// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2000 Lars Knoll (knoll@kde.org)
//           (C) 2000 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2006 Graham Dennis (graham.dennis@gmail.com)
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// How a table shares its sizes out: its inline size among its columns, by what
// its cells and columns ask for, and its block size among its sections and
// rows.
//
// Upstream: third_party/blink/renderer/core/layout/table/table_layout_utils.h
// Upstream: third_party/blink/renderer/core/layout/table/table_layout_utils.cc
// Upstream: third_party/blink/renderer/core/style/computed_style.h

#ifndef MITTO_LAYOUT_TABLE_TABLE_LAYOUT_UTILS_H_
#define MITTO_LAYOUT_TABLE_TABLE_LAYOUT_UTILS_H_

#include <stddef.h>

#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/min_max_sizes.h"
#include "mitto/layout/table/table_layout_algorithm_types.h"

namespace mitto {

class ComputedStyle;
class TableBorders;
class TableNode;

// The space between the cells of a table and around them, which collapsed
// borders leave none of.
LogicalSize TableBorderSpacing(const ComputedStyle& table_style);

// Table size distribution algorithms.

size_t ComputeMaximumNonMergeableColumnCount(
    const HeapValueVector<BlockNode>& columns,
    bool is_fixed_layout);

scoped_refptr<TableTypes::Columns> ComputeColumnConstraints(
    const BlockNode& table,
    const TableGroupedChildren& grouped_children,
    const TableBorders& table_borders);

// ColspanCellTabulator keeps track of columns occupied by colspanned cells
// when traversing rows in a section. It is used to compute cell's actual
// column.
// Usage:
//   ColspanCellTabulator colspan_cell_tabulator;
//   for (Row r : section.rows) {
//      colspan_cell_tabulator.StartRow();
//      for (Cell c : row.cells) {
//        colspan_cell_tabulator.FindNextFreeColumn();
//        // colspan_cell_tabulator.CurrentColumn() has a valid value here.
//        colspan_cell_tabulator.ProcessCell();
//      }
//      colspan_cell_tabulator.EndRow();
//   }
class ColspanCellTabulator {
 public:
  ColspanCellTabulator();
  ColspanCellTabulator(const ColspanCellTabulator&) = delete;
  ColspanCellTabulator& operator=(const ColspanCellTabulator&) = delete;
  ~ColspanCellTabulator();

  size_t CurrentColumn() const { return current_column_; }
  void StartRow();
  void FindNextFreeColumn();
  void ProcessCell(const BlockNode& cell);
  void EndRow();

 private:
  struct Cell {
    size_t column_start;
    size_t span;
    size_t remaining_rows;
  };

  size_t current_column_ = 0;
  std::vector<Cell> colspanned_cells_;
};

// Compute maximum number of table columns that can deduced from single cell
// and its colspan.
constexpr size_t ComputeMaxColumn(size_t current_column,
                                  size_t colspan,
                                  bool is_fixed_table_layout) {
  // In fixed mode, every column is preserved.
  if (is_fixed_table_layout) {
    return current_column + colspan;
  }
  return current_column + 1;
}

// |undistributable_space| is size of space not occupied by cells
// (borders, border spacing).
MinMaxSizes ComputeGridInlineMinMax(
    const TableNode& node,
    const TableTypes::Columns& column_constraints,
    LayoutUnit undistributable_space,
    bool is_fixed_layout,
    bool is_layout_pass);

void DistributeColspanCellsToColumns(
    const TableTypes::ColspanCells& colspan_cells,
    LayoutUnit inline_border_spacing,
    bool is_fixed_layout,
    TableTypes::Columns* column_constraints);

std::vector<LayoutUnit> SynchronizeAssignableTableInlineSizeAndColumns(
    LayoutUnit assignable_table_inline_size,
    bool is_fixed_layout,
    const TableTypes::Columns& column_constraints);

void DistributeRowspanCellToRows(const TableTypes::RowspanCell& rowspan_cell,
                                 LayoutUnit border_block_spacing,
                                 TableTypes::Rows* rows);

void DistributeSectionFixedBlockSizeToRows(
    size_t start_row,
    size_t rowspan,
    LayoutUnit section_fixed_block_size,
    LayoutUnit border_block_spacing,
    LayoutUnit percentage_resolution_block_size,
    TableTypes::Rows* rows);

void DistributeTableBlockSizeToSections(LayoutUnit border_block_spacing,
                                        LayoutUnit table_block_size,
                                        TableTypes::Sections* sections,
                                        TableTypes::Rows* rows);

}  // namespace mitto

#endif  // MITTO_LAYOUT_TABLE_TABLE_LAYOUT_UTILS_H_
