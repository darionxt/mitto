// Copyright (C) 2008 Apple Inc. All Rights Reserved.
// Copyright (C) 2006, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2009 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright (C) 2007-2009 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/dom_timer.h"

#include <algorithm>
#include <limits>
#include <optional>
#include <utility>

#include "base/check.h"
#include "base/functional/bind.h"
#include "base/location.h"
#include "base/memory/raw_ref.h"
#include "base/numerics/clamped_math.h"
#include "base/numerics/safe_conversions.h"
#include "base/timer/timer.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/dom/error_reporting.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/window.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-persistent-handle.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-script.h"

namespace mitto {
namespace {

// Chrome increments the nesting level before it compares it, contrary to the
// order of the HTML Standard's steps (crbug.com/1108877), and compares it
// with 6, which gives the standard's outcome: the seventh timer of a chain is
// the first that is clamped.
constexpr int kMaxTimerNestingLevel = 6;
constexpr base::TimeDelta kMinimumInterval = base::Milliseconds(4);

// Timers shorter than this run on time, and longer ones when the thread wakes
// up anyway soon after, as Chrome has it with neither its lower threshold nor
// //base's aligned wake-ups on, as on stable by default.
constexpr base::TimeDelta kMaxHighResolutionInterval = base::Milliseconds(32);

}  // namespace

TimerSchedule ScheduleTimer(int nesting_level, base::TimeDelta timeout) {
  TimerSchedule schedule;
  // Step 10.
  if (timeout.is_negative()) {
    timeout = base::TimeDelta();
  }
  // Steps 12 and 13, before step 11, as in Chrome.
  schedule.nesting_level = base::ClampAdd(nesting_level, 1);
  schedule.precise = timeout < kMaxHighResolutionInterval;
  // Step 11.
  if (schedule.nesting_level > kMaxTimerNestingLevel &&
      timeout < kMinimumInterval) {
    timeout = kMinimumInterval;
  }
  // DOMTimer::DOMTimer(): its task type by its nesting level and timeout.
  if (schedule.nesting_level > kMaxTimerNestingLevel) {
    schedule.task_type = TaskType::kJavascriptTimerDelayedHighNesting;
  } else if (timeout.is_zero()) {
    schedule.task_type = TaskType::kJavascriptTimerImmediate;
  } else {
    schedule.task_type = TaskType::kJavascriptTimerDelayedLowNesting;
  }
  // No clamp to 1 millisecond: setTimeout() has none, and setInterval() none
  // since SetIntervalWithoutClamp, which stable has on.
  schedule.delay = timeout;
  return schedule;
}

base::TimeDelta RepeatIntervalAt(int nesting_level, base::TimeDelta interval) {
  if (nesting_level == kMaxTimerNestingLevel + 1 &&
      interval < kMinimumInterval) {
    return kMinimumInterval;
  }
  return interval;
}

struct DOMTimerCoordinator::Action {
  v8::Global<v8::Function> function;
  // The realms that a function came from, which it runs only while both have
  // their contexts.
  CallbackRealms realms;
  std::vector<v8::Global<v8::Value>> arguments;
  std::u16string code;
};

// One timer, and the //base timer that runs its task.
class DOMTimerCoordinator::DOMTimer {
 public:
  DOMTimer(DOMTimerCoordinator& coordinator,
           int32_t id,
           std::unique_ptr<Action> action,
           const TimerSchedule& schedule,
           bool single_shot)
      : coordinator_(coordinator),
        id_(id),
        action_(std::move(action)),
        nesting_level_(schedule.nesting_level),
        delay_policy_(schedule.precise
                          ? base::subtle::DelayPolicy::kPrecise
                          : base::subtle::DelayPolicy::kFlexibleNoSooner) {
    if (!single_shot) {
      repeat_interval_ = schedule.delay;
    }
    // TimerBase::Start(): no delay is a null time, for which the task is an
    // immediate one, ordered with the tasks posted beside it, not a delayed
    // one ordered once its time comes.
    next_fire_time_ = schedule.delay.is_zero()
                          ? base::TimeTicks()
                          : base::TimeTicks::Now() + schedule.delay;
    // DOMTimer::MoveToNewTaskRunner(): the queue of its task type.
    if (EventLoop* const event_loop = EventLoop::Get()) {
      timer_.SetTaskRunner(event_loop->TaskRunner(schedule.task_type));
    }
    Arm();
  }

  DOMTimer(const DOMTimer&) = delete;
  DOMTimer& operator=(const DOMTimer&) = delete;

  ~DOMTimer() = default;

  void Stop() { timer_.Stop(); }

  // Runs the timer's task as soon as it can, as a task that waited in a
  // frozen queue does once the queue thaws, without moving its next time.
  void RunSoon() {
    timer_.Start(FROM_HERE, base::TimeTicks(),
                 base::BindOnce(&DOMTimer::Fired, base::Unretained(this)),
                 delay_policy_);
  }

 private:
  void Arm() {
    timer_.Start(FROM_HERE, next_fire_time_,
                 base::BindOnce(&DOMTimer::Fired, base::Unretained(this)),
                 delay_policy_);
  }

  // Blink's TimerBase::RunInternal() and DOMTimer::Fired().
  void Fired() {
    DOMTimerCoordinator& coordinator = *coordinator_;
    if (coordinator.frozen_) {
      (next_fire_time_.is_null() ? coordinator.held_
                                 : coordinator.held_delayed_)
          .push_back(id_);
      return;
    }
    coordinator.timer_nesting_level_ = nesting_level_;
    if (repeat_interval_) {
      // The next run is on the grid of the interval, past a twentieth of it
      // from now, so that a late wake-up does not run it twice to catch up.
      const base::TimeTicks now = base::TimeTicks::Now();
      if (repeat_interval_->is_zero()) {
        next_fire_time_ = base::TimeTicks();
      } else {
        next_fire_time_ =
            (now + *repeat_interval_ / 20)
                .SnappedToNextTick(next_fire_time_, *repeat_interval_);
      }
      nesting_level_ = base::ClampAdd(nesting_level_, 1);
      const base::TimeDelta interval =
          RepeatIntervalAt(nesting_level_, *repeat_interval_);
      // DOMTimer::Fired() and TimerBase::AugmentRepeatInterval(): a clamped
      // interval moves the next run on, but not before now.
      if (interval != *repeat_interval_) {
        next_fire_time_ =
            std::max(now, next_fire_time_ + (interval - *repeat_interval_));
      }
      repeat_interval_ = interval;
      Arm();
      // The action may clear this timer, which then waits in `clearing_`.
      coordinator.Execute(*action_);
      coordinator.timer_nesting_level_ = 0;
      coordinator.clearing_.clear();
      return;
    }
    // A one-shot timer leaves the list before its action runs.
    std::unique_ptr<DOMTimer> self = coordinator.Take(id_);
    coordinator.Execute(*action_);
    coordinator.timer_nesting_level_ = 0;
    coordinator.clearing_.clear();
  }

  const raw_ref<DOMTimerCoordinator> coordinator_;
  const int32_t id_;
  const std::unique_ptr<Action> action_;
  int nesting_level_;
  const base::subtle::DelayPolicy delay_policy_;
  std::optional<base::TimeDelta> repeat_interval_;
  base::TimeTicks next_fire_time_;
  base::DeadlineTimer timer_;
};

DOMTimerCoordinator::DOMTimerCoordinator(v8::Isolate* isolate,
                                         v8::Local<v8::Context> context)
    : isolate_(isolate),
      context_(std::make_unique<v8::Global<v8::Context>>(isolate, context)) {}

DOMTimerCoordinator::~DOMTimerCoordinator() = default;

int32_t DOMTimerCoordinator::SetTimeout(
    v8::Local<v8::Function> handler,
    int32_t timeout,
    const std::vector<v8::Local<v8::Value>>& arguments) {
  auto action = std::make_unique<Action>();
  // A handler that the entered window may not reach is dropped, and the timer
  // runs nothing, as ScheduledAction leaves its function null.
  if (EnteredMayAccess()) {
    action->function.Reset(isolate_, handler);
    action->realms = CallbackRealms(isolate_, handler);
    for (const v8::Local<v8::Value> argument : arguments) {
      action->arguments.emplace_back(isolate_, argument);
    }
  }
  return Install(std::move(action), timeout, /*single_shot=*/true);
}

int32_t DOMTimerCoordinator::SetTimeout(const std::u16string& handler,
                                        int32_t timeout) {
  // Chrome sets no timer to run nothing.
  if (handler.empty()) {
    return 0;
  }
  auto action = std::make_unique<Action>();
  if (EnteredMayAccess()) {
    action->code = handler;
  }
  return Install(std::move(action), timeout, /*single_shot=*/true);
}

int32_t DOMTimerCoordinator::SetInterval(
    v8::Local<v8::Function> handler,
    int32_t timeout,
    const std::vector<v8::Local<v8::Value>>& arguments) {
  auto action = std::make_unique<Action>();
  if (EnteredMayAccess()) {
    action->function.Reset(isolate_, handler);
    action->realms = CallbackRealms(isolate_, handler);
    for (const v8::Local<v8::Value> argument : arguments) {
      action->arguments.emplace_back(isolate_, argument);
    }
  }
  return Install(std::move(action), timeout, /*single_shot=*/false);
}

int32_t DOMTimerCoordinator::SetInterval(const std::u16string& handler,
                                         int32_t timeout) {
  if (handler.empty()) {
    return 0;
  }
  auto action = std::make_unique<Action>();
  if (EnteredMayAccess()) {
    action->code = handler;
  }
  return Install(std::move(action), timeout, /*single_shot=*/false);
}

bool DOMTimerCoordinator::EnteredMayAccess() const {
  const v8::HandleScope handle_scope(isolate_);
  const Window* const target = Window::From(isolate_, context_->Get(isolate_));
  const Window* const entered = Window::Entered();
  return !target || !entered || entered == target || !target->HasDocument() ||
         !entered->HasDocument() || Window::CanAccess(*entered, *target);
}

void DOMTimerCoordinator::Clear(int32_t id) {
  if (id <= 0) {
    return;
  }
  std::unique_ptr<DOMTimer> timer = Take(id);
  // A repeating timer that clears itself goes once its action returns.
  if (timer && timer_nesting_level_ != 0) {
    clearing_.push_back(std::move(timer));
  }
}

void DOMTimerCoordinator::Stop() {
  for (const auto& [id, timer] : timers_) {
    timer->Stop();
  }
  for (const std::unique_ptr<DOMTimer>& timer : clearing_) {
    timer->Stop();
  }
}

void DOMTimerCoordinator::Resume() {
  frozen_ = false;
  RunSoon(std::exchange(held_, {}));
}

void DOMTimerCoordinator::ResumeDelayed() {
  RunSoon(std::exchange(held_delayed_, {}));
}

void DOMTimerCoordinator::RunSoon(const std::vector<int32_t>& ids) {
  for (const int32_t id : ids) {
    if (const auto found = timers_.find(id); found != timers_.end()) {
      found->second->RunSoon();
    }
  }
}

int32_t DOMTimerCoordinator::Install(std::unique_ptr<Action> action,
                                     int32_t timeout,
                                     bool single_shot) {
  const int32_t id = NextId();
  const TimerSchedule schedule =
      ScheduleTimer(timer_nesting_level_, base::Milliseconds(timeout));
  timers_.emplace(id, std::make_unique<DOMTimer>(*this, id, std::move(action),
                                                 schedule, single_shot));
  return id;
}

int32_t DOMTimerCoordinator::NextId() {
  while (true) {
    if (circular_sequential_id_ == std::numeric_limits<int32_t>::max()) {
      circular_sequential_id_ = 1;
    } else {
      ++circular_sequential_id_;
    }
    if (!timers_.contains(circular_sequential_id_)) {
      return circular_sequential_id_;
    }
  }
}

std::unique_ptr<DOMTimerCoordinator::DOMTimer> DOMTimerCoordinator::Take(
    int32_t id) {
  const auto found = timers_.find(id);
  if (found == timers_.end()) {
    return nullptr;
  }
  std::unique_ptr<DOMTimer> timer = std::move(found->second);
  timers_.erase(found);
  return timer;
}

// Blink's ScheduledAction::Execute(): a function is called with the window as
// `this` and the timer's arguments; source text runs as a classic script. What
// either throws is reported, as an error that nothing caught.
void DOMTimerCoordinator::Execute(const Action& action) {
  const v8::HandleScope handle_scope(isolate_);
  const v8::Local<v8::Context> context = context_->Get(isolate_);
  const v8::Context::Scope context_scope(context);
  // ScheduledAction::Execute().
  Window* const window = Window::From(isolate_, context);
  if (window && !window->CanExecuteScripts(/*about_to_execute=*/true)) {
    return;
  }
  // InvokeAndReportException(): a function of a realm, or given by one,
  // whose context has gone runs nothing, and throws an Error that no script
  // threw, which reaches no listener.
  if (!action.function.IsEmpty() && !action.realms.IsRunnable()) {
    return;
  }
  // Nor one whose handler ScheduledAction dropped.
  if (action.function.IsEmpty() && action.code.empty()) {
    return;
  }
  if (!action.function.IsEmpty()) {
    std::vector<v8::Local<v8::Value>> arguments;
    arguments.reserve(action.arguments.size());
    for (const v8::Global<v8::Value>& argument : action.arguments) {
      arguments.push_back(argument.Get(isolate_));
    }
    // CallbackInvokeHelper: the realm that set the timer is the backup
    // incumbent, and the function runs in its own realm, the entry of what it
    // calls, as a listener does, with the window for `this`.
    std::optional<v8::Context::BackupIncumbentScope> incumbent_scope;
    if (v8::Local<v8::Context> incumbent_context;
        ExecutionContext::V8ContextOf(isolate_, action.realms.incumbent())
            .ToLocal(&incumbent_context)) {
      incumbent_scope.emplace(incumbent_context);
    }
    const v8::Local<v8::Function> function = action.function.Get(isolate_);
    v8::Local<v8::Context> function_context;
    if (!function->GetCreationContext(isolate_).ToLocal(&function_context)) {
      function_context = context;
    }
    const v8::Context::Scope function_scope(function_context);
    // V8ScriptRunner::CallFunction() runs the microtasks once the function
    // returns, while the incumbent is still backed up, so that a promise job
    // with no script of a page's on the stack takes it. After the TryCatch,
    // so that what the function threw is reported first, as Blink's verbose
    // TryCatch reports it as it is thrown.
    const v8::MicrotasksScope microtasks_scope(
        context, v8::MicrotasksScope::kRunMicrotasks);
    const v8::TryCatch try_catch(isolate_);
    std::ignore = function->Call(function_context, context->Global(),
                                 base::checked_cast<int>(arguments.size()),
                                 arguments.data());
    // A function's exception goes to the function's realm.
    if (try_catch.HasCaught() && try_catch.CanContinue()) {
      bindings::ReportExceptionInCallbackRealm(isolate_, function, try_catch);
    }
    return;
  }
  // Blink's ScheduledAction: a classic script of no URL whose errors are not
  // muted (kDoNotSanitize), even when a script of another origin set it, so
  // that an error reports the document's URL and its error object, which go
  // to the timer's window.
  const v8::MicrotasksScope microtasks_scope(
      context, v8::MicrotasksScope::kRunMicrotasks);
  const v8::TryCatch try_catch(isolate_);
  v8::Local<v8::String> source;
  v8::Local<v8::Script> script;
  v8::ScriptOrigin origin = ClassicScriptOrigin(v8::String::Empty(isolate_),
                                                /*muted_errors=*/false);
  if (action.code.size() <= static_cast<size_t>(v8::String::kMaxLength) &&
      v8::String::NewFromTwoByte(
          isolate_, reinterpret_cast<const uint16_t*>(action.code.data()),
          v8::NewStringType::kNormal,
          base::checked_cast<int>(action.code.size()))
          .ToLocal(&source) &&
      v8::Script::Compile(context, source, &origin).ToLocal(&script)) {
    std::ignore = script->Run(context);
  }
  if (try_catch.HasCaught() && try_catch.CanContinue()) {
    bindings::ReportException(isolate_, try_catch.Exception(),
                              try_catch.Message());
  }
}

}  // namespace mitto
