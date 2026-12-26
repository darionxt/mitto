// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/table/table_break_token_data.h

#include "mitto/layout/table/table_break_token_data.h"

namespace mitto {

TableBreakTokenData::TableBreakTokenData(
    const TableTypes::Rows& rows,
    const TableTypes::CellBlockConstraints& cell_block_constraints,
    const TableTypes::Sections& sections,
    LayoutUnit total_table_min_block_size,
    LayoutUnit consumed_table_box_block_size,
    bool has_entered_table_box,
    bool is_past_table_box)
    : BreakTokenAlgorithmData(kTableData),
      rows(rows),
      cell_block_constraints(cell_block_constraints),
      sections(sections),
      total_table_min_block_size(total_table_min_block_size),
      consumed_table_box_block_size(consumed_table_box_block_size),
      has_entered_table_box(has_entered_table_box),
      is_past_table_box(is_past_table_box) {}

TableBreakTokenData::~TableBreakTokenData() = default;

}  // namespace mitto
