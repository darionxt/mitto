// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the layout algorithm of a table row keeps in the break token of its box.
//
// Upstream: third_party/blink/renderer/core/layout/table/table_row_break_token_data.h

#ifndef MITTO_LAYOUT_TABLE_TABLE_ROW_BREAK_TOKEN_DATA_H_
#define MITTO_LAYOUT_TABLE_TABLE_ROW_BREAK_TOKEN_DATA_H_

#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/break_token_algorithm_data.h"
#include "mitto/layout/casting.h"

namespace mitto {

class TableRowBreakTokenData final : public BreakTokenAlgorithmData {
 public:
  explicit TableRowBreakTokenData(LayoutUnit previous_consumed_row_block_size);

  // Similar to |consumed_block_size| however it will stop increasing once it
  // reaches the total block-size rather than keep expanding based on its
  // content.
  const LayoutUnit previous_consumed_row_block_size;
};

template <>
struct DowncastTraits<TableRowBreakTokenData> {
  static bool AllowFrom(const BreakTokenAlgorithmData& data) {
    return data.Type() == BreakTokenAlgorithmData::kTableRowData;
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_TABLE_TABLE_ROW_BREAK_TOKEN_DATA_H_
