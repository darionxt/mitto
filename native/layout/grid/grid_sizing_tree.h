// Copyright 2021 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tree of a grid and its subgrids that track sizing walks, with the items
// and tracks of each.
//
// Upstream: third_party/blink/renderer/core/layout/grid/grid_sizing_tree.h
// Upstream: third_party/blink/renderer/core/layout/grid/grid_sizing_tree.cc

#ifndef MITTO_LAYOUT_GRID_GRID_SIZING_TREE_H_
#define MITTO_LAYOUT_GRID_GRID_SIZING_TREE_H_

#include <stdint.h>

#include <optional>

#include "base/check_op.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/grid/grid_data.h"
#include "mitto/layout/grid/grid_item.h"
#include "mitto/layout/grid/grid_subtree.h"
#include "mitto/layout/grid/grid_track_collection.h"
#include "mitto/layout/layout_box.h"
#include "mitto/style/computed_style_constants.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_map.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

// In subgrid, we allow "subgridded items" to be considered by the sizing
// algorithm of an ancestor grid that may not be its parent grid.
//
// For a given subgridded item, this class encapsulates a pointer to its
// `GridItemData` in the context of its parent grid (i.e., its properties are
// relative to its parent's area and writing mode) and a pointer to the actual
// `GridLayoutData` of the grid that directly contains the subgridded item.
class SubgriddedItemData {
  CPPGC_STACK_ALLOCATED();

 public:
  SubgriddedItemData() = default;

  SubgriddedItemData(const GridItemData& item_data_in_parent,
                     const GridLayoutData* parent_layout_data,
                     WritingMode parent_writing_mode)
      : item_data_in_parent_(&item_data_in_parent),
        parent_layout_data_(parent_layout_data),
        parent_writing_mode_(parent_writing_mode) {}

  explicit operator bool() const { return item_data_in_parent_ != nullptr; }

  const GridItemData* operator->() const {
    DCHECK(item_data_in_parent_);
    return item_data_in_parent_;
  }

  const GridItemData& operator*() const { return *operator->(); }

  bool IsSubgrid() const {
    return item_data_in_parent_ && item_data_in_parent_->IsSubgrid();
  }

  const GridLayoutTrackCollection& Columns(
      std::optional<WritingMode> container_writing_mode = std::nullopt) const {
    DCHECK(parent_layout_data_);

    return (!container_writing_mode ||
            IsParallelWritingMode(*container_writing_mode,
                                  parent_writing_mode_))
               ? parent_layout_data_->Columns()
               : parent_layout_data_->Rows();
  }

  const GridLayoutTrackCollection& Rows(
      std::optional<WritingMode> container_writing_mode = std::nullopt) const {
    DCHECK(parent_layout_data_);

    return (!container_writing_mode ||
            IsParallelWritingMode(*container_writing_mode,
                                  parent_writing_mode_))
               ? parent_layout_data_->Rows()
               : parent_layout_data_->Columns();
  }

  const GridLayoutData* ParentLayoutData() const { return parent_layout_data_; }

 private:
  const GridItemData* item_data_in_parent_{nullptr};
  const GridLayoutData* parent_layout_data_{nullptr};
  WritingMode parent_writing_mode_{WritingMode::kHorizontalTb};
};

inline constexpr SubgriddedItemData kNoSubgriddedItemData;

// This class represents a grid tree (see `grid_subtree.h`) and contains the
// necessary data to perform the track sizing algorithm of its nested subgrids.
class GridSizingTree {
  CPPGC_STACK_ALLOCATED();

 public:
  struct GridTreeNode {
    CPPGC_DISALLOW_NEW();

   public:
    // Without default member initializers, which a struct inside a class
    // cannot use before the end of that class, where HeapValueVector already
    // asks whether it has a default value.
    GridTreeNode()
        : subtree_size(1), writing_mode(WritingMode::kHorizontalTb) {}

    void Trace(cppgc::Visitor* visitor) const {
      visitor->Trace(grid_items);
      visitor->Trace(layout_data);
    }

    cppgc::Member<GridItems> grid_items;
    // TODO(crbug.com/460491953): Make this cppgc::Member<const GridLayoutData>
    cppgc::Member<GridLayoutData> layout_data;
    uint32_t subtree_size;
    WritingMode writing_mode;
  };

  // Out of line, as Chromium's style wants of a class that holds maps.
  GridSizingTree();
  GridSizingTree(GridSizingTree&&);
  GridSizingTree(const GridSizingTree&) = delete;
  GridSizingTree& operator=(GridSizingTree&&);
  GridSizingTree& operator=(const GridSizingTree&) = delete;
  ~GridSizingTree();

  void AddToPreorderTraversal(const BlockNode& grid_node);

  void SetSizingNodeData(const BlockNode& grid_node,
                         GridItems* grid_items,
                         GridLayoutData* layout_data);

  GridItems& GetGridItems(uint32_t index = 0) { return *At(index).grid_items; }

  GridLayoutData& LayoutData(uint32_t index = 0) {
    return *At(index).layout_data;
  }

  // Creates a copy of the current grid geometry for the entire tree in a new
  // `GridLayoutTree` instance, which doesn't hold the grid items.
  const GridLayoutTree* FinalizeTree() const;

  // Same as `FinalizeTree`, but only includes the subtree rooted at
  // `subtree_root`. The returned `GridLayoutTree` is a fresh, standalone tree
  // (the subtree's root is at index 0 in the returned tree).
  const GridLayoutTree* FinalizeSubtreeAt(uint32_t subtree_root) const;

  void ReleaseTrackSizingData() {
    for (auto& tree_node : tree_data_) {
      if (tree_node.layout_data) {
        tree_node.layout_data->ReleaseTrackSizingData();
      }
    }
  }

  SubgriddedItemData LookupSubgriddedItemData(
      const GridItemData& grid_item) const;

  uint32_t LookupSubgridIndex(const BlockNode& grid_node) const;

  uint32_t Size() const { return tree_data_.size(); }

  uint32_t SubtreeSize(uint32_t index) const { return At(index).subtree_size; }

  // Includes baseline alignment in descendant subgrids, not just the root.
  bool HasBaselines() const { return tree_has_baselines_; }

  bool HasSubgridWithIndefiniteStandaloneAxis() const {
    return has_subgrid_with_indefinite_standalone_axis_;
  }

  void SetSubgridHasIndefiniteStandaloneAxis() {
    has_subgrid_with_indefinite_standalone_axis_ = true;
  }

  // True if any grid item in the tree (at any depth) has a contribution that
  // depends on the block-size of its grid area. This is aggregated as items are
  // measured.
  bool HasBlockSizeDependentGridItem() const {
    return has_block_size_dependent_grid_item_;
  }

  void SetHasBlockSizeDependentGridItem() {
    has_block_size_dependent_grid_item_ = true;
  }

  // True if any nested subgrid's baseline was deferred during track sizing
  // because its layout subtree had unresolved geometry.
  bool HasDeferredSubgridBaseline() const {
    return has_deferred_subgrid_baseline_;
  }
  void SetHasDeferredSubgridBaseline() {
    has_deferred_subgrid_baseline_ = true;
  }

 private:
  struct SubgriddedItemIndices {
    uint32_t item_index_in_parent;
    uint32_t parent_grid_index;
  };

  GridTreeNode& At(uint32_t index) {
    DCHECK_LT(index, tree_data_.size());
    return tree_data_[index];
  }

  const GridTreeNode& At(uint32_t index) const {
    DCHECK_LT(index, tree_data_.size());
    return tree_data_[index];
  }

  // Stores a subgrid's index in the grid sizing tree; this is useful when we
  // want to create a `GridSizingSubtree` for an arbitrary subgrid.
  //
  // Blink's maps here are HeapHashMaps. The tree lives on the stack while its
  // grid lays out and the layout tree keeps the boxes, so these maps hold them
  // by plain pointers that no one traces.
  absl::flat_hash_map<const LayoutBox*, uint32_t> subgrid_index_lookup_map_;

  // In order to correctly determine the available space of a subgridded item,
  // which might be measured by a different grid than its parent grid, this map
  // recovers the item's `SubgriddedItemData`, whose layout data should be used
  // to compute its span size within its parent grid's tracks.
  absl::flat_hash_map<const LayoutBox*, SubgriddedItemIndices>
      subgridded_item_data_lookup_map_;

  HeapValueVector<GridTreeNode> tree_data_;
  bool tree_has_baselines_{false};

  // True if any subgrid in the tree has an indefinite standalone-axis track.
  bool has_subgrid_with_indefinite_standalone_axis_{false};

  // True if any grid item in the tree depends on the block-size of its area.
  bool has_block_size_dependent_grid_item_{false};

  // True if a nested subgrid's baseline was deferred during track sizing.
  bool has_deferred_subgrid_baseline_{false};
};

// This class represents a subtree in a `GridSizingTree` and provides seamless
// traversal over the tree and access to the sizing tree's lookup methods.
class GridSizingSubtree : public GridSubtree<GridSizingTree> {
  CPPGC_STACK_ALLOCATED();

 public:
  // Out of line, as Chromium's style wants of a class with a templated base
  // and fields.
  GridSizingSubtree();

  explicit GridSizingSubtree(GridSizingTree* sizing_tree,
                             uint32_t subtree_root = 0);

  GridSizingSubtree(const GridSizingSubtree&);
  GridSizingSubtree& operator=(const GridSizingSubtree&);

  GridSizingSubtree FirstChild() const {
    return GridSizingSubtree(sizing_tree_,
                             GridSubtree::FirstChild(SizingTree()));
  }

  GridSizingSubtree NextSibling() const {
    return GridSizingSubtree(sizing_tree_,
                             GridSubtree::NextSibling(SizingTree()));
  }

  SubgriddedItemData LookupSubgriddedItemData(
      const GridItemData& grid_item) const {
    return SizingTree().LookupSubgriddedItemData(grid_item);
  }

  uint32_t LookupSubgridIndex(const GridItemData& subgrid_data) const {
    DCHECK(subgrid_data.IsSubgrid());
    return SizingTree().LookupSubgridIndex(subgrid_data.node);
  }

  uint32_t LookupSubgridSubtreeIndex(const GridItemData& subgrid_data) const {
    return LookupSubgridIndex(subgrid_data) - subtree_root_;
  }

  GridSizingSubtree SubgridSizingSubtree(
      const GridItemData& subgrid_data) const {
    DCHECK(subgrid_data.IsSubgrid());

    return GridSizingSubtree(
        sizing_tree_,
        /*subtree_root=*/SizingTree().LookupSubgridIndex(subgrid_data.node));
  }

  // This method is only intended to be used to validate that the given grid
  // node is the respective root of the current subtree.
  bool HasValidRootFor(const BlockNode& grid_node) const {
    return sizing_tree_ &&
           sizing_tree_->LookupSubgridIndex(grid_node) == subtree_root_;
  }

  GridItems& GetGridItems() const {
    return SizingTree().GetGridItems(subtree_root_);
  }

  GridLayoutData& LayoutData() const {
    return SizingTree().LayoutData(subtree_root_);
  }

  GridSizingTrackCollection& SizingCollection(
      GridTrackSizingDirection track_direction) const {
    return LayoutData().SizingCollection(track_direction);
  }

  // Finalizes the current subtree into a fresh `GridLayoutTree` that contains
  // only this subtree's nodes (the subtree's root is at index 0). See
  // `GridSizingTree::FinalizeSubtreeAt`.
  const GridLayoutTree* FinalizeTree() const {
    return SizingTree().FinalizeSubtreeAt(subtree_root_);
  }

  void SetSubgridHasIndefiniteStandaloneAxis() const {
    SizingTree().SetSubgridHasIndefiniteStandaloneAxis();
  }

  void SetHasBlockSizeDependentGridItem() const {
    SizingTree().SetHasBlockSizeDependentGridItem();
  }

  void SetHasDeferredSubgridBaseline() const {
    SizingTree().SetHasDeferredSubgridBaseline();
  }

 private:
  GridSizingSubtree(GridSizingTree* sizing_tree, GridSubtree subtree);

  GridSizingTree& SizingTree() const {
    DCHECK(sizing_tree_);
    return *sizing_tree_;
  }

  // Pointer to the sizing tree shared by multiple subtree instances.
  GridSizingTree* sizing_tree_{nullptr};
};

// Blink has a constant `kNoGridSizingSubtree`, which its callers use for no
// subtree; as the constructors of this class are out of line, which a
// constant cannot call, they make an empty `GridSizingSubtree()` instead.

}  // namespace mitto

#endif  // MITTO_LAYOUT_GRID_GRID_SIZING_TREE_H_
