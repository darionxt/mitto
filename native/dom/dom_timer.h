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
//
// The timers of a window: setTimeout(), setInterval() and the clearing of
// either, as the HTML Standard has them, and as Chrome runs them where it
// differs: on the real clock, as delayed tasks of the Page's event loop. The
// defaults of SetIntervalWithoutClamp, LowerHighResolutionTimerThreshold and
// AlignWakeUps decide the clamp and the precision, so their files are named.
//
// Upstream: third_party/blink/renderer/core/scheduler/dom_timer.h
// Upstream: third_party/blink/renderer/core/scheduler/dom_timer.cc
// Upstream: third_party/blink/renderer/core/scheduler/scheduled_action.cc
// Upstream: third_party/blink/renderer/platform/timer.cc
// Upstream: third_party/blink/common/features.cc
// Upstream: base/task/task_features.cc

#ifndef MITTO_DOM_DOM_TIMER_H_
#define MITTO_DOM_DOM_TIMER_H_

#include <stddef.h>
#include <stdint.h>

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/time/time.h"
#include "mitto/dom/event_loop.h"
#include "v8/include/v8-forward.h"

namespace mitto {

// When a timer runs, as Chrome decides it from the HTML Standard's timer
// initialisation steps.
struct TimerSchedule {
  // How long after it is set it runs, after clamping.
  base::TimeDelta delay;
  // The timer's nesting level, which the timers that its task sets start from.
  int nesting_level = 0;
  // Whether it runs on time, rather than when the thread wakes up anyway soon
  // after.
  bool precise = false;
  // The task type of its task, by its nesting level and delay.
  TaskType task_type = TaskType::kJavascriptTimerImmediate;
};

// The schedule of a timer set with `timeout` while a timer of `nesting_level`
// runs, or 0 outside a timer.
TimerSchedule ScheduleTimer(int nesting_level, base::TimeDelta timeout);

// The interval of a repeating timer whose nesting level has just become
// `nesting_level`, which was `interval`: at least 4 milliseconds once it is
// deep enough.
base::TimeDelta RepeatIntervalAt(int nesting_level, base::TimeDelta interval);

// The timers of one window's context. It stops each when it goes, or when
// Stop() says the context has gone, as Blink stops a context's timers when the
// context is destroyed.
class DOMTimerCoordinator {
 public:
  // The timers run in `context`.
  DOMTimerCoordinator(v8::Isolate* isolate, v8::Local<v8::Context> context);

  DOMTimerCoordinator(const DOMTimerCoordinator&) = delete;
  DOMTimerCoordinator& operator=(const DOMTimerCoordinator&) = delete;

  ~DOMTimerCoordinator();

  // Each returns the timer's ID, which is never 0, or 0 for a timer that it
  // does not set: one whose handler is an empty string, as in Chrome.
  int32_t SetTimeout(v8::Local<v8::Function> handler,
                     int32_t timeout,
                     const std::vector<v8::Local<v8::Value>>& arguments);
  int32_t SetTimeout(const std::u16string& handler, int32_t timeout);
  int32_t SetInterval(v8::Local<v8::Function> handler,
                      int32_t timeout,
                      const std::vector<v8::Local<v8::Value>>& arguments);
  int32_t SetInterval(const std::u16string& handler, int32_t timeout);

  // Stops the timer with ID `id`, if there is one, whichever kind it is.
  void Clear(int32_t id);

  // DOMTimer::ContextDestroyed(): no timer runs again. The one that runs now,
  // whose action may have ended the context, returns first, and the timers go
  // with the coordinator.
  void Stop();

  // FrameScheduler's frozen queues, as the back/forward cache freezes a
  // window: a timer whose time comes while frozen does not run, and runs once
  // the queues thaw, in the order the times came, as the task that waited in a
  // frozen queue does: one of no delay as Resume() thaws them, and one that
  // had a delay after what the page's resume and pageshow listeners post, as
  // ResumeDelayed() says they have.
  void Freeze() { frozen_ = true; }
  void Resume();
  void ResumeDelayed();

  // How many timers are set.
  size_t size() const { return timers_.size(); }

 private:
  class DOMTimer;
  friend class DOMTimer;

  // A timer's handler: a function and its arguments, or source text.
  struct Action;

  int32_t Install(std::unique_ptr<Action> action,
                  int32_t timeout,
                  bool single_shot);
  // Whether the entered window may access this context's window, as Blink's
  // ScheduledAction asks before it keeps a handler, which a window's script
  // that took this window's setTimeout() may no longer do once
  // document.domain parted the two. True for a worker's context.
  bool EnteredMayAccess() const;
  int32_t NextId();
  // Takes the timer with ID `id` out of the list, if there is one.
  std::unique_ptr<DOMTimer> Take(int32_t id);
  void Execute(const Action& action);
  // Runs each of the timers with `ids` that is still set as soon as it can.
  void RunSoon(const std::vector<int32_t>& ids);

  const raw_ptr<v8::Isolate> isolate_;
  const std::unique_ptr<v8::Global<v8::Context>> context_;
  std::map<int32_t, std::unique_ptr<DOMTimer>> timers_;
  int32_t circular_sequential_id_ = 0;
  // The nesting level of the timer that runs, or 0.
  int timer_nesting_level_ = 0;
  // The timers cleared while a timer runs, which go once it returns, since the
  // one that runs may be among them.
  std::vector<std::unique_ptr<DOMTimer>> clearing_;
  bool frozen_ = false;
  // The IDs of the timers whose times came while frozen, and those of them
  // that had a delay.
  std::vector<int32_t> held_;
  std::vector<int32_t> held_delayed_;
};

}  // namespace mitto

#endif  // MITTO_DOM_DOM_TIMER_H_
