// Copyright 2016 The Chromium Authors
// Copyright 2023 The Chromium Authors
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

#include "mitto/layout/inline/inline_items_builder.h"

#include <algorithm>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "base/containers/span.h"
#include "base/notreached.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/element.h"
#include "mitto/layout/inline/inline_node_data.h"
#include "mitto/layout/layout_counter.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/layout/layout_text.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/counter_style.h"
#include "mitto/text/text_offset_map.h"

namespace mitto {

namespace {

constexpr char16_t kTab = u'\t';
constexpr char16_t kLineFeed = u'\n';
constexpr char16_t kFormFeed = u'\f';
constexpr char16_t kCarriageReturn = u'\r';
constexpr char16_t kSpace = u' ';
constexpr char16_t kZeroWidthSpace = u'\u200B';
constexpr char16_t kZeroWidthNonJoiner = u'\u200C';
constexpr char16_t kLeftToRightEmbedding = u'\u202A';
constexpr char16_t kRightToLeftEmbedding = u'\u202B';
constexpr char16_t kPopDirectionalFormatting = u'\u202C';
constexpr char16_t kLeftToRightOverride = u'\u202D';
constexpr char16_t kRightToLeftOverride = u'\u202E';
constexpr char16_t kLeftToRightIsolate = u'\u2066';
constexpr char16_t kRightToLeftIsolate = u'\u2067';
constexpr char16_t kFirstStrongIsolate = u'\u2068';
constexpr char16_t kPopDirectionalIsolate = u'\u2069';
constexpr char16_t kObjectReplacementCharacter = u'\uFFFC';

bool IsCollapsibleSpace(char16_t character) {
  return character == kSpace || character == kLineFeed || character == kTab ||
         character == kCarriageReturn;
}

// Characters needing a separate control item than other text items.
// It makes the line breaker easier to handle.
bool IsControlItemCharacter(char16_t character) {
  return character == kLineFeed || character == kTab ||
         // Make ZWNJ a control character so that it can prevent kerning.
         character == kZeroWidthNonJoiner ||
         // Ignore carriage return and form feed.
         // https://drafts.csswg.org/css-text-3/#white-space-processing
         // https://github.com/w3c/csswg-drafts/issues/855
         //
         // Include them here to avoid shaping these glyphs, and to help the
         // line breaker to ignore them.
         character == kCarriageReturn || character == kFormFeed;
}

// Whether the character may read from the right to the left, or asks for it.
bool MaybeBidiRtl(char16_t character) {
  return character >= 0x0590 &&
         // The builder may emit it.
         character != kZeroWidthSpace &&
         // General Punctuation such as curly quotes.
         !(character >= 0x2010 && character <= 0x2029) &&
         // CJK etc., up to Surrogate Pairs.
         !(character >= 0x206A && character <= 0xD7FF) &&
         // Common in CJK.
         character < 0xFF00;
}

}  // namespace

// A part of a text after `text-transform`, with how many characters of the
// original one each of its characters stands for.
class InlineItemsBuilder::TransformedString {
  CPPGC_STACK_ALLOCATED();

 public:
  // Without a map, each stands for one.
  explicit TransformedString(std::u16string_view view,
                             base::span<const uint32_t> length_map = {})
      : view_(view), length_map_(length_map) {
    DCHECK(length_map.empty() || length_map.size() == view.size());
  }

  std::u16string_view View() const { return view_; }
  base::span<const uint32_t> LengthMap() const { return length_map_; }
  uint32_t Length() const { return base::checked_cast<uint32_t>(view_.size()); }

  TransformedString Substring(uint32_t start, uint32_t end) const {
    return TransformedString(view_.substr(start, end - start),
                             length_map_.empty()
                                 ? length_map_
                                 : length_map_.subspan(start, end - start));
  }

 private:
  const std::u16string_view view_;
  const base::span<const uint32_t> length_map_;
};

InlineItemsBuilder::InlineItemsBuilder(InlineItems& items)
    : InlineItemsBuilder(items, /*is_text_combine=*/false) {}

InlineItemsBuilder::InlineItemsBuilder(InlineItems& items, bool is_text_combine)
    : InlineItemsBuilder(items,
                         is_text_combine,
                         /*is_svg_text=*/false,
                         /*svg_chunk_offsets=*/nullptr) {}

InlineItemsBuilder::InlineItemsBuilder(
    InlineItems& items,
    const HeapValueVector<SvgTextChunkOffsets>* svg_chunk_offsets)
    : InlineItemsBuilder(items,
                         /*is_text_combine=*/false,
                         /*is_svg_text=*/true,
                         svg_chunk_offsets) {}

InlineItemsBuilder::InlineItemsBuilder(
    InlineItems& items,
    bool is_text_combine,
    bool is_svg_text,
    const HeapValueVector<SvgTextChunkOffsets>* svg_chunk_offsets)
    : items_(items),
      is_text_combine_(is_text_combine),
      is_svg_text_(is_svg_text),
      svg_chunk_offsets_(svg_chunk_offsets) {
  DCHECK(items.empty());
}

InlineItemsBuilder::~InlineItemsBuilder() {
  DCHECK(bidi_context_.empty());
  DCHECK(boxes_.empty());
}

uint32_t InlineItemsBuilder::TextLength() const {
  return base::checked_cast<uint32_t>(text_.size());
}

// Determine whether a newline should be removed or not.
// CSS Text, Segment Break Transformation Rules
// https://drafts.csswg.org/css-text-3/#line-break-transform
bool InlineItemsBuilder::ShouldRemoveNewline(size_t length,
                                             std::u16string_view after) const {
  // Remove if either before/after the newline is zeroWidthSpaceCharacter.
  return (length && text_[length - 1] == kZeroWidthSpace) ||
         after.starts_with(kZeroWidthSpace);
}

InlineItem* InlineItemsBuilder::LastItemToCollapseWith() const {
  for (size_t i = items_.size(); i; --i) {
    InlineItem* const item = items_[i - 1];
    if (item->EndCollapseType() != InlineItem::kOpaqueToCollapsing) {
      return item;
    }
  }
  return nullptr;
}

void InlineItemsBuilder::MoveItemsAfter(const InlineItem& item, int32_t delta) {
  for (size_t i = items_.size(); items_[i - 1] != &item; --i) {
    InlineItem& moved = *items_[i - 1];
    moved.SetOffset(moved.StartOffset() + delta, moved.EndOffset() + delta);
  }
}

InlineItem& InlineItemsBuilder::AppendItem(InlineItem::InlineItemType type,
                                           uint32_t start,
                                           LayoutObject* layout_object) {
  auto* const item = bindings::MakeGarbageCollected<InlineItem>(
      type, start, TextLength(), layout_object);
  items_.push_back(item);
  return *item;
}

InlineItem& InlineItemsBuilder::AppendTextItem(
    const TransformedString& string,
    LayoutText& layout_text,
    InlineItem::InlineItemType type) {
  const uint32_t start = TextLength();
  AppendTransformedString(string);
  is_block_level_ = false;
  return AppendItem(type, start, &layout_text);
}

void InlineItemsBuilder::AppendEmptyTextItem(LayoutText& layout_text) {
  InlineItem& item = AppendItem(InlineItem::kText, TextLength(), &layout_text);
  item.SetEndCollapseType(InlineItem::kOpaqueToCollapsing);
  item.SetIsEmptyItem(true);
  item.SetIsBlockLevel(true);
}

void InlineItemsBuilder::AppendText(LayoutText& layout_text) {
  const OffsetMappingBuilder::SourceScope scope(mapping_builder_, &layout_text);
  if (layout_text.IsWordBreak()) {
    if (is_text_combine_) [[unlikely]] {
      // The texts of `text-combine-upright: all` make no chances of a break,
      // but a <wbr> breaks the line there even with `overflow-wrap: normal`
      // and `word-break: keep-all`.
      Append(InlineItem::kText, kZeroWidthSpace, &layout_text);
      return;
    }
    AppendBreakOpportunity(layout_text);
    return;
  }
  const std::u16string& text = layout_text.TransformedText();
  const bool is_symbol = layout_text.Symbol() != SymbolMarker::kNone;
  // The text of one symbol has one character, and in a marker a suffix.
  if (is_symbol && layout_text.IsCounter() && text.size() > 1) {
    AppendSymbolsOfCounter(To<LayoutCounter>(layout_text));
    return;
  }
  std::vector<uint32_t> length_map;
  if (const text::TextOffsetMap* const offset_map =
          layout_text.GetTextOffsetMap()) {
    length_map = offset_map->CreateLengthMap(
        base::checked_cast<uint32_t>(layout_text.OriginalText().size()),
        base::checked_cast<uint32_t>(text.size()));
  }
  AppendText(TransformedString(text, length_map), layout_text);
  if (is_symbol) {
    SetIsSymbolMarker();
  }
}

void InlineItemsBuilder::AppendSymbolsOfCounter(LayoutCounter& counter) {
  // The text must be in the following form:
  // Symbol, separator, symbol, separator, symbol, ...
  // `text-transform` may have made the separators longer. Chrome still goes by
  // their length before that, and shows symbols for characters of their rest.
  const std::u16string_view text = counter.TransformedText();
  const std::u16string separator =
      counter.Counter().Separator().value_or(std::u16string());
  for (size_t i = 0; i < text.size(); ++i) {
    if (i && !separator.empty()) {
      AppendText(TransformedString(separator), counter);
      i += separator.size();
      if (i >= text.size()) {
        break;
      }
    }
    AppendText(TransformedString(text.substr(i, 1)), counter);
    SetIsSymbolMarker();
  }
}

void InlineItemsBuilder::SetIsSymbolMarker() {
  // A line break in the suffix of a counter style is an item of its own.
  if (InlineItem& item = *items_.back(); item.Type() == InlineItem::kText) {
    item.SetTextType(TextItemType::kSymbolMarker);
  }
}

void InlineItemsBuilder::AppendText(const TransformedString& string,
                                    LayoutText& layout_text) {
  if (!string.Length()) {
    AppendEmptyTextItem(layout_text);
    return;
  }
  RestoreTrailingCollapsibleSpaceIfRemoved();

  if (svg_chunk_offsets_ && AppendTextChunks(string, layout_text)) {
    return;
  }
  const ComputedStyle& style = layout_text.Style();
  if (style.ShouldPreserveWhiteSpaces()) {
    AppendPreserveWhitespace(string, layout_text);
  } else if (style.ShouldPreserveBreaks() && !is_text_combine_ &&
             !is_svg_text_ && !ruby_nesting_level_) {
    AppendPreserveNewline(string, layout_text);
  } else {
    AppendCollapseWhitespace(string, layout_text);
  }
}

bool InlineItemsBuilder::AppendTextChunks(const TransformedString& string,
                                          LayoutText& layout_text) {
  const base::span<const SvgTextChunkOffsets> chunks =
      svg_chunk_offsets_->AsSpan();
  const auto found = std::ranges::find(
      chunks, &layout_text,
      [](const SvgTextChunkOffsets& chunk) { return chunk.layout_text.Get(); });
  if (found == chunks.end()) {
    return false;
  }
  const auto append = [&](uint32_t start, uint32_t end) {
    if (start >= end) {
      return;
    }
    const TransformedString chunk = string.Substring(start, end);
    if (layout_text.Style().ShouldPreserveWhiteSpaces()) {
      AppendPreserveWhitespace(chunk, layout_text);
    } else {
      AppendCollapseWhitespace(chunk, layout_text);
    }
  };
  uint32_t start = 0;
  for (const uint32_t offset : found->offsets) {
    // The offset is one of the node, whose text a `text-transform` can make
    // shorter.
    uint32_t end = std::min(offset, string.Length());
    // Or longer: then it can be within what one character became. The chunk
    // starts with that character.
    while (end < string.Length() && !string.LengthMap().empty() &&
           !string.LengthMap()[end]) {
      --end;
    }
    append(start, end);
    ExitAndEnterSvgTextChunk(layout_text);
    start = end;
  }
  append(start, string.Length());
  return true;
}

void InlineItemsBuilder::AppendTransformedString(
    const TransformedString& string) {
  text_ += string.View();
  const base::span<const uint32_t> lengths = string.LengthMap();
  if (lengths.empty()) {
    mapping_builder_.AppendIdentityMapping(string.Length());
    return;
  }

  // 1 followed by 0+     => expanded
  // 2 or larger          => shrink
  // 1+ not followed by 0 => identity
  uint32_t identity_length = 0;
  const auto append_identity = [&] {
    if (identity_length) {
      mapping_builder_.AppendIdentityMapping(identity_length);
      identity_length = 0;
    }
  };
  for (size_t i = 0; i < lengths.size();) {
    const uint32_t dom_length = lengths[i];
    // The map does not start with 0.
    CHECK_NE(dom_length, 0u);
    uint32_t text_content_length = 1;
    for (++i; i < lengths.size() && !lengths[i]; ++i) {
      ++text_content_length;
    }
    if (dom_length == 1 && text_content_length == 1) {
      ++identity_length;
      continue;
    }
    append_identity();
    mapping_builder_.AppendVariableMapping(dom_length, text_content_length);
  }
  append_identity();
}

void InlineItemsBuilder::AppendCollapseWhitespace(
    const TransformedString& string,
    LayoutText& layout_text) {
  const std::u16string_view view = string.View();
  DCHECK(!view.empty());

  // This algorithm segments the input string at the collapsible space, and
  // process collapsible space run and non-space run alternately.
  uint32_t offset = 0;
  // Moves to the end of the collapsible spaces. Returns whether this space run
  // contains a newline or not, because it changes the collapsing behavior.
  const auto skip_spaces = [&] {
    bool has_newline = false;
    for (; offset < view.size() && IsCollapsibleSpace(view[offset]); ++offset) {
      has_newline |= view[offset] == kLineFeed;
    }
    return has_newline;
  };
  // Appends a space for a run of `length`, or none if it collapses entirely.
  const auto append_spaces = [&](uint32_t length, bool insert_space) {
    if (insert_space) {
      text_ += kSpace;
      mapping_builder_.AppendIdentityMapping(1);
      --length;
    }
    if (length) {
      mapping_builder_.AppendCollapsedMapping(length);
    }
  };

  // The first run, regardless it is a collapsible space run or not, is special
  // that it can interact with the last item. Depends on the end of the last
  // item, it may either change collapsing behavior to collapse the leading
  // spaces of this item entirely, or remove the trailing spaces of the last
  // item.

  // Due to this difference, this algorithm process the first run first, then
  // loop through the rest of runs.
  uint32_t start_offset;
  InlineItem::CollapseType end_collapse = InlineItem::kNotCollapsible;
  bool space_run_has_newline = false;
  if (IsCollapsibleSpace(view.front())) {
    // Find the end of the collapsible space run.
    space_run_has_newline = skip_spaces();

    // LayoutBR does not set preserve_newline, but should be preserved.
    if (space_run_has_newline && view.size() == 1 && layout_text.IsBR()) {
      // https://drafts.csswg.org/css-ruby/#anon-gen-unbreak
      if (is_text_combine_ || ruby_nesting_level_) [[unlikely]] {
        AppendTextItem(TransformedString(u" "), layout_text);
      } else {
        AppendForcedBreakCollapseWhitespace(layout_text);
      }
      return;
    }

    // Check the last item this space run may be collapsed with.
    // A space at the beginning of the paragraph goes away, as CSS requires.
    bool insert_space = false;
    if (InlineItem* const item = LastItemToCollapseWith()) {
      if (item->EndCollapseType() == InlineItem::kNotCollapsible) {
        // The last item does not end with a collapsible space.
        // Insert a space to represent this space run.
        insert_space = true;
      } else {
        // The last item ends with a collapsible space this run should collapse
        // to. Collapse the entire space run in this item.
        DCHECK_EQ(item->EndCollapseType(), InlineItem::kCollapsible);

        // If the space run either in this item or in the last item contains a
        // newline, apply segment break rules. This may result in removal of
        // the space in the last item.
        if ((space_run_has_newline || item->IsEndCollapsibleNewline()) &&
            item->Type() == InlineItem::kText &&
            ShouldRemoveNewline(item->EndOffset() - 1, view.substr(offset))) {
          RemoveTrailingCollapsibleSpace(*item);
          space_run_has_newline = false;
        } else if (!item->Style().ShouldWrapLine() &&
                   layout_text.Style().ShouldWrapLine()) {
          // Otherwise, remove the space run entirely, collapsing to the space
          // in the last item.

          // There is a special case to generate a break opportunity though.
          // Spec-wise, collapsed spaces are "zero advance width, invisible,
          // but retains its soft wrap opportunity".
          // https://drafts.csswg.org/css-text-3/#collapse
          // In most cases, this is not needed and that collapsed spaces are
          // removed entirely. However, when the first collapsible space is
          // 'nowrap', and the following collapsed space is 'wrap', the
          // collapsed space needs to create a break opportunity.
          // Note that we don't need to generate a break opportunity right
          // after a forced break.
          if (!item->IsForcedLineBreak()) {
            AppendGeneratedBreakOpportunity(layout_text);
          }
        }
      }
    }

    // If this space run contains a newline, apply segment break rules.
    if (space_run_has_newline &&
        ShouldRemoveNewline(text_.size(), view.substr(offset))) {
      insert_space = space_run_has_newline = false;
    }

    // Done computing the interaction with the last item. Start appending.
    start_offset = TextLength();
    append_spaces(offset, insert_space);
    // If this space run is at the end of this item, keep whether the
    // collapsible space run has a newline or not in the item.
    if (offset == view.size()) {
      end_collapse = InlineItem::kCollapsible;
    }
  } else {
    // If the last item ended with a collapsible space run with segment breaks,
    // apply segment break rules. This may result in removal of the space in the
    // last item.
    InlineItem* const item = LastItemToCollapseWith();
    if (item && item->EndCollapseType() == InlineItem::kCollapsible &&
        item->IsEndCollapsibleNewline() &&
        ShouldRemoveNewline(item->EndOffset() - 1, view)) {
      RemoveTrailingCollapsibleSpace(*item);
    }
    start_offset = TextLength();
  }

  // The first run is done. Loop through the rest of runs.
  while (offset < view.size()) {
    // Append the non-space text until we find a collapsible space.
    const uint32_t start_of_non_space = offset;
    while (offset < view.size() && !IsCollapsibleSpace(view[offset])) {
      ++offset;
    }
    AppendTransformedString(string.Substring(start_of_non_space, offset));
    end_collapse = InlineItem::kNotCollapsible;
    space_run_has_newline = false;
    if (offset == view.size()) {
      break;
    }

    // Process a collapsible space run. Because leading spaces are handled
    // before this loop, no need to check cross-item collapsing.
    const uint32_t start_of_spaces = offset;
    space_run_has_newline = skip_spaces();
    // If this space run contains a newline, apply segment break rules.
    const bool remove_newline =
        space_run_has_newline &&
        ShouldRemoveNewline(text_.size(), view.substr(offset));
    append_spaces(offset - start_of_spaces, !remove_newline);
    if (remove_newline) {
      // It stays |kNotCollapsible| because the newline is removed, not
      // collapsed.
      space_run_has_newline = false;
    } else {
      end_collapse = InlineItem::kCollapsible;
    }
  }

  if (TextLength() == start_offset) {
    AppendEmptyTextItem(layout_text);
    return;
  }
  AppendItem(InlineItem::kText, start_offset, &layout_text)
      .SetEndCollapseType(end_collapse, space_run_has_newline);
  is_block_level_ = false;
}

uint32_t InlineItemsBuilder::InsertBreakOpportunityAfterLeadingPreservedSpaces(
    const TransformedString& string,
    LayoutText& layout_text,
    uint32_t start) {
  if (is_text_combine_) [[unlikely]] {
    return start;
  }
  // Check if we are at a preserved space character and auto-wrap is enabled.
  const std::u16string_view view = string.View();
  if (!layout_text.Style().ShouldWrapLine() || start >= view.size() ||
      view[start] != kSpace) {
    return start;
  }
  // Preserved leading spaces must be at the beginning of the first line or just
  // after a forced break.
  if (start ? view[start - 1] != kLineFeed
            : !text_.empty() && text_.back() != kLineFeed) {
    return start;
  }
  uint32_t end = start;
  while (end < view.size() && view[end] == kSpace) {
    ++end;
  }
  AppendTextItem(string.Substring(start, end), layout_text);
  AppendGeneratedBreakOpportunity(layout_text);
  return end;
}

// Even when without whitespace collapsing, control characters (newlines and
// tabs) are in their own control items to make the line breaker not special.
void InlineItemsBuilder::AppendPreserveWhitespace(
    const TransformedString& string,
    LayoutText& layout_text) {
  const std::u16string_view view = string.View();
  // A soft wrap opportunity exists at the end of the sequence of preserved
  // spaces. https://drafts.csswg.org/css-text-3/#white-space-phase-1
  // Due to our optimization to give opportunities before spaces, the
  // opportunity after leading preserved spaces needs a special code in the line
  // breaker. Generate an opportunity to make it easy.
  uint32_t start =
      InsertBreakOpportunityAfterLeadingPreservedSpaces(string, layout_text, 0);
  while (start < view.size()) {
    const char16_t character = view[start];
    switch (character) {
      case kLineFeed:
        ++start;
        if (is_text_combine_ || ruby_nesting_level_) [[unlikely]] {
          AppendTextItem(TransformedString(u" "), layout_text);
          break;
        }
        AppendForcedBreak(layout_text);
        // A forced break is not a collapsible space, but following collapsible
        // spaces are leading spaces and they need a special code in the line
        // breaker. Generate an opportunity to make it easy.
        start = InsertBreakOpportunityAfterLeadingPreservedSpaces(
            string, layout_text, start);
        break;
      case kTab: {
        uint32_t end = start;
        while (end < view.size() && view[end] == kTab) {
          ++end;
        }
        AppendTextItem(string.Substring(start, end), layout_text,
                       InlineItem::kControl)
            .SetTextType(TextItemType::kFlowControl);
        start = end;
        is_score_line_break_disabled_ = true;
        break;
      }
      case kCarriageReturn:
      case kFormFeed:
        Append(InlineItem::kControl, character, &layout_text)
            .SetTextType(TextItemType::kFlowControl);
        ++start;
        break;
      default: {
        // ZWNJ splits item, but it should be text.
        uint32_t end = start + 1;
        while (end < view.size() && !IsControlItemCharacter(view[end])) {
          ++end;
        }
        AppendTextItem(string.Substring(start, end), layout_text);
        start = end;
        break;
      }
    }
  }
}

void InlineItemsBuilder::AppendPreserveNewline(const TransformedString& string,
                                               LayoutText& layout_text) {
  const std::u16string_view view = string.View();
  for (uint32_t start = 0; start < view.size();) {
    if (view[start] == kLineFeed) {
      AppendForcedBreakCollapseWhitespace(layout_text);
      ++start;
      continue;
    }
    const uint32_t end = static_cast<uint32_t>(
        std::min(view.find(kLineFeed, start), view.size()));
    AppendCollapseWhitespace(string.Substring(start, end), layout_text);
    start = end;
  }
}

void InlineItemsBuilder::AppendForcedBreak(LayoutText& layout_text) {
  // Combined text ignores forced breaks.
  // https://drafts.csswg.org/css-writing-modes-3/#text-combine-layout
  DCHECK(!is_text_combine_);
  // At the forced break, add bidi controls to pop all contexts.
  // https://drafts.csswg.org/css-writing-modes-3/#bidi-embedding-breaks
  // These bidi controls need to be associated with the |layout_text| so
  // that items from a LayoutObject are consecutive.
  {
    const OffsetMappingBuilder::SourceScope scope(mapping_builder_, nullptr);
    for (const BidiContext& bidi : std::views::reverse(bidi_context_)) {
      AppendOpaque(InlineItem::kBidiControl, bidi.exit, &layout_text);
    }
  }

  InlineItem& item = Append(InlineItem::kControl, kLineFeed, &layout_text);
  item.SetTextType(TextItemType::kForcedLineBreak);
  // A forced break is not a collapsible space, but following collapsible spaces
  // are leading spaces and that they should be collapsed.
  // Pretend that this item ends with a collapsible space, so that following
  // collapsible spaces can be collapsed.
  item.SetEndCollapseType(InlineItem::kCollapsible);

  // Then re-add bidi controls to restore the bidi context.
  {
    const OffsetMappingBuilder::SourceScope scope(mapping_builder_, nullptr);
    for (const BidiContext& bidi : bidi_context_) {
      AppendOpaque(InlineItem::kBidiControl, bidi.enter, &layout_text);
    }
  }

  // Bisecting available widths can't handle multiple logical paragraphs, so
  // forced break should disable it. See `ParagraphLineBreaker`.
  is_bisect_line_break_disabled_ = true;
}

void InlineItemsBuilder::AppendForcedBreakCollapseWhitespace(
    LayoutText& layout_text) {
  // Remove collapsible spaces immediately before a preserved newline.
  RemoveTrailingCollapsibleSpaceIfExists();
  AppendForcedBreak(layout_text);
}

InlineItem& InlineItemsBuilder::AppendBreakOpportunity(
    LayoutText& layout_text) {
  InlineItem& item =
      AppendOpaque(InlineItem::kControl, kZeroWidthSpace, &layout_text);
  item.SetTextType(TextItemType::kFlowControl);
  return item;
}

void InlineItemsBuilder::AppendGeneratedBreakOpportunity(
    LayoutText& layout_text) {
  if (is_svg_text_) {
    return;
  }
  const OffsetMappingBuilder::SourceScope scope(mapping_builder_, nullptr);
  AppendBreakOpportunity(layout_text).SetIsGeneratedForLineBreak();
}

InlineItem& InlineItemsBuilder::Append(InlineItem::InlineItemType type,
                                       char16_t character,
                                       LayoutObject* layout_object) {
  DCHECK_NE(character, kSpace);
  text_ += character;
  mapping_builder_.AppendIdentityMapping(1);
  InlineItem& item = AppendItem(type, TextLength() - 1, layout_object);
  is_block_level_ &= item.IsBlockLevel();
  return item;
}

InlineItem& InlineItemsBuilder::AppendOpaque(InlineItem::InlineItemType type,
                                             char16_t character,
                                             LayoutObject* layout_object) {
  InlineItem& item = Append(type, character, layout_object);
  item.SetEndCollapseType(InlineItem::kOpaqueToCollapsing);
  return item;
}

void InlineItemsBuilder::AppendOpaque(InlineItem::InlineItemType type,
                                      LayoutObject* layout_object) {
  InlineItem& item = AppendItem(type, TextLength(), layout_object);
  item.SetEndCollapseType(InlineItem::kOpaqueToCollapsing);
  is_block_level_ &= item.IsBlockLevel();
}

void InlineItemsBuilder::AppendAtomicInline(LayoutObject& layout_object) {
  const OffsetMappingBuilder::SourceScope scope(mapping_builder_,
                                                &layout_object);
  RestoreTrailingCollapsibleSpaceIfRemoved();
  Append(InlineItem::kAtomicInline, kObjectReplacementCharacter,
         &layout_object);

  // When this atomic inline is inside of an inline box, the height of the
  // inline box can be different from the height of the atomic inline. Ensure
  // the inline box creates a box fragment so that its height is available in
  // the fragment tree.
  if (!boxes_.empty()) {
    To<LayoutInline>(items_[boxes_.back().item_index]->GetLayoutObject())
        ->SetShouldCreateBoxFragment();
  }
}

void InlineItemsBuilder::AppendBlockInInline(LayoutObject& layout_object) {
  // Before a block-in-inline is like after a forced break.
  RemoveTrailingCollapsibleSpaceIfExists();
  // After a block-in-inline is like after a forced break. See
  // |AppendForcedBreak|.
  Append(InlineItem::kBlockInInline, kObjectReplacementCharacter,
         &layout_object)
      .SetEndCollapseType(InlineItem::kCollapsible);

  // Prevent the inline box from culling to avoid the need of the special
  // logic when traversing.
  DCHECK(!layout_object.Parent() || IsA<LayoutInline>(layout_object.Parent()));
  if (LayoutObject* const parent = layout_object.Parent()) {
    To<LayoutInline>(parent)->SetShouldCreateBoxFragment();
  }

  // Block-in-inline produces 3 logical paragraphs. It requires to bisect
  // block-in-inline, before it and after it separately. See
  // `ParagraphLineBreaker`.
  is_bisect_line_break_disabled_ = true;
}

void InlineItemsBuilder::AppendFloating(LayoutObject& layout_object) {
  // Out-of-flow elements should be ignored for text processing.
  // https://drafts.csswg.org/css-text-3/#text-encoding
  AppendOpaque(InlineItem::kFloating, &layout_object);
  has_floats_ = true;
  // Floats/exclusions require computing line heights, which is currently
  // skipped during the bisect. See `ParagraphLineBreaker`.
  is_bisect_line_break_disabled_ = true;
  // `ScoreLineBreaker` supports "simple" floats. See `LineWidths`.
}

void InlineItemsBuilder::AppendOutOfFlowPositioned(
    LayoutObject& layout_object) {
  // Out-of-flow elements should be ignored for text processing.
  // https://drafts.csswg.org/css-text-3/#text-encoding
  AppendOpaque(InlineItem::kOutOfFlowPositioned, &layout_object);
  has_out_of_flow_positioned_ = true;
}

void InlineItemsBuilder::AppendListMarker(LayoutObject& layout_object) {
  AppendOpaque(InlineItem::kListMarker, &layout_object);
}

void InlineItemsBuilder::RemoveTrailingCollapsibleSpaceIfExists() {
  InlineItem* const item = LastItemToCollapseWith();
  if (item && item->EndCollapseType() == InlineItem::kCollapsible) {
    RemoveTrailingCollapsibleSpace(*item);
  }
}

// Removes the collapsible space at the end of the specified item.
void InlineItemsBuilder::RemoveTrailingCollapsibleSpace(InlineItem& item) {
  DCHECK_EQ(item.EndCollapseType(), InlineItem::kCollapsible);
  // A forced break pretends that it's a collapsible space, see
  // |AppendForcedBreak()|. It should not be removed.
  if (item.Type() != InlineItem::kText) {
    DCHECK(item.IsForcedLineBreak() ||
           item.Type() == InlineItem::kBlockInInline);
    return;
  }

  CHECK_GT(item.Length(), 0u);
  const uint32_t space_offset = item.EndOffset() - 1;
  DCHECK_EQ(text_[space_offset], kSpace);
  text_.erase(space_offset, 1);
  mapping_builder_.CollapseTrailingSpace(space_offset);

  // Keep the item even if the length became zero. This is not needed for
  // the layout purposes, but needed to maintain LayoutObject states. See
  // |AppendEmptyTextItem()|.
  item.SetEndOffset(space_offset);
  item.SetEndCollapseType(InlineItem::kCollapsed);

  // Trailing spaces can be removed across non-character items.
  // Adjust their offsets if after the removed index.
  MoveItemsAfter(item, -1);
}

// Restore removed collapsible space at the end of items.
void InlineItemsBuilder::RestoreTrailingCollapsibleSpaceIfRemoved() {
  InlineItem* const item = LastItemToCollapseWith();
  if (!item || item->EndCollapseType() != InlineItem::kCollapsed) {
    return;
  }
  const uint32_t space_offset = item->EndOffset();
  mapping_builder_.RestoreTrailingCollapsibleSpace(
      *To<LayoutText>(item->GetLayoutObject()), space_offset);
  text_.insert(space_offset, 1, kSpace);
  item->SetEndOffset(space_offset + 1);
  item->SetEndCollapseType(InlineItem::kCollapsible);
  MoveItemsAfter(*item, 1);
}

void InlineItemsBuilder::EnterBidiContext(const LayoutObject* layout_object,
                                          char16_t enter,
                                          char16_t exit) {
  AppendOpaque(InlineItem::kBidiControl, enter, nullptr);
  bidi_context_.push_back(
      {.layout_object = layout_object, .enter = enter, .exit = exit});
  has_bidi_controls_ = true;
}

void InlineItemsBuilder::EnterBidiContext(const LayoutObject* layout_object,
                                          const ComputedStyle& style,
                                          char16_t ltr_enter,
                                          char16_t rtl_enter,
                                          char16_t exit) {
  EnterBidiContext(layout_object,
                   IsLtr(style.Direction()) ? ltr_enter : rtl_enter, exit);
}

void InlineItemsBuilder::ExitBidiContexts(const LayoutObject* layout_object) {
  while (!bidi_context_.empty() &&
         bidi_context_.back().layout_object == layout_object) {
    AppendOpaque(InlineItem::kBidiControl, bidi_context_.back().exit, nullptr);
    bidi_context_.pop_back();
  }
}

// The logic is similar to AppendForcedBreak().
void InlineItemsBuilder::ExitAndEnterSvgTextChunk(LayoutText& layout_text) {
  DCHECK(svg_chunk_offsets_);
  if (bidi_context_.empty()) {
    return;
  }
  // These bidi controls need to be associated with the |layout_text| so
  // that items from a LayoutObject are consecutive.
  const OffsetMappingBuilder::SourceScope scope(mapping_builder_, nullptr);
  for (const BidiContext& bidi : std::views::reverse(bidi_context_)) {
    AppendOpaque(InlineItem::kBidiControl, bidi.exit, &layout_text);
  }
  // Then re-add bidi controls to restore the bidi context.
  for (const BidiContext& bidi : bidi_context_) {
    AppendOpaque(InlineItem::kBidiControl, bidi.enter, &layout_text);
  }
}

void InlineItemsBuilder::EnterBlock(const ComputedStyle& style) {
  if (style.RtlOrdering() != EOrder::kLogical) {
    EnterBidiContext(nullptr, style, kLeftToRightOverride, kRightToLeftOverride,
                     kPopDirectionalFormatting);
  } else {
    if (svg_chunk_offsets_) {
      // The first chunk of a <text>. ExitBlock() ends the last.
      EnterBidiContext(nullptr, style, kLeftToRightIsolate, kRightToLeftIsolate,
                       kPopDirectionalIsolate);
    }
    // Handle bidi-override on the block itself.
    switch (style.GetUnicodeBidi()) {
      case UnicodeBidi::kNormal:
      case UnicodeBidi::kEmbed:
      case UnicodeBidi::kIsolate:
        // Isolate and embed values are enforced by default and redundant on the
        // block elements.
        // Direction is handled as the paragraph level by BidiParagraph.
        if (IsRtl(style.Direction())) {
          has_bidi_controls_ = true;
        }
        break;
      case UnicodeBidi::kBidiOverride:
      case UnicodeBidi::kIsolateOverride:
        EnterBidiContext(nullptr, style, kLeftToRightOverride,
                         kRightToLeftOverride, kPopDirectionalFormatting);
        break;
      case UnicodeBidi::kPlaintext:
        // Plaintext is handled as the paragraph level by BidiParagraph.
        has_bidi_controls_ = true;
        break;
    }
  }

  if (style.GetTextEmphasisMark() != TextEmphasisMark::kNone) {
    has_text_emphasis_ = true;
  }

  // A list item has a line for its marker.
  if (style.IsDisplayListItem() && style.ListStyleType()) {
    is_block_level_ = false;
  }
}

void InlineItemsBuilder::ExitBlock() {
  ExitBidiContexts(nullptr);

  // Segment Break Transformation Rules[1] defines to keep trailing new lines,
  // but it will be removed in Phase II[2]. We prefer not to add trailing new
  // lines and collapsible spaces in Phase I.
  RemoveTrailingCollapsibleSpaceIfExists();
}

void InlineItemsBuilder::OpenRubyColumn(LayoutObject* ruby,
                                        const ComputedStyle& style) {
  AppendOpaque(
      InlineItem::kOpenRubyColumn,
      IsLtr(style.Direction()) ? kLeftToRightIsolate : kRightToLeftIsolate,
      ruby);
}

void InlineItemsBuilder::CloseRubyColumn(LayoutObject* ruby) {
  AppendOpaque(InlineItem::kCloseRubyColumn, kPopDirectionalIsolate, ruby);
}

void InlineItemsBuilder::PushBox(const InlineItem& open_tag) {
  const ComputedStyle& style = open_tag.Style();
  const FontHeight text_metrics = style.GetFontHeight();
  // Set |ShouldCreateBoxFragment| of the parent box if needed.
  if (!boxes_.empty() &&
      // When a child inline box has margins, the parent has different
      // width/height from the union of children.
      (style.MayHaveMargin() ||
       // Because a culled inline box computes its position from its first
       // child, when the first child is shifted vertically, its position will
       // shift too. Note, this is needed only when it's the first child, but
       // checking it need to take collapsed spaces into account. Uncull even
       // when it's not the first child.
       style.VerticalAlign() != EVerticalAlign::kBaseline ||
       // Parent and child boxes of different font metrics may have different
       // heights and/or locations in block direction.
       text_metrics != boxes_.back().text_metrics ||
       // The metrics are computed before `text-box-trim` is applied.
       style.TextBoxTrim() != ETextBoxTrim::kNone)) {
    To<LayoutInline>(items_[boxes_.back().item_index]->GetLayoutObject())
        ->SetShouldCreateBoxFragment();
  }
  boxes_.push_back(
      {.item_index = items_.size() - 1, .text_metrics = text_metrics});
}

void InlineItemsBuilder::PopBox() {
  // Set ShouldCreateBoxFragment if this inline box is empty so that we can
  // compute its position/size correctly. Check this by looking for any
  // non-empty items after the last |kOpenTag|.
  const size_t open_tag = boxes_.back().item_index;
  boxes_.pop_back();
  auto* const box = To<LayoutInline>(items_[open_tag]->GetLayoutObject());
  if (box->ShouldCreateBoxFragment()) {
    return;
  }
  for (size_t i = items_.size() - 1; i > open_tag; --i) {
    const InlineItem& item = *items_[i];
    // An empty one is a float, a positioned box or a collapsed space. And
    // because we can't collapse trailing spaces until next node, we create box
    // fragment for it: <div>ab<span> </span></div>
    if (!item.IsEmptyItem() && !item.IsCollapsibleSpaceOnly()) {
      return;
    }
  }
  // Blink leaves an <area> out, for its hit testing fails with a fragment.
  const Element* const element = box->GetElement();
  if (!element || !element->IsHTMLElement() ||
      element->LocalName() != u"area") {
    box->SetShouldCreateBoxFragment();
  }
}

void InlineItemsBuilder::EnterInline(LayoutInline& layout_inline) {
  // https://drafts.csswg.org/css-writing-modes-3/#bidi-control-codes-injection-table
  const ComputedStyle& style = layout_inline.Style();
  if (style.RtlOrdering() == EOrder::kLogical) {
    switch (style.GetUnicodeBidi()) {
      case UnicodeBidi::kNormal:
        break;
      case UnicodeBidi::kEmbed:
        EnterBidiContext(&layout_inline, style, kLeftToRightEmbedding,
                         kRightToLeftEmbedding, kPopDirectionalFormatting);
        break;
      case UnicodeBidi::kBidiOverride:
        EnterBidiContext(&layout_inline, style, kLeftToRightOverride,
                         kRightToLeftOverride, kPopDirectionalFormatting);
        break;
      case UnicodeBidi::kIsolate:
        EnterBidiContext(&layout_inline, style, kLeftToRightIsolate,
                         kRightToLeftIsolate, kPopDirectionalIsolate);
        break;
      case UnicodeBidi::kPlaintext:
        EnterBidiContext(&layout_inline, kFirstStrongIsolate,
                         kPopDirectionalIsolate);
        break;
      case UnicodeBidi::kIsolateOverride:
        EnterBidiContext(&layout_inline, kFirstStrongIsolate,
                         kPopDirectionalIsolate);
        EnterBidiContext(&layout_inline, style, kLeftToRightOverride,
                         kRightToLeftOverride, kPopDirectionalFormatting);
        break;
    }
  }

  if (style.GetTextEmphasisMark() != TextEmphasisMark::kNone) {
    has_text_emphasis_ = true;
  }

  const bool is_ruby_text = layout_inline.IsInlineRubyText();
  if (is_ruby_text) {
    has_ruby_ = true;
    ++ruby_nesting_level_;
    LayoutObject* const parent = layout_inline.Parent();
    if (parent->IsInlineRuby()) {
      AppendOpaque(InlineItem::kRubyLinePlaceholder, parent);
    } else {
      // This creates a ruby column with a placeholder-only ruby-base.
      OpenRubyColumn(nullptr, style);
      AppendOpaque(InlineItem::kRubyLinePlaceholder, nullptr);
      is_score_line_break_disabled_ = true;
    }
  }
  AppendOpaque(InlineItem::kOpenTag, &layout_inline);
  PushBox(*items_.back());

  if (layout_inline.IsInlineRuby()) {
    OpenRubyColumn(&layout_inline, style);
    // Blink has no forced breaks in a ruby's base until its columns can break.
    ++ruby_nesting_level_;
    AppendOpaque(InlineItem::kRubyLinePlaceholder, &layout_inline);
    is_score_line_break_disabled_ = true;
  } else if (is_ruby_text) {
    AppendOpaque(InlineItem::kRubyLinePlaceholder, &layout_inline);
  }
}

void InlineItemsBuilder::ExitInline(LayoutInline& layout_inline) {
  const bool is_ruby_text = layout_inline.IsInlineRubyText();
  if (layout_inline.IsInlineRuby()) {
    --ruby_nesting_level_;
    const size_t size = items_.size();
    if (size >= 3 && items_[size - 3]->Type() == InlineItem::kCloseRubyColumn &&
        items_[size - 2]->Type() == InlineItem::kOpenRubyColumn &&
        items_[size - 1]->Type() == InlineItem::kRubyLinePlaceholder) {
      // Remove the column that the last ruby text opened.
      text_.resize(items_[size - 2]->StartOffset());
      items_.pop_back();
      items_.pop_back();
      mapping_builder_.RevertIdentityMapping1();
    } else {
      CloseRubyColumn(&layout_inline);
    }
  } else if (is_ruby_text) {
    AppendOpaque(InlineItem::kRubyLinePlaceholder, &layout_inline);
  }

  PopBox();
  AppendOpaque(InlineItem::kCloseTag, &layout_inline);

  if (is_ruby_text) {
    --ruby_nesting_level_;
    LayoutObject* const parent = layout_inline.Parent();
    if (parent->IsInlineRuby()) {
      CloseRubyColumn(parent);
      // This produces almost-empty ruby-columns if </ruby> follows.
      // The beginning part of this function removes such ruby-columns.
      OpenRubyColumn(parent, parent->Style());
      AppendOpaque(InlineItem::kRubyLinePlaceholder, &layout_inline);
      is_score_line_break_disabled_ = true;
    } else {
      CloseRubyColumn(nullptr);
    }
  }

  ExitBidiContexts(&layout_inline);
}

void InlineItemsBuilder::DidFinishCollectInlines(InlineNodeData& data) {
  data.offset_mapping = mapping_builder_.Build();
  data.text_content = std::move(text_);
  data.text_content_is_8bit = std::ranges::all_of(
      data.text_content, [](char16_t character) { return character <= 0xFF; });
  data.has_non_latin1_characters =
      std::ranges::any_of(data.text_content, [](char16_t character) {
        return character > 0xFF && character != kObjectReplacementCharacter;
      });
  // The text may still have no characters that read from the right to the left,
  // which the segmentation into runs finds out.
  data.is_bidi_enabled = has_bidi_controls_ ||
                         std::ranges::any_of(data.text_content, MaybeBidiRtl);
  data.has_floats = has_floats_;
  data.has_out_of_flow_positioned = has_out_of_flow_positioned_;
  data.has_ruby = has_ruby_;
  data.has_text_emphasis = has_text_emphasis_;
  data.is_block_level = is_block_level_;
  data.is_bisect_line_break_disabled = is_bisect_line_break_disabled_;
  data.is_score_line_break_disabled = is_score_line_break_disabled_;
#if DCHECK_IS_ON()
  data.CheckConsistency();
#endif
}

}  // namespace mitto
