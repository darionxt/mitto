// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/table/table_borders.h"

#include "mitto/layout/block_node.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/length_utils.h"
#include "mitto/layout/table/layout_table_column_visitor.h"
#include "mitto/layout/table/table_layout_algorithm_types.h"
#include "mitto/layout/table/table_layout_utils.h"
#include "mitto/style/writing_mode_utils.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

namespace {

// https://www.w3.org/TR/css-tables-3/#conflict-resolution-for-collapsed-borders
bool IsSourceMoreSpecificThanEdge(EBorderStyle source_style,
                                  LayoutUnit source_width,
                                  const TableBorders::Edge& edge) {
  if (edge.edge_side == TableBorders::EdgeSide::kDoNotFill) {
    return false;
  }

  if (!edge.style || source_style == EBorderStyle::kHidden) {
    return true;
  }

  const EBorderStyle edge_border_style =
      TableBorders::BorderStyle(edge.style.get(), edge.edge_side);
  if (edge_border_style == EBorderStyle::kHidden) {
    return false;
  }

  const LayoutUnit edge_width =
      TableBorders::BorderWidth(edge.style.get(), edge.edge_side);
  if (source_width < edge_width) {
    return false;
  }
  if (source_width > edge_width) {
    return true;
  }
  return source_style > edge_border_style;
}

// Merges the borders of the <col>s, or else those of the <colgroup>s, into the
// table's.
class ColumnBordersMarker {
  CPPGC_STACK_ALLOCATED();

 public:
  enum class Kind { kCol, kColgroup };

  ColumnBordersMarker(Kind kind,
                      size_t table_row_count,
                      size_t box_order,
                      WritingDirectionMode table_writing_direction,
                      TableBorders& borders)
      : kind_(kind),
        table_row_count_(table_row_count),
        box_order_(box_order),
        table_writing_direction_(table_writing_direction),
        borders_(borders) {}

  void VisitCol(const LayoutInputNode& column,
                size_t start_column_index,
                size_t span) {
    if (kind_ != Kind::kCol) {
      return;
    }
    for (size_t i = 0; i < span; ++i) {
      Merge(column, start_column_index + i, 1);
    }
  }
  void EnterColgroup(const LayoutInputNode& colgroup,
                     size_t start_column_index) {}
  void LeaveColgroup(const LayoutInputNode& colgroup,
                     size_t start_column_index,
                     size_t span,
                     bool has_children) {
    if (kind_ == Kind::kColgroup) {
      Merge(colgroup, start_column_index, span);
    }
  }

 private:
  void Merge(const LayoutInputNode& node, size_t start_column, size_t span) {
    borders_.MergeBorders(0, start_column, table_row_count_, span, node.Style(),
                          TableBorders::EdgeSource::kColumn, box_order_,
                          table_writing_direction_);
  }

  const Kind kind_;
  const size_t table_row_count_;
  const size_t box_order_;
  const WritingDirectionMode table_writing_direction_;
  TableBorders& borders_;
};

}  // namespace

// static
scoped_refptr<const TableBorders> TableBorders::ComputeTableBorders(
    const BlockNode& table) {
  const ComputedStyle& table_style = table.Style();
  const bool is_collapsed =
      table_style.BorderCollapse() == EBorderCollapse::kCollapse;
  auto table_borders = base::MakeRefCounted<TableBorders>(
      ComputeNonCollapsedTableBorders(table_style), is_collapsed);

  if (!is_collapsed) {
    return table_borders;
  }

  const TableGroupedChildren grouped_children(table);
  const WritingDirectionMode table_writing_direction =
      table_style.GetWritingDirection();
  const bool is_fixed_layout = table_style.IsFixedTableLayout();

  size_t box_order = 0;
  size_t table_column_count = ComputeMaximumNonMergeableColumnCount(
      grouped_children.columns, is_fixed_layout);
  size_t table_row_index = 0;
  // Mark cell borders.
  bool found_multispan_cells = false;
  for (const BlockNode section : grouped_children) {
    const size_t section_start_row = table_row_index;
    ColspanCellTabulator tabulator;
    for (BlockNode row = To<BlockNode>(section.FirstChild()); row;
         row = To<BlockNode>(row.NextSibling())) {
      tabulator.StartRow();
      for (BlockNode cell = To<BlockNode>(row.FirstChild()); cell;
           cell = To<BlockNode>(cell.NextSibling())) {
        tabulator.FindNextFreeColumn();
        const size_t cell_colspan = cell.TableCellColspan();
        found_multispan_cells |=
            cell.TableCellRowspan() > 1 || cell_colspan > 1;
        // Rowspan has to be limited by section size. Since we do not know
        // section size, we have to rerun cell distribution with limited
        // rowspans.
        table_column_count =
            std::max(table_column_count,
                     ComputeMaxColumn(tabulator.CurrentColumn(), cell_colspan,
                                      is_fixed_layout));
        if (!found_multispan_cells) {
          table_borders->MergeBorders(
              table_row_index, tabulator.CurrentColumn(),
              cell.TableCellRowspan(), cell_colspan, cell.Style(),
              EdgeSource::kCell, ++box_order, table_writing_direction);
        }
        tabulator.ProcessCell(cell);
      }
      tabulator.EndRow();
      ++table_row_index;
    }
    table_borders->AddSection(section_start_row,
                              table_row_index - section_start_row);
  }

  table_borders->SetLastColumnIndex(table_column_count);
  const size_t table_row_count = table_row_index;
  table_row_index = 0;

  // Mark cell borders again with limited rowspan.
  // If any cells have rowspan, need to redistribute cell borders.
  if (found_multispan_cells) {
    size_t section_index = 0;
    for (const BlockNode section : grouped_children) {
      ColspanCellTabulator tabulator;
      for (BlockNode row = To<BlockNode>(section.FirstChild()); row;
           row = To<BlockNode>(row.NextSibling())) {
        tabulator.StartRow();
        for (BlockNode cell = To<BlockNode>(row.FirstChild()); cell;
             cell = To<BlockNode>(cell.NextSibling())) {
          tabulator.FindNextFreeColumn();
          table_borders->MergeBorders(
              table_row_index, tabulator.CurrentColumn(),
              cell.TableCellRowspan(), cell.TableCellColspan(), cell.Style(),
              EdgeSource::kCell, ++box_order, table_writing_direction,
              section_index);
          tabulator.ProcessCell(cell);
        }
        tabulator.EndRow();
        ++table_row_index;
      }
      ++section_index;
    }
  }

  // Mark row borders.
  table_row_index = 0;
  for (const BlockNode section : grouped_children) {
    for (BlockNode row = To<BlockNode>(section.FirstChild()); row;
         row = To<BlockNode>(row.NextSibling())) {
      table_borders->MergeBorders(table_row_index, 0, 1, table_column_count,
                                  row.Style(), EdgeSource::kRow, ++box_order,
                                  table_writing_direction);
      ++table_row_index;
    }
  }

  // Mark section borders.
  // It is tempting to traverse sections at the same time as rows,
  // but it would cause precedence errors.
  size_t section_index = 0;
  for (const BlockNode section : grouped_children) {
    const Section section_info = table_borders->GetSection(section_index);
    table_borders->MergeBorders(section_info.start_row, 0,
                                section_info.row_count, table_column_count,
                                section.Style(), EdgeSource::kSection,
                                ++box_order, table_writing_direction);
    ++section_index;
  }

  // Mark column borders.
  // COL borders have precedence over COLGROUP borders.
  // We have to traverse COL first, then COLGROUP.
  ColumnBordersMarker col_borders_marker(
      ColumnBordersMarker::Kind::kCol, table_row_count, ++box_order,
      table_writing_direction, *table_borders);
  VisitLayoutTableColumn(grouped_children.columns, table_column_count,
                         &col_borders_marker);
  ColumnBordersMarker colgroup_borders_marker(
      ColumnBordersMarker::Kind::kColgroup, table_row_count, ++box_order,
      table_writing_direction, *table_borders);
  VisitLayoutTableColumn(grouped_children.columns, table_column_count,
                         &colgroup_borders_marker);

  // Mark table borders.
  table_borders->MergeBorders(0, 0, table_row_count, table_column_count,
                              table_style, EdgeSource::kTable, ++box_order,
                              table_writing_direction);

  table_borders->UpdateTableBorder(table_row_count, table_column_count);

  return table_borders;
}

TableBorders::TableBorders(const BoxStrut& table_border, bool is_collapsed)
    : table_border_(table_border), is_collapsed_(is_collapsed) {}

TableBorders::~TableBorders() = default;

#if DCHECK_IS_ON()
bool TableBorders::operator==(const TableBorders& other) const {
  if (edges_.size() != other.edges_.size()) {
    return false;
  }
  // Unlike Blink's, this also compares what the styles of the edges give, so
  // that borders kept through a change of a style show.
  for (size_t i = 0; i < edges_.size(); ++i) {
    if (edges_[i].edge_side != other.edges_[i].edge_side ||
        edges_[i].box_order != other.edges_[i].box_order ||
        BorderStyle(i) != other.BorderStyle(i) ||
        BorderWidth(i) != other.BorderWidth(i)) {
      return false;
    }
  }
  return sections_ == other.sections_ &&
         edges_per_row_ == other.edges_per_row_ &&
         table_border_ == other.table_border_ &&
         last_column_index_ == other.last_column_index_ &&
         is_collapsed_ == other.is_collapsed_;
}
#endif

// static
LayoutUnit TableBorders::BorderWidth(const ComputedStyle* style,
                                     EdgeSide edge_side) {
  if (!style) {
    return LayoutUnit();
  }
  switch (edge_side) {
    case EdgeSide::kLeft:
      return LayoutUnit(style->BorderLeftWidth());
    case EdgeSide::kRight:
      return LayoutUnit(style->BorderRightWidth());
    case EdgeSide::kTop:
      return LayoutUnit(style->BorderTopWidth());
    case EdgeSide::kBottom:
      return LayoutUnit(style->BorderBottomWidth());
    case EdgeSide::kDoNotFill:
      return LayoutUnit();
  }
}

// static
EBorderStyle TableBorders::BorderStyle(const ComputedStyle* style,
                                       EdgeSide edge_side) {
  if (!style) {
    return EBorderStyle::kNone;
  }
  EBorderStyle border_style;
  switch (edge_side) {
    case EdgeSide::kLeft:
      border_style = style->BorderLeftStyle();
      break;
    case EdgeSide::kRight:
      border_style = style->BorderRightStyle();
      break;
    case EdgeSide::kTop:
      border_style = style->BorderTopStyle();
      break;
    case EdgeSide::kBottom:
      border_style = style->BorderBottomStyle();
      break;
    case EdgeSide::kDoNotFill:
      border_style = EBorderStyle::kNone;
      break;
  }
  return ComputedStyle::CollapsedBorderStyle(border_style);
}

bool TableBorders::CanPaint(size_t edge_index) const {
  if (!HasEdgeAtIndex(edge_index)) {
    return false;
  }
  const EBorderStyle border_style = BorderStyle(edge_index);
  if (border_style == EBorderStyle::kNone ||
      border_style == EBorderStyle::kHidden) {
    return false;
  }
  return BorderWidth(edge_index) != 0;
}

BoxStrut TableBorders::GetCellBorders(size_t row,
                                      size_t column,
                                      size_t rowspan,
                                      size_t colspan) const {
  BoxStrut border_strut;
  if (edges_per_row_ == 0) {
    return border_strut;
  }
  DCHECK_EQ(edges_.size() % edges_per_row_, 0u);
  if (column * 2 >= edges_per_row_ || row >= edges_.size() / edges_per_row_) {
    return border_strut;
  }

  // Compute inline border widths.
  const size_t first_inline_start_edge = row * edges_per_row_ + column * 2;
  const size_t first_inline_end_edge = first_inline_start_edge + colspan * 2;
  for (size_t i = 0; i < rowspan; ++i) {
    const size_t start_edge_index =
        first_inline_start_edge + i * edges_per_row_;
    border_strut.inline_start =
        std::max(border_strut.inline_start, CanPaint(start_edge_index)
                                                ? BorderWidth(start_edge_index)
                                                : LayoutUnit());
    if (start_edge_index >= edges_.size()) {
      break;
    }
    const size_t end_edge_index = first_inline_end_edge + i * edges_per_row_;
    border_strut.inline_end = std::max(
        border_strut.inline_end,
        CanPaint(end_edge_index) ? BorderWidth(end_edge_index) : LayoutUnit());
  }
  // Compute block border widths.
  const size_t start_edge_column_index = column * 2 + 1;
  for (size_t i = 0; i < colspan; ++i) {
    const size_t current_column_index = start_edge_column_index + i * 2;
    if (current_column_index >= edges_per_row_) {
      break;
    }
    const size_t start_edge_index = row * edges_per_row_ + current_column_index;
    border_strut.block_start =
        std::max(border_strut.block_start, CanPaint(start_edge_index)
                                               ? BorderWidth(start_edge_index)
                                               : LayoutUnit());
    const size_t end_edge_index = start_edge_index + rowspan * edges_per_row_;
    border_strut.block_end = std::max(
        border_strut.block_end,
        CanPaint(end_edge_index) ? BorderWidth(end_edge_index) : LayoutUnit());
  }
  DCHECK(is_collapsed_);
  // If borders are not divisible by 2, two half borders will not add up
  // to original border size (off by 1/64px). This is ok, because
  // pixel snapping will round to physical pixels.
  border_strut.block_start /= 2;
  border_strut.block_end /= 2;
  border_strut.inline_start /= 2;
  border_strut.inline_end /= 2;
  return border_strut;
}

void TableBorders::UpdateTableBorder(size_t table_row_count,
                                     size_t table_column_count) {
  DCHECK(is_collapsed_);
  if (edges_per_row_ == 0) {
    table_border_ = BoxStrut();
    return;
  }
  DCHECK_GE((table_column_count + 1) * 2, edges_per_row_);
  table_border_ = GetCellBorders(0, 0, table_row_count, table_column_count);
}

BoxStrut TableBorders::CellBorder(
    const BlockNode& cell,
    size_t row,
    size_t column,
    size_t section,
    WritingDirectionMode table_writing_direction) const {
  if (is_collapsed_) {
    return GetCellBorders(row, column,
                          ClampRowspan(section, row, cell.TableCellRowspan()),
                          ClampColspan(column, cell.TableCellColspan()));
  }
  return ComputeBorders(
      ConstraintSpaceBuilder(table_writing_direction.GetWritingMode(),
                             table_writing_direction, /*is_new_fc=*/false)
          .ToConstraintSpace(),
      cell);
}

// As we are determining the intrinsic size of the table at this stage,
// %-padding resolves against an indefinite size.
BoxStrut TableBorders::CellPaddingForMeasure(
    const ComputedStyle& cell_style,
    WritingDirectionMode table_writing_direction) const {
  if (!cell_style.MayHavePadding()) {
    return BoxStrut();
  }
  return ComputePadding(
      ConstraintSpaceBuilder(table_writing_direction.GetWritingMode(),
                             table_writing_direction, /*is_new_fc=*/false)
          .ToConstraintSpace(),
      cell_style);
}

void TableBorders::MergeBorders(size_t cell_start_row,
                                size_t cell_start_column,
                                size_t rowspan,
                                size_t colspan,
                                const ComputedStyle& source_style,
                                EdgeSource source,
                                size_t box_order,
                                WritingDirectionMode table_writing_direction,
                                size_t section_index) {
  DCHECK(is_collapsed_);
  // Can be 0 in empty table parts.
  if (rowspan == 0 || colspan == 0) {
    return;
  }

  const size_t clamped_colspan = ClampColspan(cell_start_column, colspan);
  const size_t clamped_rowspan =
      source == EdgeSource::kCell
          ? ClampRowspan(section_index, cell_start_row, rowspan)
          : rowspan;
  const bool mark_inner_borders = source == EdgeSource::kCell &&
                                  (clamped_rowspan > 1 || clamped_colspan > 1);

  if (mark_inner_borders) {
    EnsureCellColumnFits(cell_start_column + clamped_colspan - 1);
    EnsureCellRowFits(cell_start_row + clamped_rowspan - 1);
  } else {
    const PhysicalToLogical<EBorderStyle> border_style(
        table_writing_direction, source_style.BorderTopStyle(),
        source_style.BorderRightStyle(), source_style.BorderBottomStyle(),
        source_style.BorderLeftStyle());
    if (border_style.InlineStart() == EBorderStyle::kNone &&
        border_style.InlineEnd() == EBorderStyle::kNone &&
        border_style.BlockStart() == EBorderStyle::kNone &&
        border_style.BlockEnd() == EBorderStyle::kNone) {
      return;
    }
    // Only need to ensure edges that will be assigned exist.
    if (border_style.InlineEnd() == EBorderStyle::kNone &&
        border_style.BlockStart() == EBorderStyle::kNone &&
        border_style.BlockEnd() == EBorderStyle::kNone) {
      EnsureCellColumnFits(cell_start_column);
    } else {
      EnsureCellColumnFits(cell_start_column + clamped_colspan - 1);
    }
    if (border_style.InlineStart() == EBorderStyle::kNone &&
        border_style.InlineEnd() == EBorderStyle::kNone &&
        border_style.BlockEnd() == EBorderStyle::kNone) {
      EnsureCellRowFits(cell_start_row);
    } else {
      EnsureCellRowFits(cell_start_row + clamped_rowspan - 1);
    }
  }

  const PhysicalToLogical<EdgeSide> edge_side(
      table_writing_direction, EdgeSide::kTop, EdgeSide::kRight,
      EdgeSide::kBottom, EdgeSide::kLeft);
  MergeRowAxisBorder(cell_start_row, cell_start_column, clamped_colspan,
                     source_style, box_order, edge_side.BlockStart());
  MergeRowAxisBorder(cell_start_row + clamped_rowspan, cell_start_column,
                     clamped_colspan, source_style, box_order,
                     edge_side.BlockEnd());
  MergeColumnAxisBorder(cell_start_row, cell_start_column, clamped_rowspan,
                        source_style, box_order, edge_side.InlineStart());
  MergeColumnAxisBorder(cell_start_row, cell_start_column + clamped_colspan,
                        clamped_rowspan, source_style, box_order,
                        edge_side.InlineEnd());
  if (mark_inner_borders) {
    MarkInnerBordersAsDoNotFill(cell_start_row, cell_start_column,
                                clamped_rowspan, clamped_colspan);
  }
}

void TableBorders::MergeRowAxisBorder(size_t start_row,
                                      size_t start_column,
                                      size_t colspan,
                                      const ComputedStyle& source_style,
                                      size_t box_order,
                                      EdgeSide physical_side) {
  const EBorderStyle source_border_style =
      BorderStyle(&source_style, physical_side);
  if (source_border_style == EBorderStyle::kNone) {
    return;
  }
  const LayoutUnit source_border_width =
      BorderWidth(&source_style, physical_side);
  const size_t start_edge = edges_per_row_ * start_row + start_column * 2 + 1;
  const size_t end_edge = start_edge + colspan * 2;
  for (size_t current_edge = start_edge; current_edge < end_edge;
       current_edge += 2) {
    Edge& edge = edges_[current_edge];
    // https://www.w3.org/TR/css-tables-3/#border-specificity
    if (IsSourceMoreSpecificThanEdge(source_border_style, source_border_width,
                                     edge)) {
      edge.style = base::WrapRefCounted(&source_style);
      edge.edge_side = physical_side;
      edge.box_order = box_order;
    }
  }
}

void TableBorders::MergeColumnAxisBorder(size_t start_row,
                                         size_t start_column,
                                         size_t rowspan,
                                         const ComputedStyle& source_style,
                                         size_t box_order,
                                         EdgeSide physical_side) {
  const EBorderStyle source_border_style =
      BorderStyle(&source_style, physical_side);
  if (source_border_style == EBorderStyle::kNone) {
    return;
  }
  const LayoutUnit source_border_width =
      BorderWidth(&source_style, physical_side);
  const size_t start_edge = edges_per_row_ * start_row + start_column * 2;
  const size_t end_edge = start_edge + rowspan * edges_per_row_;
  for (size_t current_edge = start_edge; current_edge < end_edge;
       current_edge += edges_per_row_) {
    Edge& edge = edges_[current_edge];
    // https://www.w3.org/TR/css-tables-3/#border-specificity
    if (IsSourceMoreSpecificThanEdge(source_border_style, source_border_width,
                                     edge)) {
      edge.style = base::WrapRefCounted(&source_style);
      edge.edge_side = physical_side;
      edge.box_order = box_order;
    }
  }
}

// Rowspanned/colspanned cells need to mark inner edges as do-not-fill to
// prevent tables parts from drawing into them.
void TableBorders::MarkInnerBordersAsDoNotFill(size_t start_row,
                                               size_t start_column,
                                               size_t rowspan,
                                               size_t colspan) {
  // Mark block axis edges.
  size_t start_edge = (start_column * 2) + 2;
  size_t end_edge = start_edge + (colspan - 1) * 2;
  for (size_t row = start_row;
       row < start_row + rowspan && start_edge != end_edge; ++row) {
    const size_t row_offset = row * edges_per_row_;
    for (size_t edge = row_offset + start_edge; edge < row_offset + end_edge;
         edge += 2) {
      // DCHECK(!edges_[edge].style) is true in most tables. But,
      // when two cells overlap each other, (really an error)
      // style might already be assigned.
      if (!edges_[edge].style) {
        edges_[edge].edge_side = EdgeSide::kDoNotFill;
      }
    }
  }
  // Mark inline axis edges.
  start_edge = start_column * 2 + 1;
  end_edge = start_edge + colspan * 2;
  for (size_t row = start_row + 1; row < start_row + rowspan; ++row) {
    const size_t row_offset = row * edges_per_row_;
    for (size_t edge = row_offset + start_edge; edge < row_offset + end_edge;
         edge += 2) {
      if (!edges_[edge].style) {
        edges_[edge].edge_side = EdgeSide::kDoNotFill;
      }
    }
  }
}

// Inline edges are edges between columns.
void TableBorders::EnsureCellColumnFits(size_t cell_column) {
  const size_t desired_edges_per_row = (cell_column + 2) * 2;
  if (desired_edges_per_row <= edges_per_row_) {
    return;
  }

  // When number of columns changes, all rows have to be resized.
  // Edges must be copied to new positions. This can be expensive.
  // Most tables do not change number of columns after the 1st row.
  const size_t row_count =
      edges_per_row_ == 0 ? 1 : edges_.size() / edges_per_row_;
  edges_.resize(row_count * desired_edges_per_row);
  for (size_t row_index = row_count - 1; row_index > 0; --row_index) {
    size_t new_edge = desired_edges_per_row - 1;
    bool done = false;
    // while loop is necessary to count down with unsigned.
    do {
      const size_t new_edge_index =
          row_index * desired_edges_per_row + new_edge;
      if (new_edge < edges_per_row_) {
        const size_t old_edge_index = row_index * edges_per_row_ + new_edge;
        DCHECK_LT(old_edge_index, edges_.size());
        edges_[new_edge_index] = edges_[old_edge_index];
      } else {
        edges_[new_edge_index].style = nullptr;
        edges_[new_edge_index].edge_side = EdgeSide::kTop;
      }
      done = new_edge-- == 0;
    } while (!done);
  }
  // Previous loop does not clear out new cells in the first row.
  for (size_t edge_index = edges_per_row_; edge_index < desired_edges_per_row;
       ++edge_index) {
    edges_[edge_index].style = nullptr;
    edges_[edge_index].edge_side = EdgeSide::kTop;
  }
  edges_per_row_ = desired_edges_per_row;
}

// Block edges are edges between rows.
void TableBorders::EnsureCellRowFits(size_t cell_row) {
  DCHECK_NE(edges_per_row_, 0u);
  const size_t current_block_edges = edges_.size() / edges_per_row_;
  const size_t desired_block_edges = cell_row + 2;
  if (desired_block_edges <= current_block_edges) {
    return;
  }
  edges_.resize(desired_block_edges * edges_per_row_);
}

}  // namespace mitto
