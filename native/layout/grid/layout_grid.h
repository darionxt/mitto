// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A grid container: it keeps where its items were placed, and the minimum and
// maximum sizes of a subgrid, until its style or children change.
//
// Upstream: third_party/blink/renderer/core/layout/grid/layout_grid.h
// Upstream: third_party/blink/renderer/core/layout/grid/layout_grid.cc

#ifndef MITTO_LAYOUT_GRID_LAYOUT_GRID_H_
#define MITTO_LAYOUT_GRID_LAYOUT_GRID_H_

#include <stdint.h>

#include <optional>
#include <vector>

#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/grid/grid_data.h"
#include "mitto/layout/grid/subgrid_min_max_sizes_cache.h"
#include "mitto/layout/layout_block.h"
#include "mitto/layout/min_max_sizes.h"
#include "mitto/style/style_grid_types.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class ComputedStyle;
class LayoutObject;

class LayoutGrid : public LayoutBlock {
 public:
  explicit LayoutGrid(Node* node);
  ~LayoutGrid() override;

  const char* GetName() const override;

  static std::vector<LayoutUnit> ComputeTrackSizeRepeaterForRange(
      const GridLayoutTrackCollection& track_collection,
      uint32_t range_index);
  static std::vector<LayoutUnit> ComputeExpandedPositions(
      const GridLayoutTrackCollection& track_collection);

  static const GridLayoutData* GetGridLayoutDataFromFragments(
      const LayoutBlock* layout_block);
  static LayoutUnit ComputeGridGap(const GridLayoutData* grid_layout_data,
                                   GridTrackSizingDirection track_direction);

  // Whether a change of style from `old_style` to `new_style` can move the
  // items. `needs_full_layout` is what Blink reads from the difference of the
  // styles: only a layout can change the number of automatic repetitions.
  static bool GridPlacementInputsDidChange(
      const ComputedStyle& new_style,
      const ComputedStyle& old_style,
      bool needs_full_layout,
      std::optional<GridTrackSizingDirection> track_direction = std::nullopt);

  bool HasCachedPlacementData() const;
  const GridPlacementData& CachedPlacementData() const;
  void SetCachedPlacementData(GridPlacementData&& placement_data);

  bool HasCachedSubgridMinMaxSizes() const;
  const MinMaxSizes& CachedSubgridMinMaxSizes() const;
  void SetSubgridMinMaxSizesCache(MinMaxSizes&& min_max_sizes,
                                  const GridLayoutData& layout_data);
  bool ShouldInvalidateSubgridMinMaxSizesCacheFor(
      const GridLayoutData& layout_data) const;

  uint32_t AutoRepeatCountForDirection(
      GridTrackSizingDirection track_direction) const;
  uint32_t ExplicitGridStartForDirection(
      GridTrackSizingDirection track_direction) const;
  uint32_t ExplicitGridEndForDirection(
      GridTrackSizingDirection track_direction) const;
  LayoutUnit GridGap(GridTrackSizingDirection track_direction) const;
  LayoutUnit GridItemOffset(GridTrackSizingDirection track_direction) const;
  // The used sizes of the tracks, which getComputedStyle() gives for
  // grid-template-columns and grid-template-rows.
  std::vector<LayoutUnit> TrackSizesForComputedStyle(
      GridTrackSizingDirection track_direction) const;
  static std::vector<LayoutUnit> CollectTrackSizesForComputedStyle(
      const GridLayoutData* grid_layout_data,
      GridTrackSizingDirection track_direction);

  std::vector<LayoutUnit> GridTrackPositions(
      GridTrackSizingDirection track_direction) const;

  const GridLayoutData* LayoutData() const;

  void Trace(cppgc::Visitor* visitor) const override;

 private:
  void MarkGridDirty();

  void AddChild(LayoutObject* new_child, LayoutObject* before_child) override;
  void RemoveChild(LayoutObject* child) override;
  void StyleDidChange(const ComputedStyle* old_style,
                      const ComputedStyle& new_style) override;

  std::optional<GridPlacementData> cached_placement_data_;
  cppgc::Member<const SubgridMinMaxSizesCache> cached_subgrid_min_max_sizes_;
};

template <>
struct DowncastTraits<LayoutGrid> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsLayoutGrid();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_GRID_LAYOUT_GRID_H_
