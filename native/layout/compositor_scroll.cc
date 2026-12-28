// Copyright 2013 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Copyright 2011 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/compositor_scroll.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "mitto/layout/layout_box.h"
#include "mitto/layout/snap_container.h"
#include "mitto/layout/snap_selection_strategy.h"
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

void CompositorScroll::Begin() {
  is_latched_ = true;
  if (!is_snap_of_its_own_) {
    return;
  }
  // DidLatchToScroller() ends the snap after a sequence before this one. Its
  // `scrollend` comes with that of this one, if this one scrolls.
  is_snap_of_its_own_ = false;
  animating_snap_targets_.reset();
  animation_curve_.reset();
  is_finished_ = false;
  snap_strategy_.reset();
  did_scroll_x_ = false;
  did_scroll_y_ = false;
}

bool CompositorScroll::Update(const gfx::Vector2dF& delta,
                              bool is_precise,
                              const ScrollableArea::CompositorFrame& frame,
                              base::TimeDelta delayed_by) {
  frame_interval_ = frame.interval;
  // A scroll of the user's that begins ends one of a script, as that of a key
  // does in ScrollableArea::UserScroll(). cc runs the two side by side, and
  // nothing there says which one the box follows. One that moves nothing leaves
  // the script's alone.
  if (is_precise) {
    // ScrollBegin() of such a scroll stops one that runs. ScrollSingleNode().
    const ScrollOffset old_offset = CurrentOffset();
    animation_curve_.reset();
    animating_snap_targets_.reset();
    is_finished_ = false;
    const ScrollOffset offset = scrollable_area_->ClampScrollOffset(
        old_offset + UserScrollableDelta(delta));
    const bool scrolled = IsScroll(offset - old_offset);
    if (scrolled) {
      scrollable_area_->CancelProgrammaticScrollAnimation();
      DidScroll(offset - old_offset, offset, is_precise);
    }
    moved_to_ = offset;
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
    // The animation is no longer targeting a snap position. By clearing the
    // target, this will ensure that we attempt to resnap at the end of this
    // animation.
    animating_snap_targets_.reset();
    if (IsScroll(delta)) {
      DidScroll(delta, target, is_precise);
    }
    RequestFrames();
    return IsScroll(delta);
  }

  const gfx::Vector2dF applied_delta = ComputeScrollDelta(delta);
  if (IsScroll(applied_delta)) {
    DidScroll(
        delta,
        scrollable_area_->ClampScrollOffset(CurrentOffset() + applied_delta),
        is_precise);
  }
  return Animate(applied_delta, delayed_by);
}

bool CompositorScroll::Animate(const gfx::Vector2dF& applied_delta,
                               base::TimeDelta delayed_by) {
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
  hold_time_ = frame_interval_;
  start_time_.reset();
  is_finished_ = false;
  RequestFrames();
  return true;
}

void CompositorScroll::DidScroll(const gfx::Vector2dF& delta,
                                 const ScrollOffset& offset,
                                 bool is_precise) {
  did_scroll_x_ |= std::abs(delta.x()) > kScrollEpsilon;
  did_scroll_y_ |= std::abs(delta.y()) > kScrollEpsilon;
  // CreateSnapStrategy(). A notch of the wheel goes on to the next position in
  // its direction, whose scroll has ended long before the sequence does.
  const gfx::PointF position = scrollable_area_->ScrollOffsetToPosition(offset);
  snap_strategy_ = is_precise
                       ? SnapSelectionStrategy::CreateForEndPosition(
                             position, did_scroll_x_, did_scroll_y_)
                       : SnapSelectionStrategy::CreateForDirection(
                             position, delta,
                             SnapSelectionStrategy::StopAlwaysFilter::kIgnore,
                             /*uses_fractional_offsets=*/true);
}

bool CompositorScroll::SnapAtScrollEnd(SnapReason reason) {
  const SnapContainer* const container = scrollable_area_->snap_container_;
  if (!container) {
    return false;
  }
  const gfx::PointF current_position =
      scrollable_area_->ScrollOffsetToPosition(CurrentOffset());
  if (!snap_strategy_) {
    snap_strategy_ = SnapSelectionStrategy::CreateForEndPosition(
        current_position, did_scroll_x_, did_scroll_y_);
  }
  const SnapPositionData snap =
      container->Data().FindSnapPosition(*snap_strategy_);
  if (snap.type == SnapPositionData::Type::kNone) {
    // Leaves the areas that the box is snapped to until the sequence is over.
    if (reason == SnapReason::kSequenceEnd) {
      SetSnapTargets(snap.target_ids);
    }
    return false;
  }
  if (Animate(snap.position - current_position, base::TimeDelta()) &&
      IsAnimating()) {
    // Forget the scroll container that is currently latched so that any scroll
    // gesture that occurs during the snap animation will be allowed to scroll
    // the appropriate container. Only do this when the gesture has ended.
    is_snap_of_its_own_ = !is_latched_;
    // The updated snap target will be set when the animation is completed.
    animating_snap_targets_ = snap.target_ids;
    return true;
  }
  SetSnapTargets(snap.target_ids);
  return false;
}

void CompositorScroll::SetSnapTargets(const TargetSnapAreaIds& target_ids) {
  SnapContainer* const container = scrollable_area_->snap_container_;
  if (!container ||
      (!new_snap_targets_ && container->Data().target_ids() == target_ids)) {
    return;
  }
  if (scrollable_area_->RegisterForAnimation()) {
    new_snap_targets_ = target_ids;
  } else {
    container->SetTargetIds(target_ids);
  }
}

void CompositorScroll::End() {
  if (!is_latched_) {
    return;
  }
  is_latched_ = false;
  // Snaps at its end if it still runs.
  if (!IsAnimating() && !SnapAtScrollEnd(SnapReason::kSequenceEnd)) {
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
    scrollable_area_->DidCompositorScroll(*moved_to_,
                                          ScrollSourceType::kRelativeScroll);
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
            animation_curve_->GetValue(local_time)),
        ScrollSourceType::kRelativeScroll);
  }
  // ScrollingCoordinator::DidCompositorScroll(), and then
  // WebFrameWidgetImpl::UpdateCompositorScrollState().
  if (new_snap_targets_ && scrollable_area_->snap_container_) {
    scrollable_area_->snap_container_->SetTargetIds(*new_snap_targets_);
  }
  new_snap_targets_.reset();
  if (snap_strategy_) {
    scrollable_area_->EnqueueScrollSnapChangingFromCompositor(*snap_strategy_);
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
  is_snap_of_its_own_ = false;
  animation_curve_.reset();
  if (animating_snap_targets_) {
    SetSnapTargets(*std::exchange(animating_snap_targets_, std::nullopt));
  } else if (SnapAtScrollEnd(SnapReason::kScrollAnimationFinished)) {
    return;
  }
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
    scrollable_area_->DidCompositorScroll(*moved_to_,
                                          ScrollSourceType::kRelativeScroll);
    moved_to_.reset();
  }
}

void CompositorScroll::DidEnd() {
  snap_strategy_.reset();
  const bool did_scroll = did_scroll_x_ || did_scroll_y_;
  did_scroll_x_ = false;
  did_scroll_y_ = false;
  // Only indicate that the scroll gesture ended if scrolling actually occurred
  // so that we don't fire a "scrollend" event.
  if (!did_scroll) {
    return;
  }
  is_scroll_end_due_ = scrollable_area_->RegisterForAnimation();
}

}  // namespace mitto
