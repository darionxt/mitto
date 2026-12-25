// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/inline/ruby_utils.h"

#include <stdlib.h>

#include <algorithm>
#include <set>
#include <string>
#include <string_view>
#include <tuple>

#include "base/check.h"
#include "base/check_op.h"
#include "base/containers/span.h"
#include "base/notreached.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/css/computed_style_base_constants.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/font_description.h"
#include "mitto/fonts/han_kerning.h"
#include "mitto/fonts/layout_locale.h"
#include "mitto/fonts/shape_result.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/logical_rect.h"
#include "mitto/layout/geometry/writing_mode_converter.h"
#include "mitto/layout/inline/inline_box_state.h"
#include "mitto/layout/inline/inline_item_result.h"
#include "mitto/layout/inline/inline_item_result_ruby_column.h"
#include "mitto/layout/inline/inline_node_data.h"
#include "mitto/layout/inline/justification_utils.h"
#include "mitto/layout/inline/line_info.h"
#include "mitto/layout/inline/logical_line_container.h"
#include "mitto/layout/inline/logical_line_item.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/logical_fragment.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/style_font.h"
#include "mitto/text/text_direction.h"
#include "third_party/icu/source/common/unicode/uchar.h"
#include "third_party/icu/source/common/unicode/utf16.h"

namespace mitto {

namespace {

using fonts::HanKerning;
using fonts::HanKerningCharType;
using fonts::ShapeResult;
using fonts::SimpleFontData;
using text::IsLtr;

constexpr float kHanKerningHalf = 0.5f;
constexpr float kHanKerningQuarter = 0.25f;

inline bool IsSpaceForRubyOverhang(UChar32 ch) {
  return u_charType(ch) == U_SPACE_SEPARATOR;
}

// The character at `i`, which goes on to the one after it, or 0 at the end.
UChar32 CodePointAtAndNext(std::u16string_view text, size_t& i) {
  if (i >= text.size()) {
    return 0;
  }
  UChar32 character;
  U16_NEXT(text, i, text.size(), character);
  return character;
}

UChar32 CodePointAtOrZero(std::u16string_view text, size_t i) {
  return CodePointAtAndNext(text, i);
}

// The character before `i`, which goes back to it, or 0 at `start_offset`.
UChar32 CodePointAtAndPrevious(std::u16string_view text,
                               size_t start_offset,
                               size_t& i) {
  if (i <= start_offset) {
    return 0;
  }
  UChar32 character;
  U16_PREV(text, start_offset, i, character);
  return character;
}

// Blink's fonts ask for the type of a UTF-16 code unit too.
char16_t ToCodeUnit(UChar32 character) {
  return static_cast<char16_t>(character);
}

// No character outside of the BMP is a full-width punctuation mark.
bool MaybeHanKerningMiddle(UChar32 character) {
  return U_IS_BMP(character) &&
         fonts::MaybeHanKerningMiddle(ToCodeUnit(character));
}

const SimpleFontData& PrimaryFontOf(const ComputedStyle& style) {
  return style.GetFont()->GetFont().PrimaryFont();
}

LayoutUnit FixedAscentOf(const ComputedStyle& style) {
  return LayoutUnit(
      PrimaryFontOf(style).metrics().FloatAscent(style.GetFontBaseline()));
}

LayoutUnit FixedDescentOf(const ComputedStyle& style) {
  return LayoutUnit(
      PrimaryFontOf(style).metrics().FloatDescent(style.GetFontBaseline()));
}

// The fonts of a text's glyphs.
std::set<const SimpleFontData*> UsedFonts(const ShapeResult& shape_result) {
  std::set<const SimpleFontData*> used_fonts;
  for (const fonts::ShapedRun& run : shape_result.runs()) {
    if (run.font) {
      used_fonts.insert(run.font.get());
    }
  }
  return used_fonts;
}

std::tuple<LayoutUnit, LayoutUnit> AdjustTextOverUnderOffsetsForEmHeight(
    LayoutUnit over,
    LayoutUnit under,
    const ComputedStyle& style,
    const ShapeResult& shape_result) {
  DCHECK_LE(over, under);
  const FontBaseline font_baseline = style.GetFontBaseline();
  const LayoutUnit line_height = under - over;
  const LayoutUnit primary_ascent = FixedAscentOf(style);
  const LayoutUnit primary_descent = line_height - primary_ascent;

  const LayoutUnit kNoDiff = LayoutUnit::Max();
  LayoutUnit over_diff = kNoDiff;
  LayoutUnit under_diff = kNoDiff;
  for (const SimpleFontData* run_font : UsedFonts(shape_result)) {
    const FontHeight normalized_height =
        run_font->NormalizedTypoAscentAndDescent(font_baseline);
    // Floor() is better than Round().  We should not subtract pixels larger
    // than |primary_ascent - em_box.ascent|.
    const LayoutUnit current_over_diff(
        (primary_ascent - normalized_height.ascent)
            .ClampNegativeToZero()
            .Floor());
    const LayoutUnit current_under_diff(
        (primary_descent - normalized_height.descent)
            .ClampNegativeToZero()
            .Floor());
    over_diff = std::min(over_diff, current_over_diff);
    under_diff = std::min(under_diff, current_under_diff);
  }
  if (over_diff == kNoDiff) {
    over_diff = LayoutUnit();
  }
  if (under_diff == kNoDiff) {
    under_diff = LayoutUnit();
  }
  return {over + over_diff, under - under_diff};
}

FontHeight ComputeEmHeight(const LogicalLineItem& line_item) {
  if (line_item.shape_result) {
    const ComputedStyle& style = *line_item.Style();
    const FontBaseline font_baseline = style.GetFontBaseline();
    const FontHeight primary_height =
        PrimaryFontOf(style).metrics().GetFloatFontHeight(font_baseline);
    FontHeight result_height;
    for (const SimpleFontData* run_font :
         UsedFonts(line_item.shape_result->data)) {
      result_height.Unite(
          run_font->NormalizedTypoAscentAndDescent(font_baseline));
    }
    result_height.ascent = std::min(LayoutUnit(result_height.ascent.Ceil()),
                                    primary_height.ascent);
    result_height.descent = std::min(LayoutUnit(result_height.descent.Ceil()),
                                     primary_height.descent);
    result_height.Move(line_item.rect.offset.block_offset +
                       primary_height.ascent);
    return result_height;
  }
  if (line_item.layout_result) {
    const PhysicalFragment& fragment =
        line_item.layout_result->GetPhysicalFragment();
    const ComputedStyle& style = fragment.Style();
    const LayoutUnit inline_size =
        LogicalFragment(style.GetWritingDirection(), fragment).InlineSize();
    if (inline_size && fragment.IsAtomicInline()) {
      const LogicalRect overflow =
          WritingModeConverter(
              {ToLineWritingMode(style.GetWritingMode()), style.Direction()},
              fragment.Size())
              .ToLogical(
                  To<PhysicalBoxFragment>(fragment).ScrollableOverflow());
      // Assume 0 is the baseline.  BlockOffset() is always negative.
      return FontHeight(-overflow.offset.block_offset - line_item.BlockOffset(),
                        overflow.BlockEndOffset() + line_item.BlockOffset());
    }
  }
  return FontHeight();
}

bool IsFullWidthGlyph(const ShapeResult& text_shape_result,
                      const SimpleFontData& font,
                      std::u16string_view text_content,
                      uint32_t text_offset) {
  const UChar32 character = CodePointAtOrZero(text_content, text_offset);
  const uint32_t code_unit_length = U16_LENGTH(character);
  const float end_position = text_shape_result.PositionForOffset(
      text_offset + code_unit_length - text_shape_result.StartIndex());
  const float start_position = text_shape_result.PositionForOffset(
      text_offset - text_shape_result.StartIndex());
  const float glyph_width = std::abs(end_position - start_position);
  const float advance_min =
      static_cast<float>(font.platform_data().size() * .9);
  return glyph_width > advance_min;
}

const fonts::LayoutLocale& LocaleOf(const ComputedStyle& style) {
  return style.GetFont()->GetFont().description().LocaleOrDefault();
}

bool TrimsPunctuation(const ComputedStyle& style) {
  return style.GetFontDescription().text_spacing_trim !=
         fonts::TextSpacingTrim::kSpaceAll;
}

bool CanTrimHanKerningOpen(const ShapeResult& shape_result,
                           const ComputedStyle& style,
                           std::u16string_view text_content,
                           uint32_t text_offset) {
  const UChar32 character = CodePointAtOrZero(text_content, text_offset);
  if (!U_IS_BMP(character) ||
      !fonts::MaybeHanKerningOpen(ToCodeUnit(character))) {
    return false;
  }
  const SimpleFontData& primary_font = PrimaryFontOf(style);
  if (!IsFullWidthGlyph(shape_result, primary_font, text_content,
                        text_offset)) {
    return false;
  }
  if (text_offset == 0 || !TrimsPunctuation(style)) {
    return true;
  }

  const HanKerning::FontData& font_data = primary_font.HanKerningData(
      LocaleOf(style), IsHorizontalTypographicMode(style.GetWritingMode()));
  const HanKerningCharType type =
      HanKerning::GetCharType(ToCodeUnit(character), font_data);
  size_t previous_index = text_offset;
  const UChar32 previous_character =
      CodePointAtAndPrevious(text_content, 0, previous_index);
  const HanKerningCharType previous_type =
      HanKerning::GetCharType(ToCodeUnit(previous_character), font_data);
  return !HanKerning::ShouldKern(type, previous_type);
}

bool CanTrimHanKerningClose(const ShapeResult& shape_result,
                            const ComputedStyle& style,
                            std::u16string_view text_content,
                            uint32_t text_offset) {
  size_t next_index = text_offset;
  const UChar32 character = CodePointAtAndNext(text_content, next_index);
  if (!U_IS_BMP(character) ||
      !fonts::MaybeHanKerningClose(ToCodeUnit(character))) {
    return false;
  }
  const SimpleFontData& primary_font = PrimaryFontOf(style);
  if (!IsFullWidthGlyph(shape_result, primary_font, text_content,
                        text_offset)) {
    return false;
  }
  if (next_index >= text_content.size() || !TrimsPunctuation(style)) {
    return true;
  }

  const HanKerning::FontData& font_data = primary_font.HanKerningData(
      LocaleOf(style), IsHorizontalTypographicMode(style.GetWritingMode()));
  const HanKerningCharType type =
      HanKerning::GetCharType(ToCodeUnit(character), font_data);
  const UChar32 next_character = CodePointAtOrZero(text_content, next_index);
  const HanKerningCharType next_type =
      HanKerning::GetCharType(ToCodeUnit(next_character), font_data);
  return !HanKerning::ShouldKernLast(/*type=*/next_type, /*last_type=*/type);
}

// Whether a ruby column is looked for past an item.
bool IsBesideRubyColumn(InlineItem::InlineItemType type) {
  return type == InlineItem::kOpenTag || type == InlineItem::kCloseTag ||
         type == InlineItem::kCloseRubyColumn ||
         type == InlineItem::kOpenRubyColumn ||
         type == InlineItem::kRubyLinePlaceholder ||
         // For consecutive spaces
         type == InlineItem::kText || type == InlineItem::kControl;
}

std::optional<uint32_t> FindPreviousRubyIndex(const InlineItemResults& items,
                                              uint32_t index) {
  DCHECK_LT(0u, index);
  uint32_t previous_ruby_index = index - 1;
  while (!items[previous_ruby_index].IsRubyColumn()) {
    if (!IsBesideRubyColumn(items[previous_ruby_index].item->Type())) {
      return std::nullopt;
    }
    if (previous_ruby_index-- == 0) {
      return std::nullopt;
    }
  }
  return previous_ruby_index;
}

// Find a previous item other than kOpenTag/kCloseTag.
// Searching items in the logical order doesn't work well with bidi
// reordering. However, it's difficult to compute overhang after bidi
// reordering because it affects line breaking.
uint32_t FindPreviousNonTagIndex(const InlineItemResults& items,
                                 uint32_t ruby_index) {
  DCHECK_LT(0u, ruby_index);
  uint32_t previous_index = ruby_index - 1;
  while ((items[previous_index].item->Type() == InlineItem::kOpenTag ||
          items[previous_index].item->Type() == InlineItem::kCloseTag) &&
         previous_index > 0) {
    --previous_index;
  }
  return previous_index;
}

// Whether the marks of a text are on the side of the line that an annotation
// with `ruby_position` is on.
bool HasEmphasisOnSideOf(const ComputedStyle& text_style,
                         RubyPosition ruby_position) {
  if (text_style.GetTextEmphasisMark() == TextEmphasisMark::kNone) {
    return false;
  }
  return text_style.GetTextEmphasisLineLogicalSide() ==
         (ruby_position == RubyPosition::kOver ? LineLogicalSide::kOver
                                               : LineLogicalSide::kUnder);
}

}  // namespace

RubyItemIndexes ParseRubyInInlineItems(const InlineItems& items,
                                       uint32_t start_item_index) {
  CHECK_LT(start_item_index, items.size());
  CHECK_EQ(items[start_item_index]->Type(), InlineItem::kOpenRubyColumn);
  std::optional<uint32_t> base_end;
  std::optional<uint32_t> annotation_start;
  for (uint32_t i = start_item_index + 1; i < items.size(); ++i) {
    const InlineItem& item = *items[i];
    if (item.Type() == InlineItem::kCloseRubyColumn) {
      DCHECK_EQ(base_end.has_value(), annotation_start.has_value());
      return {.column_start = start_item_index,
              .base_end = base_end.value_or(i),
              .annotation_start = annotation_start,
              .column_end = i};
    }
    if (item.Type() == InlineItem::kOpenTag &&
        item.GetLayoutObject()->IsInlineRubyText()) {
      DCHECK(!base_end);
      DCHECK(!annotation_start);
      base_end = i;
      annotation_start = i;
    } else if (item.Type() == InlineItem::kOpenRubyColumn) {
      i = ParseRubyInInlineItems(items, i).column_end;
    }
  }
  NOTREACHED();
}

AnnotationOverhang GetOverhang(
    LayoutUnit ruby_size,
    const LineInfo& base_line,
    const HeapValueVector<LineInfo>& annotation_line_list,
    const LineInfo& line_info,
    uint32_t ruby_index) {
  AnnotationOverhang overhang;
  const ComputedStyle& base_line_style = base_line.LineStyle();

  const ERubyAlign ruby_align = base_line_style.RubyAlign();
  switch (ruby_align) {
    case ERubyAlign::kSpaceBetween:
      return overhang;
    case ERubyAlign::kStart:
    case ERubyAlign::kSpaceAround:
    case ERubyAlign::kCenter:
      break;
  }
  LayoutUnit half_width_of_annotation_font;
  for (const LineInfo& annotation_line : annotation_line_list) {
    if (annotation_line.Width() == ruby_size) {
      half_width_of_annotation_font =
          LayoutUnit(annotation_line.LineStyle().FontSize() / 2);
      break;
    }
  }
  if (half_width_of_annotation_font == LayoutUnit()) {
    return overhang;
  }
  const LayoutUnit space = ruby_size - base_line.Width();
  if (space <= LayoutUnit()) {
    return overhang;
  }

  const std::optional<LayoutUnit> ruby_base_inset =
      ComputeRubyBaseInset(space, base_line);
  if (base_line_style.RubyOverhang() != ERubyOverhang::kSpaces) {
    if (ruby_align == ERubyAlign::kStart) {
      overhang.end = std::min(space, half_width_of_annotation_font);
      return overhang;
    }
    if (!ruby_base_inset.has_value()) {
      return overhang;
    }
    overhang.start = std::min(*ruby_base_inset, half_width_of_annotation_font);
    overhang.end = overhang.start;

    return overhang;
  }

  // Handle 'ruby-overhang: spaces' from here.

  if (ruby_index == 0) {
    // Handle an edge case for crbug.com/520181855
    if (!ruby_base_inset.has_value()) {
      return overhang;
    }
    overhang.end = (ruby_align == ERubyAlign::kStart)
                       ? std::min(space, half_width_of_annotation_font)
                       : *ruby_base_inset;
    return overhang;
  }

  const InlineItemResults& items = line_info.Results();
  std::optional<uint32_t> previous_index =
      FindPreviousNonTagIndex(items, ruby_index);

  // Find a previous ruby column to avoid overlapping annotations.
  LayoutUnit previous_ruby_overhang_end;
  if (const std::optional<uint32_t> previous_ruby_index =
          FindPreviousRubyIndex(items, ruby_index)) {
    previous_ruby_overhang_end =
        items[*previous_ruby_index].ruby_column->end_overhang;
  }

  LayoutUnit space_overhang;
  LayoutUnit previous_item_inline_size_sum;
  uint32_t space_start_offset = 0;
  const std::u16string& text_content = line_info.ItemsData().text_content;
  while (true) {
    const InlineItemResult& previous_item = items[*previous_index];
    previous_item_inline_size_sum += previous_item.inline_size;
    // Handled space separators and control items.
    // - Preserved white space
    // - No-break space (U+00A0)
    // - Other space separators
    const TextOffsetRange& previous_item_text_offset =
        previous_item.TextOffset();
    if (previous_item.item->Type() == InlineItem::kControl) {
      space_overhang += previous_item.inline_size;
      space_start_offset = previous_item_text_offset.start;
    } else if (previous_item.item->Type() == InlineItem::kText) {
      space_start_offset = previous_item_text_offset.end;
      while (space_start_offset > previous_item_text_offset.start) {
        size_t previous_space_start_offset = space_start_offset;
        const UChar32 previous_character = CodePointAtAndPrevious(
            text_content, previous_item_text_offset.start,
            previous_space_start_offset);
        if (!IsSpaceForRubyOverhang(previous_character)) {
          break;
        }
        space_start_offset = static_cast<uint32_t>(previous_space_start_offset);
      }

      if (space_start_offset == previous_item_text_offset.end) {
        // There are no space characters.
        break;
      }
      if (space_start_offset == previous_item_text_offset.start) {
        // All characters are spaces.
        space_overhang += previous_item.inline_size;
      } else {
        if (const auto& shape_result = previous_item.item->TextShapeResult()) {
          // Some characters are spaces.
          space_overhang += LayoutUnit(
              shape_result->data
                  .SubRange(space_start_offset, previous_item_text_offset.end)
                  .Width());
        }
        break;
      }
    } else {
      // There are no control and text.
      break;
    }

    if (*previous_index == 0) {
      previous_index = std::nullopt;
      break;
    }
    --*previous_index;
  }

  LayoutUnit kerning_overhang;
  if (previous_index) {
    const InlineItemResult& previous_item = items[*previous_index];
    if (previous_item.item->Type() == InlineItem::kText &&
        space_start_offset > previous_item.TextOffset().start) {
      const ComputedStyle& previous_item_style = previous_item.item->Style();
      size_t last_non_space_index = space_start_offset;
      const UChar32 last_non_space_character =
          CodePointAtAndPrevious(text_content, 0, last_non_space_index);
      const LayoutUnit font_size(previous_item_style.FontSize());
      if (CanTrimHanKerningClose(previous_item.item->TextShapeResult()->data,
                                 previous_item_style, text_content,
                                 static_cast<uint32_t>(last_non_space_index))) {
        kerning_overhang = LayoutUnit(font_size * kHanKerningHalf);
      } else if (MaybeHanKerningMiddle(last_non_space_character)) {
        kerning_overhang = LayoutUnit(font_size * kHanKerningQuarter);
      }
    }
  }

  if (!ruby_base_inset.has_value()) {
    return overhang;
  }
  if (ruby_align == ERubyAlign::kStart) {
    overhang.end = std::min(space, *ruby_base_inset * 2);
    return overhang;
  }
  overhang.start =
      std::min(*ruby_base_inset, space_overhang + kerning_overhang);
  overhang.start =
      std::min(previous_item_inline_size_sum - previous_ruby_overhang_end,
               overhang.start);
  overhang.end = *ruby_base_inset;
  return overhang;
}

AnnotationOverhang GetOverhang(const InlineItemResult& item,
                               const LineInfo& line_info,
                               uint32_t ruby_index) {
  DCHECK(item.IsRubyColumn());
  const InlineItemResultRubyColumn& column = *item.ruby_column;
  return GetOverhang(item.inline_size, column.base_line,
                     column.annotation_line_list, line_info, ruby_index);
}

bool CanApplyStartOverhang(const LineInfo& line_info,
                           uint32_t ruby_index,
                           const ComputedStyle& ruby_style,
                           LayoutUnit& start_overhang) {
  if (start_overhang <= LayoutUnit()) {
    return false;
  }
  const InlineItemResults& items = line_info.Results();
  // Requires at least the ruby item and the previous item.
  if (ruby_index < 1) {
    return false;
  }
  const InlineItemResult& previous_item =
      items[FindPreviousNonTagIndex(items, ruby_index)];
  if (ruby_style.RubyOverhang() == ERubyOverhang::kSpaces &&
      previous_item.item->Type() == InlineItem::kControl) {
    return true;
  }
  if (previous_item.item->Type() != InlineItem::kText) {
    return false;
  }
  const ComputedStyle& previous_item_style = previous_item.item->Style();
  if (previous_item_style.FontSize() > ruby_style.FontSize()) {
    return false;
  }
  if (HasEmphasisOnSideOf(previous_item_style, ruby_style.GetRubyPosition())) {
    return false;
  }
  if (ruby_style.RubyOverhang() == ERubyOverhang::kSpaces) {
    const std::u16string& text_content = line_info.ItemsData().text_content;
    size_t previous_character_index = previous_item.TextOffset().end;
    const UChar32 previous_character =
        CodePointAtAndPrevious(text_content, previous_item.TextOffset().start,
                               previous_character_index);
    return IsSpaceForRubyOverhang(previous_character) ||
           CanTrimHanKerningClose(
               previous_item.item->TextShapeResult()->data, previous_item_style,
               text_content, static_cast<uint32_t>(previous_character_index)) ||
           MaybeHanKerningMiddle(previous_character);
  }
  start_overhang = std::min(start_overhang, previous_item.inline_size / 2);
  return true;
}

LayoutUnit CommitPendingEndOverhang(const InlineItem& text_item,
                                    const ShapeResult& shape_result,
                                    LineInfo* line_info) {
  DCHECK(line_info);
  InlineItemResults& items = *line_info->MutableResults();
  if (items.empty()) {
    return LayoutUnit();
  }
  DCHECK(text_item.Type() == InlineItem::kText ||
         text_item.Type() == InlineItem::kControl);
  size_t i = items.size() - 1;
  bool has_previous_text_or_control = false;
  while (!items[i].IsRubyColumn()) {
    const InlineItem::InlineItemType type = items[i].item->Type();
    if (!IsBesideRubyColumn(type)) {
      return LayoutUnit();
    }
    if (type == InlineItem::kText || type == InlineItem::kControl) {
      has_previous_text_or_control = true;
    }
    if (i-- == 0) {
      return LayoutUnit();
    }
  }
  InlineItemResult& column_item = items[i];
  if (column_item.pending_end_overhang <= LayoutUnit()) {
    return LayoutUnit();
  }
  const ComputedStyle& column_base_line_style =
      column_item.ruby_column->base_line.LineStyle();
  if (column_base_line_style.RubyOverhang() != ERubyOverhang::kSpaces &&
      (has_previous_text_or_control ||
       text_item.Type() == InlineItem::kControl)) {
    return LayoutUnit();
  }
  if (column_base_line_style.FontSize() < text_item.Style().FontSize()) {
    return LayoutUnit();
  }
  if (HasEmphasisOnSideOf(text_item.Style(),
                          column_base_line_style.GetRubyPosition())) {
    return LayoutUnit();
  }

  InlineItemResult& end_item =
      column_item.ruby_column->base_line.MutableResults()->back();

  if (column_base_line_style.RubyOverhang() != ERubyOverhang::kSpaces) {
    // Ideally we should refer to inline_size of |text_item| instead of the
    // width of the InlineItem's ShapeResult. However it's impossible to compute
    // inline_size of |text_item| before calling BreakText(), and BreakText()
    // requires precise |position_| which takes |end_overhang| into account.
    const LayoutUnit text_inline_size(shape_result.Width());
    const LayoutUnit end_overhang =
        std::min(column_item.pending_end_overhang, text_inline_size / 2);
    end_item.margins.inline_end -= end_overhang;
    column_item.pending_end_overhang = LayoutUnit();
    return end_overhang;
  }

  // Handle 'ruby-overhang: spaces'
  const LayoutUnit item_inline_size(shape_result.Width());
  LayoutUnit end_overhang;
  bool is_exhausted = false;
  if (text_item.Type() == InlineItem::kControl) {
    end_overhang = std::min(item_inline_size, column_item.pending_end_overhang);
    column_item.pending_end_overhang -= end_overhang;
  } else {
    DCHECK_EQ(text_item.Type(), InlineItem::kText);
    const std::u16string& text_content = line_info->ItemsData().text_content;
    uint32_t space_end = text_item.StartOffset();
    while (space_end < text_item.EndOffset()) {
      size_t next_space_end = space_end;
      if (!IsSpaceForRubyOverhang(
              CodePointAtAndNext(text_content, next_space_end))) {
        break;
      }
      space_end = static_cast<uint32_t>(next_space_end);
    }

    LayoutUnit space_overhang;
    if (space_end == text_item.EndOffset()) {
      space_overhang = item_inline_size;
    } else {
      space_overhang = LayoutUnit(
          shape_result.SubRange(text_item.StartOffset(), space_end).Width());
    }

    LayoutUnit kerning_overhang;
    if (space_end < text_item.EndOffset()) {
      const LayoutUnit font_size(text_item.Style().FontSize());
      if (CanTrimHanKerningOpen(shape_result, text_item.Style(), text_content,
                                space_end)) {
        kerning_overhang = LayoutUnit(font_size * kHanKerningHalf);
      } else if (MaybeHanKerningMiddle(
                     CodePointAtOrZero(text_content, space_end))) {
        kerning_overhang = LayoutUnit(font_size * kHanKerningQuarter);
      }
    }

    end_overhang = std::min(column_item.pending_end_overhang,
                            space_overhang + kerning_overhang);

    if (space_end < text_item.EndOffset()) {
      is_exhausted = true;
    } else {
      column_item.pending_end_overhang -= end_overhang;
    }
  }

  column_item.ruby_column->end_overhang += end_overhang;
  if (is_exhausted) {
    column_item.pending_end_overhang = LayoutUnit();
  }
  end_item.margins.inline_end -= end_overhang;
  return end_overhang;
}

std::pair<LayoutUnit, LayoutUnit> ApplyRubyAlign(LayoutUnit available_line_size,
                                                 bool on_start_edge,
                                                 bool on_end_edge,
                                                 LineInfo& line_info) {
  DCHECK(line_info.IsRubyBase() || line_info.IsRubyText());
  const LayoutUnit space = available_line_size - line_info.WidthForAlignment();
  if (space <= LayoutUnit()) {
    return {LayoutUnit(), LayoutUnit()};
  }

  const bool is_ltr = IsLtr(line_info.BaseDirection());
  ETextAlign text_align = line_info.TextAlign();
  switch (line_info.LineStyle().RubyAlign()) {
    case ERubyAlign::kSpaceAround:
      // We respect to the text-align value as ever if ruby-align is the
      // initial value.
      break;
    case ERubyAlign::kSpaceBetween:
      on_start_edge = true;
      on_end_edge = true;
      text_align = ETextAlign::kJustify;
      break;
    case ERubyAlign::kStart:
      return is_ltr ? std::make_pair(LayoutUnit(), space)
                    : std::make_pair(space, LayoutUnit());
    case ERubyAlign::kCenter:
      return {space / 2, space / 2};
  }

  // Handle `space-around` and `space-between`.
  if (text_align == ETextAlign::kJustify) {
    JustificationTarget target;
    if (on_start_edge && on_end_edge) {
      // Switch to `space-between` if this needs to align both edges.
      target = JustificationTarget::kNormal;
    } else if (line_info.IsRubyBase()) {
      target = JustificationTarget::kRubyBase;
    } else {
      DCHECK(line_info.IsRubyText());
      target = JustificationTarget::kRubyText;
    }
    const std::optional<LayoutUnit> inset =
        ApplyJustification(space, target, &line_info);
    // https://drafts.csswg.org/css-ruby/#line-edge
    if (inset) {
      if (on_start_edge && !on_end_edge) {
        return {LayoutUnit(), *inset * 2};
      }
      if (!on_start_edge && on_end_edge) {
        return {*inset * 2, LayoutUnit()};
      }
      return {*inset, *inset};
    }
    if (on_start_edge && !on_end_edge) {
      return {LayoutUnit(), space};
    }
    if (!on_start_edge && on_end_edge) {
      return {space, LayoutUnit()};
    }
    return {space / 2, space / 2};
  }

  if (text_align == ETextAlign::kStart) {
    text_align = is_ltr ? ETextAlign::kLeft : ETextAlign::kRight;
  } else if (text_align == ETextAlign::kEnd) {
    text_align = is_ltr ? ETextAlign::kRight : ETextAlign::kLeft;
  }
  switch (text_align) {
    case ETextAlign::kLeft:
    case ETextAlign::kWebkitLeft:
      return {LayoutUnit(), space};

    case ETextAlign::kRight:
    case ETextAlign::kWebkitRight:
      return {space, LayoutUnit()};

    case ETextAlign::kCenter:
    case ETextAlign::kWebkitCenter:
      return {space / 2, space / 2};

    case ETextAlign::kStart:
    case ETextAlign::kEnd:
    case ETextAlign::kJustify:
    case ETextAlign::kMatchParent:
      break;
  }
  NOTREACHED();
}

AnnotationMetrics ComputeAnnotationOverflow(
    const LogicalLineItems& logical_line,
    const FontHeight& line_box_metrics,
    LayoutUnit line_font_size,
    std::optional<FontHeight> annotation_metrics) {
  // Min/max position of content and annotations, ignoring line-height.
  // They are distance from the line box top.
  const LayoutUnit line_over;
  LayoutUnit content_over = line_over + line_box_metrics.ascent;
  LayoutUnit content_under = content_over;

  bool has_over_annotation = false;
  bool has_under_annotation = false;
  bool has_over_emphasis = false;
  bool has_under_emphasis = false;

  const LayoutUnit line_under = line_over + line_box_metrics.LineHeight();
  for (const LogicalLineItem& item : logical_line) {
    if (!item.HasInFlowFragment()) {
      continue;
    }
    if (item.IsControl() || item.IsRubyLinePlaceholder()) {
      continue;
    }
    const LayoutUnit text_box_over =
        line_box_metrics.ascent + item.BlockOffset();
    const LayoutUnit text_box_under =
        line_box_metrics.ascent + item.BlockEndOffset();
    LayoutUnit item_over = text_box_over;
    LayoutUnit item_under = text_box_under;
    const ComputedStyle* const style = item.Style();
    if (item.shape_result) {
      if (style) {
        std::tie(item_over, item_under) = AdjustTextOverUnderOffsetsForEmHeight(
            item_over, item_under, *style, item.shape_result->data);
      }
    } else {
      if (item.IsAtomicInline()) {
        item_under = ComputeEmHeight(item).LineHeight();
      } else if (item.IsInlineBox()) {
        continue;
      }
    }

    if (style && style->GetTextEmphasisMark() != TextEmphasisMark::kNone) {
      const LayoutUnit emphasis_mark_height =
          InlineBoxState::ComputeEmphasisMarkOutsets(*style).LineHeight();
      if (style->GetTextEmphasisLineLogicalSide() == LineLogicalSide::kOver) {
        item_over = text_box_over -
                    (emphasis_mark_height + item.annotation_metrics.ascent);
        has_over_emphasis = true;
      } else {
        item_under = text_box_under + emphasis_mark_height +
                     item.annotation_metrics.descent;
        has_under_emphasis = true;
      }
    }
    content_over = std::min(content_over, item_over);
    content_under = std::max(content_under, item_under);
  }

  if (annotation_metrics) {
    if (annotation_metrics->ascent) {
      content_over = std::min(
          content_over, line_box_metrics.ascent - annotation_metrics->ascent);
      has_over_annotation = true;
    }
    if (annotation_metrics->descent) {
      content_under = std::max(
          content_under, line_box_metrics.ascent + annotation_metrics->descent);
      has_under_annotation = true;
    }
  }

  // Probably this is an empty line. We should secure font-size space.
  if (content_under - content_over < line_font_size) {
    const LayoutUnit half_leading =
        ((line_box_metrics.LineHeight() - line_font_size) / 2)
            .ClampNegativeToZero();
    content_over = line_over + half_leading;
    content_under = line_under - half_leading;
  }

  // With some fonts, text fragment sizes can exceed line-height.
  // We'd like to set overflow only if we have annotations.
  if (content_over < line_over && !has_over_annotation && !has_over_emphasis) {
    content_over = line_over;
  }
  if (content_under > line_under && !has_under_annotation &&
      !has_under_emphasis) {
    content_under = line_under;
  }

  return {.overflow_over = (line_over - content_over).ClampNegativeToZero(),
          .overflow_under = (content_under - line_under).ClampNegativeToZero(),
          .space_over = (content_over - line_over).ClampNegativeToZero(),
          .space_under = (line_under - content_under).ClampNegativeToZero()};
}

// ================================================================

void UpdateRubyColumnInlinePositions(
    const LogicalLineItems& line_items,
    LayoutUnit inline_size,
    HeapValueVector<cppgc::Member<LogicalRubyColumn>>& column_list) {
  for (const auto& column : column_list) {
    LayoutUnit inline_offset;
    const uint32_t start_index = column->start_index;
    CHECK_LE(start_index, line_items.size());
    if (start_index < line_items.size()) {
      inline_offset = line_items[start_index].rect.offset.inline_offset;
    } else if (line_items.size() > 0) {
      const LogicalLineItem& last_item = line_items[start_index - 1];
      inline_offset = last_item.rect.offset.inline_offset +
                      last_item.rect.InlineEndOffset();
    } else {
      inline_offset = inline_size;
    }
    column->annotation_items->MoveInInlineDirection(inline_offset);
    column->state_stack.MoveBoxDataInInlineDirection(inline_offset);
    UpdateRubyColumnInlinePositions(*column->annotation_items, inline_size,
                                    column->RubyColumnList());
  }
}

void SetTextEmphasisAnnotationMetrics(
    const HeapValueVector<cppgc::Member<LogicalRubyColumn>>& column_list,
    LogicalLineItems& line_box) {
  for (uint32_t index = 0; index < line_box.size(); ++index) {
    LogicalLineItem& item = line_box[index];
    if (!item.IsItemType(InlineItem::kText)) {
      continue;
    }
    const ComputedStyle* const style = item.Style();
    if (!style || style->GetTextEmphasisMark() == TextEmphasisMark::kNone) {
      continue;
    }

    const LogicalRubyColumn* matched_column = nullptr;
    for (const auto& column : column_list) {
      if (column->start_index <= index && index < column->EndIndex()) {
        matched_column = column.Get();
        break;
      }
    }

    const LayoutUnit over_initial = -FixedAscentOf(*style);
    const LayoutUnit under_initial = FixedDescentOf(*style);

    LayoutUnit over = over_initial;
    LayoutUnit under = under_initial;
    if (item.shape_result) {
      std::tie(over, under) = AdjustTextOverUnderOffsetsForEmHeight(
          over, under, *style, item.shape_result->data);
    }

    if (matched_column) {
      if (matched_column->layout_annotation_metrics.ascent) {
        over = -matched_column->layout_annotation_metrics.ascent;
      }
      if (matched_column->layout_annotation_metrics.descent) {
        under = matched_column->layout_annotation_metrics.descent;
      }
    }
    item.annotation_metrics = {over_initial - over, under - under_initial};
  }

  for (const auto& column : column_list) {
    if (column->annotation_items) {
      SetTextEmphasisAnnotationMetrics(column->RubyColumnList(),
                                       *column->annotation_items);
    }
  }
}

// ================================================================

namespace {

FontHeight ComputeLogicalLineEmHeight(const LogicalLineItems& line_items) {
  FontHeight height;
  for (const LogicalLineItem& item : line_items) {
    height.Unite(ComputeEmHeight(item));
  }
  return height;
}

FontHeight ComputeLogicalLineEmHeight(const LogicalLineItems& line_items,
                                      base::span<const uint32_t> index_list) {
  if (index_list.empty()) {
    return ComputeLogicalLineEmHeight(line_items);
  }
  FontHeight height;
  for (const uint32_t index : index_list) {
    height.Unite(ComputeEmHeight(line_items[index]));
  }
  return height;
}

// The emphasis mark height (outsets) of an item, or zero if it has no mark.
FontHeight ComputeEmphasisHeight(const LogicalLineItem& item) {
  if (!item.HasInFlowFragment()) {
    return FontHeight();
  }
  const ComputedStyle* const style = item.Style();
  if (!style || style->GetTextEmphasisMark() == TextEmphasisMark::kNone) {
    return FontHeight();
  }
  return InlineBoxState::ComputeEmphasisMarkOutsets(*style);
}

// Computes the maximum emphasis mark heights (outsets) among all items in
// `line_items` that have a text-emphasis mark applied.
FontHeight ComputeEmphasisHeights(const LogicalLineItems& line_items) {
  FontHeight heights;
  for (const LogicalLineItem& item : line_items) {
    heights.Unite(ComputeEmphasisHeight(item));
  }
  return heights;
}

}  // namespace

RubyBlockPositionCalculator::RubyBlockPositionCalculator() = default;
RubyBlockPositionCalculator::~RubyBlockPositionCalculator() = default;

RubyBlockPositionCalculator& RubyBlockPositionCalculator::GroupLines(
    const ColumnList& column_list) {
  HandleRubyLine(EnsureRubyLine(RubyLevel()), column_list);
  return *this;
}

FontHeight RubyBlockPositionCalculator::HandleRubyLine(
    const RubyLine& current_ruby_line,
    const ColumnList& column_list) {
  if (column_list.empty()) {
    return FontHeight();
  }

  HeapValueVector<AnnotationDepth> depth_stack;
  FontHeight max_annotation_metrics;
  for (size_t i = 0; i < column_list.size(); ++i) {
    // Push depth values with zeros.  Actual depths are fixed on closing this
    // ruby column.
    depth_stack.push_back(AnnotationDepth{.column = column_list[i]});

    // Close this ruby column and parent ruby columns which are not parents of
    // the next column. Blink looks at the end of this one alone.
    if (i + 1 < column_list.size() &&
        column_list[i]->EndIndex() > column_list[i + 1]->start_index) {
      continue;
    }
    while (!depth_stack.empty()) {
      AnnotationDepth closing_depth = depth_stack.back();
      RubyLevel annotation_level = current_ruby_line.Level();
      const bool is_over =
          closing_depth.column->ruby_position == RubyPosition::kOver;
      annotation_level.push_back(is_over ? ++closing_depth.over_depth
                                         : --closing_depth.under_depth);
      RubyLine& annotation_line = EnsureRubyLine(annotation_level);
      annotation_line.Append(*closing_depth.column);
      FontHeight closing_metrics = HandleRubyLine(
          annotation_line, closing_depth.column->RubyColumnList());
      annotation_line.MaybeRecordBaseIndexes(*closing_depth.column);

      LayoutUnit annotation_height;
      if (closing_depth.column->annotation_items) {
        annotation_height =
            ComputeLogicalLineEmHeight(*closing_depth.column->annotation_items)
                .LineHeight();
      }
      if (is_over) {
        closing_metrics.ascent += annotation_height;
      } else {
        closing_metrics.descent += annotation_height;
      }
      closing_depth.column->annotation_metrics = closing_metrics;
      max_annotation_metrics.Unite(closing_metrics);

      depth_stack.pop_back();
      if (!depth_stack.empty()) {
        AnnotationDepth& parent_depth = depth_stack.back();
        parent_depth.over_depth =
            std::max(parent_depth.over_depth, closing_depth.over_depth);
        parent_depth.under_depth =
            std::min(parent_depth.under_depth, closing_depth.under_depth);
      }
    }
  }
  CHECK(depth_stack.empty());
  return max_annotation_metrics;
}

RubyBlockPositionCalculator::RubyLine*
RubyBlockPositionCalculator::FindRubyLine(const RubyLevel& level) const {
  // We do linear search because ruby_lines_ typically has only two items.
  for (const auto& line : ruby_lines_) {
    if (line->Level() == level) {
      return line.Get();
    }
  }
  return nullptr;
}

RubyBlockPositionCalculator::RubyLine&
RubyBlockPositionCalculator::EnsureRubyLine(const RubyLevel& level) {
  if (RubyLine* const line = FindRubyLine(level)) {
    return *line;
  }
  ruby_lines_.push_back(bindings::MakeGarbageCollected<RubyLine>(level));
  return *ruby_lines_.back();
}

const RubyBlockPositionCalculator::RubyLine*
RubyBlockPositionCalculator::FindRubyLineOf(
    const LogicalRubyColumn& column) const {
  if (column.annotation_items) {
    for (const auto& line : ruby_lines_) {
      if (line->ContainsColumn(&column)) {
        return line.Get();
      }
    }
  }
  return nullptr;
}

RubyBlockPositionCalculator& RubyBlockPositionCalculator::PlaceLines(
    const LogicalLineItems& base_line_items,
    const FontHeight& line_box_metrics) {
  DCHECK(!ruby_lines_.empty()) << "This must be called after GroupLines().";
  annotation_metrics_ = FontHeight();

  RubyLine* const root = BuildTree();
  CHECK(root);
  const FontHeight total_subtree_metrics =
      ComputeRelativeOffsets(*root, base_line_items, line_box_metrics);
  ComputeOffsetsFromBase(*root, LayoutUnit());

  if (!root->OverChildren().empty()) {
    annotation_metrics_.ascent = total_subtree_metrics.ascent;
  }
  if (!root->UnderChildren().empty()) {
    annotation_metrics_.descent = total_subtree_metrics.descent;
  }
  return *this;
}

RubyBlockPositionCalculator& RubyBlockPositionCalculator::AddLinesTo(
    LogicalLineContainer& line_container) {
  DCHECK(!annotation_metrics_.IsEmpty())
      << "This must be called after PlaceLines().";
  for (const auto& ruby_line : ruby_lines_) {
    ruby_line->AddLinesTo(line_container);
  }
  return *this;
}

FontHeight RubyBlockPositionCalculator::AnnotationMetrics() const {
  DCHECK(!annotation_metrics_.IsEmpty())
      << "This must be called after PlaceLines().";
  return annotation_metrics_;
}

void RubyBlockPositionCalculator::UpdateColumnLayoutAnnotationMetrics(
    const ColumnList& column_list) const {
  for (const auto& column : column_list) {
    UpdateColumnLayoutAnnotationMetrics(*column, LayoutUnit());
  }
}

void RubyBlockPositionCalculator::UpdateColumnLayoutAnnotationMetrics(
    LogicalRubyColumn& column,
    LayoutUnit base_offset) const {
  LayoutUnit child_base_offset = base_offset;
  if (const RubyLine* const associated_line = FindRubyLineOf(column)) {
    child_base_offset = associated_line->Offset();
  }

  for (const auto& sub_column : column.RubyColumnList()) {
    UpdateColumnLayoutAnnotationMetrics(*sub_column, child_base_offset);
  }

  LayoutUnit min_offset = LayoutUnit::Max();
  LayoutUnit max_offset = LayoutUnit::Min();

  AccumulateColumnOffsets(column, min_offset, max_offset);

  FontHeight new_metrics;
  if (min_offset != LayoutUnit::Max()) {
    new_metrics.ascent = base_offset - min_offset;
  }
  if (max_offset != LayoutUnit::Min()) {
    new_metrics.descent = max_offset - base_offset;
  }
  column.layout_annotation_metrics = new_metrics;
}

void RubyBlockPositionCalculator::AccumulateColumnOffsets(
    const LogicalRubyColumn& column,
    LayoutUnit& min_offset,
    LayoutUnit& max_offset) const {
  if (const RubyLine* const associated_line = FindRubyLineOf(column)) {
    const RubyLevel& level = associated_line->Level();
    FontHeight metrics = ComputeLogicalLineEmHeight(*column.annotation_items);
    metrics += ComputeEmphasisHeights(*column.annotation_items);

    if (!level.empty() && level[0] > 0) {
      min_offset = std::min(min_offset, -metrics.ascent);
    } else if (!level.empty() && level[0] < 0) {
      max_offset = std::max(max_offset, metrics.descent);
    }
  }

  for (const auto& sub_column : column.RubyColumnList()) {
    AccumulateColumnOffsets(*sub_column, min_offset, max_offset);
  }
}

RubyBlockPositionCalculator::RubyLine*
RubyBlockPositionCalculator::BuildTree() {
  for (const auto& line : ruby_lines_) {
    if (line->IsBaseLevel()) {
      continue;
    }
    RubyLevel parent_level = line->Level();
    const int32_t last_level = parent_level.back();
    parent_level.pop_back();
    if (RubyLine* const parent = FindRubyLine(parent_level)) {
      if (last_level > 0) {
        parent->AddOverChild(line.Get());
      } else {
        parent->AddUnderChild(line.Get());
      }
    }
  }

  for (const auto& line : ruby_lines_) {
    line->SortChildren();
  }

  return FindRubyLine(RubyLevel());
}

FontHeight RubyBlockPositionCalculator::ComputeRelativeOffsets(
    RubyLine& node,
    const LogicalLineItems& base_line_items,
    const FontHeight& line_box_metrics) {
  FontHeight node_metrics;
  if (node.IsBaseLevel()) {
    if (!node.OverChildren().empty()) {
      node_metrics = ComputeLogicalLineEmHeight(
          base_line_items, node.OverChildren().front()->BaseIndexList());
    } else if (!node.UnderChildren().empty()) {
      node_metrics = ComputeLogicalLineEmHeight(
          base_line_items, node.UnderChildren().front()->BaseIndexList());
    }
    if (!node_metrics.LineHeight()) {
      node_metrics = line_box_metrics;
    }
  } else {
    node_metrics = node.UpdateMetrics();
  }

  LayoutUnit subtree_ascent = node_metrics.ascent;
  LayoutUnit subtree_descent = node_metrics.descent;
  const FontHeight node_emphasis =
      node.ComputeLevelEmphasisHeights(base_line_items);

  if (!node.OverChildren().empty()) {
    LayoutUnit current_offset = -node_metrics.ascent;
    size_t i = 0;

    // 1. Own annotations
    for (; i < node.OverChildren().size(); ++i) {
      RubyLine& child = *node.OverChildren()[i];
      if (child.Level().size() <= node.Level().size()) {
        break;
      }
      const FontHeight child_subtree_metrics =
          ComputeRelativeOffsets(child, base_line_items, line_box_metrics);
      const LayoutUnit child_relative_offset =
          current_offset - child_subtree_metrics.descent;
      child.SetRelativeOffset(child_relative_offset);
      current_offset = child_relative_offset - child_subtree_metrics.ascent;
    }

    // 1.5. Include own annotations in subtree ascent
    subtree_ascent = std::max(subtree_ascent, -current_offset);

    // 2. Node's emphasis
    LayoutUnit emphasis_top_with_anno = LayoutUnit::Max();
    if (i > 0) {
      const FontHeight emphasis_with_anno =
          node.ComputeParentEmphasisHeightsForChild(*node.OverChildren()[i - 1],
                                                    base_line_items);
      emphasis_top_with_anno = current_offset - emphasis_with_anno.ascent;
    }
    const LayoutUnit emphasis_top_without_anno =
        -node_metrics.ascent - node_emphasis.ascent;
    const LayoutUnit emphasis_top =
        std::min(emphasis_top_with_anno, emphasis_top_without_anno);
    subtree_ascent = std::max(subtree_ascent, -emphasis_top);

    // 3. Higher-level annotations
    for (; i < node.OverChildren().size(); ++i) {
      RubyLine& child = *node.OverChildren()[i];
      const FontHeight child_subtree_metrics =
          ComputeRelativeOffsets(child, base_line_items, line_box_metrics);
      const FontHeight parent_emphasis_for_child =
          node.ComputeParentEmphasisHeightsForChild(child, base_line_items);

      const LayoutUnit child_bottom =
          current_offset - parent_emphasis_for_child.ascent;
      const LayoutUnit child_relative_offset =
          child_bottom - child_subtree_metrics.descent;
      child.SetRelativeOffset(child_relative_offset);
      current_offset = child_relative_offset - child_subtree_metrics.ascent;

      subtree_ascent = std::max(subtree_ascent, -current_offset);
    }
  } else {
    subtree_ascent += node_emphasis.ascent;
  }

  if (!node.UnderChildren().empty()) {
    LayoutUnit current_offset = node_metrics.descent;
    size_t i = 0;

    // 1. Own annotations
    for (; i < node.UnderChildren().size(); ++i) {
      RubyLine& child = *node.UnderChildren()[i];
      if (child.Level().size() <= node.Level().size()) {
        break;
      }
      const FontHeight child_subtree_metrics =
          ComputeRelativeOffsets(child, base_line_items, line_box_metrics);
      const LayoutUnit child_relative_offset =
          current_offset + child_subtree_metrics.ascent;
      child.SetRelativeOffset(child_relative_offset);
      current_offset = child_relative_offset + child_subtree_metrics.descent;
    }

    // 1.5. Include own annotations in subtree descent
    subtree_descent = std::max(subtree_descent, current_offset);

    // 2. Node's emphasis
    LayoutUnit emphasis_bottom_with_anno = LayoutUnit::Min();
    if (i > 0) {
      const FontHeight emphasis_with_anno =
          node.ComputeParentEmphasisHeightsForChild(
              *node.UnderChildren()[i - 1], base_line_items);
      emphasis_bottom_with_anno = current_offset + emphasis_with_anno.descent;
    }
    const LayoutUnit emphasis_bottom_without_anno =
        node_metrics.descent + node_emphasis.descent;
    const LayoutUnit emphasis_bottom =
        std::max(emphasis_bottom_with_anno, emphasis_bottom_without_anno);
    subtree_descent = std::max(subtree_descent, emphasis_bottom);

    // 3. Higher-level annotations
    for (; i < node.UnderChildren().size(); ++i) {
      RubyLine& child = *node.UnderChildren()[i];
      const FontHeight child_subtree_metrics =
          ComputeRelativeOffsets(child, base_line_items, line_box_metrics);
      const FontHeight parent_emphasis_for_child =
          node.ComputeParentEmphasisHeightsForChild(child, base_line_items);

      const LayoutUnit child_top =
          current_offset + parent_emphasis_for_child.descent;
      const LayoutUnit child_relative_offset =
          child_top + child_subtree_metrics.ascent;
      child.SetRelativeOffset(child_relative_offset);
      current_offset = child_relative_offset + child_subtree_metrics.descent;

      subtree_descent = std::max(subtree_descent, current_offset);
    }
  } else {
    subtree_descent += node_emphasis.descent;
  }

  return {subtree_ascent, subtree_descent};
}

void RubyBlockPositionCalculator::ComputeOffsetsFromBase(
    RubyLine& node,
    LayoutUnit parent_offset_from_base) {
  const LayoutUnit offset_from_base =
      parent_offset_from_base + node.RelativeOffset();
  node.SetOffset(offset_from_base);
  node.MoveInBlockDirection(offset_from_base);

  for (const auto& child : node.OverChildren()) {
    ComputeOffsetsFromBase(*child, offset_from_base);
  }
  for (const auto& child : node.UnderChildren()) {
    ComputeOffsetsFromBase(*child, offset_from_base);
  }
}

// ================================================================

RubyBlockPositionCalculator::RubyLine::RubyLine(const RubyLevel& level)
    : level_(level) {}
RubyBlockPositionCalculator::RubyLine::~RubyLine() = default;

void RubyBlockPositionCalculator::RubyLine::Trace(
    cppgc::Visitor* visitor) const {
  visitor->Trace(column_list_);
  visitor->Trace(over_children_);
  visitor->Trace(under_children_);
}

void RubyBlockPositionCalculator::RubyLine::SortChildren() {
  const auto depth = [](const cppgc::Member<RubyLine>& line) {
    return abs(line->Level().back());
  };
  std::ranges::sort(over_children_, {}, depth);
  std::ranges::sort(under_children_, {}, depth);
}

void RubyBlockPositionCalculator::RubyLine::Append(
    LogicalRubyColumn& logical_column) {
  column_list_.push_back(&logical_column);
}

void RubyBlockPositionCalculator::RubyLine::MaybeRecordBaseIndexes(
    const LogicalRubyColumn& logical_column) {
  if (IsFirstOverLevel() || IsFirstUnderLevel()) {
    base_index_list_.reserve(base_index_list_.size() + logical_column.size);
    for (uint32_t item_index = logical_column.start_index;
         item_index < logical_column.EndIndex(); ++item_index) {
      base_index_list_.push_back(item_index);
    }
  }
}

FontHeight RubyBlockPositionCalculator::RubyLine::UpdateMetrics() {
  DCHECK(metrics_.IsEmpty());
  metrics_ = FontHeight();
  for (const auto& column : column_list_) {
    const auto margins = column->state_stack.AnnotationBoxBlockAxisMargins();
    if (!margins.has_value()) {
      metrics_.Unite(ComputeLogicalLineEmHeight(*column->annotation_items));
      continue;
    }
    // A placeholder item is at [0] in LTR, but it's not at [0] in RTL.
    for (const LogicalLineItem& item : *column->annotation_items) {
      if (item.IsPlaceholder()) {
        metrics_.Unite({-item.BlockOffset() + margins->first,
                        item.BlockEndOffset() + margins->second});
        break;
      }
    }
  }
  return metrics_;
}

void RubyBlockPositionCalculator::RubyLine::MoveInBlockDirection(
    LayoutUnit offset) {
  for (const auto& column : column_list_) {
    column->annotation_items->MoveInBlockDirection(offset);
    column->state_stack.MoveBoxDataInBlockDirection(offset);
  }
}

void RubyBlockPositionCalculator::RubyLine::AddLinesTo(
    LogicalLineContainer& line_container) const {
  if (IsBaseLevel()) {
    return;
  }
  for (const auto& column : column_list_) {
    line_container.AddAnnotation(metrics_, *column->annotation_items);
  }
}

FontHeight RubyBlockPositionCalculator::RubyLine::ComputeLevelEmphasisHeights(
    const LogicalLineItems& base_line_items) const {
  if (IsBaseLevel()) {
    return ComputeEmphasisHeights(base_line_items);
  }
  FontHeight heights;
  for (const auto& column : column_list_) {
    if (column->annotation_items) {
      heights.Unite(ComputeEmphasisHeights(*column->annotation_items));
    }
  }
  return heights;
}

FontHeight
RubyBlockPositionCalculator::RubyLine::ComputeParentEmphasisHeightsForChild(
    const RubyLine& child,
    const LogicalLineItems& base_line_items) const {
  if (!IsBaseLevel()) {
    return ComputeLevelEmphasisHeights(base_line_items);
  }
  FontHeight heights;
  if (!child.BaseIndexList().empty()) {
    for (const uint32_t index : child.BaseIndexList()) {
      if (index < base_line_items.size()) {
        heights.Unite(ComputeEmphasisHeight(base_line_items[index]));
      }
    }
    return heights;
  }
  for (const auto& column : child.column_list_) {
    for (uint32_t i = column->start_index;
         i < std::min(column->EndIndex(), base_line_items.size()); ++i) {
      heights.Unite(ComputeEmphasisHeight(base_line_items[i]));
    }
  }
  return heights;
}

bool RubyBlockPositionCalculator::RubyLine::ContainsColumn(
    const LogicalRubyColumn* column) const {
  return std::ranges::any_of(column_list_, [column](const auto& member) {
    return member.Get() == column;
  });
}

// ================================================================

void RubyBlockPositionCalculator::AnnotationDepth::Trace(
    cppgc::Visitor* visitor) const {
  visitor->Trace(column);
}

}  // namespace mitto
