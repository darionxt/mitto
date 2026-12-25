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
#include "mitto/layout/inline/inline_item_result_ruby_column.h"
#include "mitto/layout/inline/inline_node_data.h"
#include "mitto/layout/inline/line_info.h"
#include "mitto/layout/inline/logical_line_item.h"
#include "mitto/style/computed_style.h"
#include "mitto/text/text_direction.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

namespace {

constexpr char16_t kObjectReplacementCharacter = 0xFFFC;
// The texts of `text-combine-upright` justify as an ideograph.
constexpr char16_t kTextCombineItemMarker = 0x3042;  // HIRAGANA LETTER A
constexpr char16_t kBaseShorterRubyMarker = kObjectReplacementCharacter;

void SetupJustificationOpportunity(const InlineItemResults& results,
                                   uint32_t end_offset,
                                   TextDirection base_direction,
                                   std::u16string_view line_text,
                                   fonts::ShapeResultExpansion& spacing);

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
  } else if (item_result.IsRubyColumn()) {
    const LineInfo& base_line = item_result.ruby_column->base_line;
    if (item_result.inline_size > base_line.Width()) {
      // Don't justify base-shorter rubies.
      spacing.CountOpportunities(method, kBaseShorterRubyMarker);
      return;
    }
    const InlineItemResults& base_results = base_line.Results();
    if (base_results.empty()) {
      return;
    }
    SetupJustificationOpportunity(
        base_results, std::min(base_results.back().EndOffset(), end_offset),
        base_line.BaseDirection(), line_text, spacing);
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
    } else if (item_result.IsRubyColumn()) {
      LineInfo& base_line = item_result.ruby_column->base_line;
      if (item_result.inline_size == base_line.Width()) {
        last_glyph_spacing =
            JustifyResults(spacing, *base_line.MutableResults());
        base_line.SetWidth(base_line.AvailableWidth(),
                           base_line.ComputeWidth());
        item_result.inline_size =
            std::max(item_result.inline_size, base_line.Width());
        item_result.ruby_column->last_base_glyph_spacing = LayoutUnit(
            TextRunLayoutUnit::FromRawValue(last_glyph_spacing).ToFloat());
      } else {
        last_glyph_spacing = 0;
        const auto [raw_spacing_before, raw_spacing_after] =
            spacing.ComputeExpansion(method, kBaseShorterRubyMarker);
        // A base-shorter ruby following a cursive script character can have
        // non-zero spacing_before. Currently we just shift the ruby by
        // spacing_before, and don't change the ruby annotation width.
        const LayoutUnit spacing_before =
            TextRunLayoutUnit::FromRawValue(raw_spacing_before)
                .To<LayoutUnit>();
        item_result.inline_size += spacing_before;
        item_result.spacing_before = spacing_before;
        // ShapeResultExpansion doesn't ask for adding space to
        // kBaseShorterRubyMarker, which is OBJECT REPLACEMENT CHARACTER, and
        // asks for adding space to the next item instead.
        DCHECK_EQ(raw_spacing_after, 0);
      }
    }
  }
  return last_glyph_spacing;
}

class ExpandableItemsFinder {
  CPPGC_STACK_ALLOCATED();

 public:
  void Find(base::span<LogicalLineItem> items) {
    for (LogicalLineItem& item : items) {
      if ((item.shape_result && HasGlyphs(item.shape_result->data)) ||
          item.layout_result) {
        last_item_ = &item;
        if (!first_item_) {
          first_item_ = &item;
        }
      } else if (item.IsRubyLinePlaceholder()) {
        last_placeholder_item_ = &item;
        if (!first_placeholder_item_) {
          first_placeholder_item_ = &item;
        }
      }
    }
  }

  LogicalLineItem* FirstExpandable() const {
    return first_item_ ? first_item_ : first_placeholder_item_;
  }
  LogicalLineItem* LastExpandable() const {
    return last_item_ ? last_item_ : last_placeholder_item_;
  }

 private:
  static bool HasGlyphs(const fonts::ShapeResult& shape_result) {
    return std::ranges::any_of(shape_result.runs(), [](const auto& run) {
      return !run.glyphs.empty();
    });
  }

  // The first or the last LogicalLineItem which has a ShapeResult or is an
  // atomic-inline.
  LogicalLineItem* first_item_ = nullptr;
  LogicalLineItem* last_item_ = nullptr;
  // The first or the last kRubyLinePlaceholder.
  LogicalLineItem* first_placeholder_item_ = nullptr;
  LogicalLineItem* last_placeholder_item_ = nullptr;
};

void ApplyLeftAndRightExpansion(LayoutUnit left_expansion,
                                LayoutUnit right_expansion,
                                LogicalLineItem& item) {
  if (item.shape_result) {
    fonts::ShapeResult shape_result = item.shape_result->data;
    shape_result.ApplyLeadingExpansion(
        left_expansion.To<TextRunLayoutUnit>().RawValue());
    shape_result.ApplyTrailingExpansion(
        right_expansion.To<TextRunLayoutUnit>().RawValue());
    item.inline_size += left_expansion + right_expansion;
    item.shape_result =
        base::MakeRefCounted<const base::RefCountedData<fonts::ShapeResult>>(
            std::move(shape_result));
  } else if (item.layout_result) {
    item.inline_size += left_expansion + right_expansion;
    item.rect.offset.inline_offset += left_expansion;
  } else {
    DCHECK(item.IsRubyLinePlaceholder());
    item.inline_size += left_expansion + right_expansion;
    item.margin_line_left += left_expansion;
  }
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
  const auto set_up = [&](fonts::ShapeResultExpansion& spacing,
                          LayoutUnit expansion) {
    SetupJustificationOpportunity(line_info.Results(), end_offset,
                                  line_info.BaseDirection(), line_text,
                                  spacing);
    // Not To(), which shifts in 32 bits and overflows from 32768 pixels on.
    spacing.SetExpansion(InlineLayoutUnit(expansion).RawValue());
  };
  std::optional<fonts::ShapeResultExpansion> spacing(std::in_place, line_text);
  set_up(*spacing, space);
  const bool is_ruby = target == JustificationTarget::kRubyText ||
                       target == JustificationTarget::kRubyBase;
  if (!spacing->HasExpansion()) {
    if (is_ruby) {
      return space / 2;
    }
    return std::nullopt;
  }

  LayoutUnit inset;
  if (is_ruby) {
    const uint32_t count =
        std::min(spacing->OpportunityCount(),
                 static_cast<uint32_t>(LayoutUnit::Max().Floor()));
    // Inset the ruby base/text by half the inter-ideograph expansion amount.
    inset = space / (count + 1);
    // For ruby text,  inset it by no more than a full-width ruby character on
    // each side.
    if (target == JustificationTarget::kRubyText) {
      inset = std::min(LayoutUnit(2 * line_info.LineStyle().FontSize()), inset);
    }
    spacing.emplace(line_text);
    set_up(*spacing, space - inset);
  }

  if (results) {
    DCHECK_EQ(&line_info.Results(), results);
    JustifyResults(*spacing, *results);
  }
  return inset / 2;
}

}  // namespace

std::optional<LayoutUnit> ApplyJustification(LayoutUnit space,
                                             JustificationTarget target,
                                             LineInfo* line_info) {
  return ApplyJustificationInternal(space, target, *line_info,
                                    line_info->MutableResults());
}

std::optional<LayoutUnit> ComputeRubyBaseInset(LayoutUnit space,
                                               const LineInfo& line_info) {
  DCHECK(line_info.IsRubyBase());
  return ApplyJustificationInternal(space, JustificationTarget::kRubyBase,
                                    line_info, nullptr);
}

bool ApplyLeftAndRightExpansion(LayoutUnit left_expansion,
                                LayoutUnit right_expansion,
                                base::span<LogicalLineItem> items) {
  if (!left_expansion && !right_expansion) {
    return true;
  }
  ExpandableItemsFinder finder;
  finder.Find(items);
  LogicalLineItem* const first_expandable = finder.FirstExpandable();
  LogicalLineItem* const last_expandable = finder.LastExpandable();
  if (first_expandable && last_expandable) {
    ApplyLeftAndRightExpansion(left_expansion, LayoutUnit(), *first_expandable);
    ApplyLeftAndRightExpansion(LayoutUnit(), right_expansion, *last_expandable);
    return true;
  }
  return false;
}

}  // namespace mitto
