// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/grid/grid_data.h"

#include <stdint.h>

#include <utility>

#include "base/check.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/grid/grid_line_resolver.h"
#include "mitto/layout/grid/grid_subtree.h"
#include "mitto/layout/grid/grid_track_collection.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

GridPlacementData::GridPlacementData(GridPlacementData&&) = default;

GridPlacementData& GridPlacementData::operator=(GridPlacementData&&) = default;

GridPlacementData::GridPlacementData(const GridLineResolver& line_resolver)
    : line_resolver(line_resolver) {}

GridPlacementData::~GridPlacementData() = default;

GridLayoutData::GridLayoutData() = default;

GridLayoutData::GridLayoutData(const GridLayoutData& other) {
  // Track collections are pure geometry; always shallow-copy.
  columns_ = other.columns_;
  rows_ = other.rows_;
  // Deep-copy baselines since they may be mutated per-subgrid.
  if (other.column_baselines_) {
    column_baselines_ = bindings::MakeGarbageCollected<GridTrackBaselines>(
        *other.column_baselines_);
  }
  if (other.row_baselines_) {
    row_baselines_ = bindings::MakeGarbageCollected<GridTrackBaselines>(
        *other.row_baselines_);
  }
}

GridLayoutTree::GridTreeNode::GridTreeNode(GridLayoutData* layout_data,
                                           uint32_t subtree_size)
    : has_unresolved_geometry(layout_data->HasIndefiniteSet()),
      layout_data(layout_data),
      subtree_size(subtree_size) {}

GridLayoutTree::GridLayoutTree(
    HeapValueVector<cppgc::Member<GridTreeNode>>&& tree_data)
    : tree_data_(std::move(tree_data)) {}

GridLayoutSubtree::GridLayoutSubtree() = default;

GridLayoutSubtree::GridLayoutSubtree(const GridLayoutTree* layout_tree,
                                     uint32_t subtree_root)
    : layout_tree_(layout_tree) {
  SetSubtreeRoot(LayoutTree(), subtree_root);
}

GridLayoutSubtree::GridLayoutSubtree(const GridLayoutTree* layout_tree,
                                     GridSubtree subtree)
    : GridSubtree(std::move(subtree)), layout_tree_(layout_tree) {}

GridLayoutSubtreeHolder::GridLayoutSubtreeHolder(
    const GridLayoutSubtree* subtree)
    : subtree_(subtree) {
  DCHECK(subtree);
}

GridLayoutSubtreeHolder::~GridLayoutSubtreeHolder() = default;

bool GridLayoutSubtreeHolder::Equals(
    const GridLayoutSubtreeHandle& other) const {
  return *subtree_ ==
         *static_cast<const GridLayoutSubtreeHolder&>(other).subtree_;
}

const GridLayoutSubtree* GetGridLayoutSubtreeOf(const ConstraintSpace& space) {
  const GridLayoutSubtreeHandle* const handle = space.GetGridLayoutSubtree();
  return handle ? static_cast<const GridLayoutSubtreeHolder*>(handle)->Subtree()
                : nullptr;
}

}  // namespace mitto
