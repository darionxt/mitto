// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the layout algorithm of a table keeps in the break token of its box.
//
// Upstream: third_party/blink/renderer/core/layout/table/table_break_token_data.h

#ifndef MITTO_LAYOUT_TABLE_TABLE_BREAK_TOKEN_DATA_H_
#define MITTO_LAYOUT_TABLE_TABLE_BREAK_TOKEN_DATA_H_

#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/break_token_algorithm_data.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/table/table_layout_algorithm_types.h"

namespace mitto {

class TableBreakTokenData final : public BreakTokenAlgorithmData {
 public:
  TableBreakTokenData(
      const TableTypes::Rows& rows,
      const TableTypes::CellBlockConstraints& cell_block_constraints,
      const TableTypes::Sections& sections,
      LayoutUnit total_table_min_block_size,
      LayoutUnit consumed_table_box_block_size,
      bool has_entered_table_box,
      bool is_past_table_box);
  ~TableBreakTokenData();

  // Table layout information that will be the same for all fragments to be
  // generated (but potentially very expensive to calculate).
  const TableTypes::Rows rows;
  const TableTypes::CellBlockConstraints cell_block_constraints;
  const TableTypes::Sections sections;
  const LayoutUnit total_table_min_block_size;

  // Similar to |consumed_block_size|, but it only counts space consumed by the
  // table box itself, i.e. excluding any captions.
  const LayoutUnit consumed_table_box_block_size;

  // True if we have entered the table box, i.e. we're past any top captions.
  const bool has_entered_table_box;

  // True if we're past the table box, i.e. all sections (or, if there are no
  // sections, this will be set once we've added all the space required by
  // specified block-size & co).
  const bool is_past_table_box;
};

template <>
struct DowncastTraits<TableBreakTokenData> {
  static bool AllowFrom(const BreakTokenAlgorithmData& data) {
    return data.Type() == BreakTokenAlgorithmData::kTableData;
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_TABLE_TABLE_BREAK_TOKEN_DATA_H_
