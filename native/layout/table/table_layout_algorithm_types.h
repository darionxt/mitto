// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the layout of a table keeps of its columns, rows, sections and cells
// while it shares sizes out among them, and the children of a table by kind.
//
// Upstream: third_party/blink/renderer/core/layout/table/table_layout_algorithm_types.h
// Upstream: third_party/blink/renderer/core/layout/table/table_layout_algorithm_types.cc

#ifndef MITTO_LAYOUT_TABLE_TABLE_LAYOUT_ALGORITHM_TYPES_H_
#define MITTO_LAYOUT_TABLE_TABLE_LAYOUT_ALGORITHM_TYPES_H_

#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <optional>
#include <vector>

#include "base/memory/ref_counted.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/min_max_sizes.h"
#include "mitto/style/writing_direction_mode.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class ComputedStyle;

// Define constraint classes for TableLayoutAlgorithm.
class TableTypes {
 public:
  static constexpr LayoutUnit kTableMaxInlineSize =
      LayoutUnit(static_cast<uint64_t>(1000000));

  // Inline constraint for a single cell.
  // Takes into account the cell style, and min/max content-sizes.
  struct CellInlineConstraint {
    LayoutUnit min_inline_size;
    LayoutUnit max_inline_size;
    std::optional<float> percent;       // 100% is stored as 100.0f
    LayoutUnit percent_border_padding;  // Border/padding used for percentage
                                        // size resolution.
    // True if this cell has a specified inline-size.
    bool is_constrained = false;

    void Encompass(const CellInlineConstraint&);
  };

  // Inline constraints for a cell that span multiple columns.
  struct ColspanCell {
    CellInlineConstraint cell_inline_constraint;
    size_t start_column;
    size_t span;
  };

  // Constraint for a column.
  struct Column {
    bool operator==(const Column& other) const = default;

    // These members are initialized from <col> and <colgroup>, then they
    // accumulate data from |CellInlineConstraint|s.
    std::optional<LayoutUnit> min_inline_size;
    std::optional<LayoutUnit> max_inline_size;
    std::optional<float> percent;       // 100% is stored as 100.0f
    LayoutUnit percent_border_padding;  // Border/padding used for percentage
                                        // size resolution.
    // True if any cell for this column is constrained.
    bool is_constrained = false;
    bool is_collapsed = false;
    bool is_table_fixed = false;
    bool is_mergeable = false;

    void Encompass(const std::optional<TableTypes::CellInlineConstraint>&);
    LayoutUnit ResolvePercentInlineSize(
        LayoutUnit percentage_resolution_inline_size) const {
      return std::max(
          min_inline_size.value_or(LayoutUnit()),
          LayoutUnit(*percent * percentage_resolution_inline_size / 100) +
              percent_border_padding);
    }
    bool IsFixed() const {
      return is_constrained && !percent && max_inline_size;
    }
  };

  // Block constraint for a single cell.
  struct CellBlockConstraint {
    LayoutUnit min_block_size;
    BoxStrut borders;
    size_t column_index;
    size_t effective_rowspan;
    bool is_constrained;  // True if this cell has a specified block-size.
    bool has_descendant_that_depends_on_percentage_block_size;
  };

  // RowspanCells span multiple rows.
  struct RowspanCell {
    // Original Legacy sorting criteria from
    // CompareRowspanCellsInHeightDistributionOrder
    bool operator<(const TableTypes::RowspanCell& rhs) const;

    size_t start_row;
    size_t effective_rowspan;
    LayoutUnit min_block_size;
  };

  struct Row {
    LayoutUnit block_size;
    size_t start_cell_index;
    size_t cell_count;
    std::optional<LayoutUnit> baseline;
    std::optional<float> percent;  // 100% is stored as 100.0f
    // |is_constrained| is true if row has specified block-size, or contains
    // constrained cells.
    bool is_constrained;
    bool has_rowspan_start;  // True if row originates a TD with rowspan > 1
    bool is_collapsed;
  };

  struct Section {
    size_t start_row;
    size_t row_count;
    LayoutUnit block_size;
    std::optional<float> percent;
    bool is_constrained;
    bool is_tbody;
    bool needs_redistribution;
  };

  static Column CreateColumn(const ComputedStyle&,
                             std::optional<LayoutUnit> default_inline_size,
                             bool is_table_fixed);

  static CellInlineConstraint CreateCellInlineConstraint(
      const BlockNode&,
      WritingDirectionMode table_writing_direction,
      bool is_fixed_layout,
      const BoxStrut& cell_border,
      const BoxStrut& cell_padding);

  static Section CreateSection(const LayoutInputNode&,
                               size_t start_row,
                               size_t row_count,
                               LayoutUnit block_size,
                               bool treat_as_tbody);

  // Columns are cached by LayoutTable, and need to be RefCounted.
  using Columns = base::RefCountedData<std::vector<Column>>;
  // Inline constraints are optional because we need to distinguish between an
  // empty cell, and a non-existent cell.
  using CellInlineConstraints =
      std::vector<std::optional<CellInlineConstraint>>;
  using ColspanCells = std::vector<ColspanCell>;
  using Caption = MinMaxSizes;
  using CellBlockConstraints = std::vector<CellBlockConstraint>;
  using RowspanCells = std::vector<RowspanCell>;
  using Rows = std::vector<Row>;
  using Sections = std::vector<Section>;
};

class TableGroupedChildrenIterator;

// Table's children grouped by type.
// When iterating through members, make sure to handle out_of_flows correctly.
struct TableGroupedChildren {
  CPPGC_STACK_ALLOCATED();

 public:
  explicit TableGroupedChildren(const BlockNode& table);
  TableGroupedChildren(const TableGroupedChildren&) = delete;
  TableGroupedChildren& operator=(const TableGroupedChildren&) = delete;
  ~TableGroupedChildren();

  HeapValueVector<BlockNode> captions;  // CAPTION
  HeapValueVector<BlockNode> columns;   // COLGROUP, COL

  BlockNode header;  // first THEAD

  // These cannot be modified except in ctor to ensure
  // TableGroupedChildrenIterator works correctly.
  HeapValueVector<BlockNode> bodies;  // TBODY/multiple THEAD/TFOOT

  BlockNode footer;  // first TFOOT

  // Default iterators iterate over tbody-like (THEAD/TBODY/TFOOT) elements.
  TableGroupedChildrenIterator begin() const;
  TableGroupedChildrenIterator end() const;
};

// Iterates table's sections in order:
// thead, tbody, tfoot
class TableGroupedChildrenIterator {
  CPPGC_STACK_ALLOCATED();

  enum CurrentSection { kNone, kHead, kBody, kFoot, kEnd };

 public:
  explicit TableGroupedChildrenIterator(
      const TableGroupedChildren& grouped_children,
      bool is_end = false);

  TableGroupedChildrenIterator& operator++();
  TableGroupedChildrenIterator& operator--();
  BlockNode operator*() const;
  bool operator==(const TableGroupedChildrenIterator& rhs) const;
  // True if section should be treated as tbody
  bool TreatAsTBody() const { return current_section_ == kBody; }

 private:
  void AdvanceForwardToNonEmptySection();
  void AdvanceBackwardToNonEmptySection();
  const TableGroupedChildren& grouped_children_;
  CurrentSection current_section_{kNone};

  // |body_vector_| can be modified only in ctor and
  // |AdvanceToNonEmptySection()|.
  const HeapValueVector<BlockNode>* body_vector_ = nullptr;
  size_t position_ = 0;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_TABLE_TABLE_LAYOUT_ALGORITHM_TYPES_H_
