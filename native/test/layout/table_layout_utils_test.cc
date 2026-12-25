// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// How a table shares its sizes out among its columns, sections and rows.
//
// Upstream: third_party/blink/renderer/core/layout/table/table_layout_utils_test.cc

#include "mitto/layout/table/table_layout_utils.h"

#include <stddef.h>

#include <array>
#include <optional>
#include <vector>

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/min_max_sizes.h"
#include "mitto/layout/table/table_layout_algorithm_types.h"
#include "mitto/layout/table/table_node.h"
#include "mitto/test/layout/box_tree_for_test.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

TableTypes::Column MakeColumn(int min_width,
                              int max_width,
                              std::optional<float> percent = std::nullopt,
                              bool is_constrained = false) {
  return {.min_inline_size = LayoutUnit(min_width),
          .max_inline_size = LayoutUnit(max_width),
          .percent = percent,
          .is_constrained = is_constrained};
}

TableTypes::Row MakeRow(int block_size,
                        bool is_constrained = false,
                        std::optional<float> percent = std::nullopt) {
  return {.block_size = LayoutUnit(block_size),
          .start_cell_index = 0,
          .cell_count = 0,
          .baseline = std::nullopt,
          .percent = percent,
          .is_constrained = is_constrained,
          .has_rowspan_start = false,
          .is_collapsed = false};
}

// A section of one row, which goes to the end of `rows`.
TableTypes::Section MakeSection(TableTypes::Rows* rows,
                                int block_size,
                                std::optional<float> percent = std::nullopt) {
  const size_t start_row = rows->size();
  rows->push_back(MakeRow(10));
  return {.start_row = start_row,
          .row_count = 1,
          .block_size = LayoutUnit(block_size),
          .percent = percent,
          .is_constrained = percent || block_size != 0,
          .is_tbody = true,
          .needs_redistribution = false};
}

}  // namespace

TEST(TableLayoutUtilsTest, DistributeColspanAutoPercent) {
  TableTypes::ColspanCell colspan_cell{
      .cell_inline_constraint = {}, .start_column = 0, .span = 3};

  scoped_refptr<TableTypes::Columns> column_constraints =
      base::MakeRefCounted<TableTypes::Columns>();

  colspan_cell.cell_inline_constraint.percent = 60.0f;
  TableTypes::ColspanCells colspan_cells;
  colspan_cells.push_back(colspan_cell);

  // Distribute over non-percent columns proportional to max size.
  // Columns: 10px, 20px, 30%
  // Distribute 60%: 10% 20% 30%
  column_constraints->data.clear();
  column_constraints->data.push_back(MakeColumn(0, 10));
  column_constraints->data.push_back(MakeColumn(0, 20));
  column_constraints->data.push_back(MakeColumn(0, 10, 30));
  DistributeColspanCellsToColumns(colspan_cells, LayoutUnit(),
                                  /*is_fixed_layout=*/false,
                                  column_constraints.get());
  EXPECT_EQ(column_constraints->data[0].percent, 10.0f);
  EXPECT_EQ(column_constraints->data[1].percent, 20.0f);

  // Distribute evenly over empty columns.
  // Columns: 0px 0px 10%
  // Distribute 60%: 25% 25% 10%
  column_constraints->data.clear();
  column_constraints->data.push_back(MakeColumn(0, 0));
  column_constraints->data.push_back(MakeColumn(0, 0));
  column_constraints->data.push_back(MakeColumn(0, 10, 10));
  DistributeColspanCellsToColumns(colspan_cells, LayoutUnit(),
                                  /*is_fixed_layout=*/false,
                                  column_constraints.get());
  EXPECT_EQ(column_constraints->data[0].percent, 25.0f);
  EXPECT_EQ(column_constraints->data[1].percent, 25.0f);
}

TEST(TableLayoutUtilsTest, DistributeColspanAutoSizeUnconstrained) {
  TableTypes::ColspanCell colspan_cell{
      .cell_inline_constraint = {}, .start_column = 0, .span = 3};

  scoped_refptr<TableTypes::Columns> column_constraints =
      base::MakeRefCounted<TableTypes::Columns>();

  // Columns distributing over auto columns.
  colspan_cell.cell_inline_constraint.min_inline_size = LayoutUnit(100);
  colspan_cell.cell_inline_constraint.max_inline_size = LayoutUnit(100);
  TableTypes::ColspanCells colspan_cells;
  colspan_cells.push_back(colspan_cell);
  // Distribute over non-percent columns proportional to max size.
  // Columns min/max: 0/10, 0/10, 0/20
  // Distribute 25, 25, 50
  column_constraints->data.clear();
  column_constraints->data.push_back(MakeColumn(0, 10));
  column_constraints->data.push_back(MakeColumn(0, 10));
  column_constraints->data.push_back(MakeColumn(0, 20));
  DistributeColspanCellsToColumns(colspan_cells, LayoutUnit(),
                                  /*is_fixed_layout=*/false,
                                  column_constraints.get());
  EXPECT_EQ(column_constraints->data[0].min_inline_size, LayoutUnit(25));
  EXPECT_EQ(column_constraints->data[1].min_inline_size, LayoutUnit(25));
  EXPECT_EQ(column_constraints->data[2].min_inline_size, LayoutUnit(50));
}

TEST(TableLayoutUtilsTest, DistributeColspanAutoSizeConstrained) {
  TableTypes::ColspanCell colspan_cell{
      .cell_inline_constraint = {}, .start_column = 0, .span = 3};

  scoped_refptr<TableTypes::Columns> column_constraints =
      base::MakeRefCounted<TableTypes::Columns>();

  // Columns distributing over auto columns.
  colspan_cell.cell_inline_constraint.min_inline_size = LayoutUnit(100);
  colspan_cell.cell_inline_constraint.max_inline_size = LayoutUnit(100);
  TableTypes::ColspanCells colspan_cells;
  colspan_cells.push_back(colspan_cell);
  // Distribute over fixed columns proportional to:
  // Columns min/max: 0/10, 0/10, 0/20
  // Distribute 25, 25, 50
  column_constraints->data.clear();
  column_constraints->data.push_back(
      MakeColumn(0, 10, std::nullopt, /*is_constrained=*/true));
  column_constraints->data.push_back(
      MakeColumn(10, 10, std::nullopt, /*is_constrained=*/true));
  column_constraints->data.push_back(
      MakeColumn(0, 20, std::nullopt, /*is_constrained=*/true));
  DistributeColspanCellsToColumns(colspan_cells, LayoutUnit(),
                                  /*is_fixed_layout=*/false,
                                  column_constraints.get());
  EXPECT_EQ(column_constraints->data[0].min_inline_size, LayoutUnit(25));
  EXPECT_EQ(column_constraints->data[1].min_inline_size, LayoutUnit(25));
  EXPECT_EQ(column_constraints->data[2].min_inline_size, LayoutUnit(50));
}

TEST(TableLayoutUtilsTest, DistributeColspanAutoExactMaxSize) {
  // If column widths sum match table widths exactly, column widths
  // should not be redistributed at all.
  // The error occurs if widths are redistributed, and column widths
  // change due to floating point rounding.
  auto column_widths = std::to_array<LayoutUnit>({
      LayoutUnit(0.1),
      LayoutUnit(22.123456),
      LayoutUnit(33.789012),
      LayoutUnit(2000.345678),
  });
  scoped_refptr<TableTypes::Columns> column_constraints =
      base::MakeRefCounted<TableTypes::Columns>();
  column_constraints->data.clear();
  column_constraints->data.push_back(
      {.min_inline_size = LayoutUnit(0), .max_inline_size = column_widths[0]});
  column_constraints->data.push_back({.min_inline_size = LayoutUnit(3.33333),
                                      .max_inline_size = column_widths[1]});
  column_constraints->data.push_back({.min_inline_size = LayoutUnit(3.33333),
                                      .max_inline_size = column_widths[2]});
  column_constraints->data.push_back(
      {.min_inline_size = LayoutUnit(0), .max_inline_size = column_widths[3]});

  LayoutUnit assignable_table_inline_size =
      column_widths[0] + column_widths[1] + column_widths[2] + column_widths[3];
  const std::vector<LayoutUnit> column_sizes =
      SynchronizeAssignableTableInlineSizeAndColumns(
          assignable_table_inline_size, /*is_fixed_layout=*/false,
          *column_constraints);
  EXPECT_EQ(column_sizes[0], column_widths[0]);
  EXPECT_EQ(column_sizes[1], column_widths[1]);
  EXPECT_EQ(column_sizes[2], column_widths[2]);
  EXPECT_EQ(column_sizes[3], column_widths[3]);
}

TEST(TableLayoutUtilsTest, ComputeGridInlineMinMax) {
  BoxTreeForTest tree;
  LayoutBox* const flexbox = tree.AddBox(&tree.View(), "display: flex");
  const TableNode node(tree.AddBox(flexbox, "display: table"));

  scoped_refptr<TableTypes::Columns> column_constraints =
      base::MakeRefCounted<TableTypes::Columns>();

  LayoutUnit undistributable_space;
  bool is_fixed_layout = false;
  bool is_layout_pass = true;

  // No percentages, just sums up min/max.
  column_constraints->data.push_back(MakeColumn(10, 100));
  column_constraints->data.push_back(MakeColumn(20, 200));
  column_constraints->data.push_back(MakeColumn(30, 300));

  MinMaxSizes minmax =
      ComputeGridInlineMinMax(node, *column_constraints, undistributable_space,
                              is_fixed_layout, is_layout_pass);
  EXPECT_EQ(minmax.min_size, LayoutUnit(60));
  EXPECT_EQ(minmax.max_size, LayoutUnit(600));

  // Percentage: 99px max size/10% cell =>
  // table max size of 100%/10% * 99px
  column_constraints->data.clear();
  column_constraints->data.push_back(MakeColumn(10, 99, 10));
  column_constraints->data.push_back(MakeColumn(10, 10));
  column_constraints->data.push_back(MakeColumn(10, 10));
  minmax =
      ComputeGridInlineMinMax(node, *column_constraints, undistributable_space,
                              is_fixed_layout, is_layout_pass);
  EXPECT_EQ(minmax.min_size, LayoutUnit(30));
  EXPECT_EQ(minmax.max_size, LayoutUnit(990));

  is_layout_pass = false;
  minmax =
      ComputeGridInlineMinMax(node, *column_constraints, undistributable_space,
                              is_fixed_layout, is_layout_pass);
  EXPECT_EQ(minmax.min_size, LayoutUnit(30));
  EXPECT_EQ(minmax.max_size, LayoutUnit(119));

  // Percentage: total percentage of 20%, and non-percent width of 800 =>
  // table max size of 800 + (20% * 800/80%) = 1000
  is_layout_pass = true;
  column_constraints->data.clear();
  column_constraints->data.push_back(MakeColumn(10, 100, 10));
  column_constraints->data.push_back(MakeColumn(10, 10, 10));
  column_constraints->data.push_back(MakeColumn(10, 800));
  minmax =
      ComputeGridInlineMinMax(node, *column_constraints, undistributable_space,
                              is_fixed_layout, is_layout_pass);
  EXPECT_EQ(minmax.min_size, LayoutUnit(30));
  EXPECT_EQ(minmax.max_size, LayoutUnit(1000));
}

TEST(TableLayoutUtilsTest, DistributeRowspanCellToRows) {
  const TableTypes::RowspanCell rowspan_cell = {
      .start_row = 0,
      .effective_rowspan = 3,
      .min_block_size = LayoutUnit(300)};
  TableTypes::Rows rows;

  // Distribute to regular rows, rows grow in proportion to size.
  rows.push_back(MakeRow(10));
  rows.push_back(MakeRow(20));
  rows.push_back(MakeRow(30));
  DistributeRowspanCellToRows(rowspan_cell, LayoutUnit(), &rows);
  EXPECT_EQ(rows[0].block_size, LayoutUnit(50));
  EXPECT_EQ(rows[1].block_size, LayoutUnit(100));
  EXPECT_EQ(rows[2].block_size, LayoutUnit(150));

  // If some rows are empty, non-empty row gets everything
  rows.clear();
  rows.push_back(MakeRow(0));
  rows.push_back(MakeRow(10));
  rows.push_back(MakeRow(0));
  DistributeRowspanCellToRows(rowspan_cell, LayoutUnit(), &rows);
  EXPECT_EQ(rows[0].block_size, LayoutUnit(0));
  EXPECT_EQ(rows[1].block_size, LayoutUnit(300));
  EXPECT_EQ(rows[2].block_size, LayoutUnit(0));

  // If all rows are empty, last row gets everything.
  rows.clear();
  rows.push_back(MakeRow(0));
  rows.push_back(MakeRow(0));
  rows.push_back(MakeRow(0));
  DistributeRowspanCellToRows(rowspan_cell, LayoutUnit(), &rows);
  EXPECT_EQ(rows[0].block_size, LayoutUnit(0));
  EXPECT_EQ(rows[1].block_size, LayoutUnit(0));
  EXPECT_EQ(rows[2].block_size, LayoutUnit(300));
}

TEST(TableLayoutUtilsTest, DistributeSectionFixedBlockSizeToRows) {
  TableTypes::Rows rows;

  // Percentage rows get percentage, rest is distributed evenly.
  rows.push_back(MakeRow(100));
  rows.push_back(MakeRow(100, /*is_constrained=*/true, 50));
  rows.push_back(MakeRow(100));
  DistributeSectionFixedBlockSizeToRows(/*start_row=*/0, /*rowspan=*/3,
                                        LayoutUnit(1000), LayoutUnit(),
                                        LayoutUnit(1000), &rows);
  EXPECT_EQ(rows[0].block_size, LayoutUnit(250));
  EXPECT_EQ(rows[1].block_size, LayoutUnit(500));
  EXPECT_EQ(rows[2].block_size, LayoutUnit(250));
}

TEST(TableLayoutUtilsTest, DistributeTableBlockSizeToSections) {
  TableTypes::Sections sections;
  TableTypes::Rows rows;

  // Empty sections only grow if there are no other growable sections.
  sections.push_back(MakeSection(&rows, 0));
  sections.push_back(MakeSection(&rows, 100));
  DistributeTableBlockSizeToSections(LayoutUnit(), LayoutUnit(500), &sections,
                                     &rows);
  EXPECT_EQ(sections[0].block_size, LayoutUnit(400));

  // Sections with % block size grow to percentage.
  sections.clear();
  rows.clear();
  sections.push_back(MakeSection(&rows, 100, 90));
  sections.push_back(MakeSection(&rows, 100));
  DistributeTableBlockSizeToSections(LayoutUnit(), LayoutUnit(1000), &sections,
                                     &rows);
  EXPECT_EQ(sections[0].block_size, LayoutUnit(900));
  EXPECT_EQ(sections[1].block_size, LayoutUnit(100));

  // When table height is greater than sum of intrinsic heights,
  // intrinsic heights are computed, and then they grow in
  // proportion to intrinsic height.
  sections.clear();
  rows.clear();
  sections.push_back(MakeSection(&rows, 100, 30));
  sections.push_back(MakeSection(&rows, 100));
  // 30% section grows to 300px.
  // Extra 600 px is distributed between 300 and 100 px proportionally.
  DistributeTableBlockSizeToSections(LayoutUnit(), LayoutUnit(1000), &sections,
                                     &rows);
  EXPECT_EQ(sections[0].block_size, LayoutUnit(300));
  EXPECT_EQ(sections[1].block_size, LayoutUnit(700));

  // If there is a constrained section, and an unconstrained section,
  // unconstrained section grows.
  sections.clear();
  rows.clear();
  TableTypes::Section section(MakeSection(&rows, 100));
  section.is_constrained = false;
  sections.push_back(section);
  sections.push_back(MakeSection(&rows, 100));
  DistributeTableBlockSizeToSections(LayoutUnit(), LayoutUnit(1000), &sections,
                                     &rows);
  EXPECT_EQ(sections[0].block_size, LayoutUnit(900));
  EXPECT_EQ(sections[1].block_size, LayoutUnit(100));
}

}  // namespace mitto
