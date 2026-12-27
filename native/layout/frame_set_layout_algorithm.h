// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The layout of a <frameset>: its rows and columns, and a frame or another
// <frameset> in each cell.
//
// Upstream: third_party/blink/renderer/core/layout/frame_set_layout_algorithm.h
// Upstream: third_party/blink/renderer/core/layout/frame_set_layout_algorithm.cc

#ifndef MITTO_LAYOUT_FRAME_SET_LAYOUT_ALGORITHM_H_
#define MITTO_LAYOUT_FRAME_SET_LAYOUT_ALGORITHM_H_

#include <stddef.h>

#include <vector>

#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/block_break_token.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/box_fragment_builder.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/layout_algorithm.h"
#include "mitto/layout/min_max_sizes.h"

namespace mitto {

class LayoutResult;
struct HtmlDimension;

// Blink moves the borders by what the user dragged them, and keeps the sizes of
// the rows and columns to paint and drag the borders. Both are missing here.
class FrameSetLayoutAlgorithm
    : public LayoutAlgorithm<BlockNode, BoxFragmentBuilder, BlockBreakToken> {
 public:
  explicit FrameSetLayoutAlgorithm(const LayoutAlgorithmParams& params);

  const LayoutResult* Layout();
  MinMaxSizesResult ComputeMinMaxSizes(const MinMaxSizesInput&);

 private:
  // The sizes of `count` rows or columns, which `grid` gives, in whole pixels.
  std::vector<LayoutUnit> LayoutAxis(size_t count,
                                     const std::vector<HtmlDimension>& grid,
                                     LayoutUnit available_length) const;
  void LayoutChildren(const std::vector<LayoutUnit>& row_sizes,
                      const std::vector<LayoutUnit>& column_sizes,
                      LayoutUnit border_thickness);
  void LayoutChild(const BlockNode& child,
                   const PhysicalOffset& position,
                   const PhysicalSize& child_size);
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_FRAME_SET_LAYOUT_ALGORITHM_H_
