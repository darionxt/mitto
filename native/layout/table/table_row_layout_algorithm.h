// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The layout of the row of a table: its cells side by side, at the columns and
// with the block size that the table found for them, aligned at one baseline.
//
// Blink also breaks a row across fragmentainers. No box is broken here yet.
//
// Upstream: third_party/blink/renderer/core/layout/table/table_row_layout_algorithm.h
// Upstream: third_party/blink/renderer/core/layout/table/table_row_layout_algorithm.cc

#ifndef MITTO_LAYOUT_TABLE_TABLE_ROW_LAYOUT_ALGORITHM_H_
#define MITTO_LAYOUT_TABLE_TABLE_ROW_LAYOUT_ALGORITHM_H_

#include "base/notreached.h"
#include "mitto/layout/block_break_token.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/box_fragment_builder.h"
#include "mitto/layout/layout_algorithm.h"
#include "mitto/layout/min_max_sizes.h"

namespace mitto {

class LayoutResult;

class TableRowLayoutAlgorithm
    : public LayoutAlgorithm<BlockNode, BoxFragmentBuilder, BlockBreakToken> {
 public:
  explicit TableRowLayoutAlgorithm(const LayoutAlgorithmParams& params);

  const LayoutResult* Layout();

  MinMaxSizesResult ComputeMinMaxSizes(const MinMaxSizesInput&) {
    // Table layout does not compute minmax for table row.
    NOTREACHED();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_TABLE_TABLE_ROW_LAYOUT_ALGORITHM_H_
