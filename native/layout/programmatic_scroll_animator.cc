// Copyright 2014 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/programmatic_scroll_animator.h"

#include <utility>

#include "base/check.h"

namespace mitto {

ProgrammaticScrollAnimator::ProgrammaticScrollAnimator(
    ScrollableArea& scrollable_area)
    : scrollable_area_(&scrollable_area) {}

ProgrammaticScrollAnimator::~ProgrammaticScrollAnimator() = default;

void ProgrammaticScrollAnimator::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(scrollable_area_);
}

void ProgrammaticScrollAnimator::ScrollToOffsetWithoutAnimation(
    const ScrollOffset& offset,
    ScrollSourceType source_type) {
  CancelAnimation();
  source_type_ = source_type;
  ScrollOffsetChanged(offset);
}

void ProgrammaticScrollAnimator::AnimateToOffset(const ScrollOffset& offset,
                                                 ScrollSourceType source_type,
                                                 ScrollCallback on_finish) {
  if (run_state_ == RunState::kPostAnimationCleanup) {
    ResetAnimationState();
  }
  RunOnFinish(ScrollableArea::ScrollCompletionMode::kInterruptedByScroll);
  on_finish_ = std::move(on_finish);
  if (animation_curve_ && target_offset_ == offset) {
    return;
  }
  // The scroll that runs does not turn towards the new end: another one starts
  // at rest from where it has come to.
  start_time_ = base::TimeTicks();
  target_offset_ = offset;
  source_type_ = source_type;
  animation_curve_.emplace(
      scrollable_area_->ScrollOffsetToPosition(target_offset_));
  if (!scrollable_area_->RegisterForAnimation()) {
    ResetAnimationState();
    ScrollOffsetChanged(offset);
    return;
  }
  run_state_ = RunState::kWaitingToSendToCompositor;
}

void ProgrammaticScrollAnimator::CancelAnimation() {
  RunOnFinish(ScrollableArea::ScrollCompletionMode::kInterruptedByScroll);
  switch (run_state_) {
    case RunState::kIdle:
    case RunState::kWaitingToCancelOnCompositor:
    case RunState::kPostAnimationCleanup:
      break;
    case RunState::kWaitingToSendToCompositor:
      if (compositor_animation_) {
        // We still have a previous animation running on the compositor.
        run_state_ = RunState::kWaitingToCancelOnCompositor;
      } else {
        ResetAnimationState();
      }
      break;
    case RunState::kRunningOnMainThread:
      run_state_ = RunState::kPostAnimationCleanup;
      break;
    case RunState::kRunningOnCompositor:
      run_state_ = RunState::kWaitingToCancelOnCompositor;
      break;
  }
}

bool ProgrammaticScrollAnimator::HasRunningAnimation() const {
  return run_state_ != RunState::kPostAnimationCleanup &&
         (animation_curve_ ||
          run_state_ == RunState::kWaitingToSendToCompositor);
}

void ProgrammaticScrollAnimator::ApplyCompositorUpdate(
    base::TimeTicks frame_time) {
  if (!compositor_animation_) {
    return;
  }
  if (compositor_animation_->is_finished) {
    // CompositorAnimationFinished().
    compositor_animation_.reset();
    if (run_state_ != RunState::kWaitingToSendToCompositor) {
      run_state_ = RunState::kPostAnimationCleanup;
    }
    // As in Blink, a scroll that has yet to start ends with the one before it.
    AnimationFinished();
    return;
  }
  CompositorAnimation& animation = *compositor_animation_;
  if (animation.start_time.is_null()) {
    animation.start_time = frame_time;
  }
  const base::TimeDelta elapsed_time = frame_time - animation.start_time;
  const gfx::PointF value = animation.curve.GetValue(elapsed_time);
  // LayerTreeHost::UpdateScrollOffsetFromImpl(): the main thread hears how far
  // the compositor has moved the box, which adds to a scroll of a script that
  // the compositor has yet to hear of.
  const ScrollOffset offset = scrollable_area_->GetScrollOffset() +
                              (scrollable_area_->ScrollPositionToOffset(value) -
                               animation.committed_offset);
  last_compositor_frame_time_ = frame_time;
  // KeyframeModel::IsFinishedAt().
  animation.is_finished = elapsed_time >= animation.curve.Duration();
  scrollable_area_->DidCompositorScroll(offset, ScrollSourceType::kNone);
}

void ProgrammaticScrollAnimator::TickAnimation(base::TimeTicks frame_time) {
  if (run_state_ != RunState::kRunningOnMainThread) {
    return;
  }
  if (start_time_.is_null()) {
    start_time_ = frame_time;
  }
  const base::TimeDelta elapsed_time = frame_time - start_time_;
  const bool is_finished = elapsed_time > animation_curve_->Duration();
  ScrollOffsetChanged(scrollable_area_->ScrollPositionToOffset(
      animation_curve_->GetValue(elapsed_time)));
  if (is_finished) {
    run_state_ = RunState::kPostAnimationCleanup;
    AnimationFinished();
  }
}

void ProgrammaticScrollAnimator::UpdateCompositorAnimations(
    base::TimeTicks frame_time,
    base::TimeDelta frame_interval) {
  if (run_state_ == RunState::kPostAnimationCleanup) {
    ResetAnimationState();
    return;
  }

  if (compositor_animation_ && run_state_ != RunState::kRunningOnCompositor) {
    // The one before a new one, or one that was cancelled.
    DCHECK(run_state_ == RunState::kWaitingToCancelOnCompositor ||
           run_state_ == RunState::kWaitingToSendToCompositor);
    compositor_animation_.reset();
    if (run_state_ == RunState::kWaitingToCancelOnCompositor) {
      ResetAnimationState();
      return;
    }
  }

  const ScrollableArea::ScrollThread thread =
      scrollable_area_->GetScrollThread();
  if (run_state_ == RunState::kWaitingToSendToCompositor) {
    if (thread == ScrollableArea::ScrollThread::kMain) {
      RunOnMainThread();
      return;
    }
    const ScrollOffset& scroll_offset = scrollable_area_->GetScrollOffset();
    compositor_animation_.emplace(
        CompositorAnimation{.curve = *animation_curve_,
                            .start_time = base::TimeTicks(),
                            .committed_offset = scroll_offset});
    compositor_animation_->curve.SetInitialValue(
        scrollable_area_->ScrollOffsetToPosition(scroll_offset));
    // Where a scroll makes the compositor draw the content again, it is still
    // at that if it scrolled the box in this frame or in one of the two before.
    // The new scroll then starts with the next frame, as Chrome's does at a
    // scale of 1 and 1.25 on a display of 60 Hz. A faster one is taken to need
    // as many frames. Chrome no longer waits three frames after a scroll that
    // came to its end. Three frames after an instant scroll that cut one short
    // is not measured.
    const bool still_draws =
        thread == ScrollableArea::ScrollThread::kCompositorWithRaster &&
        !last_compositor_frame_time_.is_null() &&
        frame_time - last_compositor_frame_time_ < 2.5 * frame_interval;
    if (!still_draws) {
      compositor_animation_->start_time = frame_time;
    }
    run_state_ = RunState::kRunningOnCompositor;
    return;
  }

  // If the scrollable area switched to require main thread scrolling during a
  // composited animation, continue the animation on the main thread.
  if (run_state_ == RunState::kRunningOnCompositor &&
      thread == ScrollableArea::ScrollThread::kMain) {
    compositor_animation_.reset();
    RunOnMainThread();
  }
  if (compositor_animation_) {
    compositor_animation_->committed_offset =
        scrollable_area_->GetScrollOffset();
  }
}

void ProgrammaticScrollAnimator::ResetAnimationState() {
  run_state_ = RunState::kIdle;
  compositor_animation_.reset();
  animation_curve_.reset();
  start_time_ = base::TimeTicks();
  RunOnFinish(ScrollableArea::ScrollCompletionMode::kInterruptedByScroll);
}

void ProgrammaticScrollAnimator::AnimationFinished() {
  RunOnFinish(ScrollableArea::ScrollCompletionMode::kFinished);
}

void ProgrammaticScrollAnimator::RunOnFinish(
    ScrollableArea::ScrollCompletionMode mode) {
  if (on_finish_) {
    std::move(on_finish_).Run(mode);
  }
}

void ProgrammaticScrollAnimator::RunOnMainThread() {
  run_state_ = RunState::kRunningOnMainThread;
  animation_curve_->SetInitialValue(scrollable_area_->ScrollOffsetToPosition(
      scrollable_area_->GetScrollOffset()));
}

void ProgrammaticScrollAnimator::ScrollOffsetChanged(
    const ScrollOffset& offset) {
  scrollable_area_->ScrollOffsetChanged(
      scrollable_area_->ClampScrollOffset(offset), ScrollType::kProgrammatic,
      source_type_);
}

}  // namespace mitto
