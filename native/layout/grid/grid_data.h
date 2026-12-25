// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What a grid's layout keeps: where its items were placed, its tracks in both
// directions, and the tree of them that a grid and its subgrids share.
//
// Upstream: third_party/blink/renderer/core/layout/grid/grid_data.h

#ifndef MITTO_LAYOUT_GRID_GRID_DATA_H_
#define MITTO_LAYOUT_GRID_GRID_DATA_H_

#include <stdint.h>

#include <utility>
#include <vector>

#include "base/check_op.h"
#include "base/dcheck_is_on.h"
#include "base/memory/values_equivalent.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/grid/grid_area.h"
#include "mitto/layout/grid/grid_line_resolver.h"
#include "mitto/layout/grid/grid_subtree.h"
#include "mitto/layout/grid/grid_track_collection.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

struct GridPlacementData {
 public:
  // Out of line, as Chromium's style wants of a struct that holds a vector.
  GridPlacementData(GridPlacementData&&);
  GridPlacementData& operator=(GridPlacementData&&);

  explicit GridPlacementData(const GridLineResolver& line_resolver);
  ~GridPlacementData();

  bool operator==(const GridPlacementData& other) const {
    return grid_item_positions == other.grid_item_positions &&
           column_start_offset == other.column_start_offset &&
           row_start_offset == other.row_start_offset &&
           line_resolver == other.line_resolver;
  }

  uint32_t AutoRepeatTrackCount(
      GridTrackSizingDirection track_direction) const {
    return line_resolver.AutoRepeatTrackCount(track_direction);
  }

  uint32_t ExplicitGridTrackCount(
      GridTrackSizingDirection track_direction) const {
    return line_resolver.ExplicitGridTrackCount(track_direction);
  }

  bool HasStandaloneAxis(GridTrackSizingDirection track_direction) const {
    return line_resolver.HasStandaloneAxis(track_direction);
  }

  uint32_t StartOffset(GridTrackSizingDirection track_direction) const {
    return (track_direction == kForColumns) ? column_start_offset
                                            : row_start_offset;
  }

  uint32_t SubgridSpanSize(GridTrackSizingDirection track_direction) const {
    return line_resolver.SubgridSpanSize(track_direction);
  }

  GridLineResolver line_resolver;
  std::vector<GridArea> grid_item_positions;
  uint32_t column_start_offset{0};
  uint32_t row_start_offset{0};
};

// This struct contains the column and row data necessary to layout grid items.
// For grid sizing, it will store |GridSizingTrackCollection| pointers, which
// are able to modify the geometry of its sets. However, after sizing is done,
// it should only copy |GridLayoutTrackCollection| immutable data.
class GridLayoutData : public cppgc::GarbageCollected<GridLayoutData> {
 public:
  GridLayoutData();
  GridLayoutData(GridLayoutData&&) = delete;
  GridLayoutData& operator=(GridLayoutData&&) = delete;

  GridLayoutData(const GridLayoutData& other);

  bool operator==(const GridLayoutData& other) const {
    return base::ValuesEquivalent(columns_.Get(), other.columns_.Get()) &&
           base::ValuesEquivalent(rows_.Get(), other.rows_.Get()) &&
           base::ValuesEquivalent(column_baselines_.Get(),
                                  other.column_baselines_.Get()) &&
           base::ValuesEquivalent(row_baselines_.Get(),
                                  other.row_baselines_.Get());
  }

  bool HasSubgriddedAxis(GridTrackSizingDirection track_direction) const {
    return (track_direction == kForColumns)
               ? !(columns_ && columns_->IsForSizing())
               : !(rows_ && rows_->IsForSizing());
  }

  bool HasTrackCollection(GridTrackSizingDirection track_direction) const {
    return (track_direction == kForColumns) ? !!columns_ : !!rows_;
  }

  bool IsSubgridWithStandaloneAxis(
      GridTrackSizingDirection track_direction) const {
    return columns_ && rows_ &&
           ((track_direction == kForColumns)
                ? columns_->IsForSizing() && !rows_->IsForSizing()
                : rows_->IsForSizing() && !columns_->IsForSizing());
  }

  GridLayoutTrackCollection& Columns() const {
    DCHECK(columns_);
    DCHECK_EQ(columns_->Direction(), kForColumns);
    return *columns_;
  }

  GridLayoutTrackCollection& Rows() const {
    DCHECK(rows_);
    DCHECK_EQ(rows_->Direction(), kForRows);
    return *rows_;
  }

  GridSizingTrackCollection& SizingCollection(
      GridTrackSizingDirection track_direction) const {
    DCHECK(!HasSubgriddedAxis(track_direction));

    return To<GridSizingTrackCollection>(
        (track_direction == kForColumns) ? Columns() : Rows());
  }

  // This method is intended for subgrids with both a standalone and a
  // subgridded axis. Returns the only subgridded track collection.
  const GridLayoutTrackCollection* OnlySubgriddedCollection() const {
    DCHECK(columns_);
    DCHECK(rows_);
    DCHECK_NE(columns_->IsForSizing(), rows_->IsForSizing());
    return columns_->IsForSizing() ? rows_.Get() : columns_.Get();
  }

  void SetTrackCollection(GridLayoutTrackCollection* track_collection) {
    DCHECK(track_collection);

    if (track_collection->Direction() == kForColumns) {
      columns_ = track_collection;
    } else {
      rows_ = track_collection;
    }
  }

  void ReleaseTrackSizingData() {
    if (columns_) {
      columns_->ReleaseTrackSizingData();
    }
    if (rows_) {
      rows_->ReleaseTrackSizingData();
    }
#if DCHECK_IS_ON()
    sizing_data_released_ = true;
#endif
  }

  void ValidateSizingData() const {
#if DCHECK_IS_ON()
    DCHECK(!sizing_data_released_);
#endif
  }

  // Returns true if any existing axis has an indefinite set. Handles the case
  // where one axis may not have a track collection (e.g., the stacking axis in
  // grid-lanes).
  bool HasIndefiniteSet() const {
    return (columns_ && Columns().HasIndefiniteSet()) ||
           (rows_ && Rows().HasIndefiniteSet());
  }

  bool HasBaselines(GridTrackSizingDirection track_direction) const {
    return (track_direction == kForColumns) ? !!column_baselines_
                                            : !!row_baselines_;
  }

  LayoutUnit MajorBaseline(GridTrackSizingDirection track_direction,
                           uint32_t set_index) const {
    const auto* baselines = (track_direction == kForColumns)
                                ? column_baselines_.Get()
                                : row_baselines_.Get();
    if (!baselines || set_index >= baselines->major.size()) {
      return LayoutUnit::Min();
    }
    return baselines->major[set_index];
  }

  LayoutUnit MinorBaseline(GridTrackSizingDirection track_direction,
                           uint32_t set_index) const {
    const auto* baselines = (track_direction == kForColumns)
                                ? column_baselines_.Get()
                                : row_baselines_.Get();
    if (!baselines || set_index >= baselines->minor.size()) {
      return LayoutUnit::Min();
    }
    return baselines->minor[set_index];
  }

  void CreateBaselines(GridTrackSizingDirection track_direction) {
    auto& baselines =
        (track_direction == kForColumns) ? column_baselines_ : row_baselines_;
    baselines = bindings::MakeGarbageCollected<GridTrackBaselines>();
  }

  void ResetBaselines(GridTrackSizingDirection track_direction,
                      uint32_t set_count) {
    auto& baselines =
        (track_direction == kForColumns) ? column_baselines_ : row_baselines_;
    if (!baselines) {
      baselines = bindings::MakeGarbageCollected<GridTrackBaselines>();
    }
    baselines->Reset(set_count);
  }

  void SetMajorBaseline(GridTrackSizingDirection track_direction,
                        uint32_t set_index,
                        LayoutUnit candidate_baseline) {
    auto* baselines = (track_direction == kForColumns) ? column_baselines_.Get()
                                                       : row_baselines_.Get();
    DCHECK(baselines && set_index < baselines->major.size());
    if (candidate_baseline > baselines->major[set_index]) {
      baselines->major[set_index] = candidate_baseline;
    }
  }

  void SetMinorBaseline(GridTrackSizingDirection track_direction,
                        uint32_t set_index,
                        LayoutUnit candidate_baseline) {
    auto* baselines = (track_direction == kForColumns) ? column_baselines_.Get()
                                                       : row_baselines_.Get();
    DCHECK(baselines && set_index < baselines->minor.size());
    if (candidate_baseline > baselines->minor[set_index]) {
      baselines->minor[set_index] = candidate_baseline;
    }
  }

  void SetBaselines(GridTrackSizingDirection track_direction,
                    GridTrackBaselines* baselines) {
    if (track_direction == kForColumns) {
      column_baselines_ = baselines;
    } else {
      row_baselines_ = baselines;
    }
  }

  const GridTrackBaselines* GetBaselines(
      GridTrackSizingDirection track_direction) const {
    return (track_direction == kForColumns) ? column_baselines_.Get()
                                            : row_baselines_.Get();
  }

  void Trace(cppgc::Visitor* visitor) const {
    visitor->Trace(columns_);
    visitor->Trace(rows_);
    visitor->Trace(column_baselines_);
    visitor->Trace(row_baselines_);
  }

 private:
  cppgc::Member<GridLayoutTrackCollection> columns_;
  cppgc::Member<GridLayoutTrackCollection> rows_;

  cppgc::Member<GridTrackBaselines> column_baselines_;
  cppgc::Member<GridTrackBaselines> row_baselines_;

#if DCHECK_IS_ON()
  bool sizing_data_released_ = false;
#endif
};

// Subgrid layout relies on the root grid to perform the track sizing algorithm
// for every level of nested subgrids. This class contains the finalized layout
// data of every node in a grid tree (see `grid_subtree.h`), which will be
// passed down to the constraint space of a subgrid to perform layout.
//
// Note that this class allows subtrees to be compared for equality; this is
// important because when we store this tree within a constraint space we want
// to be able to invalidate the cached layout result of a subgrid based on
// whether the provided subtree's track were sized exactly the same.
class GridLayoutTree : public cppgc::GarbageCollected<GridLayoutTree> {
 public:
  struct GridTreeNode : public cppgc::GarbageCollected<GridTreeNode> {
    GridTreeNode(GridLayoutData* layout_data, uint32_t subtree_size);

    void Trace(cppgc::Visitor* visitor) const { visitor->Trace(layout_data); }

    bool has_unresolved_geometry;
    cppgc::Member<GridLayoutData> layout_data;
    uint32_t subtree_size;
  };

  explicit GridLayoutTree(
      HeapValueVector<cppgc::Member<GridTreeNode>>&& tree_data);

  bool AreSubtreesEqual(uint32_t subtree_root,
                        const GridLayoutTree& other,
                        uint32_t other_subtree_root) const {
    const uint32_t subtree_size = SubtreeSize(subtree_root);

    if (subtree_size != other.SubtreeSize(other_subtree_root)) {
      return false;
    }

    for (uint32_t i = 0; i < subtree_size; ++i) {
      if (*other.LayoutData(other_subtree_root + i) !=
          *LayoutData(subtree_root + i)) {
        return false;
      }
    }
    return true;
  }

  bool HasUnresolvedGeometry(uint32_t index) const {
    DCHECK_LT(index, tree_data_.size());
    return tree_data_[index]->has_unresolved_geometry;
  }

  GridLayoutData* LayoutData(uint32_t index) const {
    DCHECK_LT(index, tree_data_.size());
    return tree_data_[index]->layout_data.Get();
  }

  uint32_t Size() const { return tree_data_.size(); }

  uint32_t SubtreeSize(uint32_t index) const {
    DCHECK_LT(index, tree_data_.size());
    return tree_data_[index]->subtree_size;
  }

  void Trace(cppgc::Visitor* visitor) const { visitor->Trace(tree_data_); }

 private:
  HeapValueVector<cppgc::Member<GridTreeNode>> tree_data_;
};

// This class represents a subtree in a `GridLayoutTree` and mostly serves two
// purposes: provide seamless iteration over the tree structure and compare
// input subtrees to invalidate a subgrid's cached layout result.
class GridLayoutSubtree : public cppgc::GarbageCollected<GridLayoutSubtree>,
                          public GridSubtree<GridLayoutTree> {
 public:
  GridLayoutSubtree();

  explicit GridLayoutSubtree(const GridLayoutTree* layout_tree,
                             uint32_t subtree_root = 0);

  GridLayoutSubtree(const GridLayoutTree* layout_tree, GridSubtree subtree);

  GridLayoutSubtree* FirstChild() const {
    return bindings::MakeGarbageCollected<GridLayoutSubtree>(
        layout_tree_, GridSubtree::FirstChild(LayoutTree()));
  }

  GridLayoutSubtree* NextSibling() const {
    return bindings::MakeGarbageCollected<GridLayoutSubtree>(
        layout_tree_, GridSubtree::NextSibling(LayoutTree()));
  }

  // This method is meant to be used for layout invalidation, so we only care
  // about comparing the layout data of both subtrees.
  bool operator==(const GridLayoutSubtree& other) const {
    return (layout_tree_ && other.layout_tree_)
               ? layout_tree_->AreSubtreesEqual(
                     subtree_root_, *other.layout_tree_, other.subtree_root_)
               : !layout_tree_ && !other.layout_tree_;
  }

  bool HasUnresolvedGeometry() const {
    return LayoutTree().HasUnresolvedGeometry(subtree_root_);
  }

  GridLayoutData* LayoutData() const {
    return LayoutTree().LayoutData(subtree_root_);
  }

  void Trace(cppgc::Visitor* visitor) const { visitor->Trace(layout_tree_); }

 private:
  const GridLayoutTree& LayoutTree() const {
    DCHECK(layout_tree_);
    return *layout_tree_;
  }

  // Pointer to the layout tree shared by multiple subtree instances.
  cppgc::Member<const GridLayoutTree> layout_tree_;
};

// Keeps a subtree alive for a constraint space. Blink's space traces it, but
// this one is not on the heap. A subtree holds only track data, so that no
// cycle goes through it.
class GridLayoutSubtreeHolder final : public GridLayoutSubtreeHandle {
 public:
  explicit GridLayoutSubtreeHolder(const GridLayoutSubtree* subtree);

  const GridLayoutSubtree* Subtree() const { return subtree_.Get(); }

 private:
  ~GridLayoutSubtreeHolder() override;

  // GridLayoutSubtreeHandle.
  bool Equals(const GridLayoutSubtreeHandle& other) const override;

  cppgc::Persistent<const GridLayoutSubtree> subtree_;
};

// The subtree of the space, or null if it has none.
const GridLayoutSubtree* GetGridLayoutSubtreeOf(const ConstraintSpace& space);

}  // namespace mitto

#endif  // MITTO_LAYOUT_GRID_GRID_DATA_H_
