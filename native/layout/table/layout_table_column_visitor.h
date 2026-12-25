// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Goes through the columns that a table's <col>s and <colgroup>s stand for.
//
// Upstream: third_party/blink/renderer/core/layout/table/layout_table_column_visitor.h

#ifndef MITTO_LAYOUT_TABLE_LAYOUT_TABLE_COLUMN_VISITOR_H_
#define MITTO_LAYOUT_TABLE_LAYOUT_TABLE_COLUMN_VISITOR_H_

#include <stddef.h>

#include <algorithm>

#include "base/check.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/layout/block_node.h"

namespace mitto {

// Rules for computed spans of COLGROUP/COL elements are complicated.
// 1) Spans cannot protrude outside of table boundary.
// 2) Colgroup span is
//    a) sum of children COL spans if it has children.
//    b) span attribute if it has no children.
//
// This function implements a Visitor pattern for LayoutTableColumn
// traversal, and computes correct spans.
//
// class Visitor {
//   void VisitCol(const LayoutInputNode& column,
//                 size_t start_column_index,
//                 size_t span);
//   void EnterColgroup(const LayoutInputNode& colgroup,
//                      size_t start_column_index);
//   void LeaveColgroup(const LayoutInputNode& colgroup,
//                      size_t start_column_index,
//                      size_t span,
//                      bool has_children);
// }
template <typename Visitor>
void VisitLayoutTableColumn(const HeapValueVector<BlockNode>& columns,
                            size_t table_column_count,
                            Visitor* visitor) {
  size_t current_column_index = 0;

  auto visit_col = [&](const BlockNode& col) {
    const size_t span = std::min(col.TableColumnSpan(),
                                 table_column_count - current_column_index);
    visitor->VisitCol(col, current_column_index, span);
    current_column_index += span;
    return span;
  };

  for (const BlockNode& table_column : columns) {
    // Col spans can cause columns to extend beyond table's edge.
    // These columns are ignored.
    if (current_column_index >= table_column_count) {
      break;
    }
    if (table_column.IsTableCol()) {  // COL element.
      visit_col(table_column);
      continue;
    }
    DCHECK(table_column.IsTableColgroup());
    // Visit COLGROUP element.
    visitor->EnterColgroup(table_column, current_column_index);
    BlockNode col_child = To<BlockNode>(table_column.FirstChild());
    const size_t colgroup_start_index = current_column_index;
    size_t colgroup_span = 0;
    const bool has_children = bool(col_child);
    if (col_child) {
      while (col_child) {
        colgroup_span += visit_col(col_child);
        if (current_column_index >= table_column_count) {
          break;
        }
        col_child = To<BlockNode>(col_child.NextSibling());
      }
    } else {
      // If COLGROUP has no children, its span is defined by the COLGROUP.
      colgroup_span = std::min(table_column.TableColumnSpan(),
                               table_column_count - current_column_index);
      current_column_index += colgroup_span;
    }
    visitor->LeaveColgroup(table_column, colgroup_start_index, colgroup_span,
                           has_children);
  }
}

}  // namespace mitto

#endif  // MITTO_LAYOUT_TABLE_LAYOUT_TABLE_COLUMN_VISITOR_H_
