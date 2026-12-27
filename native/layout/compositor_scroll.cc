// Copyright 2013 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Copyright 2011 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/compositor_scroll.h"

#include <algorithm>
#include <cmath>

#include "mitto/layout/layout_box.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/size.h"

// Upstream: cc/animation/scroll_offset_animations_impl.cc
// Upstream: cc/input/input_handler.cc
// Upstream: cc/trees/layer_tree_host_impl.cc

namespace mitto {
namespace {

// Of input_handler.cc, and of LayerTreeHostImpl::ScrollAnimationCreate(), below
// which a scroll is no animation.
constexpr float kScrollEpsilon = 0.1f;

bool IsScroll(const gfx::Vector2dF& delta) {
  return std::abs(delta.x()) > kScrollEpsilon ||
         std::abs(delta.y()) > kScrollEpsilon;
}

}  // namespace

CompositorScroll::CompositorScroll(ScrollableArea& scrollable_area)
    : scrollable_area_(&scrollable_area) {}

CompositorScroll::~CompositorScroll() = default;

void CompositorScroll::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(scrollable_area_);
}

gfx::Vector2dF CompositorScroll::ComputeScrollDelta(
    const gfx::Vector2dF& delta) const {
  const ScrollOffset old_offset = CurrentOffset();
  gfx::Vector2dF updated_delta = scrollable_area_->ClampScrollOffset(
                                     old_offset + UserScrollableDelta(delta)) -
                                 old_offset;
  // LimitDeltaToScrollerSize().
  const gfx::Size size = VisibleContentSize(*scrollable_area_->GetLayoutBox());
  const float width = static_cast<float>(size.width());
  const float height = static_cast<float>(size.height());
  updated_delta.set_x(std::clamp(updated_delta.x(), -width, width));
  updated_delta.set_y(std::clamp(updated_delta.y(), -height, height));
  return updated_delta;
}

bool CompositorScroll::Update(const gfx::Vector2dF& delta,
                              bool is_precise,
                              const ScrollableArea::CompositorFrame& frame,
                              base::TimeDelta delayed_by) {
  // A scroll of the user's that begins ends one of a script, as that of a key
  // does in ScrollableArea::UserScroll(). cc runs the two side by side, and
  // nothing there says which one the box follows. One that moves nothing leaves
  // the script's alone.
  if (is_precise) {
    // ScrollBegin() of such a scroll stops one that runs. ScrollSingleNode().
    const ScrollOffset old_offset = CurrentOffset();
    animation_curve_.reset();
    const ScrollOffset offset = scrollable_area_->ClampScrollOffset(
        old_offset + UserScrollableDelta(delta));
    const bool scrolled = IsScroll(offset - old_offset);
    if (scrolled) {
      scrollable_area_->CancelProgrammaticScrollAnimation();
    }
    moved_to_ = offset;
    did_scroll_ |= scrolled;
    RequestFrames();
    return scrolled;
  }

  if (animation_curve_) {
    // UpdateImplAnimationScrollTargetWithDelta(), which counts as a scroll even
    // where the content reaches no further.
    const ScrollOffset target = scrollable_area_->ClampScrollOffset(
        scrollable_area_->ScrollPositionToOffset(
            animation_curve_->target_value()) +
        UserScrollableDelta(delta));
    animation_curve_->UpdateTarget(
        LocalTime(frame.time) - delayed_by,
        scrollable_area_->ScrollOffsetToPosition(target));
    is_finished_ = false;
    did_scroll_ |= IsScroll(delta);
    RequestFrames();
    return IsScroll(delta);
  }

  // LayerTreeHostImpl::ScrollAnimationCreate().
  const gfx::Vector2dF applied_delta = ComputeScrollDelta(delta);
  const ScrollOffset current_offset = CurrentOffset();
  const ScrollOffset target_offset =
      scrollable_area_->ClampScrollOffset(current_offset + applied_delta);
  if (!IsScroll(applied_delta)) {
    // No scroll animation due to small delta.
    if (!applied_delta.IsZero()) {
      moved_to_ = target_offset;
      RequestFrames();
    }
    return false;
  }
  scrollable_area_->CancelProgrammaticScrollAnimation();
  animation_curve_.emplace(
      scrollable_area_->ScrollOffsetToPosition(target_offset),
      ScrollOffsetAnimationCurve::ScrollType::kMouseWheel);
  animation_curve_->SetInitialValue(
      scrollable_area_->ScrollOffsetToPosition(current_offset), delayed_by);
  // Start the animation one full frame in.
  hold_time_ = frame.interval;
  start_time_.reset();
  is_finished_ = false;
  did_scroll_ = true;
  RequestFrames();
  return true;
}

void CompositorScroll::End() {
  if (!is_latched_) {
    return;
  }
  is_latched_ = false;
  if (!IsAnimating()) {
    DidEnd();
  }
}

void CompositorScroll::AdjustAnimation(const gfx::Vector2d& adjustment) {
  if (animation_curve_) {
    animation_curve_->ApplyAdjustment(adjustment);
    if (!start_time_) {
      // ScrollAnimationApplyAdjustment(): the animation that takes its place
      // starts at its start.
      hold_time_ = base::TimeDelta();
    }
  }
  if (moved_to_) {
    *moved_to_ += ScrollOffset(adjustment);
  }
}

void CompositorScroll::ApplyCompositorUpdate(base::TimeTicks frame_time) {
  if (moved_to_) {
    scrollable_area_->DidCompositorScroll(*moved_to_);
    moved_to_.reset();
  }
  if (animation_curve_) {
    if (!start_time_) {
      start_time_ = frame_time - hold_time_;
    }
    const base::TimeDelta local_time = LocalTime(frame_time);
    // KeyframeModel::IsFinishedAt().
    is_finished_ = local_time >= animation_curve_->Duration();
    scrollable_area_->DidCompositorScroll(
        scrollable_area_->ScrollPositionToOffset(
            animation_curve_->GetValue(local_time)));
  }
  if (is_scroll_end_due_) {
    is_scroll_end_due_ = false;
    scrollable_area_->OnScrollFinished(/*enqueue_scrollend=*/true);
  }
}

void CompositorScroll::UpdateAnimationState() {
  if (!is_finished_) {
    return;
  }
  // ScrollOffsetAnimationFinished().
  is_finished_ = false;
  animation_curve_.reset();
  if (!is_latched_) {
    DidEnd();
  }
}

gfx::Vector2dF CompositorScroll::UserScrollableDelta(
    const gfx::Vector2dF& delta) const {
  return gfx::Vector2dF(
      scrollable_area_->UserInputScrollable(ScrollableArea::Axis::kHorizontal)
          ? delta.x()
          : 0,
      scrollable_area_->UserInputScrollable(ScrollableArea::Axis::kVertical)
          ? delta.y()
          : 0);
}

ScrollOffset CompositorScroll::CurrentOffset() const {
  return moved_to_ ? *moved_to_ : scrollable_area_->GetScrollOffset();
}

base::TimeDelta CompositorScroll::LocalTime(base::TimeTicks frame_time) const {
  return start_time_ ? frame_time - *start_time_ : hold_time_;
}

void CompositorScroll::RequestFrames() {
  if (scrollable_area_->RegisterForAnimation()) {
    return;
  }
  if (animation_curve_) {
    moved_to_ = scrollable_area_->ScrollPositionToOffset(
        animation_curve_->target_value());
    animation_curve_.reset();
  }
  if (moved_to_) {
    scrollable_area_->DidCompositorScroll(*moved_to_);
    moved_to_.reset();
  }
}

void CompositorScroll::DidEnd() {
  // Only indicate that the scroll gesture ended if scrolling actually occurred
  // so that we don't fire a "scrollend" event.
  if (!did_scroll_) {
    return;
  }
  did_scroll_ = false;
  is_scroll_end_due_ = scrollable_area_->RegisterForAnimation();
}

}  // namespace mitto
