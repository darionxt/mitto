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
//
// The animation frame callbacks of a window's context: requestAnimationFrame(),
// webkitRequestAnimationFrame() and cancelAnimationFrame() as Chrome runs
// them. A callback runs in the next frame that the page's animator begins,
// with the frame's time on the document's clock, coarsened, and every
// callback of a frame gets the same time. A callback asked for in a frame runs
// in the next. Events that the DOM queues for a frame, such as a dialog's
// close, fire in it before the callbacks, pagereveal first, and once these have
// run, the document is laid out, if something waits for that, and its
// ResizeObservers hear of it. A window with no frame, the program's given a
// script, asks the event loop for its frames itself.
//
// A dedicated worker's, as Blink's WorkerAnimationFrameProvider runs them,
// runs all of a frame's callbacks in one microtask, each with the frame's time
// since the worker's time origin, coarsened as performance.now() is.
//
// Upstream: third_party/blink/renderer/core/frame/local_dom_window.cc
// Upstream: third_party/blink/renderer/core/dom/scripted_animation_controller.cc
// Upstream: third_party/blink/renderer/core/dom/frame_request_callback_collection.cc
// Upstream: third_party/blink/renderer/core/page/page_animator.cc
// Upstream: third_party/blink/renderer/core/frame/local_frame_view.cc

#ifndef MITTO_DOM_ANIMATION_FRAME_CONTROLLER_H_
#define MITTO_DOM_ANIMATION_FRAME_CONTROLLER_H_

#include <stddef.h>
#include <stdint.h>

#include <memory>
#include <optional>
#include <vector>

#include "base/containers/span.h"
#include "base/functional/callback.h"
#include "base/functional/function_ref.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "mitto/dom/animation/animation_clock.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-persistent-handle.h"

namespace mitto {

class DisplayLockDocumentState;
class DocumentAnimations;
class Event;
class EventTarget;
class FrameScrolling;
class PageAnimator;
class Window;
struct StyleChangeTask;

class AnimationFrameController {
 public:
  // The callbacks run in `context`, a window's, or with
  // `worker_time_origin`, a dedicated worker's.
  AnimationFrameController(
      v8::Isolate* isolate,
      v8::Local<v8::Context> context,
      std::optional<base::TimeTicks> worker_time_origin = std::nullopt);

  AnimationFrameController(const AnimationFrameController&) = delete;
  AnimationFrameController& operator=(const AnimationFrameController&) = delete;

  ~AnimationFrameController();

  // Returns the callback's ID, from 1 up. A `legacy` callback, of
  // webkitRequestAnimationFrame(), gets the frame's time on the wall clock.
  int32_t RequestAnimationFrame(v8::Local<v8::Function> callback, bool legacy);
  void CancelAnimationFrame(int32_t id);
  // ScriptedAnimationController::EnqueueEvent(): `event` fires at `target` in
  // the next frame, before its callbacks.
  void EnqueueEvent(EventTarget& target, Event& event);
  // ScriptedAnimationController::EnqueuePerFrameEvent(): the same, unless an
  // event of that type waits for `target` already, as one `scroll` tells of
  // all that a frame scrolled.
  void EnqueuePerFrameEvent(EventTarget& target, Event& event);

  // The window goes on with another document. In Blink each document has a
  // controller of its own, so the events that the old one's wait with never
  // fire.
  void DropEvents();

  // ScriptedAnimationController::EnqueueTask(), as Document's
  // EnqueueAnimationFrameTask() asks it: `task` runs in the next frame, after
  // its events and before its callbacks, where script may run, as the focus
  // of a fragment's element does.
  void EnqueueTask(base::OnceClosure task);
  // ScriptedAnimationController::EnqueueMediaQueryChangeListeners():
  // `call_listeners` runs in the next frame, before the events of its media
  // queries.
  void EnqueueMediaQueryListeners(base::OnceClosure call_listeners);

  // `update` lays out the window's document where the next frame lays out
  // each, or the frame that runs now, if it has yet to do so once more.
  void RequestLayout(base::OnceClosure update);
  // The same for what goes by a change alone, for which
  // PageAnimator::ScheduleVisualUpdate() asks for the frame.
  void RequestLayoutForChange(base::OnceClosure update);
  bool HasLayoutUpdates() const { return !layout_updates_.empty(); }
  // LocalFrameView's post-lifecycle steps, where an intersection observer
  // that delivers in them, as Blink's observer of lazy images does, hears of
  // what came near the viewport: `steps` runs at the end of the next frame,
  // once everything is laid out.
  void RequestPostLifecycleSteps(base::OnceClosure steps);
  // Whether the lifecycle of a frame has seen the last change that
  // StyleChangeCount() counts.
  bool HadFrameSinceStyleChange() const;
  // StyleChangeCount() at the end of the last frame's lifecycle, with what its
  // own layout changed, or none before the first frame.
  std::optional<uint64_t> StyleChangeCountAfterFrame() const {
    return style_change_count_after_frame_;
  }
  // The same of Chrome, which has frames that nothing here asks for.
  bool HasHadTimeForFrameSinceStyleChange() const;
  // Whether the lifecycle of a frame, here or in Chrome, may have seen
  // `change`, the first of some.
  bool MayHaveHadFrameSince(const StyleChangeTask& change) const;

  // The animations of the window's document need a frame. Its end, which
  // UpdateAnimationsAtEnd() is, does away with the need.
  void RequestFrameForAnimations();

  // LayerTreeHost::SetNeedsCommit(): the display has something else to show of
  // the window's document than a change of styles, as after a scroll.
  void SetNeedsCommit() { needs_commit_ = true; }
  // Whether anything changed since the last frame that the display would show.
  bool HasUnshownChange() const;
  // The same at the end of a frame, which shows it, and also what its own
  // layout changed, such as the inner editor that a text field gets with its
  // style.
  bool TakeUnshownChange();
  // PageAnimator::AssumeChangesShown().
  void AssumeChangesShown();
  // PaintTiming::NotifyPaintFinished(): a frame has painted the document.
  void NotifyPaintFinished();
  // The same for the document's PaintTiming.
  void MarkPaintTiming();
  // LocalFrameView::RunPrePaintLifecyclePhase(), after each layout of a frame:
  // finds what is not where it was.
  void TrackLayoutShifts();
  // What the display should have answered to the document's view transitions by
  // the time that a frame begins.
  void ReceiveOverdueCaptureRects();
  // LocalFrameView::RunViewTransitionSteps(): whether the lifecycle has to run
  // again after it.
  bool RunViewTransitionSteps();
  // WillCommitCompositorFrame(), for a view transition that waits for it.
  void WillCommitFrame();

  // Whether Chrome would have had a frame of the window's document by now: its
  // rendering began in an earlier task, and a frame's time ago.
  bool HasHadTimeForFrame() const;
  // Whether the lifecycle of a frame, whose layout Blink runs after the
  // callbacks, has come since `moment`, or by now would have in Chrome, which
  // has one frame after the other.
  bool HasHadFrameSince(const AnimationClock::Moment& moment) const;
  // The same, but from the beginning of a frame on, before its callbacks.
  bool HasBegunFrameSince(const AnimationClock::Moment& moment) const;

  bool AnimationsNeedFrame() const { return animations_need_frame_; }

  // How many callbacks, events and tasks wait for a frame.
  size_t size() const {
    return callbacks_.size() + events_.size() + tasks_.size();
  }

  // LocalFrameView's lifecycle updates, which a document that a navigation
  // loads holds back until Document::BeginLifecycleUpdatesIfRenderingReady():
  // no frame comes before then, so what waits for one waits on.
  void DeferLifecycleUpdates() { lifecycle_updates_deferred_ = true; }
  // LocalFrameView::SetThrottledForViewTransition(): no frame comes while the
  // display shows the state before a view transition of the document.
  void SetThrottledForViewTransition(bool is_throttled);
  void BeginLifecycleUpdates();

  // ScriptedAnimationController::ContextDestroyed(): nothing runs in a frame
  // again, not even in the frame that runs now, whose callback may have ended
  // the context. What waits goes with the controller.
  void Stop() { weak_factory_.InvalidateWeakPtrs(); }

  // A page that the back/forward cache freezes, which is hidden, begins no
  // frame, so what waits for one waits on until Resume(), as a page in
  // Chrome's cache gets no frames from its compositor.
  void Freeze() { frozen_ = true; }
  void Resume();

  // What the page's animator asks of a window's controller.
  bool IsFrozen() const { return frozen_; }
  bool LifecycleUpdatesDeferred() const { return lifecycle_updates_deferred_; }
  bool CanBeginFrames() const {
    return !frozen_ && !lifecycle_updates_deferred_ &&
           !throttled_for_view_transition_;
  }
  // HasScheduledFrameTasks(): whether a callback, an event, a task, an
  // animation, a layout, post-lifecycle steps or the document's autofocus
  // candidates wait for a frame.
  bool HasScheduledFrameTasks() const {
    return HasFrameCallback() || !events_.empty() || !tasks_.empty() ||
           !media_query_listeners_.empty() || animations_need_frame_ ||
           !layout_updates_.empty() || !post_lifecycle_steps_.empty() ||
           has_autofocus_candidates_;
  }
  bool HasFrameCallback() const { return !callbacks_.empty(); }
  base::WeakPtr<AnimationFrameController> GetWeakPtr() {
    return weak_factory_.GetWeakPtr();
  }
  // The steps of a frame, each of which the animator runs for every document
  // before the next. The document's animation clock takes the frame's time, and
  // keeps it until LetAnimationClockMoveOn().
  void UpdateAnimationTime(base::TimeTicks frame_time);
  // The time of the frame that runs, or of the last one, not coarsened.
  base::TimeTicks FrameTime() const { return frame_time_; }
  // What Chrome's compositor scrolled since the last frame, which the main
  // thread hears of with the frame, before its steps.
  void ApplyCompositorScrolls(base::TimeTicks frame_time);
  // UpdateAnimationsForDocument(): the smooth scrolls of the main thread.
  void ServiceScrollAnimations();
  // ScriptedAnimationController::DispatchEvents() with a filter: the events
  // of `step` that wait now fire, and the rest wait on.
  enum class EventStep {
    kPageReveal,
    kResize,
    // `scroll` and `scrollend`, and what comes with scroll snapping.
    kScroll,
    // The MediaQueryListEvents.
    kMediaQuery,
    // Those of no other step, such as a dialog's close.
    kOther,
  };
  void DispatchEvents(EventStep step);
  // DocumentAnimations::UpdateAnimationTimingForAnimationFrame().
  void UpdateAnimations();
  void RunTasks();
  // Step 7: Document::FlushAutofocusCandidates() of the window's document,
  // which tells the controller whether its candidates still wait, as Blink's
  // HasScheduledFrameTasks() asks it, and whose focus runs listeners.
  void FlushAutofocusCandidates();
  void SetHasAutofocusCandidates(bool has);
  void RunFrameCallbacks();
  // LocalFrameView::UpdateLifecyclePhasesInternal() for the documents of
  // `controllers`, up to where a frame would paint: lays out each, then tells
  // their ResizeObservers, and does so again for as long as one of these had
  // anything to hear. They run script, which may end the context of any of the
  // documents.
  static void UpdateLifecyclePhases(
      base::span<const base::WeakPtr<AnimationFrameController>> controllers);
  // DocumentAnimations::UpdateAnimations(), once the styles are up to date.
  void UpdateAnimationsAtEnd();
  void RunPostLifecycleSteps();
  void LetAnimationClockMoveOn();

 private:
  struct FrameCallback;
  struct QueuedEvent;
  struct WorkerFrame;

  // The window whose document has its frames here, or null.
  Window* GetWindow() const;
  // What scrolls in the window's document, or null while nothing has.
  FrameScrolling* GetFrameScrolling() const;
  // The animator of the page of the window's frame, or null for a worker's
  // controller and a window with no frame.
  PageAnimator* GetPageAnimator() const;
  void ScheduleAnimationIfNeeded();
  // Notes when Chrome could begin the first frame.
  void NoteRenderingBegins();
  // Those of the document that the window of the current context shows.
  static DocumentAnimations& CurrentDocumentAnimations();
  // A frame that this controller asked the event loop for itself.
  void ServiceScriptedAnimations(base::TimeTicks frame_time);
  void ExecuteFrameCallbacks(double high_res_now_ms,
                             double high_res_now_ms_legacy);
  // Runs those of `waiting` that wait now, in the order they came, until one
  // ends the window's context. One that comes meanwhile waits on.
  void RunInContext(std::vector<base::OnceClosure>& waiting);
  // RunStyleAndLayoutLifecyclePhases(): what RequestLayout() asked for.
  void RunStyleAndLayout();
  // LocalFrameView::RunSnapshotPostLayoutStateSteps(): whether the boxes are
  // out of date after it.
  bool UpdatePostLayoutSnapshots();
  void ScheduleNextPostLayoutSnapshots();
  // The rest of it: what the window's ResizeObservers observe, in this document
  // or another.
  void UpdateLayoutForResizeObservers();
  // LocalFrameView::RunResizeObserverSteps(): whether the boxes may be out of
  // date after it.
  bool RunResizeObserverSteps();
  void ClearResizeObserverLimit();
  // Those of the documents that have elements which skip their contents.
  static void ForEachDisplayLockState(
      base::span<const base::WeakPtr<AnimationFrameController>> controllers,
      base::FunctionRef<void(DisplayLockDocumentState&)> function);
  // LocalFrameView::RunPostLayoutIntersectionObserverSteps(), if something of
  // the documents was laid out again: whether an element shows its contents
  // now, for which this frame has to lay out once more.
  static bool RunPostLayoutIntersectionObserverSteps(
      base::span<const base::WeakPtr<AnimationFrameController>> controllers);
  // The microtask of a worker's frame.
  static void RunWorkerFrameCallbacks(void* data);

  const raw_ptr<v8::Isolate> isolate_;
  const std::unique_ptr<v8::Global<v8::Context>> context_;
  const std::optional<base::TimeTicks> worker_time_origin_;
  // Those that wait for the next frame, and those that the current frame
  // runs.
  std::vector<std::unique_ptr<FrameCallback>> callbacks_;
  std::vector<std::unique_ptr<FrameCallback>> callbacks_to_invoke_;
  std::vector<std::unique_ptr<QueuedEvent>> events_;
  std::vector<base::OnceClosure> tasks_;
  std::vector<base::OnceClosure> media_query_listeners_;
  bool has_autofocus_candidates_ = false;
  std::vector<base::OnceClosure> layout_updates_;
  std::vector<base::OnceClosure> post_lifecycle_steps_;
  // StyleChangeCount() where the last frame laid out last, or none before the
  // first frame.
  std::optional<uint64_t> style_change_count_of_frame_;
  std::optional<uint64_t> style_change_count_after_frame_;
  // When that was.
  base::TimeTicks lifecycle_time_;
  // What HasUnshownChange() goes by: StyleChangeCount() at the last change of
  // styles that the display shows, and whether anything else changed.
  std::optional<uint64_t> shown_style_change_count_;
  bool needs_commit_ = false;
  int32_t last_id_ = 0;
  bool animations_need_frame_ = false;
  bool frame_requested_ = false;
  bool lifecycle_updates_deferred_ = false;
  bool frozen_ = false;
  bool throttled_for_view_transition_ = false;
  // When the window's document could first have a frame.
  AnimationClock::Moment rendering_begin_;
  // When its last frame began and when the lifecycle of one was last done, or
  // null before the first.
  base::TimeTicks frame_begin_;
  base::TimeTicks lifecycle_end_;
  // FrameTime(), and the task of that frame.
  base::TimeTicks frame_time_;
  std::optional<uint32_t> task_of_frame_;
  base::WeakPtrFactory<AnimationFrameController> weak_factory_{this};
};

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_FRAME_CONTROLLER_H_
