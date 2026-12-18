// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The layout of a block container.
//
// Upstream: third_party/blink/renderer/core/layout/block_layout_algorithm.h
// Upstream: third_party/blink/renderer/core/layout/block_layout_algorithm.cc

#ifndef MITTO_LAYOUT_BLOCK_LAYOUT_ALGORITHM_H_
#define MITTO_LAYOUT_BLOCK_LAYOUT_ALGORITHM_H_

#include "mitto/layout/block_break_token.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/box_fragment_builder.h"
#include "mitto/layout/layout_algorithm.h"
#include "mitto/layout/min_max_sizes.h"

namespace mitto {

class LayoutResult;

// Puts the children below each other. Margins, floats and positioned children
// are not taken into account yet.
class BlockLayoutAlgorithm
    : public LayoutAlgorithm<BlockNode, BoxFragmentBuilder, BlockBreakToken> {
 public:
  explicit BlockLayoutAlgorithm(const LayoutAlgorithmParams& params);
  ~BlockLayoutAlgorithm();

  MinMaxSizesResult ComputeMinMaxSizes(const MinMaxSizesInput& input);
  const LayoutResult* Layout();
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_BLOCK_LAYOUT_ALGORITHM_H_
