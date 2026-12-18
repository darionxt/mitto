// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/inline/inline_node.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/values_equivalent.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/han_kerning.h"
#include "mitto/fonts/harfbuzz_shaper.h"
#include "mitto/fonts/run_segmenter.h"
#include "mitto/fonts/shape_result.h"
#include "mitto/fonts/shape_result_spacing.h"
#include "mitto/fonts/text_spacing_trim.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/inline/inline_break_token.h"
#include "mitto/layout/inline/inline_child_layout_context.h"
#include "mitto/layout/inline/inline_items_builder.h"
#include "mitto/layout/inline/inline_node_data.h"
#include "mitto/layout/inline/line_box_fragment_builder.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/layout/layout_text.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/style_font.h"
#include "mitto/text/bidi_paragraph.h"
#include "third_party/icu/source/common/unicode/uscript.h"

namespace mitto {

namespace {

using fonts::Font;
using fonts::HanKerning;
using fonts::RunSegmenter;
using fonts::ShapeResult;

constexpr char16_t kZeroWidthNonJoiner = u'\u200C';
constexpr char16_t kNoBreakSpace = u'\u00A0';
constexpr char16_t kObjectReplacementCharacter = u'\uFFFC';

// Returns whether this text should break shaping. Even within a box, text runs
// that have different shaping properties need to break shaping.
bool ShouldBreakShapingBeforeText(const InlineItem& item,
                                  const InlineItem& start_item) {
  return item.Direction() != start_item.Direction() ||
         !base::ValuesEquivalent(item.Style().GetFont(),
                                 start_item.Style().GetFont());
}

// Returns whether the start or the end of this box should break shaping.
// https://drafts.csswg.org/css-text-3/#boundary-shaping
bool ShouldBreakShapingAtBox(const InlineItem& item) {
  const ComputedStyle& style = item.Style();
  if (style.VerticalAlign() != EVerticalAlign::kBaseline) {
    return true;
  }
  const auto has_size = [](int border, const Length& padding,
                           const Length& margin) {
    return border || !padding.IsZero() || !margin.IsZero();
  };
  return item.Type() == InlineItem::kOpenTag
             ? has_size(style.LogicalBorderWidths().InlineStart(),
                        style.LogicalPaddings().InlineStart(),
                        style.LogicalMargins().InlineStart())
             : has_size(style.LogicalBorderWidths().InlineEnd(),
                        style.LogicalPaddings().InlineEnd(),
                        style.LogicalMargins().InlineEnd());
}

// Returns the index after the last item whose text is shaped with that of the
// item at `start`. This ensures that adjacent text items are shaped together
// whenever possible as this is required for accurate cross-element shaping.
size_t FindShapingEnd(const InlineItemsData& data, size_t start) {
  const InlineItem& start_item = *data.items[start];
  size_t end = start + 1;
  for (size_t i = end; i < data.items.size(); ++i) {
    const InlineItem& item = *data.items[i];
    switch (item.Type()) {
      case InlineItem::kText:
        if (!item.Length()) {
          break;
        }
        if (ShouldBreakShapingBeforeText(item, start_item) ||
            // Break shaping at ZWNJ so that it prevents kerning. ZWNJ is always
            // at the beginning of an item for this purpose; see
            // InlineItemsBuilder.
            data.text_content[item.StartOffset()] == kZeroWidthNonJoiner) {
          return end;
        }
        end = i + 1;
        break;
      case InlineItem::kOpenTag:
      case InlineItem::kCloseTag:
        if (ShouldBreakShapingAtBox(item)) {
          return end;
        }
        break;
      default:
        // Do not shape across control characters (line breaks, zero width
        // spaces, etc) and boxes.
        return end;
    }
  }
  return end;
}

fonts::SharedShapeResult ToShared(ShapeResult result) {
  return base::MakeRefCounted<const base::RefCountedData<ShapeResult>>(
      std::move(result));
}

}  // namespace

InlineNode::InlineNode(LayoutBlockFlow* block)
    : LayoutInputNode(block, kInline) {
  DCHECK(block);
  DCHECK(block->ChildrenInline());
}

const LayoutResult* InlineNode::Layout(
    const ConstraintSpace& space,
    const BreakToken* break_token,
    InlineChildLayoutContext* context) const {
  DCHECK(context);
  PrepareLayoutIfNeeded();

  LineBoxFragmentBuilder builder(*this, &Style(), space,
                                 space.GetWritingDirection(),
                                 To<InlineBreakToken>(break_token));
  builder.SetBaseDirection(Style().Direction());
  builder.SetIsSelfCollapsing();
  builder.SetIsEmptyLineBox();
  builder.SetBfcLineOffset(space.GetBfcOffset().line_offset);
  if (std::optional<LayoutUnit> forced_bfc_block_offset =
          space.ForcedBfcBlockOffset()) {
    builder.SetBfcBlockOffset(*forced_bfc_block_offset);
    builder.SetLineBoxBfcBlockOffset(*forced_bfc_block_offset);
  }
  builder.SetExclusionSpace(space.GetExclusionSpace());
  if (!builder.BfcBlockOffset()) {
    builder.SetAdjoiningObjectTypes(space.GetAdjoiningObjectTypes());
  }
  builder.SetLinesUntilClamp(space.LinesUntilClamp());
  builder.SetEndMarginStrut(space.GetMarginStrut());
  return builder.ToLineBoxFragment();
}

MinMaxSizesResult InlineNode::ComputeMinMaxSizes(
    WritingMode container_writing_mode,
    const ConstraintSpace& space,
    const MinMaxSizesInput& input) const {
  PrepareLayoutIfNeeded();
  return MinMaxSizesResult(MinMaxSizes(),
                           /*depends_on_block_constraints=*/false);
}

bool InlineNode::IsStickyImagesQuirkForContentSize() const {
  return GetDocument().InQuirksMode() &&
         Style().Display() == EDisplay::kTableCell &&
         Style().LogicalWidth().IsAuto();
}

std::u16string InlineNode::TextContentForStickyImagesQuirk(
    const InlineItemsData& items_data) {
  std::u16string text_content = items_data.text_content;
  for (size_t i = 0; i < items_data.items.size(); ++i) {
    const InlineItem& item = *items_data.items[i];
    if (item.Type() == InlineItem::kAtomicInline && item.IsImage()) {
      DCHECK_EQ(text_content[item.StartOffset()], kObjectReplacementCharacter);
      text_content[item.StartOffset()] = kNoBreakSpace;
    }
  }
  return text_content;
}

const InlineItemsData& InlineNode::ItemsData(bool is_first_line) const {
  return EnsureData();
}

bool InlineNode::UseFirstLineStyleItemsData() const {
  // No rule gives the first line a style of its own yet.
  return false;
}

TextDirection InlineNode::BaseDirection() const {
  return EnsureData().base_direction;
}

bool InlineNode::IsBidiEnabled() const {
  return EnsureData().is_bidi_enabled;
}

bool InlineNode::HasFloats() const {
  return EnsureData().has_floats;
}

bool InlineNode::IsBlockLevel() const {
  return EnsureData().is_block_level;
}

const InlineNodeData& InlineNode::EnsureData() const {
  LayoutBlockFlow* const block = GetLayoutBlockFlow();
  InlineNodeData* data = block->GetInlineNodeData();
  if (data && !block->NeedsCollectInlines()) {
    return *data;
  }
  data = bindings::MakeGarbageCollected<InlineNodeData>();
  CollectInlines(*data);
  SegmentBidiRuns(*data);
  // Blink keeps text whose characters all are of Latin-1 in one byte each, and
  // then shapes it as one run of Latin.
  if (data->is_bidi_enabled || data->has_non_latin1_characters) {
    data->segments = RunSegmenter::Segment(data->text_content);
  } else if (!data->text_content.empty()) {
    data->segments = {
        {.start = 0,
         .end = base::checked_cast<uint32_t>(data->text_content.size()),
         .script = USCRIPT_LATIN}};
  }
  InlineItem::UpdateIndex(data->items);
  ShapeText(*data);
  block->SetInlineNodeData(data);
  block->ClearNeedsCollectInlines();
  return *data;
}

void InlineNode::PrepareLayoutIfNeeded() const {
  EnsureData();
  // CollectInlines() takes the texts and the inline boxes as they are, so that
  // their marks go. One that stays would keep the next from the block.
  const LayoutBlockFlow* const block = GetLayoutBlockFlow();
  LayoutObject* child = block->FirstChild();
  while (child) {
    if (child->IsText() || child->IsLayoutInline()) {
      child->ClearNeedsLayout();
      child = child->NextInPreOrder(block);
    } else {
      child = child->NextInPreOrderAfterChildren(block);
    }
  }
}

void InlineNode::CollectInlines(InlineNodeData& data) const {
  LayoutBlockFlow* const block = GetLayoutBlockFlow();
  InlineItemsBuilder builder(data.items);
  builder.EnterBlock(block->Style());
  LayoutObject* object = block->FirstChild();
  while (object) {
    if (auto* const layout_inline = DynamicTo<LayoutInline>(object)) {
      layout_inline->UpdateShouldCreateBoxFragment();
      layout_inline->ClearNeedsCollectInlines();
      builder.EnterInline(*layout_inline);
      if (LayoutObject* const child = layout_inline->FirstChild()) {
        object = child;
        continue;
      }
      builder.ExitInline(*layout_inline);
    } else {
      object->SetIsInInlineFormattingContext(true);
      if (auto* const layout_text = DynamicTo<LayoutText>(object)) {
        layout_text->ClearNeedsCollectInlines();
        builder.AppendText(*layout_text);
      } else if (object->IsFloating()) {
        builder.AppendFloating(*object);
      } else if (object->IsOutOfFlowPositioned()) {
        builder.AppendOutOfFlowPositioned(*object);
      } else if (object->IsAtomicInline()) {
        builder.AppendAtomicInline(*object);
      } else {
        DCHECK(!object->IsInline());
        builder.AppendBlockInInline(*object);
      }
    }

    // Find the next sibling, or parent, until we reach |block|.
    while (!object->NextSibling() && object->Parent() != block) {
      object = object->Parent();
      builder.ExitInline(*To<LayoutInline>(object));
    }
    object = object->NextSibling();
  }
  builder.ExitBlock();
  builder.DidFinishCollectInlines(data);
}

// Segment bidi runs by resolving bidi embedding levels.
// http://unicode.org/reports/tr9/#Resolving_Embedding_Levels
void InlineNode::SegmentBidiRuns(InlineNodeData& data) const {
  if (!data.is_bidi_enabled) {
    return;
  }

  std::optional<TextDirection> base_direction;
  if (Style().GetUnicodeBidi() != UnicodeBidi::kPlaintext) {
    base_direction = Style().Direction();
  }
  std::optional<text::BidiParagraph> bidi;
  if (data.text_content.empty()) {
    data.base_direction = base_direction.value_or(TextDirection::kLtr);
  } else {
    bidi.emplace(data.text_content, base_direction);
    data.base_direction = bidi->BaseDirection();
  }
  if (IsLtr(data.base_direction) && (!bidi || bidi->IsUnidirectional())) {
    // All runs are LTR, no need to reorder.
    data.is_bidi_enabled = false;
    return;
  }

  // If this IFC has out-of-flow objects, create a text with them represented by
  // the U+FFFC OBJECT REPLACEMENT CHARACTER. The [CSS Text] defines that
  // out-of-flow elements must be ignored for text processing, but many existing
  // tests require them to act as a [neutral] like U+FFFC OBJECT REPLACEMENT
  // CHARACTER, and all browsers match.
  //
  // [CSS Text]: https://drafts.csswg.org/css-text-3/#text-encoding
  // [neutral]: https://unicode.org/reports/tr9/#ON
  std::u16string text_with_out_of_flow;
  // Where the characters that stand for them are in it.
  std::vector<uint32_t> out_of_flow_offsets;
  if (data.has_floats || data.has_out_of_flow_positioned) {
    uint32_t last_offset = 0;
    for (size_t i = 0; i < data.items.size(); ++i) {
      const InlineItem& item = *data.items[i];
      if (item.IsFloatingOrOutOfFlowPositioned()) {
        text_with_out_of_flow.append(data.text_content, last_offset,
                                     item.StartOffset() - last_offset);
        last_offset = item.StartOffset();
        out_of_flow_offsets.push_back(
            base::checked_cast<uint32_t>(text_with_out_of_flow.size()));
        text_with_out_of_flow += kObjectReplacementCharacter;
      }
    }
    text_with_out_of_flow.append(data.text_content, last_offset);
    bidi.emplace(text_with_out_of_flow, base_direction);
  }
  if (!bidi) {
    return;
  }

  // Copy resolved levels to the items. If a boundary is within an item, this
  // involves splitting.
  size_t num_out_of_flow = 0;
  size_t item_index = 0;
  for (const text::BidiParagraph::Run& run : bidi->GetLogicalRuns()) {
    const size_t num_out_of_flow_before = num_out_of_flow;
    while (num_out_of_flow < out_of_flow_offsets.size() &&
           out_of_flow_offsets[num_out_of_flow] < run.end) {
      ++num_out_of_flow;
    }
    item_index = InlineItem::SetBidiLevel(
        data.items, item_index,
        run.end - static_cast<uint32_t>(num_out_of_flow), run.level,
        num_out_of_flow - num_out_of_flow_before);
  }
}

void InlineNode::ShapeText(InlineItemsData& data) const {
  const std::u16string& text_content = data.text_content;
  const InlineItems& items = data.items;
  const bool allow_word_spacing_anywhere = Style().ShouldPreserveWhiteSpaces();
  bool is_start_of_paragraph = true;
  for (size_t index = 0; index < items.size();) {
    const InlineItem& start_item = *items[index];
    if (start_item.Type() != InlineItem::kText || !start_item.Length()) {
      ++index;
      if (!start_item.IsOpaqueForTextProcessing()) {
        is_start_of_paragraph = start_item.IsForcedLineBreak();
      }
      continue;
    }

    // Shape the items with the full context of the entire node.
    const Font& font = start_item.Style().GetFont()->GetFont();
    const fonts::HarfBuzzShaper shaper(font.cache(), text_content,
                                       data.segments);
    const HanKerning::Options options = {
        .is_line_start = is_start_of_paragraph,
        .apply_start =
            is_start_of_paragraph &&
            ShouldTrimStartOfParagraph(font.description().text_spacing_trim) &&
            fonts::MaybeHanKerningOpen(text_content[start_item.StartOffset()]),
    };
    is_start_of_paragraph = false;
    const size_t end_index = FindShapingEnd(data, index);
    ShapeResult shape_result =
        shaper.Shape(font, start_item.Direction(), start_item.StartOffset(),
                     items[end_index - 1]->EndOffset(), options);
    const fonts::ShapeResultSpacing spacing(text_content, font.description(),
                                            allow_word_spacing_anywhere);
    if (spacing.HasSpacing()) {
      shape_result.ApplySpacing(spacing);
    }

    // If the text is from one item, use the ShapeResult as is.
    if (end_index == index + 1) {
      items[index++]->SetShapeResult(ToShared(std::move(shape_result)));
      continue;
    }
    // If the text is from multiple items, split the ShapeResult to
    // corresponding items.
    //
    // This does not look at where it is safe to break, because this is not a
    // line break. The ShapeResult is broken into multiple results, but they
    // must look like they were not broken.
    //
    // When multiple code units shape to one glyph, such as ligatures, the
    // item that has its first code unit keeps the glyph.
    for (; index < end_index; ++index) {
      InlineItem& item = *items[index];
      if (item.Type() == InlineItem::kText && item.Length()) {
        item.SetShapeResult(ToShared(
            shape_result.SubRange(item.StartOffset(), item.EndOffset())));
      }
    }
  }
}

}  // namespace mitto
