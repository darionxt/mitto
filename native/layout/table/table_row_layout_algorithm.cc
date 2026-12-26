// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/table/table_row_layout_algorithm.h"

#include <stddef.h>

#include <optional>

#include "base/check_op.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/block_layout_algorithm_utils.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/geometry/logical_offset.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/logical_box_fragment.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/table/table_constraint_space_data.h"
#include "mitto/layout/table/table_layout_utils.h"

namespace mitto {

TableRowLayoutAlgorithm::TableRowLayoutAlgorithm(
    const LayoutAlgorithmParams& params)
    : LayoutAlgorithm(params) {}

const LayoutResult* TableRowLayoutAlgorithm::Layout() {
  const TableConstraintSpaceData& table_data =
      *GetConstraintSpace().TableData();
  const TableConstraintSpaceData::Row& row =
      table_data.rows[GetConstraintSpace().TableRowIndex()];
  DCHECK_EQ(table_data.table_writing_direction.GetWritingMode(),
            GetConstraintSpace().GetWritingMode());

  // Lays the cells out, and adds them to the row if its baseline is known.
  auto place_cells = [&](std::optional<LayoutUnit> row_baseline) {
    RowBaselineTabulator row_baseline_tabulator;
    size_t cell_index = row.start_cell_index;
    for (BlockNode cell = To<BlockNode>(Node().FirstChild()); cell;
         cell = To<BlockNode>(cell.NextSibling())) {
      const TableConstraintSpaceData::Cell& cell_data =
          table_data.cells[cell_index++];
      const bool has_rowspan = cell_data.rowspan_block_size != kIndefiniteSize;

      ConstraintSpaceBuilder space_builder(GetConstraintSpace(),
                                           cell.Style().GetWritingDirection(),
                                           /*is_new_fc=*/true);
      SetupTableCellConstraintSpaceBuilder(
          table_data.table_writing_direction, cell, cell_data.borders,
          table_data.column_locations,
          has_rowspan ? cell_data.rowspan_block_size : row.block_size,
          container_builder_.InlineSize(), row_baseline, cell_data.start_column,
          cell_data.is_initial_block_size_indefinite,
          table_data.is_table_block_size_specified,
          table_data.has_collapsed_borders, LayoutResultCacheSlot::kLayout,
          &space_builder);
      const LayoutResult* const cell_result =
          cell.Layout(space_builder.ToConstraintSpace());
      DCHECK_EQ(cell_result->Status(), LayoutResult::kSuccess);

      if (row_baseline) {
        container_builder_.AddResult(
            *cell_result,
            LogicalOffset(
                table_data.column_locations[cell_data.start_column].offset -
                    table_data.table_border_spacing.inline_size,
                LayoutUnit()));
      }

      row_baseline_tabulator.ProcessCell(
          LogicalBoxFragment(
              table_data.table_writing_direction,
              To<PhysicalBoxFragment>(cell_result->GetPhysicalFragment())),
          ComputeContentAlignmentForTableCell(cell.Style()), has_rowspan,
          cell_data.has_descendant_that_depends_on_percentage_block_size);
    }
    return row_baseline_tabulator;
  };

  // Determine the baseline for the table-row if we haven't been provided a
  // cached one. This can happen if we have a %-block-size descendant which may
  // adjust the position of the baseline.
  std::optional<LayoutUnit> row_baseline = row.baseline;
  if (!row_baseline) {
    row_baseline = place_cells(std::nullopt).ComputeBaseline(row.block_size);
  }
  const RowBaselineTabulator row_baseline_tabulator = place_cells(row_baseline);

  // Since we always visit all cells in a row (cannot break halfway through;
  // each cell establishes a parallel flows that needs to be examined
  // separately), we have seen all children by now.
  container_builder_.SetHasSeenAllChildren();

  container_builder_.SetIntrinsicBlockSize(LayoutUnit());
  container_builder_.SetFragmentsTotalBlockSize(row.block_size);
  if (row.is_collapsed) {
    container_builder_.SetIsHiddenDueToLayout(true);
  }
  container_builder_.SetIsTablePart();

  // NOTE: When we support "align-content: last baseline" for tables there may
  // be two baseline alignment contexts.
  container_builder_.SetBaselines(row_baseline_tabulator.ComputeBaseline(
      container_builder_.FragmentBlockSize()));

  container_builder_.HandleOofsAndSpecialDescendants();
  return container_builder_.ToBoxFragment();
}

}  // namespace mitto
