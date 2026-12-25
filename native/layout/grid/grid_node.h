// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A grid container as an input to layout: it makes the grid's items and keeps
// where they were placed.
//
// Upstream: third_party/blink/renderer/core/layout/grid/grid_node.h
// Upstream: third_party/blink/renderer/core/layout/grid/grid_node.cc

#ifndef MITTO_LAYOUT_GRID_GRID_NODE_H_
#define MITTO_LAYOUT_GRID_GRID_NODE_H_

#include "base/check.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/grid/grid_data.h"
#include "mitto/layout/grid/grid_line_resolver.h"
#include "mitto/layout/grid/layout_grid.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/min_max_sizes.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

struct GridItemData;
class GridItems;
class GridSizingSubtree;

// Grid specific extensions to `BlockNode`.
class GridNode final : public BlockNode {
 public:
  explicit GridNode(LayoutBox* box) : BlockNode(box) {
    DCHECK(box);
    DCHECK(box->IsLayoutGrid());
  }

  bool HasCachedPlacementData() const {
    return To<LayoutGrid>(box_.Get())->HasCachedPlacementData();
  }

  const GridPlacementData& CachedPlacementData() const {
    return To<LayoutGrid>(box_.Get())->CachedPlacementData();
  }

  const GridLineResolver& CachedLineResolver() const {
    return CachedPlacementData().line_resolver;
  }

  void InvalidateSubgridMinMaxSizesCache() const {
    box_->SetSubgridMinMaxSizesCacheDirty(true);
  }

  bool ShouldInvalidateSubgridMinMaxSizesCacheFor(
      const GridLayoutData& layout_data) const {
    return To<LayoutGrid>(box_.Get())
        ->ShouldInvalidateSubgridMinMaxSizesCacheFor(layout_data);
  }

  // If `opt_oof_children` is provided, aggregate any out of flow children.
  //
  // `parent_is_auto_placed` is true when this grid is itself an auto-placed
  // subgrid inside a grid-lanes ancestor — i.e. the ancestor resolves its own
  // track positions after track sizing, so this subgrid's position in the
  // ancestor's tracks is unknown at sizing time. As such, any items within this
  // subgrid should also be considered auto-placed if true.
  GridItems* ConstructGridItems(
      const GridLineResolver& line_resolver,
      bool* must_invalidate_placement_cache,
      bool parent_is_auto_placed = false,
      HeapValueVector<cppgc::Member<LayoutBox>>* opt_oof_children = nullptr,
      bool* opt_has_nested_subgrid = nullptr) const;

  MinMaxSizesResult ComputeSubgridMinMaxSizes(
      const GridSizingSubtree& sizing_subtree,
      const ConstraintSpace& space) const;

  LayoutUnit ComputeSubgridIntrinsicBlockSize(
      const GridSizingSubtree& sizing_subtree,
      const ConstraintSpace& space) const;

  // Adjusts a subgridded item's span to be relative to the parent grid's
  // coordinate system.
  void AdjustSubgriddedItemSpan(const GridItemData& subgrid_item,
                                GridItemData& subgridded_item) const;

  // Computes the set indices for the `subgrid_item` in both the column and row
  // axes.
  void ComputeSetIndicesForSubgrid(GridItemData& subgrid_item,
                                   GridLayoutData& layout_data) const;

  // Constructs grid items with explicit subgrid parameters.
  GridItems* ConstructGridItems(
      const GridLineResolver& line_resolver,
      const ComputedStyle& root_grid_style,
      const ComputedStyle& parent_grid_style,
      bool must_consider_grid_items_for_column_sizing,
      bool must_consider_grid_items_for_row_sizing,
      bool* must_invalidate_placement_cache,
      bool parent_is_auto_placed = false,
      HeapValueVector<cppgc::Member<LayoutBox>>* opt_oof_children = nullptr,
      bool* opt_has_nested_subgrid = nullptr) const;
};

template <>
struct DowncastTraits<GridNode> {
  static bool AllowFrom(const LayoutInputNode& node) { return node.IsGrid(); }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_GRID_GRID_NODE_H_
