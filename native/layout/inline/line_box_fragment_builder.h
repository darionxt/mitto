// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Builds the fragment of a line.
//
// Upstream: third_party/blink/renderer/core/layout/inline/line_box_fragment_builder.h
// Upstream: third_party/blink/renderer/core/layout/inline/line_box_fragment_builder.cc

#ifndef MITTO_LAYOUT_INLINE_LINE_BOX_FRAGMENT_BUILDER_H_
#define MITTO_LAYOUT_INLINE_LINE_BOX_FRAGMENT_BUILDER_H_

#include <optional>

#include "base/check.h"
#include "mitto/fonts/font_height.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/fragment_builder.h"
#include "mitto/layout/inline/inline_break_token.h"
#include "mitto/layout/inline/inline_node.h"
#include "mitto/layout/inline/physical_line_box_fragment.h"

namespace mitto {

class LogicalLineContainer;
class LogicalLineItems;

class LineBoxFragmentBuilder final : public FragmentBuilder {
  CPPGC_STACK_ALLOCATED();

 public:
  LineBoxFragmentBuilder(InlineNode node,
                         const ComputedStyle* style,
                         const ConstraintSpace& space,
                         WritingDirectionMode writing_direction,
                         const InlineBreakToken* break_token);
  ~LineBoxFragmentBuilder();

  // Clears what a try of the line left, to try it in the next layout
  // opportunity.
  void Reset();

  const InlineBreakToken* PreviousBreakToken() const {
    return To<InlineBreakToken>(previous_break_token_);
  }

  LayoutUnit LineHeight() const {
    return metrics_.LineHeight().ClampNegativeToZero();
  }

  void SetInlineSize(LayoutUnit inline_size) {
    size_.inline_size = inline_size;
  }

  void SetHangInlineSize(LayoutUnit hang_inline_size) {
    hang_inline_size_ = hang_inline_size;
  }

  // Mark this line box is an "empty" line box. See LineBoxType.
  void SetIsEmptyLineBox() {
    line_box_type_ = PhysicalLineBoxFragment::kEmptyLineBox;
  }

  // See PhysicalLineBoxFragment::IsLineForParallelFlow().
  void SetIsLineForParallelFlow() { is_line_for_parallel_flow_ = true; }

  const std::optional<LayoutUnit>& LineBoxBfcBlockOffset() const {
    return line_box_bfc_block_offset_;
  }
  void SetLineBoxBfcBlockOffset(LayoutUnit offset) {
    DCHECK(bfc_block_offset_);
    line_box_bfc_block_offset_ = offset;
  }

  // How much of the end of the line `text-box-trim` trims, which the layout of
  // the block takes off. Blink's LayoutResult carries it and whether the line
  // is one to trim, which Blink keeps in FragmentBuilder for boxes too; the
  // block's side of it is not here yet.
  const std::optional<LayoutUnit>& TrimBlockEndBy() const {
    return trim_block_end_by_;
  }
  void SetTrimBlockEndBy(LayoutUnit trim_block_end_by) {
    trim_block_end_by_ = trim_block_end_by;
  }
  bool IsBlockEndTrimmableLine() const { return is_block_end_trimmable_line_; }
  void SetIsBlockEndTrimmableLine() { is_block_end_trimmable_line_ = true; }

  void SetAnnotationBlockOffsetAdjustment(LayoutUnit adjustment) {
    annotation_block_offset_adjustment_ = adjustment;
  }
  // See LayoutResult::AnnotationOverflow().
  void SetAnnotationOverflow(LayoutUnit overflow) {
    annotation_overflow_ = overflow;
  }
  LayoutUnit AnnotationOverflow() const { return annotation_overflow_; }

  const FontHeight& Metrics() const { return metrics_; }
  void SetMetrics(const FontHeight& metrics) { metrics_ = metrics; }

  void SetBaseDirection(TextDirection direction) {
    base_direction_ = direction;
  }

  // Set the break token for the fragment to build.
  // Is nullptr if we didn't break.
  void SetBreakToken(const InlineBreakToken* break_token) {
    break_token_ = break_token;
  }

  void SetClearanceAfterLine(LayoutUnit clearance) {
    clearance_after_line_ = clearance;
  }

  // Creates the fragment. Can only be called once.
  // Propagate data in |container| to this fragment, such as the floats and
  // the out-of-flow boxes of the line.
  void PropagateChildrenData(LogicalLineContainer& container);

  const LayoutResult* ToLineBoxFragment();

 private:
  void PropagateChildrenDataFromLineItems(LogicalLineItems& children);

  std::optional<LayoutUnit> line_box_bfc_block_offset_;
  std::optional<LayoutUnit> trim_block_end_by_;
  std::optional<LayoutUnit> clearance_after_line_;
  FontHeight metrics_ = FontHeight::Empty();
  LayoutUnit hang_inline_size_;
  LayoutUnit annotation_block_offset_adjustment_;
  LayoutUnit annotation_overflow_;
  PhysicalLineBoxFragment::LineBoxType line_box_type_ =
      PhysicalLineBoxFragment::kNormalLineBox;
  TextDirection base_direction_ = TextDirection::kLtr;
  bool is_block_end_trimmable_line_ = false;
  bool is_line_for_parallel_flow_ = false;

  friend class LayoutResult;
  friend class PhysicalLineBoxFragment;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_LINE_BOX_FRAGMENT_BUILDER_H_
