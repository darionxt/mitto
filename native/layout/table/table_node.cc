// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/table/table_node.h"

#include "base/check.h"
#include "base/dcheck_is_on.h"
#include "mitto/layout/geometry/fragment_geometry.h"
#include "mitto/layout/layout_algorithm.h"
#include "mitto/layout/length_utils.h"
#include "mitto/layout/table/layout_table.h"
#include "mitto/layout/table/table_layout_algorithm.h"
#include "mitto/layout/table/table_layout_utils.h"

namespace mitto {

const TableBorders* TableNode::GetTableBorders() const {
  auto* const layout_table = To<LayoutTable>(box_.Get());
  if (const TableBorders* const table_borders =
          layout_table->GetCachedTableBorders()) {
#if DCHECK_IS_ON()
    // A change of the table that left its borders on the box would show here.
    DCHECK(*TableBorders::ComputeTableBorders(*this) == *table_borders);
#endif
    return table_borders;
  }
  layout_table->SetCachedTableBorders(TableBorders::ComputeTableBorders(*this));
  return layout_table->GetCachedTableBorders();
}

const BoxStrut& TableNode::GetTableBordersStrut() const {
  return GetTableBorders()->TableBorder();
}

scoped_refptr<const TableTypes::Columns> TableNode::GetColumnConstraints(
    const TableGroupedChildren& grouped_children) const {
  auto* const layout_table = To<LayoutTable>(box_.Get());
  scoped_refptr<const TableTypes::Columns> column_constraints =
      layout_table->GetCachedTableColumnConstraints();
  if (!column_constraints) {
    column_constraints =
        ComputeColumnConstraints(*this, grouped_children, *GetTableBorders());
    layout_table->SetCachedTableColumnConstraints(column_constraints);
  }
  return column_constraints;
}

LayoutUnit TableNode::ComputeTableInlineSize(
    const ConstraintSpace& space,
    const BoxStrut& border_padding) const {
  return TableLayoutAlgorithm::ComputeTableInlineSize(*this, space,
                                                      border_padding);
}

LayoutUnit TableNode::ComputeCaptionBlockSize(
    const ConstraintSpace& space) const {
  const FragmentGeometry geometry =
      CalculateInitialFragmentGeometry(space, *this, /*break_token=*/nullptr);
  TableLayoutAlgorithm algorithm(LayoutAlgorithmParams(*this, geometry, space));
  return algorithm.ComputeCaptionBlockSize();
}

bool TableNode::AllowColumnPercentages(bool is_layout_pass) const {
  if (Style().LogicalWidth().HasMaxContent()) {
    return false;
  }
  if (is_layout_pass) {
    return true;
  }
  // TODO(layout-dev): This function breaks the rule of "no tree-walks".
  // However for this specific case it adds a lot of overhead for little gain.
  // In the future, we could have a bit on a LayoutObject which indicates if we
  // should allow column percentages, and maintain this when adding/removing
  // from the tree.
  const LayoutBox* block = box_->ContainingBlock();
  while (!block->IsLayoutView()) {
    if (block->IsTableCell() || block->IsFlexibleBox() ||
        block->IsLayoutGrid()) {
      return false;
    }

    block = block->ContainingBlock();
  }
  return true;
}

}  // namespace mitto
