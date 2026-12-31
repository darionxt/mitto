// Copyright (C) 2006, 2007, 2008, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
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
// Copyright (C) 2011 Google Inc. All Rights Reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. AND ITS CONTRIBUTORS ``AS IS''
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
// THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL APPLE INC. OR ITS CONTRIBUTORS
// BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
// CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
// SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
// CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
// THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2015 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1998, 1999 Torben Weis <weis@kde.org>
//                     1999 Lars Knoll <knoll@kde.org>
//                     1999 Antti Koivisto <koivisto@kde.org>
//                     2000 Dirk Mueller <mueller@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
//           (C) 2006 Graham Dennis (graham.dennis@gmail.com)
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
// Copyright (C) 2009 Google Inc. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.

#include "mitto/dom/animation_frame_controller.h"

#include <algorithm>
#include <tuple>
#include <utility>

#include "base/check.h"
#include "base/containers/span.h"
#include "base/functional/bind.h"
#include "base/no_destructor.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_media_query_list_event.h"
#include "mitto/dom/animation/animation_clock.h"
#include "mitto/dom/animation/document_animations.h"
#include "mitto/dom/animation/document_timeline.h"
#include "mitto/dom/display_lock_document_state.h"
#include "mitto/dom/document.h"
#include "mitto/dom/document_load_timing.h"
#include "mitto/dom/document_view_transitions.h"
#include "mitto/dom/event.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/event_target.h"
#include "mitto/dom/event_timing_queue.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_scrolling.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/intersection_observer_controller.h"
#include "mitto/dom/layout_shift_tracker.h"
#include "mitto/dom/page_animator.h"
#include "mitto/dom/paint_timing.h"
#include "mitto/dom/performance.h"
#include "mitto/dom/resize_observer_controller.h"
#include "mitto/dom/scheduler_task_context.h"
#include "mitto/dom/style_version.h"
#include "mitto/dom/time_clamper.h"
#include "mitto/dom/window.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-primitive.h"

namespace mitto {
namespace {

EventLoop& EventLoopOfPage() {
  // The Page program always makes one before it runs a script.
  EventLoop* const event_loop = EventLoop::Get();
  CHECK(event_loop);
  return *event_loop;
}

// PageAnimator::ServiceScriptedAnimations()'s clamper, one for the process,
// with a secret apart from that of performance.now().
const TimeClamper& AnimationTimeClamper() {
  static const base::NoDestructor<TimeClamper> clamper;
  return *clamper;
}

// The step of a frame that fires `event`.
AnimationFrameController::EventStep StepOf(const Event& event) {
  using EventStep = AnimationFrameController::EventStep;
  const std::u16string type = event.Type();
  if (type == u"pagereveal") {
    return EventStep::kPageReveal;
  }
  if (type == u"resize") {
    return EventStep::kResize;
  }
  if (type == u"scroll" || type == u"scrollsnapchange" ||
      type == u"scrollsnapchanging" || type == u"scrollend") {
    return EventStep::kScroll;
  }
  if (event.GetWrapperTypeInfo() ==
      &bindings::V8MediaQueryListEvent::kWrapperTypeInfo) {
    return EventStep::kMediaQuery;
  }
  return EventStep::kOther;
}

}  // namespace

struct AnimationFrameController::FrameCallback {
  int32_t id = 0;
  bool is_cancelled = false;
  bool use_legacy_time_base = false;
  v8::Global<v8::Function> callback;
  // The realms it came from, which it runs only while both have their
  // contexts.
  CallbackRealms realms;
  // CaptureCurrentTaskState(): FrameRequestCallback supports task
  // attribution, so a yield() in the callback inherits what the task that
  // asked for it had.
  cppgc::Persistent<SchedulerTaskContext> task_state;
};

// The microtask of a worker's frame: the controller, while it lasts, and the
// frame's time.
struct AnimationFrameController::WorkerFrame {
  base::WeakPtr<AnimationFrameController> controller;
  double time = 0;
};

struct AnimationFrameController::QueuedEvent {
  cppgc::Persistent<EventTarget> target;
  cppgc::Persistent<Event> event;
};

AnimationFrameController::AnimationFrameController(
    v8::Isolate* isolate,
    v8::Local<v8::Context> context,
    std::optional<base::TimeTicks> worker_time_origin)
    : isolate_(isolate),
      context_(std::make_unique<v8::Global<v8::Context>>(isolate, context)),
      worker_time_origin_(worker_time_origin) {
  // Only a document has animations, whose clock is the main thread's.
  if (!worker_time_origin_) {
    NoteRenderingBegins();
  }
}

AnimationFrameController::~AnimationFrameController() = default;

// FrameRequestCallbackCollection::RegisterFrameCallback(), then
// ScriptedAnimationController::ScheduleAnimationIfNeeded().
int32_t AnimationFrameController::RequestAnimationFrame(
    v8::Local<v8::Function> callback,
    bool legacy) {
  auto frame_callback = std::make_unique<FrameCallback>();
  // ++next_callback_id_, an int, from 1 up.
  last_id_ = static_cast<int32_t>(static_cast<uint32_t>(last_id_) + 1);
  frame_callback->id = last_id_;
  frame_callback->use_legacy_time_base = legacy;
  frame_callback->callback.Reset(isolate_, callback);
  frame_callback->realms = CallbackRealms(isolate_, callback);
  frame_callback->task_state = SchedulerTaskContext::Current(isolate_);
  callbacks_.push_back(std::move(frame_callback));
  ScheduleAnimationIfNeeded();
  return last_id_;
}

// FrameRequestCallbackCollection::CancelFrameCallback(): one that waits goes,
// and one that the current frame has yet to run is skipped.
void AnimationFrameController::CancelAnimationFrame(int32_t id) {
  const auto waiting = std::ranges::find_if(
      callbacks_, [id](const auto& callback) { return callback->id == id; });
  if (waiting != callbacks_.end()) {
    callbacks_.erase(waiting);
    return;
  }
  for (const std::unique_ptr<FrameCallback>& callback : callbacks_to_invoke_) {
    if (callback->id == id) {
      callback->is_cancelled = true;
      return;
    }
  }
}

void AnimationFrameController::EnqueueEvent(EventTarget& target, Event& event) {
  events_.push_back(std::make_unique<QueuedEvent>(
      QueuedEvent{.target = &target, .event = &event}));
  ScheduleAnimationIfNeeded();
}

void AnimationFrameController::EnqueuePerFrameEvent(EventTarget& target,
                                                    Event& event) {
  const bool is_queued = std::ranges::any_of(
      events_, [&](const std::unique_ptr<QueuedEvent>& queued) {
        return queued->target.Get() == &target &&
               queued->event->Type() == event.Type();
      });
  if (!is_queued) {
    EnqueueEvent(target, event);
  }
}

void AnimationFrameController::DropEvents() {
  events_.clear();
  media_query_listeners_.clear();
}

void AnimationFrameController::EnqueueTask(base::OnceClosure task) {
  tasks_.push_back(std::move(task));
  ScheduleAnimationIfNeeded();
}

void AnimationFrameController::EnqueueMediaQueryListeners(
    base::OnceClosure call_listeners) {
  media_query_listeners_.push_back(std::move(call_listeners));
  ScheduleAnimationIfNeeded();
}

void AnimationFrameController::RequestLayout(base::OnceClosure update) {
  layout_updates_.push_back(std::move(update));
  ScheduleAnimationIfNeeded();
}

void AnimationFrameController::RequestLayoutForChange(
    base::OnceClosure update) {
  layout_updates_.push_back(std::move(update));
  if (lifecycle_updates_deferred_ || frozen_) {
    return;
  }
  if (PageAnimator* const animator = GetPageAnimator()) {
    animator->ScheduleVisualUpdate();
    return;
  }
  ScheduleAnimationIfNeeded();
}

void AnimationFrameController::RequestPostLifecycleSteps(
    base::OnceClosure steps) {
  post_lifecycle_steps_.push_back(std::move(steps));
  ScheduleAnimationIfNeeded();
}

void AnimationFrameController::RequestFrameForAnimations() {
  animations_need_frame_ = true;
  ScheduleAnimationIfNeeded();
}

void AnimationFrameController::NoteRenderingBegins() {
  rendering_begin_ = AnimationClock::CurrentMoment();
}

bool AnimationFrameController::HasHadTimeForFrame() const {
  const AnimationClock::Moment now = AnimationClock::CurrentMoment();
  return CanBeginFrames() && rendering_begin_.task != now.task &&
         now.time - rendering_begin_.time >=
             AnimationClock::kApproximateFrameTime;
}

bool AnimationFrameController::HasHadFrameSince(
    const AnimationClock::Moment& moment) const {
  if (lifecycle_end_ > moment.time) {
    return true;
  }
  const AnimationClock::Moment now = AnimationClock::CurrentMoment();
  return HasHadTimeForFrame() && moment.task != now.task &&
         now.time - moment.time >= AnimationClock::kApproximateFrameTime;
}

bool AnimationFrameController::HasBegunFrameSince(
    const AnimationClock::Moment& moment) const {
  return frame_begin_ > moment.time || HasHadFrameSince(moment);
}

void AnimationFrameController::BeginLifecycleUpdates() {
  if (!lifecycle_updates_deferred_) {
    return;
  }
  lifecycle_updates_deferred_ = false;
  NoteRenderingBegins();
  // The top-level document's rendering beginning lets the frames of the
  // page's other documents begin too.
  if (PageAnimator* const animator = GetPageAnimator()) {
    animator->ScheduleAnimationIfNeeded();
    return;
  }
  ScheduleAnimationIfNeeded();
}

void AnimationFrameController::Resume() {
  frozen_ = false;
  if (PageAnimator* const animator = GetPageAnimator()) {
    animator->ScheduleAnimationIfNeeded();
    return;
  }
  ScheduleAnimationIfNeeded();
}

Window* AnimationFrameController::GetWindow() const {
  if (worker_time_origin_) {
    return nullptr;
  }
  const v8::HandleScope handle_scope(isolate_);
  ExecutionContext* const context =
      ExecutionContext::From(isolate_, context_->Get(isolate_));
  return context && context->IsWindow() ? static_cast<Window*>(context)
                                        : nullptr;
}

PageAnimator* AnimationFrameController::GetPageAnimator() const {
  const Window* const window = GetWindow();
  Frame* const frame = window ? window->GetFrame() : nullptr;
  return frame ? &frame->GetPageAnimator() : nullptr;
}

void AnimationFrameController::ScheduleAnimationIfNeeded() {
  if (!CanBeginFrames() || !HasScheduledFrameTasks()) {
    return;
  }
  // LocalFrameView::ScheduleAnimation(): the page's frames are its animator's.
  if (PageAnimator* const animator = GetPageAnimator()) {
    animator->ScheduleAnimationIfNeeded();
    return;
  }
  if (frame_requested_) {
    return;
  }
  frame_requested_ = true;
  EventLoopOfPage().RequestBeginFrame(
      base::BindOnce(&AnimationFrameController::ServiceScriptedAnimations,
                     weak_factory_.GetWeakPtr()));
}

// The frame of a worker's controller, or of a window's with no frame, which
// runs the steps of PageAnimator::ServiceScriptedAnimations() for its one
// document.
void AnimationFrameController::ServiceScriptedAnimations(
    base::TimeTicks frame_time) {
  frame_requested_ = false;
  // A frame asked for before the page froze.
  if (frozen_) {
    return;
  }
  if (worker_time_origin_) {
    // WorkerAnimationFrameProvider::BeginFrame(): a microtask runs the
    // callbacks, with the frame's time as performance.now() would give it.
    const v8::HandleScope handle_scope(isolate_);
    const ExecutionContext* const context =
        ExecutionContext::From(isolate_, context_->Get(isolate_));
    const double time = Performance::MonotonicTimeToDOMHighResTimeStamp(
        *worker_time_origin_, frame_time,
        context && context->CrossOriginIsolatedCapability());
    isolate_->EnqueueMicrotask(
        &AnimationFrameController::RunWorkerFrameCallbacks,
        new WorkerFrame{weak_factory_.GetWeakPtr(), time});
    return;
  }
  const base::WeakPtr<AnimationFrameController> self =
      weak_factory_.GetWeakPtr();
  ApplyCompositorScrolls(frame_time);
  UpdateAnimationTime(frame_time);
  DispatchEvents(EventStep::kPageReveal);
  // A listener may have ended the window's context, which stopped this.
  if (!self) {
    return;
  }
  FlushAutofocusCandidates();
  if (!self) {
    return;
  }
  DispatchEvents(EventStep::kResize);
  if (!self) {
    return;
  }
  DispatchEvents(EventStep::kScroll);
  if (!self) {
    return;
  }
  DispatchEvents(EventStep::kMediaQuery);
  if (!self) {
    return;
  }
  ServiceScrollAnimations();
  UpdateAnimations();
  if (!self) {
    return;
  }
  DispatchEvents(EventStep::kOther);
  if (!self) {
    return;
  }
  RunTasks();
  if (!self) {
    return;
  }
  RunFrameCallbacks();
  if (!self) {
    return;
  }
  const bool next_frame_has_callback = HasFrameCallback();
  UpdateLifecyclePhases(base::span_from_ref(self));
  if (!self) {
    return;
  }
  UpdateAnimationsAtEnd();
  {
    const v8::HandleScope handle_scope(isolate_);
    const v8::Context::Scope context_scope(context_->Get(isolate_));
    IntersectionObserverController::RunIntersectionObserverSteps(
        Window::Current());
  }
  RunPostLifecycleSteps();
  if (self && !next_frame_has_callback) {
    LetAnimationClockMoveOn();
  }
}

// static
DocumentAnimations& AnimationFrameController::CurrentDocumentAnimations() {
  return Window::Current().GetDocument().GetDocumentAnimations();
}

// PageAnimator::ServiceScriptedAnimations(): the document's animation clock
// takes the frame's time since its zero, the start of the navigation that
// loaded it, coarsened. Each document has a clock of its own.
void AnimationFrameController::UpdateAnimationTime(base::TimeTicks frame_time) {
  frame_begin_ = base::TimeTicks::Now();
  frame_time_ = frame_time;
  task_of_frame_ = AnimationClock::CurrentTask();
  const v8::HandleScope handle_scope(isolate_);
  const v8::Context::Scope context_scope(context_->Get(isolate_));
  base::TimeTicks time =
      Window::Current().GetDocumentLoadTiming().navigation_start;
  if (frame_time > time) {
    time += AnimationTimeClamper().ClampTimeResolution(
        frame_time - time, Window::Current().CrossOriginIsolatedCapability());
  }
  DocumentAnimations& animations = CurrentDocumentAnimations();
  animations.SetFrameTime(frame_time);
  AnimationClock& clock = animations.Clock();
  clock.SetAllowedToDynamicallyUpdateTime(false);
  clock.UpdateTime(time);
}

void AnimationFrameController::LetAnimationClockMoveOn() {
  const v8::HandleScope handle_scope(isolate_);
  const v8::Context::Scope context_scope(context_->Get(isolate_));
  CurrentDocumentAnimations().Clock().SetAllowedToDynamicallyUpdateTime(true);
}

void AnimationFrameController::UpdateAnimations() {
  const v8::HandleScope handle_scope(isolate_);
  const v8::Context::Scope context_scope(context_->Get(isolate_));
  CurrentDocumentAnimations().UpdateAnimationTimingForAnimationFrame();
}

void AnimationFrameController::UpdateAnimationsAtEnd() {
  const v8::HandleScope handle_scope(isolate_);
  const v8::Context::Scope context_scope(context_->Get(isolate_));
  // What asked for a frame since this one began is in it.
  animations_need_frame_ = false;
  CurrentDocumentAnimations().UpdateAnimations();
}

FrameScrolling* AnimationFrameController::GetFrameScrolling() const {
  const Window* const window = GetWindow();
  const Document* const document = window ? window->Document() : nullptr;
  return document ? document->ExistingFrameScrolling() : nullptr;
}

void AnimationFrameController::ApplyCompositorScrolls(
    base::TimeTicks frame_time) {
  const v8::HandleScope handle_scope(isolate_);
  if (FrameScrolling* const frame_scrolling = GetFrameScrolling()) {
    const v8::Context::Scope context_scope(context_->Get(isolate_));
    frame_scrolling->ApplyCompositorUpdate(frame_time);
  }
}

void AnimationFrameController::ServiceScrollAnimations() {
  const v8::HandleScope handle_scope(isolate_);
  if (FrameScrolling* const frame_scrolling = GetFrameScrolling()) {
    const v8::Context::Scope context_scope(context_->Get(isolate_));
    frame_scrolling->ServiceScrollAnimations(frame_time_);
  }
}

// ScriptedAnimationController::DispatchEvents(): the events of the step that
// wait now, each at its target, with its microtasks run before the next. Each
// listener runs those that it queues as it returns, while its incumbent is
// still backed up, as nothing encloses it, and what the dispatch queued
// otherwise runs after it.
void AnimationFrameController::DispatchEvents(EventStep step) {
  if (step == EventStep::kMediaQuery) {
    // They run no script.
    RunInContext(media_query_listeners_);
  }
  std::vector<std::unique_ptr<QueuedEvent>> events;
  std::vector<std::unique_ptr<QueuedEvent>> remaining;
  for (std::unique_ptr<QueuedEvent>& queued : events_) {
    (StepOf(*queued->event) == step ? events : remaining)
        .push_back(std::move(queued));
  }
  events_.swap(remaining);
  if (events.empty()) {
    return;
  }
  const v8::HandleScope handle_scope(isolate_);
  const v8::Context::Scope context_scope(context_->Get(isolate_));
  const base::WeakPtr<AnimationFrameController> self =
      weak_factory_.GetWeakPtr();
  for (const std::unique_ptr<QueuedEvent>& queued : events) {
    queued->target->DispatchEvent(queued->event.Get());
    if (!self) {
      return;
    }
    v8::MicrotasksScope::PerformCheckpoint(isolate_);
  }
}

// A callback gets the document's animation time in milliseconds, and a legacy
// one that time on the wall clock.
void AnimationFrameController::RunFrameCallbacks() {
  const v8::HandleScope handle_scope(isolate_);
  const v8::Context::Scope context_scope(context_->Get(isolate_));
  DocumentTimeline& timeline = CurrentDocumentAnimations().Timeline();
  const base::TimeDelta time =
      timeline.CurrentTimeDelta().value_or(base::TimeDelta());
  DocumentLoadTiming& timing = Window::Current().GetDocumentLoadTiming();
  ExecuteFrameCallbacks(
      time.InMillisecondsF(),
      timing.MonotonicTimeToPseudoWallTime(timing.navigation_start + time)
          .InMillisecondsF());
}

// Those that wait now, in the order they came; one that a task enqueues waits
// for the next frame.
void AnimationFrameController::RunTasks() {
  RunInContext(tasks_);
}

void AnimationFrameController::RunInContext(
    std::vector<base::OnceClosure>& waiting) {
  if (waiting.empty()) {
    return;
  }
  const v8::HandleScope handle_scope(isolate_);
  const v8::Context::Scope context_scope(context_->Get(isolate_));
  const base::WeakPtr<AnimationFrameController> self =
      weak_factory_.GetWeakPtr();
  std::vector<base::OnceClosure> closures;
  closures.swap(waiting);
  for (base::OnceClosure& closure : closures) {
    std::move(closure).Run();
    if (!self) {
      return;
    }
  }
}

void AnimationFrameController::FlushAutofocusCandidates() {
  if (!has_autofocus_candidates_) {
    return;
  }
  has_autofocus_candidates_ = false;
  const v8::HandleScope handle_scope(isolate_);
  const v8::Context::Scope context_scope(context_->Get(isolate_));
  Window& window = Window::Current();
  if (!window.HasDocument()) {
    return;
  }
  const cppgc::Persistent<Document> document(&window.GetDocument());
  document->FlushAutofocusCandidates();
}

void AnimationFrameController::SetHasAutofocusCandidates(bool has) {
  has_autofocus_candidates_ = has;
  if (has) {
    ScheduleAnimationIfNeeded();
  }
}

bool AnimationFrameController::HadFrameSinceStyleChange() const {
  return style_change_count_of_frame_ == StyleChangeCount();
}

bool AnimationFrameController::HasUnshownChange() const {
  return needs_commit_ || shown_style_change_count_ != StyleChangeCount();
}

bool AnimationFrameController::TakeUnshownChange() {
  const bool has_change = HasUnshownChange();
  AssumeChangesShown();
  return has_change;
}

void AnimationFrameController::AssumeChangesShown() {
  needs_commit_ = false;
  shown_style_change_count_ = StyleChangeCount();
}

void AnimationFrameController::NotifyPaintFinished() {
  const Window* const window = GetWindow();
  if (const Performance* const performance =
          window ? window->ExistingPerformance() : nullptr) {
    performance->EventTimings()->OnPaintFinished();
  }
}

void AnimationFrameController::ReceiveOverdueCaptureRects() {
  const v8::HandleScope handle_scope(isolate_);
  const v8::Context::Scope context_scope(context_->Get(isolate_));
  const Window& window = Window::Current();
  if (DocumentViewTransitions* const transitions =
          window.HasDocument() ? window.GetDocument().GetViewTransitions()
                               : nullptr) {
    transitions->ReceiveOverdueCaptureRects(base::TimeTicks::Now());
  }
}

bool AnimationFrameController::RunViewTransitionSteps() {
  const v8::HandleScope handle_scope(isolate_);
  const v8::Context::Scope context_scope(context_->Get(isolate_));
  const Window& window = Window::Current();
  DocumentViewTransitions* const transitions =
      window.HasDocument() ? window.GetDocument().GetViewTransitions()
                           : nullptr;
  return transitions && transitions->RunStepsInFrame();
}

void AnimationFrameController::WillCommitFrame() {
  const v8::HandleScope handle_scope(isolate_);
  const v8::Context::Scope context_scope(context_->Get(isolate_));
  const Window& window = Window::Current();
  if (DocumentViewTransitions* const transitions =
          window.HasDocument() ? window.GetDocument().GetViewTransitions()
                               : nullptr) {
    transitions->WillCommitFrame();
  }
}

void AnimationFrameController::SetThrottledForViewTransition(
    bool is_throttled) {
  throttled_for_view_transition_ = is_throttled;
  if (is_throttled) {
    return;
  }
  if (PageAnimator* const animator = GetPageAnimator()) {
    animator->ScheduleAnimationIfNeeded();
    return;
  }
  ScheduleAnimationIfNeeded();
}

void AnimationFrameController::MarkPaintTiming() {
  const v8::HandleScope handle_scope(isolate_);
  const v8::Context::Scope context_scope(context_->Get(isolate_));
  Window& window = Window::Current();
  if (PaintTiming* const timing = window.HasDocument()
                                      ? window.GetDocument().GetPaintTiming()
                                      : nullptr) {
    timing->NotifyPaintFinished();
  }
}

void AnimationFrameController::TrackLayoutShifts() {
  const v8::HandleScope handle_scope(isolate_);
  const v8::Context::Scope context_scope(context_->Get(isolate_));
  const Window& window = Window::Current();
  if (LayoutShiftTracker* const tracker =
          window.HasDocument() ? window.GetDocument().GetLayoutShiftTracker()
                               : nullptr) {
    tracker->NotifyPrePaintFinished();
  }
}

bool AnimationFrameController::HasHadTimeForFrameSinceStyleChange() const {
  if (HadFrameSinceStyleChange()) {
    return true;
  }
  // A frame that waits, or runs, has yet to see the change.
  const uint32_t task = AnimationClock::CurrentTask();
  if (!HasHadTimeForFrame() || HasScheduledFrameTasks() ||
      task_of_frame_ == task) {
    return false;
  }
  const std::optional<StyleChangeTask> last_change = LastStyleChangeTask();
  return !last_change || (last_change->number != task &&
                          base::TimeTicks::Now() - last_change->time >=
                              AnimationClock::kApproximateFrameTime);
}

bool AnimationFrameController::MayHaveHadFrameSince(
    const StyleChangeTask& change) const {
  if (lifecycle_time_ >= change.time) {
    return true;
  }
  // The frame that runs has yet to come to it.
  const uint32_t task = AnimationClock::CurrentTask();
  return change.number != task && task_of_frame_ != task &&
         HasHadTimeForFrame() &&
         base::TimeTicks::Now() - change.time >=
             AnimationClock::kApproximateFrameTime;
}

// static
void AnimationFrameController::UpdateLifecyclePhases(
    base::span<const base::WeakPtr<AnimationFrameController>> controllers) {
  ForEachDisplayLockState(controllers, [](DisplayLockDocumentState& locks) {
    locks.WillStartLifecycleUpdate();
  });
  // Once, and then again only after what the observers may have changed.
  bool updates_snapshots = true;
  bool needs_to_repeat = true;
  while (needs_to_repeat) {
    needs_to_repeat = false;
    for (const base::WeakPtr<AnimationFrameController>& controller :
         controllers) {
      if (controller) {
        controller->RunStyleAndLayout();
      }
    }
    if (std::exchange(updates_snapshots, false)) {
      for (const base::WeakPtr<AnimationFrameController>& controller :
           controllers) {
        if (controller && controller->UpdatePostLayoutSnapshots()) {
          needs_to_repeat = true;
        }
      }
      if (needs_to_repeat) {
        continue;
      }
    }
    ForEachDisplayLockState(controllers, [](DisplayLockDocumentState& locks) {
      locks.DidFinishLayout();
    });
    for (const base::WeakPtr<AnimationFrameController>& controller :
         controllers) {
      if (controller) {
        controller->UpdateLayoutForResizeObservers();
      }
    }
    for (const base::WeakPtr<AnimationFrameController>& controller :
         controllers) {
      if (controller) {
        controller->TrackLayoutShifts();
      }
    }
    if (RunPostLayoutIntersectionObserverSteps(controllers)) {
      needs_to_repeat = true;
      continue;
    }
    for (const base::WeakPtr<AnimationFrameController>& controller :
         controllers) {
      if (controller && controller->RunResizeObserverSteps()) {
        needs_to_repeat = true;
      }
    }
    if (needs_to_repeat) {
      updates_snapshots = true;
      continue;
    }
    for (const base::WeakPtr<AnimationFrameController>& controller :
         controllers) {
      if (controller && controller->RunViewTransitionSteps()) {
        needs_to_repeat = true;
      }
    }
  }
  for (const base::WeakPtr<AnimationFrameController>& controller :
       controllers) {
    if (controller) {
      controller->ClearResizeObserverLimit();
      controller->ScheduleNextPostLayoutSnapshots();
    }
  }
  // What one of them asked for meanwhile has come with this frame.
  ForEachDisplayLockState(controllers, [](DisplayLockDocumentState& locks) {
    locks.RequestFrameIfNeeded();
  });
}

// static
void AnimationFrameController::ForEachDisplayLockState(
    base::span<const base::WeakPtr<AnimationFrameController>> controllers,
    base::FunctionRef<void(DisplayLockDocumentState&)> function) {
  for (const base::WeakPtr<AnimationFrameController>& controller :
       controllers) {
    const Window* const window = controller ? controller->GetWindow() : nullptr;
    if (DisplayLockDocumentState* const locks =
            window && window->HasDocument()
                ? window->GetDocument().GetDisplayLockDocumentState()
                : nullptr) {
      function(*locks);
    }
  }
}

// static
bool AnimationFrameController::RunPostLayoutIntersectionObserverSteps(
    base::span<const base::WeakPtr<AnimationFrameController>> controllers) {
  bool needs_update = false;
  for (const base::WeakPtr<AnimationFrameController>& controller :
       controllers) {
    const Window* const window = controller ? controller->GetWindow() : nullptr;
    if (window && window->HasDocument()) {
      needs_update |= window->GetDocument().TakeNeedsDisplayLockUpdate();
    }
  }
  if (!needs_update) {
    return false;
  }
  HeapValueVector<cppgc::Member<DisplayLockDocumentState>> states;
  ForEachDisplayLockState(controllers,
                          [&states](DisplayLockDocumentState& locks) {
                            if (locks.IsObservingViewport()) {
                              states.push_back(&locks);
                            }
                          });
  return !states.empty() &&
         DisplayLockDocumentState::RunPostLayoutIntersectionObserverSteps(
             states);
}

void AnimationFrameController::RunStyleAndLayout() {
  needs_commit_ = HasUnshownChange();
  shown_style_change_count_ = StyleChangeCount();
  style_change_count_of_frame_ = StyleChangeCount();
  lifecycle_time_ = base::TimeTicks::Now();
  RunInContext(layout_updates_);
}

bool AnimationFrameController::UpdatePostLayoutSnapshots() {
  const v8::HandleScope handle_scope(isolate_);
  const v8::Context::Scope context_scope(context_->Get(isolate_));
  Window& window = Window::Current();
  return window.HasDocument() &&
         window.GetDocument().UpdatePostLayoutSnapshotsInFrame();
}

void AnimationFrameController::ScheduleNextPostLayoutSnapshots() {
  const v8::HandleScope handle_scope(isolate_);
  const v8::Context::Scope context_scope(context_->Get(isolate_));
  Window& window = Window::Current();
  if (window.HasDocument()) {
    window.GetDocument().ScheduleNextPostLayoutSnapshots();
  }
}

void AnimationFrameController::UpdateLayoutForResizeObservers() {
  const v8::HandleScope handle_scope(isolate_);
  const v8::Context::Scope context_scope(context_->Get(isolate_));
  if (ResizeObserverController* const resize_observers =
          Window::Current().GetResizeObserverController()) {
    resize_observers->UpdateLayoutOfTargets();
  }
}

bool AnimationFrameController::RunResizeObserverSteps() {
  const v8::HandleScope handle_scope(isolate_);
  const v8::Context::Scope context_scope(context_->Get(isolate_));
  const cppgc::Persistent<Window> window(&Window::Current());
  if (!window->HasDocument()) {
    return false;
  }
  if (DisplayLockDocumentState* const locks =
          window->GetDocument().GetDisplayLockDocumentState()) {
    // LocalFrameView::RunResizeObserverSteps().
    locks->ForgetSizesOfDisconnectedElements();
  }
  // UpdateLastSuccessfulPositionFallbacksAndAnchorScrollShift().
  const bool is_invalidated =
      window->GetDocument().UpdatePositionFallbacksInFrame();
  ResizeObserverController* const resize_observers =
      window->GetResizeObserverController();
  return (resize_observers && resize_observers->Notify(*window)) ||
         is_invalidated;
}

void AnimationFrameController::ClearResizeObserverLimit() {
  const v8::HandleScope handle_scope(isolate_);
  const v8::Context::Scope context_scope(context_->Get(isolate_));
  if (ResizeObserverController* const resize_observers =
          Window::Current().GetResizeObserverController()) {
    resize_observers->ClearLimit();
  }
}

void AnimationFrameController::RunPostLifecycleSteps() {
  lifecycle_end_ = base::TimeTicks::Now();
  style_change_count_after_frame_ = StyleChangeCount();
  RunInContext(post_lifecycle_steps_);
}

// static
void AnimationFrameController::RunWorkerFrameCallbacks(void* data) {
  const std::unique_ptr<WorkerFrame> frame(static_cast<WorkerFrame*>(data));
  AnimationFrameController* const controller = frame->controller.get();
  if (!controller) {
    return;
  }
  const v8::HandleScope handle_scope(controller->isolate_);
  const v8::Context::Scope context_scope(
      controller->context_->Get(controller->isolate_));
  controller->ExecuteFrameCallbacks(frame->time, frame->time);
}

// FrameRequestCallbackCollection::ExecuteFrameCallbacks(): the callbacks that
// wait now, each with undefined for `this`, and what it throws reported as an
// error that nothing caught. Its microtasks run before the next callback.
void AnimationFrameController::ExecuteFrameCallbacks(
    double high_res_now_ms,
    double high_res_now_ms_legacy) {
  callbacks_to_invoke_.swap(callbacks_);
  const v8::Local<v8::Context> context = context_->Get(isolate_);
  const base::WeakPtr<AnimationFrameController> self =
      weak_factory_.GetWeakPtr();
  // A callback may cancel a later one, so each is read from the list in turn.
  for (size_t i = 0; i < callbacks_to_invoke_.size(); ++i) {
    FrameCallback& frame_callback = *callbacks_to_invoke_[i];
    // InvokeAndReportException(): one of a realm, or given by one, whose
    // context has gone runs nothing, and throws an Error that no script
    // threw, which reaches no listener.
    if (frame_callback.is_cancelled || !frame_callback.realms.IsRunnable()) {
      continue;
    }
    const v8::MicrotasksScope microtasks_scope(
        context, v8::MicrotasksScope::kRunMicrotasks);
    const SchedulerTaskScope task_scope(isolate_,
                                        frame_callback.task_state.Get());
    const v8::TryCatch try_catch(isolate_);
    v8::Local<v8::Value> argument = v8::Number::New(
        isolate_, frame_callback.use_legacy_time_base ? high_res_now_ms_legacy
                                                      : high_res_now_ms);
    const v8::Local<v8::Function> callback =
        frame_callback.callback.Get(isolate_);
    std::ignore =
        callback->Call(context, v8::Undefined(isolate_), 1, &argument);
    // As InvokeAndReportException() reports it, from a verbose TryCatch, in
    // the callback's realm.
    if (try_catch.HasCaught() && try_catch.CanContinue()) {
      bindings::ReportExceptionInCallbackRealm(isolate_, callback, try_catch);
    }
    // The callback may have ended the window's context, which stopped this.
    if (!self) {
      return;
    }
  }
  callbacks_to_invoke_.clear();
}

}  // namespace mitto
