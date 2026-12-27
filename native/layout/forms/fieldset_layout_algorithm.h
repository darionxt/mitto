// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The layout of a <fieldset>: its rendered legend over the border at the
// block's start, and below it the anonymous box with everything else.
//
// Upstream: third_party/blink/renderer/core/layout/forms/fieldset_layout_algorithm.h
// Upstream: third_party/blink/renderer/core/layout/forms/fieldset_layout_algorithm.cc

#ifndef MITTO_LAYOUT_FORMS_FIELDSET_LAYOUT_ALGORITHM_H_
#define MITTO_LAYOUT_FORMS_FIELDSET_LAYOUT_ALGORITHM_H_

#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/block_break_token.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/box_fragment_builder.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/fragmentation_utils.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/layout_algorithm.h"
#include "mitto/layout/min_max_sizes.h"
#include "mitto/style/writing_direction_mode.h"

namespace mitto {

class LayoutResult;

class FieldsetLayoutAlgorithm
    : public LayoutAlgorithm<BlockNode, BoxFragmentBuilder, BlockBreakToken> {
 public:
  explicit FieldsetLayoutAlgorithm(const LayoutAlgorithmParams& params);

  const LayoutResult* Layout();

  MinMaxSizesResult ComputeMinMaxSizes(const MinMaxSizesInput&);

 private:
  BreakStatus LayoutChildren();
  void LayoutLegend(const BlockNode& legend);
  BreakStatus LayoutFieldsetContent(const BlockNode& fieldset_content,
                                    const BlockBreakToken* content_break_token,
                                    LogicalSize adjusted_padding_box_size);

  ConstraintSpace CreateConstraintSpaceForLegend(const BlockNode& legend,
                                                 LogicalSize available_size,
                                                 LogicalSize percentage_size);
  ConstraintSpace CreateConstraintSpaceForFieldsetContent(
      const BlockNode& fieldset_content,
      LogicalSize padding_box_size,
      LayoutUnit block_offset);

  // Return the amount of block space available in the current fragmentainer
  // for the node being laid out by this algorithm.
  LayoutUnit FragmentainerSpaceAvailable() const;

  // Consume all remaining fragmentainer space. This happens when we decide to
  // break before a child.
  //
  // https://www.w3.org/TR/css-break-3/#box-splitting
  void ConsumeRemainingFragmentainerSpace();

  const WritingDirectionMode writing_direction_;

  LayoutUnit intrinsic_block_size_;
  const LayoutUnit consumed_block_size_;
  LogicalSize border_box_size_;

  // The legend may eat from the available content box block size. This
  // represents the minimum block size needed by the border box to encompass
  // the legend.
  LayoutUnit minimum_border_box_block_size_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_FORMS_FIELDSET_LAYOUT_ALGORITHM_H_
