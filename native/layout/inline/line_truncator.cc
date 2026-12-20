// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2014 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/layout/inline/line_truncator.h"

#include <algorithm>
#include <iterator>
#include <ranges>
#include <utility>

#include "base/check_op.h"
#include "base/memory/scoped_refptr.h"
#include "base/notreached.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/font_height.h"
#include "mitto/fonts/harfbuzz_shaper.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/logical_rect.h"
#include "mitto/layout/inline/inline_box_state.h"
#include "mitto/layout/inline/line_info.h"
#include "mitto/layout/inline/logical_line_item.h"
#include "mitto/layout/inline/text_offset_range.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/style_variant.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/style_text_types.h"
#include "mitto/text/bidi_paragraph.h"

namespace mitto {

namespace {

constexpr char16_t kHorizontalEllipsis = 0x2026;
constexpr char16_t kLineFeed = 0x000A;
constexpr char16_t kLineTabulation = 0x000B;
constexpr char16_t kFormFeed = 0x000C;
constexpr char16_t kNextLine = 0x0085;
constexpr char16_t kLineSeparator = 0x2028;
constexpr char16_t kParagraphSeparator = 0x2029;
constexpr char16_t kSpace = 0x0020;
constexpr char16_t kZeroWidthSpace = 0x200B;

// Forced line breaks per CSS Text 3: a preserved segment break (line feed) or
// any character in the UAX#14 BK/NL line-breaking class.
// https://drafts.csswg.org/css-text-3/#forced-line-break
bool IsForcedLineBreak(char16_t c) {
  return c == kLineFeed || c == kLineTabulation || c == kFormFeed ||
         c == kNextLine || c == kLineSeparator || c == kParagraphSeparator;
}

std::u16string SuppressLineBreaks(const std::u16string& text) {
  const auto first_break = std::ranges::find_if(text, IsForcedLineBreak);
  if (first_break == text.end()) {
    return text;
  }

  std::u16string builder;
  builder.reserve(text.size());
  builder.append(text.begin(), first_break);
  size_t i = static_cast<size_t>(first_break - text.begin());
  while (i < text.size()) {
    const char16_t c = text[i++];
    if (!IsForcedLineBreak(c)) {
      builder.push_back(c);
      continue;
    }
    // Collapse forced line breaks.
    for (; i < text.size(); ++i) {
      if (!IsForcedLineBreak(text[i])) {
        break;
      }
    }
    // Blink leaves the transformation of segment breaks by East Asian width,
    // which the specification defers, to later.
    // https://drafts.csswg.org/css-text-3/#line-break-transform
    builder.push_back(kSpace);
  }

  return builder;
}

// Whether the UTF-16 code unit may read from the right to the left, or asks
// for it, as Blink's Character::MaybeBidiRtlUtf16() tells.
bool MaybeBidiRtl(char16_t ch) {
  return ch >= 0x0590 &&
         // `InlineItemsBuilder` may emit U+200B Zero Width Space.
         ch != kZeroWidthSpace &&
         // General Punctuation such as curly quotes.
         !(ch >= 0x2010 && ch <= 0x2029) &&
         // CJK etc., up to Surrogate Pairs.
         !(ch >= 0x206A && ch <= 0xD7FF) &&
         // Common in CJK.
         ch < 0xFF00;
}

fonts::SharedShapeResult ToShared(fonts::ShapeResult shape_result) {
  return base::MakeRefCounted<const base::RefCountedData<fonts::ShapeResult>>(
      std::move(shape_result));
}

// Blink's ShapeResult gives its width as a LayoutUnit, rounded up.
LayoutUnit SnappedWidth(const fonts::ShapeResult& shape_result) {
  return LayoutUnit::FromRawValue(shape_result.LayoutWidth());
}

}  // namespace

LineTruncator::LineTruncator(const LineInfo& line_info,
                             bool is_ellipsis_caused_by_line_clamp)
    : line_style_(&line_info.LineStyle()),
      available_width_(line_info.AvailableWidth() - line_info.TextIndent()),
      line_direction_(line_info.BaseDirection()),
      use_first_line_style_(line_info.UseFirstLineStyle()),
      is_ellipsis_caused_by_line_clamp_(is_ellipsis_caused_by_line_clamp) {}

LineTruncator::~LineTruncator() = default;

const ComputedStyle& LineTruncator::EllipsisStyle() const {
  // The ellipsis is styled according to the line style.
  // https://drafts.csswg.org/css-ui/#ellipsing-details
  DCHECK(line_style_);
  return *line_style_;
}

std::u16string LineTruncator::ComputeEllipsisText() const {
  const ComputedStyle& style = EllipsisStyle();
  const TextOverflowData& text_overflow = style.TextOverflow();
  if (text_overflow.GetType() == TextOverflowData::Type::kString &&
      !is_ellipsis_caused_by_line_clamp_) {
    return SuppressLineBreaks(text_overflow.StringValue());
  }
  return ellipsis_font_data_ &&
                 ellipsis_font_data_->HasCharacter(kHorizontalEllipsis)
             ? std::u16string(1, kHorizontalEllipsis)
             : std::u16string(u"...");
}

void LineTruncator::SetupEllipsis() {
  const fonts::Font& font = EllipsisStyle().GetFont()->GetFont();
  ellipsis_font_data_ = &font.PrimaryFont();
  DCHECK(ellipsis_font_data_);
  const std::u16string ellipsis_text = ComputeEllipsisText();
  std::optional<text::BidiParagraph> bidi;
  if (!ellipsis_text.empty() &&
      std::ranges::any_of(ellipsis_text, MaybeBidiRtl)) {
    bidi.emplace(ellipsis_text, line_direction_);
  }
  if (bidi && (!bidi->IsUnidirectional() || IsRtl(bidi->BaseDirection()))) {
    for (const text::BidiParagraph::Run& bidi_run : bidi->GetVisualRuns()) {
      std::u16string run_text =
          ellipsis_text.substr(bidi_run.start, bidi_run.Length());
      const fonts::HarfBuzzShaper shaper(font.cache(), run_text);
      const TextDirection run_direction =
          text::DirectionFromLevel(bidi_run.level);
      fonts::SharedShapeResult run_shape_result =
          ToShared(shaper.Shape(font, run_direction, 0,
                                base::checked_cast<uint32_t>(run_text.size())));
      ellipsis_width_ += SnappedWidth(run_shape_result->data);
      ellipsis_shape_results_.push_back({.shape_result = run_shape_result,
                                         .text = std::move(run_text),
                                         .bidi_level = bidi_run.level});
    }
  } else {
    const fonts::HarfBuzzShaper shaper(font.cache(), ellipsis_text);
    fonts::SharedShapeResult shape_result = ToShared(
        shaper.Shape(font, line_direction_, 0,
                     base::checked_cast<uint32_t>(ellipsis_text.size())));
    ellipsis_width_ = SnappedWidth(shape_result->data);
    ellipsis_shape_results_.push_back({.shape_result = std::move(shape_result),
                                       .text = ellipsis_text,
                                       .bidi_level = 0});
  }
}

LayoutUnit LineTruncator::PlaceEllipsisNextTo(
    LogicalLineItems* line_box,
    LogicalLineItem* ellipsized_child) {
  // Create the ellipsis, associating it with the ellipsized child.
  DCHECK(ellipsized_child->HasInFlowFragment());
  const LayoutObject* ellipsized_layout_object =
      ellipsized_child->GetMutableLayoutObject();
  DCHECK(ellipsized_layout_object);
  DCHECK(ellipsized_layout_object->IsInline());
  DCHECK(ellipsized_layout_object->IsText() ||
         ellipsized_layout_object->IsAtomicInline());

  // Now the offset of the ellpisis is determined. Place the ellpisis into the
  // line box.
  const LayoutUnit ellipsis_inline_offset =
      IsLtr(line_direction_)
          ? ellipsized_child->InlineOffset() + ellipsized_child->inline_size
          : ellipsized_child->InlineOffset() - ellipsis_width_;
  FontHeight ellipsis_metrics;
  DCHECK(ellipsis_font_data_);
  if (ellipsis_font_data_) {
    ellipsis_metrics = ellipsis_font_data_->metrics().GetFontHeight(
        line_style_->GetFontBaseline());
  }

  DCHECK(ellipsis_shape_results_.size());
  const StyleVariant style_variant = use_first_line_style_
                                         ? StyleVariant::kFirstLineEllipsis
                                         : StyleVariant::kStandardEllipsis;
  LayoutUnit current_offset = ellipsis_inline_offset;
  for (const EllipsisShapeResult& ellipsis_shape_result :
       ellipsis_shape_results_) {
    const LayoutUnit inline_size =
        SnappedWidth(ellipsis_shape_result.shape_result->data);
    line_box->AddChild(*ellipsized_layout_object, style_variant,
                       ellipsis_shape_result.shape_result,
                       ellipsis_shape_result.text,
                       LogicalRect(current_offset, -ellipsis_metrics.ascent,
                                   inline_size, ellipsis_metrics.LineHeight()),
                       ellipsis_shape_result.bidi_level);
    current_offset += inline_size;
  }
  return ellipsis_inline_offset;
}

LayoutUnit LineTruncator::TruncateLine(LayoutUnit line_width,
                                       LogicalLineItems* line_box,
                                       InlineLayoutStateStack* box_states) {
  // Shape the ellipsis and compute its inline size.
  SetupEllipsis();

  // Loop children from the logical last to the logical first to determine where
  // to place the ellipsis. Children maybe truncated or moved as part of the
  // process.
  LogicalLineItem* ellipsized_child = nullptr;
  std::optional<LogicalLineItem> truncated_child;
  if (IsLtr(line_direction_)) {
    LogicalLineItem* first_child = line_box->FirstInFlowChild();
    for (LogicalLineItem& child : std::views::reverse(*line_box)) {
      if (EllipsizeChild(line_width, ellipsis_width_, &child == first_child,
                         &child, &truncated_child)) {
        ellipsized_child = &child;
        break;
      }
    }
  } else {
    LogicalLineItem* first_child = line_box->LastInFlowChild();
    for (LogicalLineItem& child : *line_box) {
      if (EllipsizeChild(line_width, ellipsis_width_, &child == first_child,
                         &child, &truncated_child)) {
        ellipsized_child = &child;
        break;
      }
    }
  }

  // Abort if ellipsis could not be placed.
  if (!ellipsized_child) {
    return line_width;
  }

  // Truncate the text fragment if needed.
  if (truncated_child) {
    // In order to preserve layout information before truncated, hide the
    // original fragment and insert a truncated one.
    const uint32_t child_index_to_truncate =
        base::checked_cast<uint32_t>(ellipsized_child - &*line_box->begin());
    line_box->InsertChild(child_index_to_truncate + 1,
                          std::move(*truncated_child));
    box_states->ChildInserted(child_index_to_truncate + 1);
    LogicalLineItem* child_to_truncate = &(*line_box)[child_index_to_truncate];
    ellipsized_child = std::next(child_to_truncate);

    HideChild(child_to_truncate);
    DCHECK_LE(ellipsized_child->inline_size, child_to_truncate->inline_size);
    if (IsRtl(line_direction_)) [[unlikely]] {
      ellipsized_child->rect.offset.inline_offset +=
          child_to_truncate->inline_size - ellipsized_child->inline_size;
    }
  }

  // Create the ellipsis, associating it with the ellipsized child.
  const LayoutUnit ellipsis_inline_offset =
      PlaceEllipsisNextTo(line_box, ellipsized_child);
  return std::max(ellipsis_inline_offset + ellipsis_width_, line_width);
}

void LineTruncator::HideChild(LogicalLineItem* child) {
  DCHECK(child->HasInFlowFragment());

  if (const LayoutResult* layout_result = child->layout_result) {
    // Need to propagate OOF descendants in this inline-block child.
    const auto& fragment =
        To<PhysicalBoxFragment>(layout_result->GetPhysicalFragment());
    if (fragment.HasOutOfFlowPositionedDescendants()) {
      return;
    }

    // Truncate this object. Atomic inline is monolithic.
    LayoutObject* layout_object = fragment.GetMutableLayoutObject();
    DCHECK(layout_object);
    DCHECK(layout_object->IsAtomicInline());
    DCHECK(To<LayoutBox>(layout_object)->IsMonolithic());
    layout_object->SetIsTruncated(true);
    return;
  }

  if (child->inline_item) {
    child->is_hidden_due_to_layout = true;
    return;
  }

  NOTREACHED();
}

// Return the offset to place the ellipsis.
//
// This function may truncate or move the child so that the ellipsis can fit.
bool LineTruncator::EllipsizeChild(
    LayoutUnit line_width,
    LayoutUnit ellipsis_width,
    bool is_first_child,
    LogicalLineItem* child,
    std::optional<LogicalLineItem>* truncated_child) {
  DCHECK(truncated_child && !*truncated_child);

  // Leave out-of-flow children as is.
  if (!child->HasInFlowFragment()) {
    return false;
  }

  // Inline boxes should not be ellipsized. Usually they will be created in the
  // later phase, but empty inline box are already created.
  if (child->IsInlineBox()) {
    return false;
  }

  // Can't place ellipsis if this child is completely outside of the box.
  const LayoutUnit child_inline_offset =
      IsLtr(line_direction_)
          ? child->InlineOffset()
          : line_width - (child->InlineOffset() + child->inline_size);
  LayoutUnit space_for_child = available_width_ - child_inline_offset;
  if (space_for_child <= 0) {
    // This child is outside of the content box, but we still need to hide it.
    // When the box has paddings, this child outside of the content box maybe
    // still inside of the clipping box.
    if (!is_first_child) {
      HideChild(child);
    }
    return false;
  }

  // At least part of this child is in the box.
  // If |child| can fit in the space, truncate this line at the end of |child|.
  space_for_child -= ellipsis_width;
  if (space_for_child >= child->inline_size) {
    return true;
  }

  // If not all of this child can fit, try to truncate.
  if (TruncateChild(space_for_child, is_first_child, *child, truncated_child)) {
    return true;
  }

  // This child is partially in the box, but it can't be truncated to fit. It
  // should not be visible because earlier sibling will be truncated.
  if (!is_first_child) {
    HideChild(child);
  }
  return false;
}

// Truncate the specified child. Returns true if truncated successfully, false
// otherwise.
//
// Note that this function may return true even if it can't fit the child when
// |is_first_child|, because the spec defines that the first character or atomic
// inline-level element on a line must be clipped rather than ellipsed.
// https://drafts.csswg.org/css-ui/#text-overflow
bool LineTruncator::TruncateChild(
    LayoutUnit space_for_child,
    bool is_first_child,
    const LogicalLineItem& child,
    std::optional<LogicalLineItem>* truncated_child) {
  DCHECK(truncated_child && !*truncated_child);

  // If the space is not enough, try the next child.
  if (space_for_child <= 0 && !is_first_child) {
    return false;
  }

  // Only text fragments can be truncated.
  if (!child.shape_result) {
    return is_first_child;
  }

  const fonts::ShapeResult& shape_result = child.shape_result->data;
  const TextOffsetRange original_offset = child.text_offset;
  // Compute the offset to truncate.
  uint32_t offset_to_fit = shape_result.OffsetToFit(
      IsLtr(line_direction_) ? space_for_child.ToFloat()
                             : shape_result.Width() - space_for_child.ToFloat(),
      line_direction_);
  DCHECK_LE(offset_to_fit, original_offset.Length());
  if (!offset_to_fit || offset_to_fit == original_offset.Length()) {
    if (!is_first_child) {
      return false;
    }
    offset_to_fit = !offset_to_fit ? 1 : offset_to_fit - 1;
  }
  *truncated_child =
      TruncateText(child, shape_result, offset_to_fit, line_direction_);
  return true;
}

LogicalLineItem LineTruncator::TruncateText(
    const LogicalLineItem& item,
    const fonts::ShapeResult& shape_result,
    uint32_t offset_to_fit,
    TextDirection direction) {
  const TextOffsetRange new_text_offset =
      direction == shape_result.Direction()
          ? TextOffsetRange(item.StartOffset(),
                            item.StartOffset() + offset_to_fit)
          : TextOffsetRange(item.StartOffset() + offset_to_fit,
                            item.EndOffset());
  DCHECK(item.inline_item);
  return LogicalLineItem(item,
                         ToShared(shape_result.SubRange(new_text_offset.start,
                                                        new_text_offset.end)),
                         new_text_offset);
}

}  // namespace mitto
