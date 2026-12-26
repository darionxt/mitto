// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The layout of a section of a table: its rows, one under the other.
//
// Blink also breaks a section across fragmentainers, and keeps where its rows
// are, for painting. No box is broken here yet, and nothing is painted.
//
// Upstream: third_party/blink/renderer/core/layout/table/table_section_layout_algorithm.h
// Upstream: third_party/blink/renderer/core/layout/table/table_section_layout_algorithm.cc

#ifndef MITTO_LAYOUT_TABLE_TABLE_SECTION_LAYOUT_ALGORITHM_H_
#define MITTO_LAYOUT_TABLE_TABLE_SECTION_LAYOUT_ALGORITHM_H_

#include "base/notreached.h"
#include "mitto/layout/block_break_token.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/box_fragment_builder.h"
#include "mitto/layout/layout_algorithm.h"
#include "mitto/layout/min_max_sizes.h"

namespace mitto {

class LayoutResult;

class TableSectionLayoutAlgorithm
    : public LayoutAlgorithm<BlockNode, BoxFragmentBuilder, BlockBreakToken> {
 public:
  explicit TableSectionLayoutAlgorithm(const LayoutAlgorithmParams& params);

  const LayoutResult* Layout();

  MinMaxSizesResult ComputeMinMaxSizes(const MinMaxSizesInput&) {
    // Table layout does not compute minmax for table sections.
    NOTREACHED();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_TABLE_TABLE_SECTION_LAYOUT_ALGORITHM_H_
