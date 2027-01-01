// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the fragment of a table keeps for its columns, which have no fragments
// of their own.
//
// Upstream: third_party/blink/renderer/core/layout/table/table_fragment_data.h

#ifndef MITTO_LAYOUT_TABLE_TABLE_FRAGMENT_DATA_H_
#define MITTO_LAYOUT_TABLE_TABLE_FRAGMENT_DATA_H_

#include "mitto/dom/heap_value_vector.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/geometry/logical_rect.h"
#include "mitto/layout/table/layout_table_column.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

// Where a <colgroup> or <col> is along the lines of its table.
struct TableColumnGeometry {
  CPPGC_DISALLOW_NEW();

 public:
  void Trace(cppgc::Visitor* visitor) const { visitor->Trace(column); }

  cppgc::Member<const LayoutTableColumn> column;
  // From the inline-start edge of the sections.
  LayoutUnit inline_offset;
  LayoutUnit inline_size;
};

class TableFragmentData final
    : public cppgc::GarbageCollected<TableFragmentData> {
 public:
  TableFragmentData(const LogicalRect& grid_rect,
                    bool has_collapsed_borders,
                    HeapValueVector<TableColumnGeometry>&& column_geometries);
  TableFragmentData(const TableFragmentData&) = delete;
  TableFragmentData& operator=(const TableFragmentData&) = delete;

  void Trace(cppgc::Visitor* visitor) const;

  // The table without its captions, in its fragment.
  const LogicalRect& GridRect() const { return grid_rect_; }

  // Whether the table has collapsed borders, of which half is in its cells.
  bool HasCollapsedBorders() const { return has_collapsed_borders_; }

  // Null for a column that is beyond the last one of the table.
  const TableColumnGeometry* FindColumn(const LayoutTableColumn& column) const;

 private:
  const LogicalRect grid_rect_;
  const bool has_collapsed_borders_;
  const HeapValueVector<TableColumnGeometry> column_geometries_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_TABLE_TABLE_FRAGMENT_DATA_H_
