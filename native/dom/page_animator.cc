// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/page/page_animator.cc

#include "mitto/dom/page_animator.h"

#include <stddef.h>

#include <algorithm>
#include <vector>

#include "base/check.h"
#include "base/functional/bind.h"
#include "mitto/dom/animation_frame_controller.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_widget.h"
#include "mitto/dom/intersection_observer_controller.h"
#include "mitto/dom/window.h"

namespace mitto {
namespace {

AnimationFrameController* ControllerOf(const Frame& frame) {
  const Window* const window = frame.DomWindow();
  return window ? window->GetAnimationFrames() : nullptr;
}

// FrameTree::TraverseNext() from `frame` on: each frame before its children.
void AppendFramesInTreeOrder(Frame& frame, std::vector<Frame*>& frames) {
  frames.push_back(&frame);
  for (size_t i = 0; i < frame.ChildCount(); ++i) {
    if (Frame* const child = frame.ChildAt(i)) {
      AppendFramesInTreeOrder(*child, frames);
    }
  }
}

std::vector<Frame*> FramesInTreeOrder(Frame& top) {
  std::vector<Frame*> frames;
  AppendFramesInTreeOrder(top, frames);
  return frames;
}

// LocalFrameView::ForAllNonThrottledLocalFrameViews(): the controllers of the
// documents that a frame of `top`'s page lays out now. A child frame's view
// throttles until its document's rendering begins.
std::vector<base::WeakPtr<AnimationFrameController>> UnthrottledControllers(
    Frame& top) {
  std::vector<base::WeakPtr<AnimationFrameController>> controllers;
  for (Frame* const frame : FramesInTreeOrder(top)) {
    AnimationFrameController* const controller = ControllerOf(*frame);
    if (controller && controller->CanBeginFrames()) {
      controllers.push_back(controller->GetWeakPtr());
    }
  }
  return controllers;
}

}  // namespace

PageAnimator::PageAnimator(Frame& top) : top_(top) {}

PageAnimator::~PageAnimator() = default;

void PageAnimator::ScheduleAnimationIfNeeded() {
  if (frame_requested_) {
    return;
  }
  // WebViewImpl's DeferMainFrameUpdate(): the compositor begins no main frame
  // while the top-level document's rendering waits.
  const AnimationFrameController* const top = ControllerOf(*top_);
  if (!top || !top->CanBeginFrames()) {
    return;
  }
  const std::vector<Frame*> frames = FramesInTreeOrder(*top_);
  // The input that waits asks for a frame too, as
  // MainThreadEventQueue::SetNeedsMainFrame() does. While somebody waits to
  // hear when the display shows a frame, so does each change that it has yet to
  // show, as every change does in Blink.
  const FrameWidget& widget = top_->GetFrameWidget();
  const bool awaits_presentation = widget.AwaitsPresentation();
  if (!widget.NeedsFrame() && !widget.NeedsVisualUpdate() &&
      !needs_hover_update_ &&
      std::ranges::none_of(frames, [awaits_presentation](const Frame* frame) {
        const AnimationFrameController* const controller = ControllerOf(*frame);
        return controller && controller->CanBeginFrames() &&
               (controller->HasScheduledFrameTasks() ||
                (awaits_presentation && controller->HasUnshownChange()));
      })) {
    return;
  }
  frame_requested_ = true;
  EventLoop* const event_loop = EventLoop::Get();
  CHECK(event_loop);
  event_loop->RequestBeginFrame(base::BindOnce(
      &PageAnimator::ServiceScriptedAnimations, weak_factory_.GetWeakPtr()));
}

void PageAnimator::ScheduleVisualUpdate() {
  if (!servicing_animations_) {
    ScheduleAnimationIfNeeded();
  }
}

void PageAnimator::AssumeChangesShown() {
  if (frame_requested_) {
    return;
  }
  for (const Frame* const frame : FramesInTreeOrder(*top_)) {
    AnimationFrameController* const controller = ControllerOf(*frame);
    if (controller && controller->CanBeginFrames()) {
      controller->AssumeChangesShown();
    }
  }
}

void PageAnimator::ScheduleHoverUpdate() {
  if (servicing_animations_) {
    return;
  }
  needs_hover_update_ = true;
  ScheduleAnimationIfNeeded();
}

void PageAnimator::ServiceScriptedAnimations(base::TimeTicks frame_time) {
  // The display's process answers a view transition's capture well before the
  // next frame. Here a timer does, which may be later than that, so what still
  // waits for it gets it now, before anything of the frame.
  const base::WeakPtr<PageAnimator> self = weak_factory_.GetWeakPtr();
  std::vector<base::WeakPtr<AnimationFrameController>> answered;
  for (Frame* const frame : FramesInTreeOrder(*top_)) {
    AnimationFrameController* const controller = ControllerOf(*frame);
    if (controller && !controller->IsFrozen()) {
      answered.push_back(controller->GetWeakPtr());
    }
  }
  for (const base::WeakPtr<AnimationFrameController>& controller : answered) {
    if (controller) {
      controller->ReceiveCaptureRects();
    }
  }
  if (!self) {
    return;
  }
  frame_requested_ = false;
  // A frame asked for before the top-level document's rendering came to wait
  // again, as a new document's does, or before the page froze.
  const auto can_begin_frames = [this] {
    const AnimationFrameController* const top = ControllerOf(*top_);
    return top && top->CanBeginFrames();
  };
  if (!can_begin_frames()) {
    return;
  }
  // LayerTreeHost::ApplyCompositorChanges() and ApplyMutatorEvents(), before
  // the page has any event of the frame.
  top_->GetFrameWidget().BeginCompositorFrame(frame_time);
  for (Frame* const frame : FramesInTreeOrder(*top_)) {
    AnimationFrameController* const controller = ControllerOf(*frame);
    if (controller && !controller->IsFrozen()) {
      controller->ApplyCompositorScrolls(frame_time);
    }
  }
  // WidgetBase::BeginMainFrame(): the input that waited for the frame, whose
  // script may end the document.
  top_->GetFrameWidget().DispatchRafAlignedInput();
  if (!self || !can_begin_frames()) {
    return;
  }
  // WebFrameWidgetImpl::BeginMainFrame().
  needs_hover_update_ = false;
  top_->GetFrameWidget().RecomputeMouseHoverState();
  if (!self || !can_begin_frames()) {
    return;
  }
  servicing_animations_ = true;
  // GetAllDocuments(): each document's clock takes the frame's time, and those
  // whose views cannot throttle take part. EventTimingMatchingHTML is on, so
  // each takes part whether or not it waits for anything: a callback that an
  // earlier document's asks of a later one's runs in this frame.
  std::vector<base::WeakPtr<AnimationFrameController>> controllers;
  std::vector<base::WeakPtr<AnimationFrameController>> all_controllers;
  for (Frame* const frame : FramesInTreeOrder(*top_)) {
    AnimationFrameController* const controller = ControllerOf(*frame);
    // IsContextFrozenOrPaused().
    if (!controller || controller->IsFrozen()) {
      continue;
    }
    controller->UpdateAnimationTime(frame_time);
    all_controllers.push_back(controller->GetWeakPtr());
    // LocalFrameView::CanThrottleRendering(): a child frame's view throttles
    // until its document's rendering begins, and while a view transition holds
    // the old state on the display.
    if (!controller->CanBeginFrames()) {
      continue;
    }
    controllers.push_back(controller->GetWeakPtr());
  }
  // The scripts of the steps may end this as well.
  const base::WeakPtr<PageAnimator> weak_this = weak_factory_.GetWeakPtr();
  // Each step for each document, which one's script may end the context of
  // another's, before the next step. 6: pagereveal.
  for (const base::WeakPtr<AnimationFrameController>& controller :
       controllers) {
    if (controller) {
      controller->DispatchEvents(
          AnimationFrameController::EventStep::kPageReveal);
    }
  }
  // 7: the autofocus candidates, which only a top-level document has.
  for (const base::WeakPtr<AnimationFrameController>& controller :
       controllers) {
    if (controller) {
      controller->FlushAutofocusCandidates();
    }
  }
  // 8: resize, also of the documents whose views throttle.
  for (const base::WeakPtr<AnimationFrameController>& controller :
       all_controllers) {
    if (controller) {
      controller->DispatchEvents(AnimationFrameController::EventStep::kResize);
    }
  }
  // 9: the scroll steps.
  for (const base::WeakPtr<AnimationFrameController>& controller :
       controllers) {
    if (controller) {
      controller->DispatchEvents(AnimationFrameController::EventStep::kScroll);
    }
  }
  // 10: the media queries whose answer changed.
  for (const base::WeakPtr<AnimationFrameController>& controller :
       controllers) {
    if (controller) {
      controller->DispatchEvents(
          AnimationFrameController::EventStep::kMediaQuery);
    }
  }
  // 11: the smooth scrolls of the main thread and the animations, as
  // LocalFrameView::ServiceScrollAnimations() has them, then the events that
  // they and the DOM queued but those of other steps, such as a dialog's close.
  for (const base::WeakPtr<AnimationFrameController>& controller :
       controllers) {
    if (controller) {
      controller->ServiceScrollAnimations();
      controller->UpdateAnimations();
    }
    if (controller) {
      controller->DispatchEvents(AnimationFrameController::EventStep::kOther);
    }
  }
  // 12: the tasks of the fullscreen steps, which Blink's documents queue for
  // other steps too, such as the focus of a fragment's element.
  for (const base::WeakPtr<AnimationFrameController>& controller :
       controllers) {
    if (controller) {
      controller->RunTasks();
    }
  }
  // 14: the animation frame callbacks.
  bool next_frame_has_callback = false;
  for (const base::WeakPtr<AnimationFrameController>& controller :
       controllers) {
    if (controller) {
      controller->RunFrameCallbacks();
    }
    if (controller && controller->HasFrameCallback()) {
      next_frame_has_callback = true;
    }
  }
  if (!weak_this) {
    return;
  }
  // 16 and on: the lifecycle of the documents that there are now, a frame that
  // a callback made among them, as LocalFrameView::UpdateAllLifecyclePhases()
  // finds them.
  controllers = UnthrottledControllers(*top_);
  AnimationFrameController::UpdateLifecyclePhases(controllers);
  // DocumentAnimations::UpdateAnimations(), which starts the animations that
  // wait.
  for (const base::WeakPtr<AnimationFrameController>& controller :
       controllers) {
    if (controller) {
      controller->UpdateAnimationsAtEnd();
    }
  }
  // LocalFrameView::PaintTree(), which finds what changed.
  bool needs_commit = false;
  for (const base::WeakPtr<AnimationFrameController>& controller :
       controllers) {
    if (controller) {
      controller->NotifyPaintFinished();
      needs_commit |= controller->TakeUnshownChange();
      controller->MarkPaintTiming();
    }
  }
  // LocalFrameView::RunPostLifecycleSteps(), with the intersection observers of
  // every document, also of those whose rendering waits, which may only hear of
  // a target that does not intersect.
  if (Window* const window = top_->DomWindow()) {
    IntersectionObserverController::RunIntersectionObserverSteps(*window);
  }
  for (const base::WeakPtr<AnimationFrameController>& controller :
       controllers) {
    if (controller) {
      controller->RunPostLifecycleSteps();
    }
  }
  // LayerTreeHost::WillCommit().
  for (const base::WeakPtr<AnimationFrameController>& controller :
       controllers) {
    if (controller) {
      controller->WillCommitFrame();
    }
  }
  // PostAnimate(): the clocks stand still until the next frame if it comes for
  // a callback, and go on by themselves otherwise.
  if (!next_frame_has_callback) {
    for (const base::WeakPtr<AnimationFrameController>& controller :
         all_controllers) {
      if (controller) {
        controller->LetAnimationClockMoveOn();
      }
    }
  }
  if (weak_this) {
    servicing_animations_ = false;
    top_->GetFrameWidget().DidFinishFrame(frame_time, needs_commit);
    // What changed after the last layout of this frame, or in a document that
    // came later, waits for another one.
    if (std::ranges::any_of(
            UnthrottledControllers(*top_),
            [](const base::WeakPtr<AnimationFrameController>& controller) {
              return controller && controller->HasLayoutUpdates();
            })) {
      ScheduleAnimationIfNeeded();
    }
  }
}

}  // namespace mitto
