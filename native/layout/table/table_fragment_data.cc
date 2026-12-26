// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/table/table_fragment_data.h"

#include <utility>

#include "base/containers/span.h"

namespace mitto {

TableFragmentData::TableFragmentData(
    const LogicalRect& grid_rect,
    bool has_collapsed_borders,
    HeapValueVector<TableColumnGeometry>&& column_geometries)
    : grid_rect_(grid_rect),
      has_collapsed_borders_(has_collapsed_borders),
      column_geometries_(std::move(column_geometries)) {}

void TableFragmentData::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(column_geometries_);
}

const TableColumnGeometry* TableFragmentData::FindColumn(
    const LayoutTableColumn& column) const {
  const base::span<const TableColumnGeometry> geometries =
      column_geometries_.AsSpan();
  // The index of a column that the table has none for any more is an old one.
  const size_t index = column.ColumnIndex();
  return index < geometries.size() && geometries[index].column == &column
             ? &geometries[index]
             : nullptr;
}

}  // namespace mitto
