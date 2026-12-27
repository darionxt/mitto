// Copyright 2015 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What a snap container and the snap areas in it are to the search for the
// position that a scroll snaps to, and that search. Every position and rect is
// from the corner of what can be scrolled to, and every alignment is physical:
// that of the inline axis is along x and that of the block axis along y, with
// start at the left and the top.
//
// What only the compositor asks for, in a user's gesture, is not here: a
// snapport that grows as the browser's controls hide, and whether the position
// is the last one in its direction.
//
// Upstream: cc/input/scroll_snap_data.cc
// Upstream: cc/input/scroll_snap_data.h
// Upstream: ui/gfx/range/range_f.h

#ifndef MITTO_LAYOUT_SCROLL_SNAP_DATA_H_
#define MITTO_LAYOUT_SCROLL_SNAP_DATA_H_

#include <stddef.h>
#include <stdint.h>

#include <limits>
#include <optional>
#include <vector>

#include "base/check_op.h"
#include "base/memory/raw_ptr.h"
#include "mitto/style/style_scroll_types.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect_f.h"

namespace mitto {

class SnapSelectionStrategy;

// The axis of a calculation.
enum class SearchAxis { kX, kY };

// gfx::RangeF: a range along one axis, both of whose ends are in it.
class SnapRange {
 public:
  constexpr SnapRange() = default;
  constexpr SnapRange(float start, float end) : start_(start), end_(end) {}
  constexpr explicit SnapRange(float position)
      : SnapRange(position, position) {}

  static constexpr SnapRange InvalidRange() {
    return SnapRange(std::numeric_limits<float>::max());
  }
  constexpr bool IsValid() const { return *this != InvalidRange(); }

  constexpr float start() const { return start_; }
  void set_start(float start) { start_ = start; }
  constexpr float end() const { return end_; }
  void set_end(float end) { end_ = end; }

  constexpr bool is_reversed() const { return start_ > end_; }
  constexpr bool is_empty() const { return start_ == end_; }
  constexpr float GetMin() const { return start_ < end_ ? start_ : end_; }
  constexpr float GetMax() const { return start_ > end_ ? start_ : end_; }

  constexpr bool operator==(const SnapRange&) const = default;

  bool IsBoundedBy(const SnapRange& range) const;
  bool Contains(const SnapRange& range) const;
  bool Intersects(const SnapRange& range) const;

 private:
  float start_ = 0;
  float end_ = 0;
};

// cc::ElementId of a snap area: Element::SnapAreaId(), or 0 for none.
using SnapAreaId = uint32_t;

// A box that a scroll in its scroll container may snap to.
struct SnapAreaData {
  bool operator==(const SnapAreaData&) const = default;

  // How the area lines up with the snapport.
  ScrollSnapAlign align;
  // The area with its scroll-margin.
  gfx::RectF rect;
  // Whether it has `scroll-snap-stop: always`.
  bool must_snap = false;
  // Whether it or an element in it has the focus.
  bool has_focus_within = false;
  SnapAreaId id = 0;
  // How far before this one the nearest area around it is in the container's
  // list, or 0 if none is.
  size_t parent_offset = 0;
};

// The areas that a container is snapped to, which may be one along both axes.
struct TargetSnapAreaIds {
  bool operator==(const TargetSnapAreaIds&) const = default;

  SnapAreaId x = 0;
  SnapAreaId y = 0;
};

// What SnapContainerData::FindSnapPosition() finds.
struct SnapPositionData {
  enum class Type {
    kNone,
    kAligned,
    // Areas that are larger than the snapport cover it there.
    kCovered,
  };

  Type type = Type::kNone;
  gfx::PointF position;
  TargetSnapAreaIds target_ids;
};

// One area as a candidate along one axis.
class SnapSearchResult {
 public:
  // An area that lines up with this one along the axis, and may do so along the
  // other one too, which would make it the better choice.
  struct Alternative {
    raw_ptr<const SnapAreaData> area = nullptr;
    // Where the snapport lines up with it along the other axis.
    float cross_axis_snap_offset = 0;
  };

  SnapSearchResult();
  // The position `offset` along `axis`, which no area stands for. `snapport` is
  // the container's along the other axis, whose last position is `max_visible`.
  SnapSearchResult(float offset,
                   SearchAxis axis,
                   const SnapRange& snapport,
                   float max_visible);
  SnapSearchResult(const SnapSearchResult&);
  SnapSearchResult& operator=(const SnapSearchResult&);
  ~SnapSearchResult();

  // Takes the rect of `other` in, where both cover the snapport at this offset,
  // so that either would do.
  void Union(const SnapSearchResult& other);

  float snap_offset() const { return snap_offset_; }
  void set_snap_offset(float offset) { snap_offset_ = offset; }

  // The positions along the other axis at which the area shows in the snapport.
  SnapRange VisibleRange() const;

  const SnapAreaData* area() const { return area_; }
  void set_area(const SnapAreaData* area) { area_ = area; }
  SnapAreaId id() const { return area_ ? area_->id : 0; }
  bool has_focus_within() const { return area_ && area_->has_focus_within; }

  // The positions at which the area covers the snapport, if it was picked for
  // that.
  const std::optional<SnapRange>& covered_range() const {
    return covered_range_;
  }
  void set_covered_range(const SnapRange& range) { covered_range_ = range; }

  SearchAxis axis() const { return axis_; }

  const std::optional<gfx::RectF>& rect() const { return rect_; }
  void set_rect(const gfx::RectF& rect) { rect_ = rect; }

  const std::optional<Alternative>& alternative() const { return alternative_; }
  void set_alternative(const SnapAreaData* area, float cross_axis_offset) {
    alternative_ = Alternative{area, cross_axis_offset};
  }

 private:
  float snap_offset_ = 0;
  raw_ptr<const SnapAreaData> area_ = nullptr;
  std::optional<SnapRange> covered_range_;
  SearchAxis axis_ = SearchAxis::kX;
  SnapRange snapport_visible_range_;
  float snapport_max_visible_ = 0;
  std::optional<gfx::RectF> rect_;
  std::optional<Alternative> alternative_;
};

// A scroll container whose `scroll-snap-type` is not none, with its areas. The
// type's axis is physical.
class SnapContainerData {
 public:
  explicit SnapContainerData(const ScrollSnapType& type);
  SnapContainerData(const SnapContainerData&);
  SnapContainerData(SnapContainerData&&);
  SnapContainerData& operator=(const SnapContainerData&);
  SnapContainerData& operator=(SnapContainerData&&);
  ~SnapContainerData();

  bool operator==(const SnapContainerData&) const;

  // Where the scroll that `strategy` stands for snaps to.
  SnapPositionData FindSnapPosition(
      const SnapSelectionStrategy& strategy) const;

  // The areas that the container is snapped to.
  const TargetSnapAreaIds& target_ids() const { return target_ids_; }
  void set_target_ids(const TargetSnapAreaIds& ids) { target_ids_ = ids; }

  void AddSnapArea(const SnapAreaData& area);
  void set_has_focus_within(size_t index, bool has_focus_within) {
    CHECK_LT(index, areas_.size());
    areas_[index].has_focus_within = has_focus_within;
  }
  const std::vector<SnapAreaData>& areas() const { return areas_; }

  // The snapport: what shows of the container's content within its
  // scroll-padding, at the first position.
  const gfx::RectF& rect() const { return rect_; }
  void set_rect(const gfx::RectF& rect) { rect_ = rect; }
  void set_max_position(const gfx::PointF& position) {
    max_position_ = position;
  }
  // How far away from the scroll's own end a position may be.
  void set_proximity_range(const gfx::PointF& range) {
    proximity_range_ = range;
  }
  // The area that is the document's :target or has it inside.
  void set_targeted_area_id(SnapAreaId id) { targeted_area_id_ = id; }
  void set_has_horizontal_writing_mode(bool has_horizontal_writing_mode) {
    has_horizontal_writing_mode_ = has_horizontal_writing_mode;
  }

 private:
  bool IsValidSnapArea(SearchAxis axis,
                       const SnapSelectionStrategy& strategy,
                       const SnapAreaData& area) const;

  // The best area along `axis` for `strategy`, which shows while the container
  // is at `cross_axis_result` along the other axis and leaves the area of that
  // showing. A position at which an area covers the snapport counts only with
  // `considers_covering`, and with an `active_range` only the areas that
  // overlap it do.
  std::optional<SnapSearchResult> FindClosestValidAreaInternal(
      SearchAxis axis,
      const SnapSelectionStrategy& strategy,
      const SnapSearchResult& cross_axis_result,
      bool considers_covering = true,
      const std::optional<SnapRange>& active_range = std::nullopt) const;
  // The same, which also stops at the first area that has to be stopped at, and
  // looks the other way where `strategy` has a direction with nothing in it and
  // the container has to snap.
  std::optional<SnapSearchResult> FindClosestValidArea(
      SearchAxis axis,
      const SnapSelectionStrategy& strategy,
      const SnapSearchResult& cross_axis_result) const;
  // One area for both axes, wherever it is. Returns whether there is one.
  bool FindSnapPositionForMutualSnap(const SnapSelectionStrategy& strategy,
                                     SnapPositionData& result) const;
  // The area that the container is snapped to along `axis`.
  std::optional<SnapSearchResult> GetTargetSnapAreaSearchResult(
      const SnapSelectionStrategy& strategy,
      SearchAxis axis,
      const SnapSearchResult& cross_axis_result) const;

  // `area`, where it lines up with the snapport along `axis`.
  SnapSearchResult GetSnapSearchResult(SearchAxis axis,
                                       const SnapAreaData& area) const;
  // `area`, where it covers the snapport the nearest to `intended_position`
  // without any other area in it that does not cover it as well.
  std::optional<SnapSearchResult> FindCoveringCandidate(
      const SnapAreaData& area,
      SearchAxis axis,
      const SnapSearchResult& aligned_candidate,
      float intended_position) const;

  bool IsDescendantSnapArea(size_t descendant_index,
                            const SnapAreaData& ancestor) const;
  // Takes `candidate`, the area at `candidate_index`, as the alternative of
  // `current` if it is nearer along the other axis, or as near and inside of
  // the one that `current` has.
  void UpdateSearchAlternative(SnapSearchResult& current,
                               const SnapAreaData& candidate,
                               size_t candidate_index,
                               const SnapSelectionStrategy& strategy) const;
  // Has the alternative of `selection` take its place if it also lines up along
  // the other axis, where `cross_selection` or, without one, the position of
  // the container is.
  static void SelectAlternative(
      SnapSearchResult& selection,
      const std::optional<SnapSearchResult>& cross_selection,
      float cross_current_position,
      float cross_max_position);
  // The axis whose area counts where the two do not show together.
  SearchAxis SelectAxisToFollowForMutualVisibility(
      const SnapSelectionStrategy& strategy,
      const SnapSearchResult& selected_x,
      const SnapSearchResult& selected_y) const;

  ScrollSnapType type_;
  gfx::RectF rect_;
  gfx::PointF max_position_;
  gfx::PointF proximity_range_;
  std::vector<SnapAreaData> areas_;
  TargetSnapAreaIds target_ids_;
  SnapAreaId targeted_area_id_ = 0;
  bool has_horizontal_writing_mode_ = true;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SCROLL_SNAP_DATA_H_
