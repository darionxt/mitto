// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A layout that makes a new fragment of a box from its last one, where nothing
// in its flow can have moved.
//
// Upstream: third_party/blink/renderer/core/layout/simplified_layout_algorithm.h
// Upstream: third_party/blink/renderer/core/layout/simplified_layout_algorithm.cc

#ifndef MITTO_LAYOUT_SIMPLIFIED_LAYOUT_ALGORITHM_H_
#define MITTO_LAYOUT_SIMPLIFIED_LAYOUT_ALGORITHM_H_

#include "base/notreached.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/block_break_token.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/box_fragment_builder.h"
#include "mitto/layout/layout_algorithm.h"
#include "mitto/layout/min_max_sizes.h"
#include "mitto/style/writing_direction_mode.h"

namespace mitto {

class LayoutResult;
class PhysicalFragment;
struct PhysicalFragmentLink;

// The "simplified" layout algorithm will run in the following circumstances:
//  - An OOF-positioned descendant of this node (this node is its containing
//    block) has its constraints changed.
//  - A child requires "simplified" layout, i.e. an indirect-descendant
//    OOF-positioned child has its constraints changed.
//  - The block-size of the fragment has changed, and we know that it won't
//    affect any inflow children (no %-block-size descendants).
//
// This algorithm effectively performs a (convoluted) "copy" of the previous
// layout result. It will:
//  1. Copy data from the previous |LayoutResult| into the
//     |BoxFragmentBuilder|, (e.g. flags, end margin strut, etc).
//  2. Iterate through all the children and:
//    a. If OOF-positioned determine the static-position and add it as an
//       OOF-positioned candidate.
//    b. Otherwise perform layout on the inflow child (which may trigger
//       "simplified" layout on its children).
//  3. Lay out the OOF-positioned boxes.
class SimplifiedLayoutAlgorithm
    : public LayoutAlgorithm<BlockNode, BoxFragmentBuilder, BlockBreakToken> {
 public:
  SimplifiedLayoutAlgorithm(const LayoutAlgorithmParams&, const LayoutResult&);

  // Attempt to perform simplified layout on all children and return a new
  // result. If nullptr is returned, it means that simplified layout isn't
  // possible.
  const LayoutResult* Layout();

  MinMaxSizesResult ComputeMinMaxSizes(const MinMaxSizesInput&) {
    NOTREACHED();
  }

 private:
  void AddChildFragment(const PhysicalFragmentLink& old_fragment,
                        const PhysicalFragment& new_fragment,
                        const MarginStrut* margin_strut = nullptr,
                        bool is_self_collapsing = false);

  const LayoutResult& previous_result_;
  const WritingDirectionMode writing_direction_;
  // The position of the children in the previous fragment is relative to it.
  const PhysicalSize previous_physical_container_size_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SIMPLIFIED_LAYOUT_ALGORITHM_H_
