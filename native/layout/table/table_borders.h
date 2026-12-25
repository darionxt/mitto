// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The borders of a table and of its cells, where border-collapse makes the
// parts of the table share them. What Blink keeps for painting them, such as
// their colors, is not here.
//
// Upstream: third_party/blink/renderer/core/layout/table/table_borders.h
// Upstream: third_party/blink/renderer/core/layout/table/table_borders.cc

#ifndef MITTO_LAYOUT_TABLE_TABLE_BORDERS_H_
#define MITTO_LAYOUT_TABLE_TABLE_BORDERS_H_

#include <stddef.h>

#include <algorithm>
#include <limits>
#include <vector>

#include "base/check_op.h"
#include "base/dcheck_is_on.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/writing_direction_mode.h"

namespace mitto {

class BlockNode;

// When table has collapsed borders, computing borders for table parts is
// complex, and costly.
// TableBorders precomputes collapsed borders. It exposes the API for
// border access. If borders are not collapsed, the API returns regular
// borders.
//
// TableBorders methods often take rowspan/colspan arguments.
// Rowspan must never be taller than the section.
// Colspan must never be wider than the table.
// To enforce this, TableBorders keeps track of section dimensions,
// and table's last column.
//
// Collapsed borders are stored as edges.
// Edges are stored in a 1D array. The array does not grow if borders are
// not set.
// Each edge represents a cell border.
// Mapping between edges and cells is best understood like this:
// - each cell stores only two edges, left edge, and a top edge.
// - cell's right edge is the left edge of the next cell.
// - cell's bottom edge is the top edge of the cell in the next row.
//
// To store all last row/col edges, an extra imaginary cell is used.
//
// A grid with R rows and C columns has |2 * (R+1) * (C+1)| edges.
// Example; R=1, C=3, 2*(1+1)*(3+1) = 16 edges.
// Edges 7, 9, 11, 13, 14, 15 are unused.
//
//     1    3   5   7
//   ------------------    <= edges for 3 cols X 1 row
//   |0  |2  |4   |6
//   |   |   |    |
//   ------------------
//   | 8 | 10| 12 | 14
//   |   |   |    |
//   |9  |11 |13  |15

class TableBorders : public base::RefCounted<TableBorders> {
 public:
  static scoped_refptr<const TableBorders> ComputeTableBorders(
      const BlockNode& table);

  TableBorders(const BoxStrut& table_border, bool is_collapsed);
  TableBorders(const TableBorders&) = delete;
  TableBorders& operator=(const TableBorders&) = delete;

#if DCHECK_IS_ON()
  bool operator==(const TableBorders& other) const;
#endif

  enum class EdgeSource { kCell, kRow, kSection, kColumn, kTable };

  // Specifies which side of CSS style defines the edge.
  // |kDoNotFill| means edge is empty, but should not be filled.
  enum class EdgeSide { kTop, kRight, kBottom, kLeft, kDoNotFill };

  // Edge is defined by a style, and box side. Box side specifies which
  // style border defines the edge.
  struct Edge {
    scoped_refptr<const ComputedStyle> style;
    EdgeSide edge_side = EdgeSide::kTop;
    // Box order is used to compute edge painting precedence.
    // Lower box order has precedence.
    // The order value is defined as "box visited index" while computing
    // collapsed edges.
    size_t box_order = 0;
  };

  static LayoutUnit BorderWidth(const ComputedStyle* style, EdgeSide edge_side);
  static EBorderStyle BorderStyle(const ComputedStyle* style,
                                  EdgeSide edge_side);

  LayoutUnit BorderWidth(size_t edge_index) const {
    return BorderWidth(edges_[edge_index].style.get(),
                       edges_[edge_index].edge_side);
  }

  EBorderStyle BorderStyle(size_t edge_index) const {
    return BorderStyle(edges_[edge_index].style.get(),
                       edges_[edge_index].edge_side);
  }

  using Edges = std::vector<Edge>;

  struct Section {
    bool operator==(const Section&) const = default;

    size_t start_row;
    size_t row_count;
  };

  // Whether no part of the table has collapsed borders, or they are separate.
  bool IsEmpty() const { return edges_.empty(); }

  bool IsCollapsed() const { return is_collapsed_; }

  const BoxStrut& TableBorder() const { return table_border_; }

  BoxStrut CellBorder(const BlockNode& cell,
                      size_t row,
                      size_t column,
                      size_t section,
                      WritingDirectionMode table_writing_direction) const;

  BoxStrut CellPaddingForMeasure(
      const ComputedStyle& cell_style,
      WritingDirectionMode table_writing_direction) const;

  void UpdateTableBorder(size_t table_row_count, size_t table_column_count);

  // Stands for a section where a cell spans one row, or no cell is meant.
  static constexpr size_t kNoSection = std::numeric_limits<size_t>::max();

  // |section_index| is only used to clamp rowspan. Only needed for
  // cells with rowspan > 1.
  void MergeBorders(size_t start_row,
                    size_t start_column,
                    size_t rowspan,
                    size_t colspan,
                    const ComputedStyle& source_style,
                    EdgeSource source,
                    size_t box_order,
                    WritingDirectionMode table_writing_direction,
                    size_t section_index = kNoSection);

  void AddSection(size_t start_row, size_t row_count) {
    sections_.push_back(Section{start_row, row_count});
  }

  Section GetSection(size_t section_index) const {
    return sections_[section_index];
  }

  void SetLastColumnIndex(size_t last_column_index) {
    last_column_index_ = last_column_index;
  }

 private:
  friend class base::RefCounted<TableBorders>;
  ~TableBorders();

  // Whether the edge is one that takes room.
  bool CanPaint(size_t edge_index) const;

  bool HasEdgeAtIndex(size_t edge_index) const {
    return edge_index < edges_.size() && edges_[edge_index].style;
  }

  size_t ClampColspan(size_t column, size_t colspan) const {
    DCHECK_GE(last_column_index_, column);
    return std::min(colspan, last_column_index_ - column);
  }

  // Clamps rowspan by section size.
  size_t ClampRowspan(size_t section_index,
                      size_t table_row_index,
                      size_t rowspan) const {
    if (rowspan <= 1) {
      return rowspan;
    }
    DCHECK_LT(section_index, sections_.size());
    return std::min(rowspan,
                    sections_[section_index].row_count -
                        (table_row_index - sections_[section_index].start_row));
  }

  BoxStrut GetCellBorders(size_t row,
                          size_t column,
                          size_t rowspan,
                          size_t colspan) const;

  void EnsureCellColumnFits(size_t cell_column);

  void EnsureCellRowFits(size_t cell_row);

  void MergeRowAxisBorder(size_t start_row,
                          size_t start_column,
                          size_t colspan,
                          const ComputedStyle& source_style,
                          size_t box_order,
                          EdgeSide side);

  void MergeColumnAxisBorder(size_t start_row,
                             size_t start_column,
                             size_t rowspan,
                             const ComputedStyle& source_style,
                             size_t box_order,
                             EdgeSide side);

  void MarkInnerBordersAsDoNotFill(size_t start_row,
                                   size_t start_column,
                                   size_t rowspan,
                                   size_t colspan);

  Edges edges_;
  std::vector<Section> sections_;
  size_t edges_per_row_ = 0;
  BoxStrut table_border_;
  // Cells cannot extrude beyond table grid size.
  // Rowspan and colspan sizes must be clamped to enforce this.
  size_t last_column_index_ = std::numeric_limits<size_t>::max();
  const bool is_collapsed_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_TABLE_TABLE_BORDERS_H_
