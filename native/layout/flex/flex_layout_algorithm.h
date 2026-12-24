// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The layout of a flexible box, and of a -webkit-box: the flex base sizes of
// its items, the lines they break into, how they grow and shrink, and where
// justify-content, align-items, align-self and align-content put them.
//
// Blink also breaks a flexible box across fragmentainers, and fills in what
// DevTools shows of its lines. No box is broken here, and DevTools is not
// there, so neither is.
//
// Upstream: third_party/blink/renderer/core/layout/flex/flex_layout_algorithm.h
// Upstream: third_party/blink/renderer/core/layout/flex/flex_layout_algorithm.cc

#ifndef MITTO_LAYOUT_FLEX_FLEX_LAYOUT_ALGORITHM_H_
#define MITTO_LAYOUT_FLEX_FLEX_LAYOUT_ALGORITHM_H_

#include <stdint.h>

#include <optional>

#include "mitto/dom/heap_value_vector.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/block_break_token.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/box_fragment_builder.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/flex/flex_item.h"
#include "mitto/layout/flex/flex_line.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/layout_algorithm.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/min_max_sizes.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/style_alignment_data.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

class ComputedStyle;
class LayoutBox;
class PhysicalBoxFragment;

class FlexLayoutAlgorithm
    : public LayoutAlgorithm<BlockNode, BoxFragmentBuilder, BlockBreakToken> {
 public:
  explicit FlexLayoutAlgorithm(const LayoutAlgorithmParams& params);

  void SetupRelayoutData(const FlexLayoutAlgorithm& previous, RelayoutType);

  MinMaxSizesResult ComputeMinMaxSizes(const MinMaxSizesInput&);
  const LayoutResult* Layout();

 private:
  const LayoutResult* LayoutInternal();

  enum class Phase { kLayout, kRowIntrinsicSize, kColumnWrapIntrinsicSize };

  void PlaceFlexItems(
      Phase phase,
      FlexLineVector* flex_lines,
      HeapValueVector<cppgc::Member<LayoutBox>>* oof_children = nullptr,
      LayoutUnit* total_intrinsic_block_size_out = nullptr);

  bool IsContainerCrossSizeDefinite() const;

  ConstraintSpace BuildSpaceForIntrinsicInlineSize(
      const BlockNode& flex_item,
      ItemPosition alignment) const;
  ConstraintSpace BuildSpaceForFlexBasis(const BlockNode& flex_item) const;
  const ConstraintSpace BuildSpaceForLayout(
      const BlockNode& node,
      ItemPosition alignment,
      bool is_initial_block_size_indefinite,
      std::optional<LayoutUnit> override_inline_size = std::nullopt,
      std::optional<LayoutUnit> main_axis_final_size = std::nullopt,
      std::optional<LayoutUnit> line_cross_size = std::nullopt) const;

  void ConstructAndAppendFlexItems(
      Phase phase,
      HeapValueVector<cppgc::Member<LayoutBox>>* oof_children = nullptr);
  void ApplyReversals(FlexLineVector* flex_lines);
  LayoutResult::EStatus GiveItemsFinalPositionAndSize(
      FlexLineVector* flex_lines);
  LayoutResult::EStatus PropagateFlexItemInfo(const FlexItem&);

  StyleContentAlignmentData ResolvedJustifyContent() const;

  ItemPosition ResolvedAlignSelf(const ComputedStyle& child_style,
                                 bool is_out_of_flow = false) const;

  // This is same method as FlexItem but we need that logic before FlexItem is
  // constructed.
  LayoutUnit MainAxisContentExtent(
      LayoutUnit sum_hypothetical_main_size = kIndefiniteSize) const;

  // Returns the position of the baseline, given a physical fragment.
  LayoutUnit BaselineAscent(const FlexItem&, const PhysicalBoxFragment&) const;
  LayoutUnit SynthesizedBaselineAscent(const FlexItem&, const LayoutUnit) const;

  // If we should apply the automatic minimum size, see:
  // See: https://drafts.csswg.org/css-flexbox/#min-size-auto
  bool ShouldApplyAutoMinSize(const BlockNode&) const;

  void HandleOutOfFlowPositionedItems(
      HeapValueVector<cppgc::Member<LayoutBox>>& oof_children);

  // Set reading flow so they can be accessed by LayoutBox.
  void SetReadingFlowNodes(const FlexLineVector& flex_lines);

  MinMaxSizesResult ComputeMinMaxSizeOfRowContainer(const MinMaxSizesInput&);
  MinMaxSizesResult ComputeMinMaxSizeOfMultilineColumnContainer();

  HeapValueVector<FlexItem> flex_items_;

  // Used when determining the max-content width of a column-wrap flex
  // container.
  LayoutUnit largest_min_content_contribution_;

  const bool is_webkit_box_;
  const bool is_column_;
  const bool is_wrap_reverse_;
  const bool is_reverse_direction_;
  const bool is_multi_line_;
  const bool is_horizontal_flow_;
  const bool is_cross_size_definite_;
  const std::optional<uint32_t> balance_min_line_count_;
  const LogicalSize child_percentage_size_;

  const LayoutUnit gap_between_items_;
  const LayoutUnit gap_between_lines_;

  bool has_column_percent_flex_basis_ = false;
  bool ignore_child_scrollbar_changes_ = false;

  // The block size of the entire flex container.
  LayoutUnit total_block_size_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_FLEX_FLEX_LAYOUT_ALGORITHM_H_
