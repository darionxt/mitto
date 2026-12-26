// Copyright 2017 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Breaks the items of a block into lines: measures each item, finds where the
// text may break, places floats, and fills a LineInfo for each line.
//
// Upstream: third_party/blink/renderer/core/layout/inline/line_breaker.h
// Upstream: third_party/blink/renderer/core/layout/inline/line_breaker.cc

#ifndef MITTO_LAYOUT_INLINE_LINE_BREAKER_H_
#define MITTO_LAYOUT_INLINE_LINE_BREAKER_H_

#include <stdint.h>

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "mitto/fonts/harfbuzz_shaper.h"
#include "mitto/fonts/shape_result.h"
#include "mitto/fonts/shape_result_spacing.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/exclusions/line_layout_opportunity.h"
#include "mitto/layout/inline/inline_item.h"
#include "mitto/layout/inline/inline_item_result.h"
#include "mitto/layout/inline/inline_item_text_index.h"
#include "mitto/layout/inline/inline_node.h"
#include "mitto/layout/inline/inline_node_data.h"
#include "mitto/layout/inline/line_break_point.h"
#include "mitto/layout/inline/line_info.h"
#include "mitto/layout/svg/resolved_text_layout_attributes_iterator.h"
#include "mitto/text/text_break_iterator.h"
#include "mitto/text/text_direction.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class ColumnSpannerPath;
namespace fonts {
class ShapingLineBreaker;
}
namespace text {
class Hyphenation;
}

class BlockBreakToken;
class ComputedStyle;
class ConstraintSpace;
class ExclusionSpace;
class InlineBreakToken;
class LeadingFloats;
class LineBreakCandidateContext;
struct AnnotationBreakTokenData;
struct RubyBreakTokenData;
struct UnpositionedFloat;

// The line breaker needs to know which mode its in to properly handle floats.
enum class LineBreakerMode { kContent, kMinContent, kMaxContent };

// Represents a line breaker.
//
// This class measures each InlineItem and determines items to form a line,
// so that InlineLayoutAlgorithm can build a line box from the output.
class LineBreaker {
  CPPGC_STACK_ALLOCATED();

 public:
  LineBreaker(InlineNode node,
              LineBreakerMode mode,
              const ConstraintSpace& space,
              const LineLayoutOpportunity& line_opportunity,
              const LeadingFloats& leading_floats,
              const InlineBreakToken* break_token,
              const ColumnSpannerPath* column_spanner_path,
              ExclusionSpace* exclusion_space);
  LineBreaker(const LineBreaker&) = delete;
  LineBreaker& operator=(const LineBreaker&) = delete;
  ~LineBreaker();

  const InlineItemsData& ItemsData() const { return *items_data_; }

  // True if the last line has `box-decoration-break: clone`, which affected the
  // size.
  bool HasClonedBoxDecorations() const { return has_cloned_box_decorations_; }

  // Compute the next line break point and produces InlineItemResults for
  // the line.
  void NextLine(LineInfo* line_info);

  bool IsFinished() const { return current_.item_index >= Items().size(); }

  // True if there are items that the score line breaker doesn't support.
  // Conditions that can be determined by `CollectInlines` are not looked at
  // here, but some conditions can change without `CollectInlines`. They are
  // determined by this.
  bool ShouldDisableScoreLineBreak() const { return disable_score_line_break_; }
  // True if there are items that the bisect line breaker doesn't support.
  bool ShouldDisableBisectLineBreak() const {
    return disable_bisect_line_break_;
  }

  void SetLineOpportunity(const LineLayoutOpportunity& line_opportunity);
  // Override the available width to compute line breaks. This is reset after
  // each `NextLine`.
  void OverrideAvailableWidth(LayoutUnit available_width);
  // Specify to break at the `offset` rather than the available width.
  void SetBreakAt(const LineBreakPoint& offset);

  // Computing |LineBreakerMode::kMinContent| with |MaxSizeCache| caches
  // information that can help computing |kMaxContent|. It is recommended to set
  // this when computing both |kMinContent| and |kMaxContent|.
  using MaxSizeCache = std::vector<LayoutUnit>;
  void SetIntrinsicSizeOutputs(MaxSizeCache* max_size_cache,
                               bool* depends_on_block_constraints_out);

  // Compute InlineItemResult for an open tag item.
  // Returns true if this item has edge and may have non-zero inline size.
  static bool ComputeOpenTagResult(const InlineItem& item,
                                   const ConstraintSpace& space,
                                   bool is_in_svg_text,
                                   InlineItemResult* item_result);

  // This enum is private, except for |WhitespaceStateForTesting()|. See
  // |whitespace_| member.
  enum class WhitespaceState {
    kLeading,
    kNone,
    kUnknown,
    kCollapsible,
    kCollapsed,
    kPreserved,
  };
  WhitespaceState TrailingWhitespaceForTesting() const {
    return trailing_whitespace_;
  }

  // Find break candidates in the `item_result` and append to `context`. See
  // `LineBreakCandidate` and `LineBreakCandidateContext` for more details.
  void AppendCandidates(const InlineItemResult& item_result,
                        const LineInfo& line_info,
                        LineBreakCandidateContext& context);
  // True if there are any break opportunities in the `line_info`.
  bool CanBreakInside(const LineInfo& line_info);
  bool CanBreakInside(const InlineItemResult& item_result);

  // This LineBreaker handles only [start, end_item_index) of `Items()`.
  void SetInputRange(InlineItemTextIndex start,
                     uint32_t end_item_index,
                     WhitespaceState initial_whitespace_state,
                     const LineBreaker* parent);

 private:
  class ItemShapingLineBreaker;

  Document& GetDocument() const { return node_.GetDocument(); }

  // Returns true if this LineBreaker is computing min/max content size.
  bool IsComputingContentSize() const;

  // True if `this` is for a part of an IFC. Used by Ruby.
  bool IsSubLineBreaker() const { return end_item_index_ != Items().size(); }

  const std::u16string& Text() const { return *text_content_; }
  const InlineItems& Items() const { return items_data_->items; }

  InlineItemResult* AddItem(const InlineItem& item,
                            uint32_t end_offset,
                            LineInfo* line_info);
  InlineItemResult* AddItem(const InlineItem& item, LineInfo* line_info);
  InlineItemResult* AddEmptyItem(const InlineItem& item, LineInfo* line_info);

  void BreakLine(LineInfo* line_info);
  void PrepareNextLine(LineInfo* line_info);

  void ComputeLineLocation(LineInfo* line_info) const;

  // Returns true if CSS property "white-space" specified in |style| allows
  // wrap.
  bool ShouldAutoWrap(const ComputedStyle& style) const;

  enum class LineBreakState {
    // The line breaking is complete.
    kDone,

    // Overflow is detected without any earlier break opportunities. This line
    // should break at the earliest break opportunity.
    kOverflow,

    // Should complete the line at the earliest possible point.
    // Trailing spaces, <br>, or close tags should be included to the line even
    // when it is overflowing.
    kTrailing,

    // Looking for more items to fit into the current line.
    kContinue,
  };

  void HandleText(const InlineItem& item,
                  const fonts::SharedShapeResult& shape_result,
                  LineInfo* line_info);
  // Adds the text of an item in a <text>, cut where a character has a place of
  // its own.
  void SplitTextIntoSegments(const InlineItem& item,
                             const fonts::SharedShapeResult& shape_result,
                             LineInfo* line_info);
  // Whether the character at `svg_addressable_offset_` starts a segment.
  bool ShouldCreateNewSvgSegment();
  enum BreakResult { kSuccess, kOverflow, kBreakAt };
  BreakResult BreakText(InlineItemResult* item_result,
                        const InlineItem& item,
                        const fonts::SharedShapeResult& shape_result,
                        LayoutUnit available_width,
                        LayoutUnit available_width_with_hyphens,
                        LineInfo* line_info);
  bool BreakTextAt(InlineItemResult* item_result,
                   const InlineItem& item,
                   fonts::ShapingLineBreaker& breaker,
                   LineInfo* line_info);
  bool BreakTextAtPreviousBreakOpportunity(InlineItemResults& results,
                                           uint32_t item_result_index);
  bool HandleTextForFastMinContent(InlineItemResult* item_result,
                                   const InlineItem& item,
                                   const fonts::ShapeResult& shape_result,
                                   LineInfo* line_info);
  void HandleEmptyText(const InlineItem& item, LineInfo* line_info);

  fonts::SharedShapeResult TruncateLineEndResult(
      const LineInfo& line_info,
      const InlineItemResult& item_result,
      uint32_t end_offset);
  void UpdateShapeResult(const LineInfo& line_info,
                         InlineItemResult* item_result);
  fonts::ShapeResult ShapeText(const InlineItem& item,
                               uint32_t start,
                               uint32_t end,
                               fonts::HanKerning::Options options = {});

  void HandleTrailingSpaces(const InlineItem& item, LineInfo* line_info);
  void HandleTrailingSpaces(const InlineItem& item,
                            const fonts::SharedShapeResult& shape_result,
                            LineInfo* line_info);
  void RemoveTrailingCollapsibleSpace(LineInfo* line_info);
  void SplitTrailingBidiPreservedSpace(LineInfo* line_info);
  LayoutUnit TrailingCollapsibleSpaceWidth(LineInfo* line_info);
  void ComputeTrailingCollapsibleSpace(LineInfo* line_info);
  bool ComputeTrailingCollapsibleSpaceHelper(LineInfo& line_info);
  void RewindTrailingOpenTags(LineInfo* line_info);

  void HandleControlItem(const InlineItem& item, LineInfo* line_info);
  void HandleForcedLineBreak(const InlineItem* item, LineInfo* line_info);
  void HandleBidiControlItem(const InlineItem& item, LineInfo* line_info);
  void HandleAtomicInline(const InlineItem& item, LineInfo* line_info);
  void HandleBlockInInline(const InlineItem& item,
                           const BlockBreakToken* block_break_token,
                           LineInfo* line_info);
  void ComputeMinMaxContentSizeForBlockChild(const InlineItem& item,
                                             InlineItemResult* item_result,
                                             const LineBreaker* root_breaker);
  // Returns false if we can't handle the current InlineItem as a ruby.
  //
  // `retry_size` - If this is not kIndefiniteSize, the function tries to break
  //   the ruby column so that its inline-size is less than `retry_size`.
  bool HandleRuby(LineInfo* line_info, LayoutUnit retry_size = kIndefiniteSize);
  bool IsMonolithicRuby(
      const LineInfo& base_line,
      const HeapValueVector<LineInfo>& annotation_line_list) const;
  // `mode`: Must be kMaxContent or kContent.
  // `limit`: Must be non-negative or kIndefiniteSize, which means no auto-wrap.
  LineInfo CreateSubLineInfo(
      InlineItemTextIndex start,
      uint32_t end_item_index,
      LineBreakerMode mode,
      LayoutUnit limit,
      WhitespaceState initial_whitespace_state,
      bool disable_trailing_whitespace_collapsing = false);
  InlineItemResult* AddRubyColumnResult(
      const InlineItem& item,
      const LineInfo& base_line_info,
      const HeapValueVector<LineInfo>& annotation_line_list,
      const std::vector<AnnotationBreakTokenData>& annotation_data_list,
      LayoutUnit ruby_size,
      bool is_continuation,
      LineInfo& line_info);
  bool CanBreakAfterRubyColumn(const InlineItemResult& column_result,
                               uint32_t column_end_item_index) const;

  bool CanBreakAfterAtomicInline(const InlineItem& item) const;
  bool CanBreakAfter(const InlineItem& item) const;
  // Returns true when text content at |offset| is
  //    kObjectReplacementCharacter (U+FFFC), or
  //    kNoBreakSpace (U+00A0) if |sticky_images_quirk_|.
  bool MayBeAtomicInline(uint32_t offset) const;
  const InlineItem* TryGetAtomicInlineItemAfter(const InlineItem& item) const;
  uint32_t IgnorableBidiControlLength(const InlineItem& item) const;

  bool ShouldPushFloatAfterLine(UnpositionedFloat* unpositioned_float,
                                LineInfo* line_info);
  void HandleFloat(const InlineItem& item,
                   const BlockBreakToken* float_break_token,
                   LineInfo* line_info);
  void UpdateLineOpportunity();
  void RewindFloats(uint32_t new_end,
                    LineInfo& line_info,
                    InlineItemResults& item_results);

  void HandleOutOfFlowPositioned(const InlineItem& item, LineInfo* line_info);

  void HandleOpenTag(const InlineItem& item, LineInfo* line_info);
  void HandleCloseTag(const InlineItem& item, LineInfo* line_info);

  bool HandleOverflowIfNeeded(LineInfo* line_info);
  void HandleOverflow(LineInfo* line_info);
  void RetryAfterOverflow(LineInfo* line_info, InlineItemResults* item_results);
  void RewindOverflow(uint32_t new_end, LineInfo* line_info);
  void Rewind(uint32_t new_end, LineInfo* line_info);
  void ResetRewindLoopDetector() { last_rewind_.reset(); }

  const ComputedStyle& ComputeCurrentStyle(uint32_t item_result_index,
                                           LineInfo* line_info) const;
  void SetCurrentStyle(const ComputedStyle& style);
  void SetCurrentStyleForce(const ComputedStyle& style);

  bool IsPreviousItemOfType(InlineItem::InlineItemType type);
  bool IsNextNonBidiControlItemOpenTag() const;
  void MoveToNextOf(const InlineItem& item);
  void MoveToNextOf(const InlineItemResult& item_result);
  bool IsAtEnd() const { return current_.item_index >= end_item_index_; }

  void ComputeBaseDirection();
  LayoutUnit ComputeFloatOffset() const;
  void RecalcClonedBoxDecorations();

  LayoutUnit AvailableWidth() const { return available_width_; }
  LayoutUnit AvailableWidthToFit() const {
    return AvailableWidth().AddEpsilon();
  }
  LayoutUnit RemainingAvailableWidth() const {
    return AvailableWidthToFit() - position_;
  }
  bool CanFitOnLine() const {
    return position_ <= AvailableWidthToFit() ||
           (parent_breaker_ && !auto_wrap_);
  }
  void UpdateAvailableWidth();
  void UpdateAvailableWidthFromBaseAvailableWidth();

  // True if the current line is hyphenated.
  bool HasHyphen() const { return hyphen_index_.has_value(); }
  LayoutUnit AddHyphen(InlineItemResults* item_results,
                       uint32_t index,
                       InlineItemResult* item_result);
  LayoutUnit AddHyphen(InlineItemResults* item_results, uint32_t index);
  LayoutUnit AddHyphen(InlineItemResults* item_results,
                       InlineItemResult* item_result);
  LayoutUnit RemoveHyphen(InlineItemResults* item_results);
  void RestoreLastHyphen(InlineItemResults* item_results);
  void FinalizeHyphen(InlineItemResults* item_results);

  // Create an InlineBreakToken for the last line returned by NextLine().
  // Only call once per instance.
  const InlineBreakToken* CreateBreakToken(const LineInfo& line_info);

  // Represents the current offset of the input.
  LineBreakState state_;
  InlineItemTextIndex current_;
  LineBreakPoint break_at_;

  // |WhitespaceState| of the current end. When a line is broken, this indicates
  // the state of trailing whitespaces.
  // This field is not used for sub-LineBreakers.
  WhitespaceState trailing_whitespace_ = WhitespaceState::kUnknown;
  // The state just after starting BreakLine(). This can be overridden by
  // SetInputRange().
  WhitespaceState initial_whitespace_ = WhitespaceState::kLeading;

  // The addressable offset of the last character that SplitTextIntoSegments()
  // read, in a <text>.
  uint32_t svg_addressable_offset_ = 0;
  // Only where a <text> needs its text cut.
  std::optional<ResolvedTextLayoutAttributesIterator> svg_resolved_iterator_;

  // The current position from inline_start. Unlike InlineLayoutAlgorithm
  // that computes position in visual order, this position in logical order.
  LayoutUnit position_;

  // Offset of this (sub-)line's start from the tab-stop origin, i.e. the start
  // content edge of the nearest block container ancestor. Non-zero only for
  // ruby sub-LineBreakers.
  LayoutUnit tab_stop_offset_;

  LayoutUnit applied_text_indent_;
  LayoutUnit available_width_;
  // Available width without `box-decoration-break`.
  LayoutUnit base_available_width_;
  LineLayoutOpportunity line_opportunity_;

  InlineNode node_;

  LineBreakerMode mode_;

  bool is_text_combine_ = false;
  const bool is_svg_text_;
  // Whether some of the text of a <text> has places of its own, and so is cut
  // into segments. If not, its items stay whole.
  bool needs_svg_segmentation_ = false;

  // True if this line is the "first formatted line".
  // https://www.w3.org/TR/CSS22/selector.html#first-formatted-line
  bool is_first_formatted_line_ = false;

  bool use_first_line_style_ = false;

  // True when current box allows line wrapping.
  bool auto_wrap_ = false;

  // Disallow line wrapping even if the ComputedStyle allows it.
  bool disallow_auto_wrap_ = false;

  // True when current box should fallback to break anywhere if it overflows.
  bool break_anywhere_if_overflow_ = false;

  // Force LineBreakType::kBreakCharacter by ignoring the current style if
  // |break_anywhere_if_overflow_| is set. Set to find grapheme cluster
  // boundaries for 'break-word' after overflow.
  bool override_break_anywhere_ = false;

  // Disable `LineBreakType::kPhrase` even if specified by the CSS.
  bool disable_phrase_ = false;

  bool disable_score_line_break_ = false;
  bool disable_bisect_line_break_ = false;

  bool disable_trailing_whitespace_collapsing_ = false;

  // True when the line should be non-empty if |IsLastLine|..
  bool force_non_empty_if_last_line_ = false;

  // Set when the line ended with a forced break, one for the current line and
  // another for the previous line.
  bool is_forced_break_ = false;
  bool previous_line_had_forced_break_ = false;

  // Set in quirks mode when we're not supposed to break inside table cells
  // between images, and between text and images.
  bool sticky_images_quirk_ = false;

  // True if the resultant line contains a RubyColumn with inline-end overhang.
  bool maybe_have_end_overhang_ = false;

  // True if the block-in-inline broke inside, and it is to be resumed in the
  // same flow.
  bool resume_block_in_inline_in_same_flow_ = false;

#if DCHECK_IS_ON()
  bool has_considered_creating_break_token_ = false;
#endif

  raw_ptr<const InlineItemsData> items_data_;

  // `end_item_index_` is usually `Items().size()`.
  // SetInputRange() updates it.
  uint32_t end_item_index_;

  // The text that the sticky images quirk makes of |items_data_.text_content|,
  // when it is needed. See |InlineNode::TextContentForStickyImagesQuirk|.
  std::u16string text_content_for_sticky_images_quirk_;
  // The text content of this node. This is |items_data_.text_content| except
  // when sticky images quirk is needed. Blink's String shares its characters;
  // a copy here would copy the paragraph for each line.
  const raw_ref<const std::u16string> text_content_;

  const raw_ref<const ConstraintSpace> constraint_space_;
  raw_ptr<ExclusionSpace> exclusion_space_;
  raw_ptr<const InlineBreakToken> break_token_;
  const ColumnSpannerPath* column_spanner_path_;
  // This is set by the constructor, or set after filling a LineInfo.
  // BreakLine consumes it.
  raw_ptr<const RubyBreakTokenData> ruby_break_token_ = nullptr;
  raw_ptr<const ComputedStyle> current_style_ = nullptr;

  text::LazyLineBreakIterator break_iterator_;
  // The letter-spacing and word-spacing of the current style.
  std::optional<fonts::ShapeResultSpacing> spacing_;
  raw_ptr<const text::Hyphenation> hyphenation_ = nullptr;

  std::optional<uint32_t> hyphen_index_;
  bool has_any_hyphens_ = false;

  // Cache the result of |ComputeTrailingCollapsibleSpace| to avoid shaping
  // multiple times.
  struct TrailingCollapsibleSpace {
    CPPGC_STACK_ALLOCATED();

   public:
    raw_ptr<InlineItemResults> item_results = nullptr;
    uint32_t item_result_index = 0;
    fonts::SharedShapeResult collapsed_shape_result;
    // Ancestors of `item_result`. ancestor_ruby_columns[0] is the parent of
    // `item_result`, and ancestor_ruby_columns[n+1] is the parent of
    // ancestor_ruby_columns[n]. This list is empty if `item_result` is not
    // in a ruby column. The lists live as long as the line they are in.
    std::vector<std::pair<raw_ptr<InlineItemResults>, uint32_t>>
        ancestor_ruby_columns;

    InlineItemResult& ItemResult() const {
      return (*item_results)[item_result_index];
    }
  };
  std::optional<TrailingCollapsibleSpace> trailing_collapsible_space_;

  LayoutUnit override_available_width_;

  // Keep track of handled float items. See HandleFloat().
  const raw_ref<const LeadingFloats> leading_floats_;
  uint32_t leading_floats_index_ = 0u;

  // Cache for computing |MinMaxSize|. See |MaxSizeCache|.
  raw_ptr<MaxSizeCache> max_size_cache_ = nullptr;

  raw_ptr<bool> depends_on_block_constraints_out_ = nullptr;

  // The current base direction for the bidi algorithm.
  // This is copied from InlineNode, then updated after each forced line break
  // if 'unicode-bidi: plaintext'.
  TextDirection base_direction_;

  // Fields for `box-decoration-break: clone`.
  uint32_t cloned_box_decorations_count_ = 0;
  LayoutUnit cloned_box_decorations_initial_size_;
  LayoutUnit cloned_box_decorations_end_size_;
  bool has_cloned_box_decorations_ = false;

  // These fields are to detect rewind-loop.
  struct RewindIndex {
    uint32_t from_item_index;
    uint32_t to_index;
  };
  std::optional<RewindIndex> last_rewind_;

  // This member is available after calling SetInputRange().
  raw_ptr<const LineBreaker> parent_breaker_ = nullptr;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_LINE_BREAKER_H_
