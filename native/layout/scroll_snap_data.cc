// Copyright 2015 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/scroll_snap_data.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>

#include "base/check.h"
#include "base/notreached.h"
#include "mitto/layout/snap_selection_strategy.h"
#include "ui/gfx/geometry/vector2d_f.h"

namespace mitto {

bool SnapRange::IsBoundedBy(const SnapRange& range) const {
  return IsValid() && range.IsValid() && GetMin() >= range.GetMin() &&
         GetMax() <= range.GetMax();
}

bool SnapRange::Contains(const SnapRange& range) const {
  return range.IsBoundedBy(*this) &&
         // A non-empty range doesn't contain the range [max, max).
         (range.GetMax() != GetMax() || range.is_empty() == is_empty());
}

bool SnapRange::Intersects(const SnapRange& range) const {
  return std::max(GetMin(), range.GetMin()) <
             std::min(GetMax(), range.GetMax()) ||
         Contains(range) || range.Contains(*this);
}

namespace {

// How far the offset of an area may be from that of the container to line up
// with it all the same, as Blink's offsets have no fractions.
constexpr float kSnappedToTolerance = 1.0;

SearchAxis CrossAxis(SearchAxis axis) {
  return axis == SearchAxis::kX ? SearchAxis::kY : SearchAxis::kX;
}

float Along(SearchAxis axis, const gfx::PointF& position) {
  return axis == SearchAxis::kX ? position.x() : position.y();
}

SnapRange RangeAlong(SearchAxis axis, const gfx::RectF& rect) {
  return axis == SearchAxis::kX ? SnapRange(rect.x(), rect.right())
                                : SnapRange(rect.y(), rect.bottom());
}

SnapAlignment AlignmentAlong(SearchAxis axis, const SnapAreaData& area) {
  return axis == SearchAxis::kX ? area.align.inline_ : area.align.block;
}

bool HasDualAxisSnapAlignment(const SnapAreaData& area) {
  return area.align.inline_ != SnapAlignment::kNone &&
         area.align.block != SnapAlignment::kNone;
}

gfx::Vector2dF DistanceFromCorridor(double dx,
                                    double dy,
                                    const gfx::RectF& area) {
  const auto distance = [](double delta, float size) {
    if (delta < 0) {
      return -delta;
    }
    return delta > size ? delta - size : 0;
  };
  return gfx::Vector2dF(distance(dx, area.width()),
                        distance(dy, area.height()));
}

bool IsMutualVisible(const SnapSearchResult& a, const SnapSearchResult& b) {
  return SnapRange(b.snap_offset()).IsBoundedBy(a.VisibleRange()) &&
         SnapRange(a.snap_offset()).IsBoundedBy(b.VisibleRange());
}

void SetOrUpdateResult(const SnapSearchResult& candidate,
                       std::optional<SnapSearchResult>& result) {
  if (!result) {
    result = candidate;
    return;
  }
  result->Union(candidate);
  if (candidate.has_focus_within()) {
    result->set_area(candidate.area());
  }
}

const std::optional<SnapSearchResult>& ClosestSearchResult(
    float reference_position,
    const std::optional<SnapSearchResult>& a,
    const std::optional<SnapSearchResult>& b) {
  if (!a) {
    return b;
  }
  if (!b) {
    return a;
  }
  return std::abs(a->snap_offset() - reference_position) <
                 std::abs(b->snap_offset() - reference_position)
             ? a
             : b;
}

bool CanCoverSnapportOnAxis(SearchAxis axis,
                            const gfx::RectF& snapport,
                            const gfx::RectF& area_rect) {
  return axis == SearchAxis::kX ? area_rect.width() >= snapport.width()
                                : area_rect.height() >= snapport.height();
}

// The offset of an aligned candidate for which `min_offset` has the snapport at
// the start of a range, and `max_offset` at its end.
float AlignedOffset(SnapAlignment alignment,
                    float min_offset,
                    float max_offset) {
  switch (alignment) {
    case SnapAlignment::kStart:
      return min_offset;
    case SnapAlignment::kCenter:
      return (min_offset + max_offset) / 2;
    case SnapAlignment::kEnd:
      return max_offset;
    case SnapAlignment::kNone:
      break;
  }
  NOTREACHED();
}

// `aligned_candidate` in `dodging_range`, a part of its area's own
// `area_range` without other areas in it, the nearest to `preferred_offset`
// that covers the snapport there. That is of `snapport_size` and, at the first
// position, `scroll_padding` from the start.
std::optional<SnapSearchResult> SearchResultForDodgingRange(
    const SnapRange& area_range,
    const SnapRange& dodging_range,
    const SnapSearchResult& aligned_candidate,
    float preferred_offset,
    float scroll_padding,
    float snapport_size,
    SnapAlignment alignment) {
  if (dodging_range.is_empty() || dodging_range.is_reversed()) {
    return std::nullopt;
  }
  SnapSearchResult result = aligned_candidate;
  float min_offset = dodging_range.start() - scroll_padding;
  float max_offset = dodging_range.end() - scroll_padding - snapport_size;
  if (max_offset > min_offset) {
    result.set_snap_offset(
        std::clamp(preferred_offset, min_offset, max_offset));
    result.set_covered_range(SnapRange(min_offset, max_offset));
    return result;
  }

  // The scrollport does not fit in the dodging range, but we should still
  // return a snap position so that the content inside the dodging range is not
  // unreachable. Choose a position by applying the snap area's alignment.
  const float offset = AlignedOffset(alignment, min_offset, max_offset);
  min_offset = area_range.start() - scroll_padding;
  max_offset = area_range.end() - scroll_padding - snapport_size;
  if (max_offset < min_offset) {
    return std::nullopt;
  }
  result.set_snap_offset(std::clamp(offset, min_offset, max_offset));
  return result;
}

}  // namespace

SnapSearchResult::SnapSearchResult() = default;

SnapSearchResult::SnapSearchResult(float offset,
                                   SearchAxis axis,
                                   const SnapRange& snapport,
                                   float max_visible)
    : snap_offset_(offset),
      axis_(axis),
      snapport_visible_range_(snapport),
      snapport_max_visible_(max_visible) {}

SnapSearchResult::SnapSearchResult(const SnapSearchResult&) = default;

SnapSearchResult& SnapSearchResult::operator=(const SnapSearchResult&) =
    default;

SnapSearchResult::~SnapSearchResult() = default;

void SnapSearchResult::Union(const SnapSearchResult& other) {
  DCHECK(snap_offset_ == other.snap_offset_);
  DCHECK(rect_ && other.rect());
  rect_->Union(*other.rect());
}

SnapRange SnapSearchResult::VisibleRange() const {
  if (!rect_) {
    return SnapRange(0, snapport_max_visible_);
  }
  const SnapRange area = RangeAlong(CrossAxis(axis_), *rect_);
  return SnapRange(std::clamp(area.start() - snapport_visible_range_.end(),
                              0.0f, snapport_max_visible_),
                   std::clamp(area.end() - snapport_visible_range_.start(),
                              0.0f, snapport_max_visible_));
}

SnapContainerData::SnapContainerData(const ScrollSnapType& type)
    : type_(type),
      proximity_range_(std::numeric_limits<float>::max(),
                       std::numeric_limits<float>::max()) {}

SnapContainerData::SnapContainerData(const SnapContainerData&) = default;

SnapContainerData::SnapContainerData(SnapContainerData&&) = default;

SnapContainerData& SnapContainerData::operator=(const SnapContainerData&) =
    default;

SnapContainerData& SnapContainerData::operator=(SnapContainerData&&) = default;

SnapContainerData::~SnapContainerData() = default;

bool SnapContainerData::operator==(const SnapContainerData&) const = default;

void SnapContainerData::AddSnapArea(const SnapAreaData& area) {
  DCHECK_LE(area.parent_offset, areas_.size());
  areas_.push_back(area);
}

bool SnapContainerData::IsValidSnapArea(SearchAxis axis,
                                        const SnapSelectionStrategy& strategy,
                                        const SnapAreaData& area) const {
  // Under `scroll-snap-type: pair`, a snap area must define alignment on both
  // axes to be a valid snap target; single-axis areas are ignored.
  return strategy.IsValidSnapArea(axis, area) &&
         (type_.axis != SnapAxis::kPair || HasDualAxisSnapAlignment(area));
}

SnapPositionData SnapContainerData::FindSnapPosition(
    const SnapSelectionStrategy& strategy) const {
  SnapPositionData result;
  if (type_.is_none) {
    return result;
  }

  const gfx::PointF base_position = strategy.BasePosition();
  const SnapAxis axis = type_.axis;
  const bool is_2d = axis == SnapAxis::kBoth || axis == SnapAxis::kPair;
  const bool should_snap_on_x =
      strategy.ShouldSnapOnX() && (axis == SnapAxis::kX || is_2d);
  const bool should_snap_on_y =
      strategy.ShouldSnapOnY() && (axis == SnapAxis::kY || is_2d);
  if (!should_snap_on_x && !should_snap_on_y) {
    // We may arrive here because the strategy wants to snap in an axis in
    // which we do not snap, and doesn't want to snap in an axis in which we do
    // snap. Ensure that we retain the id of the target in any axis where we are
    // snapped.
    if (axis != SnapAxis::kY) {
      result.target_ids.x = target_ids_.x;
    }
    if (axis != SnapAxis::kX) {
      result.target_ids.y = target_ids_.y;
    }
    return result;
  }

  const auto search = [&](SearchAxis search_axis, SnapAreaId target_id) {
    // Start from current position in the cross axis. The search algorithm
    // expects the cross axis position to be inside scroller bounds. But since
    // we cannot always assume that the incoming value fits this criteria we
    // clamp it to the bounds to ensure this variant.
    const SearchAxis cross_axis = CrossAxis(search_axis);
    const SnapSearchResult cross_axis_result(
        std::clamp(Along(cross_axis, base_position), 0.f,
                   Along(cross_axis, max_position_)),
        cross_axis, RangeAlong(search_axis, rect_),
        Along(search_axis, max_position_));
    std::optional<SnapSearchResult> selected;
    if (strategy.ShouldPrioritizeSnapTargets() && target_id) {
      selected = GetTargetSnapAreaSearchResult(strategy, search_axis,
                                               cross_axis_result);
    }
    return selected
               ? selected
               : FindClosestValidArea(search_axis, strategy, cross_axis_result);
  };
  std::optional<SnapSearchResult> selected_x;
  std::optional<SnapSearchResult> selected_y;
  if (should_snap_on_x) {
    selected_x = search(SearchAxis::kX, target_ids_.x);
  }
  if (should_snap_on_y) {
    selected_y = search(SearchAxis::kY, target_ids_.y);
  }

  if (!selected_x && !selected_y) {
    // Searching along each axis separately can miss valid snap positions if
    // snapping along both axes and the snap positions are off screen.
    if (should_snap_on_x && should_snap_on_y &&
        !strategy.ShouldRespectSnapStop() &&
        FindSnapPositionForMutualSnap(strategy, result)) {
      result.type = SnapPositionData::Type::kAligned;
    }
    return result;
  }

  if (axis == SnapAxis::kPair) {
    // If only one axis was scrolled, SnapSelectionStrategy only searches along
    // that axis, leaving the other search result unset. Derive the unsearched
    // axis from the scrolled axis's candidate to prioritize the scrolled axis.
    if (!selected_x) {
      selected_x = GetSnapSearchResult(SearchAxis::kX, *selected_y->area());
    }
    if (!selected_y) {
      selected_y = GetSnapSearchResult(SearchAxis::kY, *selected_x->area());
    }
    // If both axes were searched and selected different snap areas, resolve to
    // a single target area according to the selection strategy.
    if (selected_x->area() != selected_y->area()) {
      const SnapSearchResult x_cross =
          GetSnapSearchResult(SearchAxis::kY, *selected_x->area());
      const SnapSearchResult y_cross =
          GetSnapSearchResult(SearchAxis::kX, *selected_y->area());
      const int comparison = strategy.Compare2dCandidates(
          gfx::PointF(selected_x->snap_offset(), x_cross.snap_offset()),
          gfx::PointF(y_cross.snap_offset(), selected_y->snap_offset()));
      // When all else is equal, prefer the candidate in the block direction.
      if (comparison > 0 || (comparison == 0 && has_horizontal_writing_mode_)) {
        selected_x = y_cross;
      } else {
        selected_y = x_cross;
      }
    }
  }

  // If snapping on both axes, ensure we find mutually visible targets. If one
  // axis failed to find a target during the initial independent pass (e.g.
  // because the target was out of bounds along the cross axis), re-search
  // that axis using the found target as a cross-axis constraint.
  if (should_snap_on_x && should_snap_on_y &&
      (!selected_x || !selected_y ||
       !IsMutualVisible(*selected_x, *selected_y))) {
    SearchAxis axis_to_follow = selected_x ? SearchAxis::kX : SearchAxis::kY;
    if (selected_x && selected_y) {
      axis_to_follow = SelectAxisToFollowForMutualVisibility(
          strategy, *selected_x, *selected_y);
    }
    if (axis_to_follow == SearchAxis::kX) {
      selected_y = FindClosestValidArea(SearchAxis::kY, strategy, *selected_x);
    } else {
      selected_x = FindClosestValidArea(SearchAxis::kX, strategy, *selected_y);
    }
  }

  // For each axis, the alternative makes a better selection if it is also
  // aligned in the cross axis.
  if (selected_y && selected_y->alternative()) {
    SelectAlternative(*selected_y, selected_x, strategy.current_position().x(),
                      max_position_.x());
  }
  if (selected_x && selected_x->alternative()) {
    SelectAlternative(*selected_x, selected_y, strategy.current_position().y(),
                      max_position_.y());
  }

  result.type = SnapPositionData::Type::kAligned;
  result.position = strategy.current_position();
  // Make sure that `result` retains what we are currently snapped to in each
  // axis in case this search had no result for one axis. This ensures we don't
  // incorrectly trigger a snap event. Don't retain ids of areas that may no
  // longer exist.
  for (const SnapAreaData& area : areas_) {
    if (area.id == target_ids_.x) {
      result.target_ids.x = target_ids_.x;
    }
    if (area.id == target_ids_.y) {
      result.target_ids.y = target_ids_.y;
    }
  }
  if (selected_x) {
    result.position.set_x(selected_x->snap_offset());
    result.target_ids.x = selected_x->id();
  }
  if (selected_y) {
    result.position.set_y(selected_y->snap_offset());
    result.target_ids.y = selected_y->id();
  }
  if ((!selected_x || selected_x->covered_range()) &&
      (!selected_y || selected_y->covered_range())) {
    result.type = SnapPositionData::Type::kCovered;
  }
  return result;
}

// This method is called only if the preferred algorithm fails to find either an
// x or a y snap position.
// The base algorithm searches on x (if appropriate) and then y (if
// appropriate). Each search is along the corridor in the search direction.
// For a search in the x-direction, areas as excluded from consideration if the
// range in the y-direction does not overlap the y base position (i.e. can
// scroll-snap in the x-direction without scrolling in the y-direction). Rules
// for scroll-snap in the y-direction are symmetric. This is the preferred
// approach, though the ordering of the searches should perhaps be determined
// based on axis locking.
// In cases where no valid snap points are found via searches along the axis
// corridors, the snap selection strategy allows for selection of areas outside
// of the corridors.
bool SnapContainerData::FindSnapPositionForMutualSnap(
    const SnapSelectionStrategy& strategy,
    SnapPositionData& result) const {
  bool found = false;
  gfx::Vector2dF smallest_distance(std::numeric_limits<float>::max(),
                                   std::numeric_limits<float>::max());

  // Snap to same element for x & y if possible.
  for (const SnapAreaData& area : areas_) {
    if (!strategy.IsValidSnapArea(SearchAxis::kX, area) ||
        !strategy.IsValidSnapArea(SearchAxis::kY, area)) {
      continue;
    }
    const float x = GetSnapSearchResult(SearchAxis::kX, area).snap_offset();
    const float dx = x - strategy.current_position().x();
    if (std::abs(dx) > proximity_range_.x()) {
      continue;
    }
    const float y = GetSnapSearchResult(SearchAxis::kY, area).snap_offset();
    const float dy = y - strategy.current_position().y();
    if (std::abs(dy) > proximity_range_.y()) {
      continue;
    }

    // Preferentially minimize block scrolling distance. Ties in block scrolling
    // distance are resolved by considering inline scrolling distance.
    const gfx::Vector2dF distance = DistanceFromCorridor(dx, dy, rect_);
    if (distance.y() < smallest_distance.y() ||
        (distance.y() == smallest_distance.y() &&
         distance.x() < smallest_distance.x())) {
      smallest_distance = distance;
      result.position = gfx::PointF(x, y);
      result.target_ids = {.x = area.id, .y = area.id};
      found = true;
    }
  }
  return found;
}

std::optional<SnapSearchResult>
SnapContainerData::GetTargetSnapAreaSearchResult(
    const SnapSelectionStrategy& strategy,
    SearchAxis axis,
    const SnapSearchResult& cross_axis_result) const {
  const SnapAreaId target_id =
      axis == SearchAxis::kX ? target_ids_.x : target_ids_.y;
  for (const SnapAreaData& area : areas_) {
    if (area.id != target_id || !IsValidSnapArea(axis, strategy, area)) {
      continue;
    }
    const SnapSearchResult aligned_result = GetSnapSearchResult(axis, area);
    if (!CanCoverSnapportOnAxis(axis, rect_, area.rect)) {
      return aligned_result;
    }
    // This code path handles snapping after layout changes. If the target snap
    // area is larger than the snapport, we need to consider snap areas nested
    // within it, which may themselves be large snap areas containing nested
    // snap areas.
    return FindClosestValidAreaInternal(axis, strategy, cross_axis_result,
                                        /*considers_covering=*/true,
                                        RangeAlong(axis, area.rect))
        .value_or(aligned_result);
  }
  return std::nullopt;
}

std::optional<SnapSearchResult> SnapContainerData::FindClosestValidArea(
    SearchAxis axis,
    const SnapSelectionStrategy& strategy,
    const SnapSearchResult& cross_axis_result) const {
  std::optional<SnapSearchResult> result =
      FindClosestValidAreaInternal(axis, strategy, cross_axis_result);

  // If there is a snap area with `scroll-snap-stop: always` between the
  // starting position and the above result, we should choose the first one.
  // This additional search is executed only if we found a result, while the
  // additional search for the relaxed strategy is executed only if we didn't
  // find a result. So we put this search first so we can return early if we
  // could find a result.
  if (result && strategy.ShouldRespectSnapStop()) {
    const std::unique_ptr<SnapSelectionStrategy> must_only_strategy =
        SnapSelectionStrategy::CreateForDirection(
            strategy.current_position(),
            strategy.IntendedPosition() - strategy.current_position(),
            SnapSelectionStrategy::StopAlwaysFilter::kRequire,
            strategy.UsesFractionalOffsets());
    const std::optional<SnapSearchResult> must_only_result =
        FindClosestValidAreaInternal(axis, *must_only_strategy,
                                     cross_axis_result,
                                     /*considers_covering=*/false);
    result = ClosestSearchResult(Along(axis, strategy.current_position()),
                                 result, must_only_result);
  }
  // Our current direction based strategies are too strict ignoring the other
  // directions even when we have no candidate in the given direction. This is
  // particularly problematic with mandatory snap points and for fling
  // gestures. To counteract this, if the direction based strategy finds no
  // candidates, we do a second search ignoring the direction (this is
  // implemented by using an equivalent EndPosition strategy).
  if (result || type_.strictness == SnapStrictness::kProximity ||
      !strategy.HasIntendedDirection()) {
    return result;
  }
  const std::unique_ptr<SnapSelectionStrategy> relaxed_strategy =
      SnapSelectionStrategy::CreateForEndPosition(strategy.current_position(),
                                                  strategy.ShouldSnapOnX(),
                                                  strategy.ShouldSnapOnY());
  return FindClosestValidAreaInternal(axis, *relaxed_strategy,
                                      cross_axis_result);
}

std::optional<SnapSearchResult> SnapContainerData::FindClosestValidAreaInternal(
    SearchAxis axis,
    const SnapSelectionStrategy& strategy,
    const SnapSearchResult& cross_axis_result,
    bool considers_covering,
    const std::optional<SnapRange>& active_range) const {
  // The cross axis result is expected to be within bounds otherwise no snap
  // area will meet the mutual visibility requirement.
  DCHECK(cross_axis_result.snap_offset() >= 0 &&
         cross_axis_result.snap_offset() <=
             Along(CrossAxis(axis), max_position_));

  // The search result from the snap area that's closest to the search origin.
  std::optional<SnapSearchResult> closest;
  // The search result with the intended position if it makes a snap area cover
  // the snapport.
  std::optional<SnapSearchResult> covering_intended;

  // The intended position of the scroll operation if there's no snap. This
  // scroll position becomes the covering candidate if there is a snap area that
  // fully covers the snapport if this position is scrolled to.
  const float intended_position = Along(axis, strategy.IntendedPosition());
  // The position from which we search for the closest snap position.
  const float base_position = Along(axis, strategy.BasePosition());

  // True if we have found a "preferred" candidate.
  bool has_preferred_candidate = false;
  const float proximity_distance = Along(axis, proximity_range_);
  float smallest_distance = proximity_distance;

  const auto evaluate = [&](const SnapSearchResult& candidate,
                            const SnapAreaData& area, size_t area_index) {
    if (!IsMutualVisible(candidate, cross_axis_result) ||
        !strategy.IsValidSnapPosition(axis, candidate.snap_offset())) {
      return;
    }
    const float distance = std::abs(candidate.snap_offset() - base_position);
    if (distance > proximity_distance) {
      return;
    }

    const bool is_preferred_candidate =
        strategy.IsPreferredSnapPosition(axis, candidate.snap_offset());
    // If we have a preferred candidate, skip those which are not preferred.
    if (has_preferred_candidate && !is_preferred_candidate) {
      return;
    }
    // If this snap area is further away from the best candidate, and
    // we either already have a preferred candidate or this candidate is not
    // preferred, then skip it.
    if (distance > smallest_distance &&
        (has_preferred_candidate || !is_preferred_candidate)) {
      return;
    }
    // Aligned snap areas that have focus should be given preference when
    // selecting snap targets.
    if (distance < smallest_distance ||
        (is_preferred_candidate &&
         (!has_preferred_candidate || candidate.has_focus_within()))) {
      smallest_distance = distance;
      closest = candidate;
      has_preferred_candidate = is_preferred_candidate;
      return;
    }
    if (!closest || closest->has_focus_within() ||
        (targeted_area_id_ && closest->id() == targeted_area_id_)) {
      return;
    }
    if (targeted_area_id_ && candidate.id() == targeted_area_id_) {
      closest = candidate;
      has_preferred_candidate = is_preferred_candidate;
      return;
    }
    // The first aligned snap area wins ties in tree order, except that an
    // ancestor is removed from consideration when its descendant is also
    // aligned at the same position.
    if (candidate.snap_offset() == closest->snap_offset() &&
        IsDescendantSnapArea(area_index, *closest->area())) {
      smallest_distance = distance;
      closest = candidate;
      has_preferred_candidate = is_preferred_candidate;
    } else if ((type_.axis == SnapAxis::kBoth ||
                type_.axis == SnapAxis::kPair) &&
               HasDualAxisSnapAlignment(area) &&
               is_preferred_candidate == has_preferred_candidate) {
      // This candidate is equally aligned with the current closest. Since it
      // can be snapped to in both axes, designate it a potential alternative
      // if we don't already have a potential alternative or it is a better
      // alternative than the current one.
      UpdateSearchAlternative(*closest, area, area_index, strategy);
    }
  };

  // Even if a snap area covers the snapport, we need to continue this
  // search to find previous and next snap positions and also to have
  // alternative snap candidates if this covering candidate is ultimately
  // rejected. And this covering snap area has its own alignment that may
  // generates a snap position rejecting the current inplace candidate.
  for (size_t i = 0; i < areas_.size(); ++i) {
    const SnapAreaData& area = areas_[i];
    if (!IsValidSnapArea(axis, strategy, area) ||
        (active_range &&
         !active_range->Intersects(RangeAlong(axis, area.rect)))) {
      continue;
    }

    const SnapSearchResult candidate = GetSnapSearchResult(axis, area);
    evaluate(candidate, area, i);
    if (!considers_covering ||
        !CanCoverSnapportOnAxis(axis, rect_, area.rect)) {
      continue;
    }
    std::optional<SnapSearchResult> covering =
        FindCoveringCandidate(area, axis, candidate, intended_position);
    if (!covering) {
      continue;
    }
    covering->set_rect(area.rect);
    if (covering->snap_offset() == intended_position) {
      SetOrUpdateResult(*covering, covering_intended);
    } else {
      // A covering candidate that is displaced from the intended position
      // should behave similarly to an aligned snap position, competing on
      // distance with other aligned snap positions - unlike a covering
      // candidate at the intended position which may be given a higher
      // priority in SnapSelectionStrategy::PickBestResult().
      evaluate(*covering, area, i);
    }
  }
  return strategy.PickBestResult(closest, covering_intended);
}

bool SnapContainerData::IsDescendantSnapArea(
    size_t descendant_index,
    const SnapAreaData& ancestor) const {
  size_t parent_offset = areas_[descendant_index].parent_offset;
  while (parent_offset) {
    CHECK_LE(parent_offset, descendant_index);
    descendant_index -= parent_offset;
    const SnapAreaData& parent = areas_[descendant_index];
    if (parent.id == ancestor.id) {
      return true;
    }
    parent_offset = parent.parent_offset;
  }
  return false;
}

SnapSearchResult SnapContainerData::GetSnapSearchResult(
    SearchAxis axis,
    const SnapAreaData& area) const {
  const SnapRange area_range = RangeAlong(axis, area.rect);
  const SnapRange snapport = RangeAlong(axis, rect_);
  float offset = 0;
  switch (AlignmentAlong(axis, area)) {
    case SnapAlignment::kStart:
      offset = area_range.start() - snapport.start();
      break;
    case SnapAlignment::kCenter:
      offset = Along(axis, area.rect.CenterPoint()) -
               Along(axis, rect_.CenterPoint());
      break;
    case SnapAlignment::kEnd:
      offset = area_range.end() - snapport.end();
      break;
    case SnapAlignment::kNone:
      NOTREACHED();
  }
  const SearchAxis cross_axis = CrossAxis(axis);
  SnapSearchResult result(std::clamp(offset, 0.0f, Along(axis, max_position_)),
                          axis, RangeAlong(cross_axis, rect_),
                          Along(cross_axis, max_position_));
  result.set_rect(area.rect);
  result.set_area(&area);
  return result;
}

std::optional<SnapSearchResult> SnapContainerData::FindCoveringCandidate(
    const SnapAreaData& area,
    SearchAxis axis,
    const SnapSearchResult& aligned_candidate,
    float intended_position) const {
  const float scroll_padding = RangeAlong(axis, rect_).start();
  const float snapport_size =
      axis == SearchAxis::kX ? rect_.width() : rect_.height();
  const SnapRange area_range = RangeAlong(axis, area.rect);
  const SnapRange preferred_snapport(
      intended_position + scroll_padding,
      intended_position + scroll_padding + snapport_size);

  SnapRange backward_dodging_range = area_range;
  SnapRange middle_dodging_range = area_range;
  SnapRange forward_dodging_range = area_range;

  for (const SnapAreaData& intruder : areas_) {
    const SnapRange intruder_range = RangeAlong(axis, intruder.rect);
    if (intruder_range.start() > area_range.end() ||
        intruder_range.end() < area_range.start()) {
      // Does not intrude.
      continue;
    }
    if (intruder_range.start() <= area_range.start() &&
        intruder_range.end() >= area_range.end()) {
      // Superset of `area` also not treated as an intruder.
      continue;
    }

    // Try three ways of dodging the intruders.
    // In full generality this requires an interval tree. But we can simplify
    // somewhat because we only care about a dodging range that is potentially
    // closer than an aligned snap position, which each intruder also
    // produces. For example, given:
    //      |---A---|     |---preferred snapport---|
    //             |---B---|
    // We do not care about the dodging range before the start of A.

    // `backward_dodging_range` finds a dodging range that is above any intruder
    // that intersects the snapport.
    if (intruder_range.end() < preferred_snapport.start()) {
      backward_dodging_range.set_start(
          std::max(backward_dodging_range.start(), intruder_range.end()));
    } else {
      backward_dodging_range.set_end(
          std::min(backward_dodging_range.end(), intruder_range.start()));
    }

    // `forward_dodging_range` finds a dodging range that is below any intruder
    // that intersects the snapport.
    if (intruder_range.start() > preferred_snapport.end()) {
      forward_dodging_range.set_end(
          std::min(forward_dodging_range.end(), intruder_range.start()));
    } else {
      forward_dodging_range.set_start(
          std::max(forward_dodging_range.start(), intruder_range.end()));
    }

    // `middle_dodging_range` finds a dodging range inside the snapport, if
    // there are intruders from above and below.
    if (intruder_range.Contains(preferred_snapport) ||
        preferred_snapport.Contains(intruder_range)) {
      middle_dodging_range = SnapRange();
    } else if (intruder_range.start() <= preferred_snapport.start()) {
      middle_dodging_range.set_start(
          std::max(middle_dodging_range.start(), intruder_range.end()));
    } else {
      DCHECK(intruder_range.end() >= preferred_snapport.end());
      middle_dodging_range.set_end(
          std::min(middle_dodging_range.end(), intruder_range.start()));
    }
  }

  const auto candidate_in = [&](const SnapRange& dodging_range) {
    return SearchResultForDodgingRange(
        area_range, dodging_range, aligned_candidate, intended_position,
        scroll_padding, snapport_size, AlignmentAlong(axis, area));
  };
  if (std::optional<SnapSearchResult> middle_candidate =
          candidate_in(middle_dodging_range)) {
    return middle_candidate;
  }
  const std::optional<SnapSearchResult> backward_candidate =
      candidate_in(backward_dodging_range);
  const std::optional<SnapSearchResult> forward_candidate =
      candidate_in(forward_dodging_range);
  return ClosestSearchResult(intended_position, backward_candidate,
                             forward_candidate);
}

void SnapContainerData::UpdateSearchAlternative(
    SnapSearchResult& current,
    const SnapAreaData& candidate,
    size_t candidate_index,
    const SnapSelectionStrategy& strategy) const {
  const SnapAreaData* const current_area = current.area();
  CHECK(current_area);
  const SearchAxis cross_axis = CrossAxis(current.axis());
  // Include the current result in the alternatives when it snaps on both
  // axes. A later candidate may still be a better alternative if it is closer
  // in the cross axis.
  if (!current.alternative() && HasDualAxisSnapAlignment(*current_area)) {
    current.set_alternative(
        current_area,
        GetSnapSearchResult(cross_axis, *current_area).snap_offset());
  }

  const float candidate_offset =
      GetSnapSearchResult(cross_axis, candidate).snap_offset();
  if (const std::optional<SnapSearchResult::Alternative>& alternative =
          current.alternative()) {
    const float base_position = Along(cross_axis, strategy.BasePosition());
    const float candidate_distance = std::abs(base_position - candidate_offset);
    const float alternative_distance =
        std::abs(base_position - alternative->cross_axis_snap_offset);
    // This candidate beats our current alternative if it is closer to the
    // base position in the cross axis than our current alternative,
    // or if it is tied with the current alternative and is its descendant.
    if (candidate_distance > alternative_distance ||
        (candidate_distance == alternative_distance &&
         !IsDescendantSnapArea(candidate_index, *alternative->area))) {
      return;
    }
  }
  current.set_alternative(&candidate, candidate_offset);
}

// static
void SnapContainerData::SelectAlternative(
    SnapSearchResult& selection,
    const std::optional<SnapSearchResult>& cross_selection,
    float cross_current_position,
    float cross_max_position) {
  const float cross_position =
      cross_selection
          ? cross_selection->snap_offset()
          : std::clamp(cross_current_position, 0.0f, cross_max_position);
  if (std::abs(cross_position -
               selection.alternative()->cross_axis_snap_offset) <=
      kSnappedToTolerance) {
    selection.set_area(selection.alternative()->area);
  }
}

SearchAxis SnapContainerData::SelectAxisToFollowForMutualVisibility(
    const SnapSelectionStrategy& strategy,
    const SnapSearchResult& selected_x,
    const SnapSearchResult& selected_y) const {
  // If snapping in one axis pushes off-screen the other snap area, this snap
  // position is invalid. https://drafts.csswg.org/css-scroll-snap-1/#snap-scope
  // In this case, first check if we need to prioritize snapping to the most
  // recent snap targets in each axis and prioritize one axis over the other
  // according to the following order:
  //  1. an axis with the focused area.
  //  2. an axis with the targeted [1] area.
  //  3. the block axis.
  // [1]https://drafts.csswg.org/selectors/#the-target-pseudo
  // If we don't prioritize snapping to the most recent snap targets, we choose
  // the axis whose snap area is closer. Then find a new snap area on the other
  // axis that is mutually visible with the selected axis' snap area.
  if (strategy.ShouldPrioritizeSnapTargets()) {
    // If we were previously snapped in one axis but not the other, follow the
    // axis we were previously snapped in.
    if (!target_ids_.x) {
      return SearchAxis::kY;
    }
    if (!target_ids_.y) {
      return SearchAxis::kX;
    }
    // Focused, then targeted snap areas should be followed.
    if (selected_x.has_focus_within()) {
      return SearchAxis::kX;
    }
    if (selected_y.has_focus_within()) {
      return SearchAxis::kY;
    }
    if (targeted_area_id_ && selected_x.id() == targeted_area_id_) {
      return SearchAxis::kX;
    }
    if (targeted_area_id_ && selected_y.id() == targeted_area_id_) {
      return SearchAxis::kY;
    }
    // Follow the block axis target.
    return has_horizontal_writing_mode_ ? SearchAxis::kY : SearchAxis::kX;
  }
  const gfx::PointF base_position = strategy.BasePosition();
  return std::abs(selected_x.snap_offset() - base_position.x()) <=
                 std::abs(selected_y.snap_offset() - base_position.y())
             ? SearchAxis::kX
             : SearchAxis::kY;
}

}  // namespace mitto
