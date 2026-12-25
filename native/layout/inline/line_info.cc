// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/inline/line_info.h"

#include <algorithm>
#include <ranges>
#include <string>

#include "base/check_op.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/fonts/shape_result.h"
#include "mitto/layout/inline/inline_break_token.h"
#include "mitto/layout/inline/inline_item_result_ruby_column.h"
#include "mitto/layout/inline/inline_node.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_result.h"
#include "mitto/style/computed_style.h"

namespace mitto {

namespace {

constexpr char16_t kSpace = u' ';
constexpr char16_t kLineFeed = u'\n';
constexpr char16_t kIdeographicSpace = 0x3000;

constexpr ETextAlign kInitialTextAlign = ETextAlign::kStart;
constexpr ETextAlignLast kInitialTextAlignLast = ETextAlignLast::kAuto;

inline bool IsHangingSpace(char16_t c) {
  return c == kSpace || c == kIdeographicSpace;
}

uint32_t GlyphCount(const InlineItemResult& item_result) {
  if (item_result.shape_result) {
    size_t count = 0;
    for (const fonts::ShapedRun& run : item_result.shape_result->data.runs()) {
      count += run.glyphs.size();
    }
    return base::checked_cast<uint32_t>(count);
  }
  if (item_result.layout_result) {
    return 1;
  }
  if (item_result.IsRubyColumn()) {
    uint32_t count = 0;
    for (const InlineItemResult& nested_result :
         item_result.ruby_column->base_line.Results()) {
      count += GlyphCount(nested_result);
    }
    return count;
  }
  return 0;
}

}  // namespace

LineInfo::LineInfo() = default;

LineInfo::LineInfo(const LineInfo&) = default;

LineInfo& LineInfo::operator=(const LineInfo&) = default;

LineInfo::~LineInfo() = default;

void LineInfo::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(results_);
  visitor->Trace(items_data_);
  visitor->Trace(break_token_);
  visitor->Trace(parallel_flow_break_tokens_);
  visitor->Trace(block_in_inline_layout_result_);
}

void LineInfo::PropagateParallelFlowBreakToken(const InlineBreakToken* token) {
  DCHECK(token->IsInParallelBlockFlow());
  parallel_flow_break_tokens_.push_back(token);
}

void LineInfo::RemoveParallelFlowBreakToken(uint32_t item_index) {
  // They are in the order of their items.
  for (size_t i = 0; i < parallel_flow_break_tokens_.size(); ++i) {
    const InlineBreakToken& break_token = *parallel_flow_break_tokens_[i];
    DCHECK(break_token.IsInParallelBlockFlow());
    if (break_token.StartItemIndex() >= item_index) {
      parallel_flow_break_tokens_.resize(i);
      break;
    }
  }
}

void LineInfo::Reset() {
  items_data_ = nullptr;
  line_style_ = nullptr;
  results_.clear();

  bfc_offset_ = BfcOffset();

  break_token_ = nullptr;
  parallel_flow_break_tokens_.clear();

  block_in_inline_layout_result_ = nullptr;

  available_width_ = LayoutUnit();
  width_ = LayoutUnit();
  hang_width_ = LayoutUnit();
  text_indent_ = LayoutUnit();
  annotation_block_start_adjustment_ = LayoutUnit();

  start_ = {0, 0};
  end_item_index_ = 0;
  end_offset_for_justify_ = 0;

  text_align_ = ETextAlign::kLeft;
  base_direction_ = TextDirection::kLtr;

  use_first_line_style_ = false;
  is_last_line_ = false;
  has_forced_break_ = false;
  is_empty_line_ = false;
  has_line_even_if_empty_ = false;
  is_block_in_inline_ = false;
  has_overflow_ = false;
  has_trailing_spaces_ = false;
  needs_accurate_end_position_ = false;
  is_ruby_base_ = false;
  is_ruby_text_ = false;
  may_have_text_combine_or_ruby_item_ = false;
  may_have_ruby_overhang_ = false;
  allow_hang_for_alignment_ = false;
  is_start_of_paragraph_ = false;
}

void LineInfo::SetLineStyle(const InlineNode& node,
                            const InlineItemsData& items_data,
                            bool use_first_line_style) {
  use_first_line_style_ = use_first_line_style;
  items_data_ = &items_data;
  const LayoutBox* box = node.GetLayoutBox();
  line_style_ = &box->Style(use_first_line_style_);
  needs_accurate_end_position_ = ComputeNeedsAccurateEndPosition();
}

ETextAlign LineInfo::GetTextAlign(bool is_last_line) const {
  if (is_ruby_base_) {
    return ETextAlign::kJustify;
  }

  if (is_ruby_text_) {
    const ETextAlign text_align = LineStyle().GetTextAlign();
    const ERubyAlign ruby_align = LineStyle().RubyAlign();
    if ((ruby_align == ERubyAlign::kSpaceAround &&
         (text_align == kInitialTextAlign ||
          text_align == ETextAlign::kJustify)) ||
        ruby_align == ERubyAlign::kSpaceBetween) {
      return ETextAlign::kJustify;
    }
  }

  return LineStyle().GetTextAlign(is_last_line);
}

bool LineInfo::ComputeNeedsAccurateEndPosition() const {
  // Some 'text-align' values need accurate end position. At this point, we
  // don't know if this is the last line or not, and thus we don't know whether
  // 'text-align' is used or 'text-align-last' is used.
  switch (GetTextAlign()) {
    case ETextAlign::kStart:
      break;
    case ETextAlign::kEnd:
    case ETextAlign::kCenter:
    case ETextAlign::kWebkitCenter:
    case ETextAlign::kJustify:
    case ETextAlign::kMatchParent:
      return true;
    case ETextAlign::kLeft:
    case ETextAlign::kWebkitLeft:
      if (IsRtl(BaseDirection())) {
        return true;
      }
      break;
    case ETextAlign::kRight:
    case ETextAlign::kWebkitRight:
      if (IsLtr(BaseDirection())) {
        return true;
      }
      break;
  }
  ETextAlignLast align_last = LineStyle().TextAlignLast();
  if (is_ruby_base_) {
    // See LayoutRubyBase::TextAlignmentForLine().
    align_last = ETextAlignLast::kJustify;
  } else if (is_ruby_text_ && align_last == kInitialTextAlignLast) {
    // See LayoutRubyText::TextAlignmentForLine().
    align_last = ETextAlignLast::kJustify;
  }
  switch (align_last) {
    case ETextAlignLast::kStart:
    case ETextAlignLast::kAuto:
      return false;
    case ETextAlignLast::kEnd:
    case ETextAlignLast::kCenter:
    case ETextAlignLast::kJustify:
    case ETextAlignLast::kMatchParent:
      return true;
    case ETextAlignLast::kLeft:
      if (IsRtl(BaseDirection())) {
        return true;
      }
      break;
    case ETextAlignLast::kRight:
      if (IsLtr(BaseDirection())) {
        return true;
      }
      break;
  }
  return false;
}

uint32_t LineInfo::InflowStartOffset() const {
  for (const InlineItemResult& item_result : Results()) {
    const InlineItem& item = *item_result.item;
    if ((item.Type() == InlineItem::kText ||
         item.Type() == InlineItem::kControl ||
         item.Type() == InlineItem::kAtomicInline) &&
        item.Length() > 0) {
      return item_result.StartOffset();
    }
    if (item_result.IsRubyColumn()) {
      const LineInfo& base_line = item_result.ruby_column->base_line;
      const uint32_t start_offset = base_line.InflowStartOffset();
      if (start_offset != base_line.EndTextOffset()) {
        return start_offset;
      }
    }
  }
  return EndTextOffset();
}

InlineItemTextIndex LineInfo::End() const {
  if (GetBreakToken()) {
    return GetBreakToken()->Start();
  }
  if (end_item_index_ && end_item_index_ < ItemsData().items.size()) {
    return {end_item_index_, ItemsData().items[end_item_index_]->StartOffset()};
  }
  return ItemsData().End();
}

uint32_t LineInfo::EndTextOffset() const {
  if (GetBreakToken()) {
    return GetBreakToken()->StartTextOffset();
  }
  if (end_item_index_ && end_item_index_ < ItemsData().items.size()) {
    return ItemsData().items[end_item_index_]->StartOffset();
  }
  return static_cast<uint32_t>(ItemsData().text_content.size());
}

uint32_t LineInfo::InflowEndOffsetInternal(bool skip_forced_break) const {
  for (const InlineItemResult& item_result : std::views::reverse(Results())) {
    DCHECK(item_result.item);
    const InlineItem& item = *item_result.item;
    if (skip_forced_break) {
      if (item.Type() == InlineItem::kControl &&
          ItemsData().text_content[item.StartOffset()] == kLineFeed) {
        continue;
      } else if (item.Type() == InlineItem::kText && item.Length() == 0) {
        continue;
      }
    }
    if (item.Type() == InlineItem::kText ||
        item.Type() == InlineItem::kControl ||
        item.Type() == InlineItem::kAtomicInline) {
      return item_result.EndOffset();
    }
    if (item_result.IsRubyColumn()) {
      const LineInfo& base_line = item_result.ruby_column->base_line;
      const uint32_t end_offset =
          base_line.InflowEndOffsetInternal(skip_forced_break);
      if (end_offset != base_line.StartOffset()) {
        return end_offset;
      }
    }
  }
  return StartOffset();
}

bool LineInfo::GlyphCountIsGreaterThan(uint32_t limit) const {
  uint32_t count = 0;
  for (const InlineItemResult& item_result : Results()) {
    count += GlyphCount(item_result);
    if (count > limit) {
      return true;
    }
  }
  return false;
}

bool LineInfo::IsHyphenated() const {
  for (const InlineItemResult& item_result : std::views::reverse(Results())) {
    if (item_result.Length()) {
      return item_result.is_hyphenated;
    }
  }
  return false;
}

bool LineInfo::HasUnsuccessfulBlockInInline() const {
  if (const LayoutResult* result = BlockInInlineLayoutResult()) {
    return result->Status() != LayoutResult::kSuccess;
  }
  return false;
}

void LineInfo::UpdateTextAlign() {
  text_align_ = GetTextAlign(IsLastLine());

  allow_hang_for_alignment_ = true;

  if (HasTrailingSpaces()) {
    hang_width_ = ComputeTrailingSpaceWidth(&end_offset_for_justify_);
    return;
  }

  hang_width_ = LayoutUnit();
  if (text_align_ == ETextAlign::kJustify) {
    end_offset_for_justify_ = InflowEndOffset();
  }
}

LayoutUnit LineInfo::ComputeTrailingSpaceWidth(uint32_t* end_offset_out) const {
  if (!has_trailing_spaces_) {
    if (end_offset_out) {
      *end_offset_out = InflowEndOffset();
    }
    return LayoutUnit();
  }

  LayoutUnit trailing_spaces_width;
  for (const InlineItemResult& item_result : std::views::reverse(Results())) {
    DCHECK(item_result.item);
    const InlineItem& item = *item_result.item;

    // If this item is opaque to whitespace collapsing, whitespace before this
    // item maybe collapsed. Keep looking for previous items.
    if (item.EndCollapseType() == InlineItem::kOpaqueToCollapsing) {
      continue;
    }
    // These items should be opaque-to-collapsing.
    DCHECK(item.Type() != InlineItem::kFloating &&
           item.Type() != InlineItem::kOutOfFlowPositioned &&
           item.Type() != InlineItem::kBidiControl);

    LayoutUnit trailing_item_width;
    bool will_continue = false;

    uint32_t end_offset = item_result.EndOffset();

    if (item.Type() == InlineItem::kControl ||
        item_result.has_only_pre_wrap_trailing_spaces) {
      trailing_item_width = item_result.inline_size;
      will_continue = true;
    } else if (item.Type() == InlineItem::kText) {
      // The last text item may contain trailing spaces if this is a last line,
      // has a forced break, or is 'white-space: pre'.

      if (!item_result.Length()) {
        DCHECK(!item_result.inline_size);
        continue;  // Skip empty items. See `LineBreaker::HandleEmptyText`.
      }
      const std::u16string& text = items_data_->text_content;
      DCHECK_GE(end_offset, 1u);
      if (IsHangingSpace(text[end_offset - 1])) {
        do {
          --end_offset;
        } while (end_offset > item_result.StartOffset() &&
                 IsHangingSpace(text[end_offset - 1]));

        // If all characters in this item_result are spaces, check next item.
        if (end_offset == item_result.StartOffset()) {
          trailing_item_width = item_result.inline_size;
          will_continue = true;
        } else {
          // To compute the accurate width, we need to reshape if |end_offset|
          // is not safe-to-break. We avoid reshaping in this case because the
          // cost is high and the difference is subtle for the purpose of this
          // function.
          DCHECK_EQ(item.Direction(), BaseDirection());
          const fonts::ShapeResult& shape_result =
              item_result.shape_result->data;
          const float end_position = shape_result.PositionForOffset(
              end_offset - shape_result.StartIndex());
          if (IsRtl(BaseDirection())) {
            trailing_item_width = LayoutUnit(end_position);
          } else {
            trailing_item_width =
                LayoutUnit(shape_result.Width() - end_position);
          }
        }
      }
    }

    if (trailing_item_width) {
      switch (item.Style().GetWhiteSpaceCollapse()) {
        case WhiteSpaceCollapse::kCollapse:
        case WhiteSpaceCollapse::kPreserveBreaks:
          trailing_spaces_width += trailing_item_width;
          break;
        case WhiteSpaceCollapse::kPreserve:
          if (item.Style().ShouldWrapLine()) {
            if (!trailing_spaces_width && (HasForcedBreak() || IsLastLine())) {
              // Conditional hang: only the part of the trailing spaces that
              // overflow the line actually hang.
              // https://drafts.csswg.org/css-text-4/#conditionally-hang
              const LayoutUnit item_end = width_ - trailing_spaces_width;
              const LayoutUnit actual_hang_width =
                  std::min(trailing_item_width, item_end - available_width_)
                      .ClampNegativeToZero();
              if (actual_hang_width != trailing_item_width) {
                will_continue = false;
              }
              trailing_spaces_width += actual_hang_width;
            } else {
              trailing_spaces_width += trailing_item_width;
            }
            break;
          }
          // Cases with text-wrap other than nowrap fall are handled just like
          // break-spaces.
          [[fallthrough]];
        case WhiteSpaceCollapse::kBreakSpaces:
          // We don't hang.
          if (will_continue) {
            end_offset = item.EndOffset();
            will_continue = false;
          }
      }
    } else {
      trailing_spaces_width += trailing_item_width;
    }

    if (!will_continue) {
      if (end_offset_out) {
        *end_offset_out = end_offset;
      }
      return trailing_spaces_width;
    }
  }

  // An empty line, or only trailing spaces.
  if (end_offset_out) {
    *end_offset_out = StartOffset();
  }
  return trailing_spaces_width;
}

LayoutUnit LineInfo::ComputeWidth() const {
  LayoutUnit inline_size = TextIndent();
  for (const InlineItemResult& item_result : Results()) {
    inline_size += item_result.inline_size;
  }

  return inline_size;
}

}  // namespace mitto
