// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/inline/justification_utils.h"

#include <stdint.h>

#include <algorithm>
#include <ranges>
#include <string_view>
#include <utility>

#include "base/check_op.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/fonts/shape_result.h"
#include "mitto/fonts/shape_result_expansion.h"
#include "mitto/layout/inline/inline_item.h"
#include "mitto/layout/inline/inline_item_result.h"
#include "mitto/layout/inline/inline_node_data.h"
#include "mitto/layout/inline/line_info.h"
#include "mitto/style/computed_style.h"
#include "mitto/text/text_direction.h"

namespace mitto {

namespace {

constexpr char16_t kObjectReplacementCharacter = 0xFFFC;
// The texts of `text-combine-upright` justify as an ideograph.
constexpr char16_t kTextCombineItemMarker = 0x3042;  // HIRAGANA LETTER A

char16_t AtomicInlineMarker(const InlineItem& item) {
  return item.IsTextCombine() ? kTextCombineItemMarker
                              : kObjectReplacementCharacter;
}

TextJustify GetTextJustify(const InlineItemResult& item_result) {
  if (!item_result.item->GetLayoutObject()) {
    // We can't justify items without LayoutObject such as control characters
    // and anonymous ruby containers.
    return TextJustify::kNone;
  }
  return item_result.item->Style().GetTextJustify();
}

// Blink's ShapeResultSpacing keeps the line's text, which the places of an
// item are counted in; here it comes as `line_text`.
//
// Blink also counts the places of a ruby column's base, and gives a ruby whose
// base is shorter one place.
void SetupItemJustificationOpportunity(const InlineItemResult& item_result,
                                       uint32_t end_offset,
                                       TextDirection base_direction,
                                       std::u16string_view line_text,
                                       fonts::ShapeResultExpansion& spacing) {
  if (item_result.StartOffset() >= end_offset) {
    return;
  }
  if (item_result.has_only_pre_wrap_trailing_spaces) {
    return;
  }
  const TextJustify method = GetTextJustify(item_result);
  if (item_result.shape_result) {
    const fonts::ShapeResult& shape_result = item_result.shape_result->data;
    const uint32_t start_index = shape_result.StartIndex();
    spacing.CountOpportunities(
        method,
        line_text.substr(
            start_index,
            std::min(shape_result.EndIndex(), end_offset) - start_index),
        base_direction);
  } else if (item_result.item->Type() == InlineItem::kAtomicInline) {
    spacing.CountOpportunities(method, AtomicInlineMarker(*item_result.item));
  }
}

// Setup a ShapeResultSpacing without serializing a line text.
void SetupJustificationOpportunity(const InlineItemResults& results,
                                   uint32_t end_offset,
                                   TextDirection base_direction,
                                   std::u16string_view line_text,
                                   fonts::ShapeResultExpansion& spacing) {
  if (results.empty()) {
    return;
  }
  if (IsRtl(base_direction)) {
    // Handle items in the reversed order. Justification is applied before
    // BiDi reorder.
    if (results.back().hyphen) {
      spacing.CountOpportunities(GetTextJustify(results.back()),
                                 results.back().hyphen.Text(), base_direction);
    }
    for (const InlineItemResult& item_result : std::views::reverse(results)) {
      SetupItemJustificationOpportunity(item_result, end_offset, base_direction,
                                        line_text, spacing);
    }
  } else {
    for (const InlineItemResult& item_result : results) {
      SetupItemJustificationOpportunity(item_result, end_offset, base_direction,
                                        line_text, spacing);
    }
    if (results.back().hyphen) {
      spacing.CountOpportunities(GetTextJustify(results.back()),
                                 results.back().hyphen.Text(), base_direction);
    }
  }
}

// This function returns spacing amount on the right of the last glyph.
// It's zero if the last item is an atomic-inline.
//
// An item's glyphs may be those of its whole text, which the item and the
// lines that take all of it share, so the expansion goes into a copy.
int32_t JustifyResults(fonts::ShapeResultExpansion& spacing,
                       InlineItemResults& results) {
  int32_t last_glyph_spacing = 0;
  for (InlineItemResult& item_result : results) {
    if (item_result.has_only_pre_wrap_trailing_spaces) {
      break;
    }
    const TextJustify method = GetTextJustify(item_result);
    if (item_result.shape_result) {
      fonts::ShapeResult shape_result = item_result.shape_result->data;
      DCHECK_EQ(shape_result.NumCharacters(), item_result.Length());
      last_glyph_spacing = shape_result.ApplyExpansion(
          method, spacing,
          static_cast<int32_t>(item_result.StartOffset()) -
              static_cast<int32_t>(shape_result.StartIndex()));
      // Blink's ShapeResult::SnappedWidth(), rounded up to a layout unit.
      item_result.inline_size =
          LayoutUnit::FromRawValue(shape_result.LayoutWidth());
      if (item_result.is_hyphenated) [[unlikely]] {
        item_result.inline_size += item_result.hyphen.InlineSize();
      }
      item_result.shape_result =
          base::MakeRefCounted<const base::RefCountedData<fonts::ShapeResult>>(
              std::move(shape_result));
    } else if (item_result.item->Type() == InlineItem::kAtomicInline) {
      last_glyph_spacing = 0;
      // The spacing before the texts of `text-combine-upright` is not zero
      // after a character that is not of CJK. See "text-combine-justify.html".
      const auto [raw_spacing_before, raw_spacing_after] =
          spacing.ComputeExpansion(method,
                                   AtomicInlineMarker(*item_result.item));
      const TextRunLayoutUnit spacing_before =
          TextRunLayoutUnit::FromRawValue(raw_spacing_before);
      const TextRunLayoutUnit spacing_after =
          TextRunLayoutUnit::FromRawValue(raw_spacing_after);
      // Blink adds the two in floats, as a LayoutUnit adds a finer unit.
      item_result.inline_size +=
          static_cast<float>(spacing_before + spacing_after);
      item_result.spacing_before = spacing_before.To<LayoutUnit>();
    }
  }
  return last_glyph_spacing;
}

std::optional<LayoutUnit> ApplyJustificationInternal(
    LayoutUnit space,
    JustificationTarget target,
    const LineInfo& line_info,
    InlineItemResults* results) {
  // Empty lines should align to start.
  if (line_info.IsEmptyLine()) {
    return std::nullopt;
  }

  // Justify the end of visible text, ignoring preserved trailing spaces.
  const uint32_t end_offset = line_info.EndOffsetForJustify();

  // If this line overflows, fallback to 'text-align: start'.
  if (space <= 0) {
    return std::nullopt;
  }

  // Can't justify an empty string.
  if (end_offset == line_info.StartOffset()) {
    return std::nullopt;
  }

  // Construct the line text to compute spacing for.
  const std::u16string_view text_content = line_info.ItemsData().text_content;
  const std::u16string_view line_text =
      end_offset == line_info.EndTextOffset()
          ? text_content
          // Cut text_content at end_offset because
          // ShapeResult::ApplyExpansion() calls
          // ShapeResultSpacing with an index over end_offset.
          : text_content.substr(0, end_offset);
  if (line_text.empty()) {
    return std::nullopt;
  }

  // Compute the spacing to justify.
  // Blink's ExpansionSetup counts the places and then tells the space, which
  // drops a place at the end of the line; SetExpansion() does that here.
  fonts::ShapeResultExpansion spacing(line_text);
  SetupJustificationOpportunity(line_info.Results(), end_offset,
                                line_info.BaseDirection(), line_text, spacing);
  spacing.SetExpansion(space.To<InlineLayoutUnit>().RawValue());
  if (!spacing.HasExpansion()) {
    return std::nullopt;
  }

  if (results) {
    DCHECK_EQ(&line_info.Results(), results);
    JustifyResults(spacing, *results);
  }
  return LayoutUnit();
}

}  // namespace

std::optional<LayoutUnit> ApplyJustification(LayoutUnit space,
                                             JustificationTarget target,
                                             LineInfo* line_info) {
  return ApplyJustificationInternal(space, target, *line_info,
                                    line_info->MutableResults());
}

}  // namespace mitto
