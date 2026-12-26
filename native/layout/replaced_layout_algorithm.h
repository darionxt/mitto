// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The layout of a replaced element.
//
// Upstream: third_party/blink/renderer/core/layout/replaced_layout_algorithm.h
// Upstream: third_party/blink/renderer/core/layout/replaced_layout_algorithm.cc

#ifndef MITTO_LAYOUT_REPLACED_LAYOUT_ALGORITHM_H_
#define MITTO_LAYOUT_REPLACED_LAYOUT_ALGORITHM_H_

#include "mitto/layout/block_break_token.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/box_fragment_builder.h"
#include "mitto/layout/layout_algorithm.h"
#include "mitto/layout/min_max_sizes.h"

namespace mitto {

class LayoutResult;

// ComputeReplacedSize() has the size before layout, so all that is left is what
// is in the box. An svg lays its content out itself, and the boxes of media
// controls, of a canvas's children and of a replaced image are missing here.
class ReplacedLayoutAlgorithm
    : public LayoutAlgorithm<BlockNode, BoxFragmentBuilder, BlockBreakToken> {
 public:
  explicit ReplacedLayoutAlgorithm(const LayoutAlgorithmParams& params);

  MinMaxSizesResult ComputeMinMaxSizes(const MinMaxSizesInput&);
  const LayoutResult* Layout();
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_REPLACED_LAYOUT_ALGORITHM_H_
