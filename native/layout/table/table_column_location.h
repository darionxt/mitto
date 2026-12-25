// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Where a column of a table is along its lines.
//
// Upstream: third_party/blink/renderer/core/layout/table/table_column_location.h

#ifndef MITTO_LAYOUT_TABLE_TABLE_COLUMN_LOCATION_H_
#define MITTO_LAYOUT_TABLE_TABLE_COLUMN_LOCATION_H_

#include "mitto/geometry/layout_unit.h"

namespace mitto {

struct TableColumnLocation {
  bool operator==(const TableColumnLocation&) const = default;

  LayoutUnit offset;
  LayoutUnit size;
  bool is_collapsed = false;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_TABLE_TABLE_COLUMN_LOCATION_H_
