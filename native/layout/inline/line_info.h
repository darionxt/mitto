// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What a line holds once it is broken: the results of its items, its width,
// how its text aligns, and where the next line starts.
//
// Upstream: third_party/blink/renderer/core/layout/inline/line_info.h
// Upstream: third_party/blink/renderer/core/layout/inline/line_info.cc

#ifndef MITTO_LAYOUT_INLINE_LINE_INFO_H_
#define MITTO_LAYOUT_INLINE_LINE_INFO_H_

#include <stdint.h>

#include <algorithm>
#include <optional>

#include "base/check.h"
#include "base/check_op.h"
#include "base/memory/raw_ptr.h"
#include "mitto/css/computed_style_base_constants.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/geometry/bfc_offset.h"
#include "mitto/layout/inline/inline_item_result.h"
#include "mitto/layout/inline/inline_item_text_index.h"
#include "mitto/layout/inline/inline_node_data.h"
#include "mitto/text/text_direction.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class ComputedStyle;
class InlineBreakToken;
class InlineNode;
class LayoutResult;

// Represents a line to build.
//
// This is a transient context object only while building line boxes.
//
// A LineInfo is used during layout by LineBreaker and InlineLayoutAlgorithm.
class LineInfo {
  CPPGC_DISALLOW_NEW();

 public:
  LineInfo();
  LineInfo(const LineInfo&);
  LineInfo& operator=(const LineInfo&);
  ~LineInfo();

  void Trace(cppgc::Visitor* visitor) const;
  void Reset();

  const InlineItemsData& ItemsData() const {
    DCHECK(items_data_);
    return *items_data_;
  }

  // The style to use for the line.
  const ComputedStyle& LineStyle() const {
    DCHECK(line_style_);
    return *line_style_;
  }
  void SetLineStyle(const InlineNode& node,
                    const InlineItemsData& items_data,
                    bool use_first_line_style);
  void OverrideLineStyle(const ComputedStyle& style) { line_style_ = &style; }

  // Returns true if this line is a "first formatted line".
  // https://www.w3.org/TR/CSS22/selector.html#first-formatted-line
  bool IsFirstFormattedLine() const { return is_first_formatted_line_; }
  void SetIsFirstFormattedLine(bool value) { is_first_formatted_line_ = value; }

  bool IsStartOfParagraph() const { return is_start_of_paragraph_; }
  void SetIsStartOfParagraph(bool value) { is_start_of_paragraph_ = value; }

  // Use ::first-line style if true.
  // https://drafts.csswg.org/css-pseudo/#selectordef-first-line
  // This is false for the "first formatted line" if '::first-line' rule is not
  // used in the document.
  // https://www.w3.org/TR/CSS22/selector.html#first-formatted-line
  bool UseFirstLineStyle() const { return use_first_line_style_; }

  // The last line of a block, or the last line before a forced line break.
  bool IsLastLine() const { return is_last_line_; }
  void SetIsLastLine(bool is_last_line) { is_last_line_ = is_last_line; }

  // If the line is marked as empty, it means that there's no content that
  // requires it to be present at all, e.g. when there are only close tags with
  // no margin/border/padding.
  bool IsEmptyLine() const { return is_empty_line_; }
  void SetIsEmptyLine() { is_empty_line_ = true; }

  // Returns true if the line has a forced break.
  bool HasForcedBreak() const { return has_forced_break_; }
  void SetHasForcedBreak() { has_forced_break_ = true; }

  // True if this line has a line box even if it is empty, such as one that
  // is a block's only line and the block can be edited.
  bool HasLineEvenIfEmpty() const { return has_line_even_if_empty_; }
  void SetHasLineEvenIfEmpty() { has_line_even_if_empty_ = true; }

  // True if this line holds a block in an inline.
  bool IsBlockInInline() const { return is_block_in_inline_; }
  void SetIsBlockInInline() { is_block_in_inline_ = true; }

  // True if this LineInfo represents the base of a ruby column, or one of its
  // annotations.
  bool IsRubyBase() const { return is_ruby_base_; }
  void SetIsRubyBase() { is_ruby_base_ = true; }
  bool IsRubyText() const { return is_ruby_text_; }
  void SetIsRubyText() { is_ruby_text_ = true; }

  // InlineItemResults for this line.
  InlineItemResults* MutableResults() { return &results_; }
  const InlineItemResults& Results() const { return results_; }

  const InlineBreakToken* GetBreakToken() const { return break_token_.Get(); }
  void SetBreakToken(const InlineBreakToken* break_token) {
    break_token_ = break_token;
  }
  // True if this line ends a paragraph; i.e., ends a block or has a forced
  // break.
  bool IsEndParagraph() const { return !GetBreakToken() || HasForcedBreak(); }

  // Where to go on in the next fragmentainer with the floats and the blocks in
  // inlines that broke in this line, which the lines after it do not wait for.
  const HeapValueVector<cppgc::Member<const InlineBreakToken>>&
  ParallelFlowBreakTokens() const {
    return parallel_flow_break_tokens_;
  }
  void PropagateParallelFlowBreakToken(const InlineBreakToken* token);
  void RemoveParallelFlowBreakToken(uint32_t item_index);

  // As Blink's Reset(), ours leaves these two as they are.
  std::optional<LayoutUnit> MinimumSpaceShortage() const {
    return minimum_space_shortage_;
  }
  void PropagateMinimumSpaceShortage(LayoutUnit shortage) {
    DCHECK_GT(shortage, LayoutUnit());
    minimum_space_shortage_ = minimum_space_shortage_
                                  ? std::min(*minimum_space_shortage_, shortage)
                                  : shortage;
  }
  LayoutUnit TallestUnbreakableBlockSize() const {
    return tallest_unbreakable_block_size_;
  }
  void PropagateTallestUnbreakableBlockSize(LayoutUnit size) {
    DCHECK_GE(size, LayoutUnit());
    tallest_unbreakable_block_size_ =
        std::max(tallest_unbreakable_block_size_, size);
  }

  // How far the line goes down for the annotations over it that have no room
  // before it, or up into the room that it has for those under the line before.
  // Blink's also counts the initial letter.
  LayoutUnit AnnotationBlockStartAdjustment() const {
    return annotation_block_start_adjustment_;
  }
  void SetAnnotationBlockStartAdjustment(LayoutUnit amount) {
    DCHECK(!IsEmptyLine());
    annotation_block_start_adjustment_ = amount;
  }

  void SetTextIndent(LayoutUnit indent) { text_indent_ = indent; }
  LayoutUnit TextIndent() const { return text_indent_; }

  ETextAlign TextAlign() const { return text_align_; }
  // Update |TextAlign()| and related fields. This depends on |IsLastLine()| and
  // that must be called after |SetIsLastLine()|.
  void UpdateTextAlign();

  BfcOffset GetBfcOffset() const { return bfc_offset_; }
  LayoutUnit AvailableWidth() const { return available_width_; }

  // The width of this line. Includes trailing spaces if they were preserved.
  // Negative width created by negative 'text-indent' is clamped to zero.
  LayoutUnit Width() const { return width_.ClampNegativeToZero(); }
  // Same as |Width()| but returns negative value as is. Preserved trailing
  // spaces may or may not be included, depends on |ShouldHangTrailingSpaces()|.
  LayoutUnit WidthForAlignment() const {
    return width_ - HangWidthForAlignment();
  }
  // Width that hangs over the end of the line; e.g., preserved trailing spaces.
  LayoutUnit HangWidth() const { return hang_width_; }
  // Same as |HangWidth()| but it may be 0 depending on |TextAlign()|.
  LayoutUnit HangWidthForAlignment() const {
    return allow_hang_for_alignment_ ? hang_width_ : LayoutUnit();
  }
  // Compute |Width()| from |Results()|. Used during line breaking, before
  // |Width()| is set. After line breaking, this should match to |Width()|
  // without clamping.
  LayoutUnit ComputeWidth() const;

  bool HasTrailingSpaces() const { return has_trailing_spaces_; }
  void SetHasTrailingSpaces() { has_trailing_spaces_ = true; }

  // True if this line has overflow, excluding preserved trailing spaces.
  bool HasOverflow() const { return has_overflow_; }
  void SetHasOverflow(bool value = true) { has_overflow_ = value; }

  // True if the line has more glyphs than `limit`, those of ruby bases
  // included.
  bool GlyphCountIsGreaterThan(uint32_t limit) const;

  // True if this line is hyphenated.
  bool IsHyphenated() const;

  void SetBfcOffset(const BfcOffset& bfc_offset) { bfc_offset_ = bfc_offset; }
  void SetWidth(LayoutUnit available_width, LayoutUnit width) {
    available_width_ = available_width;
    width_ = width;
  }

  // Start text offset of this line.
  const InlineItemTextIndex& Start() const { return start_; }
  uint32_t StartOffset() const { return start_.text_offset; }
  void SetStart(const InlineItemTextIndex& index) { start_ = index; }
  // Start text offset of this line, excluding out-of-flow objects, open tags,
  // and so on.
  uint32_t InflowStartOffset() const;

  // End offset of this line. This is the same as the start offset of the next
  // line, or the end of block if this is the last line.
  InlineItemTextIndex End() const;
  uint32_t EndTextOffset() const;
  // End text offset of this line, excluding out-of-flow objects such as
  // floating or positioned.
  uint32_t InflowEndOffset() const {
    return InflowEndOffsetInternal(/* skip_forced_break */ false);
  }
  uint32_t InflowEndOffsetWithoutForcedBreak() const {
    return InflowEndOffsetInternal(/* skip_forced_break */ true);
  }
  // End text offset for `text-align: justify`. This excludes preserved
  // trailing spaces. Available only when |TextAlign()| is |kJustify|.
  uint32_t EndOffsetForJustify() const {
    DCHECK_EQ(text_align_, ETextAlign::kJustify);
    return end_offset_for_justify_;
  }

  // End item index of this line.
  uint32_t EndItemIndex() const { return end_item_index_; }
  void SetEndItemIndex(uint32_t index) { end_item_index_ = index; }

  // The base direction of this line for the bidi algorithm.
  TextDirection BaseDirection() const { return base_direction_; }
  void SetBaseDirection(TextDirection direction) {
    base_direction_ = direction;
  }

  // Whether an accurate end position is needed, typically for end, center, and
  // justify alignment.
  bool NeedsAccurateEndPosition() const { return needs_accurate_end_position_; }

  // The block-in-inline layout result.
  const LayoutResult* BlockInInlineLayoutResult() const {
    return block_in_inline_layout_result_.Get();
  }
  void SetBlockInInlineLayoutResult(const LayoutResult* layout_result) {
    block_in_inline_layout_result_ = layout_result;
  }
  bool HasUnsuccessfulBlockInInline() const;

  // |MayHaveTextCombineOrRubyItem()| is a flag for special text handling
  // during "text-align:justify".
  bool MayHaveTextCombineOrRubyItem() const {
    return may_have_text_combine_or_ruby_item_;
  }
  void SetHaveTextCombineOrRubyItem() {
    may_have_text_combine_or_ruby_item_ = true;
  }

  // True if the line might contain ruby overhang. It affects min-max
  // computation.
  bool MayHaveRubyOverhang() const { return may_have_ruby_overhang_; }
  void SetMayHaveRubyOverhang() { may_have_ruby_overhang_ = true; }

 private:
  ETextAlign GetTextAlign(bool is_last_line = false) const;
  bool ComputeNeedsAccurateEndPosition() const;

  // The width of preserved trailing spaces.
  LayoutUnit ComputeTrailingSpaceWidth(
      uint32_t* end_offset_out = nullptr) const;

  uint32_t InflowEndOffsetInternal(bool skip_forced_break) const;

  cppgc::Member<const InlineItemsData> items_data_;
  raw_ptr<const ComputedStyle> line_style_ = nullptr;
  InlineItemResults results_;

  BfcOffset bfc_offset_;

  cppgc::Member<const InlineBreakToken> break_token_;
  HeapValueVector<cppgc::Member<const InlineBreakToken>>
      parallel_flow_break_tokens_;

  cppgc::Member<const LayoutResult> block_in_inline_layout_result_;

  LayoutUnit available_width_;
  LayoutUnit width_;
  LayoutUnit hang_width_;
  LayoutUnit text_indent_;

  LayoutUnit annotation_block_start_adjustment_;

  std::optional<LayoutUnit> minimum_space_shortage_;
  LayoutUnit tallest_unbreakable_block_size_;

  InlineItemTextIndex start_;
  uint32_t end_item_index_ = 0;
  uint32_t end_offset_for_justify_ = 0;

  ETextAlign text_align_ = ETextAlign::kLeft;
  TextDirection base_direction_ = TextDirection::kLtr;

  bool is_first_formatted_line_ = false;
  bool is_start_of_paragraph_ = false;
  bool use_first_line_style_ = false;
  bool is_last_line_ = false;
  bool has_forced_break_ = false;
  bool is_empty_line_ = false;
  bool has_line_even_if_empty_ = false;
  bool is_block_in_inline_ = false;
  bool has_overflow_ = false;
  bool has_trailing_spaces_ = false;
  bool needs_accurate_end_position_ = false;
  bool is_ruby_base_ = false;
  bool is_ruby_text_ = false;
  // Even if text combine item causes line break, this variable is not reset.
  // This variable is used to add spacing before/after text combine items if
  // "text-align: justify".
  // Also, the variable is used to represent existence of <ruby>, which needs
  // special handling for "text-align: justify".
  bool may_have_text_combine_or_ruby_item_ = false;
  bool may_have_ruby_overhang_ = false;
  bool allow_hang_for_alignment_ = false;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_LINE_INFO_H_
