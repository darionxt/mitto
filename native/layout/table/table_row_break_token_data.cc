// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/table/table_row_break_token_data.h

#include "mitto/layout/table/table_row_break_token_data.h"

namespace mitto {

TableRowBreakTokenData::TableRowBreakTokenData(
    LayoutUnit previous_consumed_row_block_size)
    : BreakTokenAlgorithmData(kTableRowData),
      previous_consumed_row_block_size(previous_consumed_row_block_size) {}

}  // namespace mitto
