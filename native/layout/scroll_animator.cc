// Copyright (c) 2011, Google Inc. All rights reserved.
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
// Copyright 2014 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/scroll_animator.h"

#include <utility>

#include "base/check.h"
#include "ui/gfx/geometry/point_f.h"

namespace mitto {

using ScrollCompletionMode = ScrollableArea::ScrollCompletionMode;

ScrollAnimator::ScrollAnimator(ScrollableArea& scrollable_area)
    : scrollable_area_(&scrollable_area) {}

ScrollAnimator::~ScrollAnimator() = default;

void ScrollAnimator::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(scrollable_area_);
}

ScrollOffset ScrollAnimator::ComputeDeltaToConsume(
    const ScrollOffset& delta) const {
  const ScrollOffset offset = DesiredTargetOffset();
  return scrollable_area_->ClampScrollOffset(offset + delta) - offset;
}

bool ScrollAnimator::UserScroll(const ScrollOffset& delta,
                                ScrollSourceType source_type,
                                ScrollCallback on_finish) {
  // We only store `on_finish_` when running an animation, and it should be
  // invoked as soon as the animation is finished. If we don't animate the
  // scroll, the callback is invoked immediately without being stored.
  DCHECK(HasRunningAnimation() || on_finish_.is_null());

  const bool needs_post_animation_cleanup =
      run_state_ == RunState::kPostAnimationCleanup;
  if (needs_post_animation_cleanup) {
    ResetAnimationState();
  }

  if (WillAnimateToOffset(DesiredTargetOffset() +
                          ComputeDeltaToConsume(delta))) {
    source_type_ = source_type;
    RunOnFinish(ScrollCompletionMode::kInterruptedByScroll);
    on_finish_ = std::move(on_finish);
    if (!NeedsFrames()) {
      // No frame would end it.
      RunOnFinish(ScrollCompletionMode::kFinished);
    }
    return true;
  }

  // If the run state when this method was called was PostAnimationCleanup and
  // we're not starting an animation, stay in PostAnimationCleanup state.
  if (needs_post_animation_cleanup) {
    run_state_ = RunState::kPostAnimationCleanup;
  }
  RunOnFinish(ScrollCompletionMode::kFinished);
  if (on_finish) {
    std::move(on_finish).Run(ScrollCompletionMode::kFinished);
  }
  return false;
}

void ScrollAnimator::AdjustAnimation(const gfx::Vector2d& adjustment) {
  if (!HasRunningAnimation()) {
    return;
  }
  target_offset_ += ScrollOffset(adjustment);
  if (!animation_curve_) {
    return;
  }
  animation_curve_->ApplyAdjustment(adjustment);
  if (run_state_ != RunState::kRunningOnMainThread &&
      RegisterAndScheduleAnimation()) {
    run_state_ = RunState::kRunningOnCompositorButNeedsAdjustment;
  }
}

void ScrollAnimator::CancelAnimation() {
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
    case RunState::kWaitingToCancelOnCompositorButNewScroll:
    case RunState::kRunningOnCompositorButNeedsAdjustment:
    case RunState::kRunningOnCompositorButNeedsUpdate:
    case RunState::kRunningOnCompositor:
      run_state_ = RunState::kWaitingToCancelOnCompositor;
      break;
  }
  RunOnFinish(ScrollCompletionMode::kFinished);
}

bool ScrollAnimator::HasRunningAnimation() const {
  return run_state_ != RunState::kPostAnimationCleanup &&
         (animation_curve_ ||
          run_state_ == RunState::kWaitingToSendToCompositor);
}

void ScrollAnimator::ApplyCompositorUpdate(base::TimeTicks frame_time) {
  if (!compositor_animation_) {
    return;
  }
  CompositorAnimation& animation = *compositor_animation_;
  const base::TimeDelta elapsed_time = frame_time - animation.start_time;
  // LayerTreeHost::UpdateScrollOffsetFromImpl(): the main thread hears how far
  // the compositor has moved the box, which adds to a scroll of a script that
  // the compositor has yet to hear of.
  const ScrollOffset offset = scrollable_area_->GetScrollOffset() +
                              (scrollable_area_->ScrollPositionToOffset(
                                   animation.curve.GetValue(elapsed_time)) -
                               animation.committed_offset);
  // KeyframeModel::IsFinishedAt().
  animation.is_finished = elapsed_time >= animation.curve.Duration();
  scrollable_area_->DidCompositorScroll(offset, ScrollSourceType::kNone);
}

void ScrollAnimator::TickAnimation(base::TimeTicks frame_time) {
  if (run_state_ != RunState::kRunningOnMainThread) {
    return;
  }
  const base::TimeDelta elapsed_time = frame_time - start_time_;
  const bool is_finished = elapsed_time > animation_curve_->Duration();
  const gfx::PointF position = animation_curve_->GetValue(elapsed_time);
  if (is_finished) {
    run_state_ = RunState::kPostAnimationCleanup;
    RunOnFinish(ScrollCompletionMode::kFinished);
  }
  ScrollOffsetChanged(scrollable_area_->ScrollPositionToOffset(position));
}

void ScrollAnimator::UpdateCompositorAnimations() {
  if (run_state_ == RunState::kPostAnimationCleanup ||
      run_state_ == RunState::kWaitingToCancelOnCompositor) {
    ResetAnimationState();
    return;
  }

  const bool should_scroll_on_main_thread =
      scrollable_area_->GetScrollThread() ==
      ScrollableArea::ScrollThread::kMain;
  if (run_state_ == RunState::kRunningOnCompositor &&
      should_scroll_on_main_thread) {
    // TakeOverCompositorAnimation().
    run_state_ = RunState::kWaitingToSendToCompositor;
  }

  if (run_state_ == RunState::kRunningOnCompositorButNeedsUpdate ||
      run_state_ == RunState::kWaitingToCancelOnCompositorButNewScroll ||
      run_state_ == RunState::kRunningOnCompositorButNeedsAdjustment) {
    if (run_state_ != RunState::kRunningOnCompositorButNeedsAdjustment) {
      // AdjustAnimation() has made the necessary adjustment to the curve.
      animation_curve_->UpdateTarget(
          base::TimeTicks::Now() - start_time_,
          scrollable_area_->ScrollOffsetToPosition(target_offset_));
    }
    if (run_state_ == RunState::kWaitingToCancelOnCompositorButNewScroll) {
      animation_curve_->SetInitialValue(
          scrollable_area_->ScrollOffsetToPosition(
              scrollable_area_->GetScrollOffset()));
    }
    run_state_ = RunState::kWaitingToSendToCompositor;
  }

  if (run_state_ == RunState::kWaitingToSendToCompositor) {
    // The one before a new one goes.
    compositor_animation_.reset();
    if (!animation_curve_) {
      // CreateAnimationCurve().
      animation_curve_.emplace(
          scrollable_area_->ScrollOffsetToPosition(target_offset_),
          ScrollOffsetAnimationCurve::ScrollType::kKeyboard);
      animation_curve_->SetInitialValue(
          scrollable_area_->ScrollOffsetToPosition(
              scrollable_area_->GetScrollOffset()));
    }
    if (should_scroll_on_main_thread) {
      run_state_ = RunState::kRunningOnMainThread;
    } else {
      compositor_animation_.emplace(
          CompositorAnimation{.curve = *animation_curve_,
                              .start_time = start_time_,
                              .committed_offset = ScrollOffset()});
      run_state_ = RunState::kRunningOnCompositor;
    }
  }
  if (!compositor_animation_) {
    return;
  }
  if (compositor_animation_->is_finished) {
    // CompositorAnimationFinished(). The compositor tells of the end by a task
    // of its own, so that no key of the next frame's finds the scroll running.
    compositor_animation_.reset();
    run_state_ = RunState::kPostAnimationCleanup;
    RunOnFinish(ScrollCompletionMode::kFinished);
    return;
  }
  compositor_animation_->committed_offset = scrollable_area_->GetScrollOffset();
}

ScrollOffset ScrollAnimator::DesiredTargetOffset() const {
  if (run_state_ == RunState::kWaitingToCancelOnCompositor) {
    return scrollable_area_->GetScrollOffset();
  }
  return animation_curve_ || run_state_ == RunState::kWaitingToSendToCompositor
             ? target_offset_
             : scrollable_area_->GetScrollOffset();
}

bool ScrollAnimator::WillAnimateToOffset(const ScrollOffset& target_offset) {
  if (run_state_ == RunState::kWaitingToCancelOnCompositor ||
      run_state_ == RunState::kWaitingToCancelOnCompositorButNewScroll) {
    DCHECK(animation_curve_);
    target_offset_ = target_offset;
    if (RegisterAndScheduleAnimation()) {
      run_state_ = RunState::kWaitingToCancelOnCompositorButNewScroll;
    }
    return true;
  }

  if (animation_curve_) {
    if (target_offset == target_offset_) {
      return true;
    }
    target_offset_ = target_offset;
    // Running on the main thread, simply update the target offset instead of
    // sending to the compositor.
    if (run_state_ == RunState::kRunningOnMainThread) {
      animation_curve_->UpdateTarget(
          base::TimeTicks::Now() - start_time_,
          scrollable_area_->ScrollOffsetToPosition(target_offset));
      return true;
    }
    if (RegisterAndScheduleAnimation()) {
      run_state_ = RunState::kRunningOnCompositorButNeedsUpdate;
    }
    return true;
  }

  // As in Blink, a key that takes back one of the same frame leaves its scroll
  // to run.
  if (target_offset == scrollable_area_->GetScrollOffset()) {
    return false;
  }
  target_offset_ = target_offset;
  start_time_ = base::TimeTicks::Now();
  if (RegisterAndScheduleAnimation()) {
    run_state_ = RunState::kWaitingToSendToCompositor;
  }
  return true;
}

bool ScrollAnimator::RegisterAndScheduleAnimation() {
  if (scrollable_area_->RegisterForAnimation()) {
    return true;
  }
  ScrollOffsetChanged(target_offset_);
  ResetAnimationState();
  return false;
}

void ScrollAnimator::ResetAnimationState() {
  run_state_ = RunState::kIdle;
  compositor_animation_.reset();
  animation_curve_.reset();
  start_time_ = base::TimeTicks();
  RunOnFinish(ScrollCompletionMode::kFinished);
}

void ScrollAnimator::RunOnFinish(ScrollCompletionMode mode) {
  if (on_finish_) {
    std::move(on_finish_).Run(mode);
  }
}

void ScrollAnimator::ScrollOffsetChanged(const ScrollOffset& offset) {
  scrollable_area_->ScrollOffsetChanged(
      scrollable_area_->ClampScrollOffset(offset), ScrollType::kUser,
      source_type_);
}

}  // namespace mitto
