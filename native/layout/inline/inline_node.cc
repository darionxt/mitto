// Copyright 2016 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/inline/inline_node.h"

#include <algorithm>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/check_op.h"
#include "base/containers/span.h"
#include "base/dcheck_is_on.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/font_orientation.h"
#include "mitto/fonts/font_width_variant.h"
#include "mitto/fonts/han_kerning.h"
#include "mitto/fonts/harfbuzz_shaper.h"
#include "mitto/fonts/orientation_iterator.h"
#include "mitto/fonts/run_segmenter.h"
#include "mitto/fonts/shape_result.h"
#include "mitto/fonts/shape_result_spacing.h"
#include "mitto/fonts/text_spacing_trim.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/exclusions/exclusion_space.h"
#include "mitto/layout/exclusions/line_layout_opportunity.h"
#include "mitto/layout/inline/inline_break_token.h"
#include "mitto/layout/inline/inline_child_layout_context.h"
#include "mitto/layout/inline/inline_item_result.h"
#include "mitto/layout/inline/inline_item_result_ruby_column.h"
#include "mitto/layout/inline/inline_items_builder.h"
#include "mitto/layout/inline/inline_layout_algorithm.h"
#include "mitto/layout/inline/inline_node_data.h"
#include "mitto/layout/inline/leading_floats.h"
#include "mitto/layout/inline/line_box_fragment_builder.h"
#include "mitto/layout/inline/line_breaker.h"
#include "mitto/layout/inline/line_info.h"
#include "mitto/layout/inline/offset_mapping.h"
#include "mitto/layout/inline/text_auto_space.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/layout/layout_text.h"
#include "mitto/layout/layout_text_combine.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/length_utils.h"
#include "mitto/layout/list/list_marker.h"
#include "mitto/layout/svg/svg_inline_node_data.h"
#include "mitto/layout/svg/svg_text_layout_attributes_builder.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/style_font.h"
#include "mitto/style/style_text_types.h"
#include "mitto/text/bidi_paragraph.h"
#include "mitto/text/tab_size.h"
#include "third_party/icu/source/common/unicode/uscript.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

namespace {

using fonts::Font;
using fonts::FontOrientation;
using fonts::HanKerning;
using fonts::OrientationIterator;
using fonts::RunSegmenter;
using fonts::ShapeResult;

constexpr char16_t kTab = u'\t';
constexpr char16_t kLineFeed = u'\n';
constexpr char16_t kZeroWidthNonJoiner = u'\u200C';
constexpr char16_t kNoBreakSpace = u'\u00A0';
constexpr char16_t kObjectReplacementCharacter = u'\uFFFC';

// The sum of the widths of the items' shaped texts. The items of the texts of
// `text-combine-upright` are only of text and of controls.
float CalculateWidthForTextCombine(const InlineItemsData& data) {
  float width = 0;
  for (size_t i = 0; i < data.items.size(); ++i) {
    const InlineItem& item = *data.items[i];
    DCHECK(item.Type() == InlineItem::kText ||
           item.Type() == InlineItem::kBidiControl ||
           item.Type() == InlineItem::kControl)
        << item.Type();
    if (const fonts::SharedShapeResult& shape_result = item.TextShapeResult()) {
      width += shape_result->data.Width();
    } else {
      // Blink's sum starts again at 0 at an item that has no shaped text, such
      // as a control, and so does this.
      width = 0;
    }
  }
  return width;
}

// Returns whether this text should break shaping. Even within a box, text runs
// that have different shaping properties need to break shaping.
bool ShouldBreakShapingBeforeText(const InlineItem& item,
                                  const InlineItem& start_item) {
  if (item.Direction() != start_item.Direction()) {
    return true;
  }
  if (&item.Style() == &start_item.Style()) {
    return false;
  }
  // As in Blink, a text in SVG of another element breaks it if its size on the
  // screen is not the one of its style, whatever its font is.
  return *item.Style().GetFont() != start_item.FontWithSvgScaling();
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
        if (item.IsSymbolMarker() ||
            ShouldBreakShapingBeforeText(item, start_item) ||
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

// Finds where in each text of a <text> a chunk of its characters starts, but
// for the first one of all. `mapping` is that of the items that
// `svg_attributes` read.
void FindSvgTextChunks(const SvgTextLayoutAttributesBuilder& svg_attributes,
                       const OffsetMapping& mapping,
                       SvgInlineNodeData& svg_data) {
  const base::span<const OffsetMappingUnit> units = mapping.GetUnits();
  for (size_t i = 0; i < svg_data.character_data_list.size(); ++i) {
    const auto& [addressable_offset, data] = svg_data.character_data_list[i];
    if (!data.anchored_chunk || !addressable_offset) {
      continue;
    }
    const uint32_t text_content_offset =
        svg_attributes.IfcTextContentOffsetAt(i);
    // OffsetMapping::GetLastMappingUnit().
    const auto next = std::ranges::upper_bound(
        units, text_content_offset, {}, &OffsetMappingUnit::TextContentStart);
    CHECK(next != units.begin());
    const OffsetMappingUnit& unit = *std::prev(next);
    const auto* const text = To<LayoutText>(&unit.GetLayoutObject());
    HeapValueVector<SvgTextChunkOffsets>& chunks = svg_data.chunk_offsets;
    if (chunks.empty() || chunks.back().layout_text != text) {
      chunks.emplace_back(text);
    }
    chunks.back().offsets.push_back(
        unit.ConvertTextContentToFirstDOMOffset(text_content_offset));
  }
}

// The width of a text rounded up to layout units, as Blink's
// ShapeResult::SnappedWidth() gives it.
LayoutUnit SnappedWidth(const ShapeResult& shape_result) {
  return LayoutUnit::FromRawValue(shape_result.LayoutWidth());
}

// Whether `text-decoration` draws a line of a text in a ruby base on the side
// of the annotations, which Blink moves out of its way. mitto lacks the
// geometry of those lines. In vertical text an underline may be on either side.
bool HasDecorationBesideAnnotation(const ComputedStyle& base,
                                   RubyPosition position) {
  constexpr TextDecorationLine kUnder = TextDecorationLine::kUnderline |
                                        TextDecorationLine::kSpellingError |
                                        TextDecorationLine::kGrammarError;
  constexpr TextDecorationLine kOver = TextDecorationLine::kOverline;
  const TextDecorationLine beside = !base.IsHorizontalWritingMode()
                                        ? kUnder | kOver
                                    : position == RubyPosition::kOver ? kOver
                                                                      : kUnder;
  return (base.TextDecorationsInEffect() & beside) != TextDecorationLine::kNone;
}

// Whether the style of a text or an inline box asks for what the lines are not
// laid out as Chrome's are for yet. InlineNode::HasStandInLayout() reads it.
bool HasStandInItems(const InlineItemsData& data) {
  // The sides of the annotations of the ruby columns around the item, and how
  // many annotations it is in.
  std::vector<RubyPosition> ruby_positions;
  uint32_t annotation_nesting_level = 0;
  for (size_t i = 0; i < data.items.size(); ++i) {
    const InlineItem& item = *data.items[i];
    if (item.Type() == InlineItem::kOpenRubyColumn) {
      // A ruby text that is in no ruby has an empty base.
      ruby_positions.push_back(item.GetLayoutObject()
                                   ? item.Style().GetRubyPosition()
                                   : RubyPosition::kOver);
    } else if (item.Type() == InlineItem::kCloseRubyColumn) {
      ruby_positions.pop_back();
    } else if (item.Type() == InlineItem::kOpenTag &&
               item.GetLayoutObject()->IsInlineRubyText()) {
      ++annotation_nesting_level;
    } else if (item.Type() == InlineItem::kCloseTag &&
               item.GetLayoutObject()->IsInlineRubyText()) {
      --annotation_nesting_level;
    } else if (item.Type() == InlineItem::kText && !annotation_nesting_level &&
               std::ranges::any_of(ruby_positions, [&item](
                                                       RubyPosition position) {
                 return HasDecorationBesideAnnotation(item.Style(), position);
               })) {
      return true;
    }
    // A text that belongs in a LayoutTextCombine and is in none, as in the
    // boxes of a document, which have no LayoutTextCombine yet.
    if (const LayoutObject* const object = item.GetLayoutObject();
        object && LayoutTextCombine::ShouldBeParentOf(*object)) {
      return true;
    }
    // An initial letter, whose size goes by the ink of its glyphs.
    if (item.GetLayoutObject() &&
        item.Style().StyleType() == kPseudoIdFirstLetter &&
        !item.Style().InitialLetter().IsNormal()) {
      return true;
    }
    if (item.Type() != InlineItem::kText &&
        item.Type() != InlineItem::kOpenTag) {
      continue;
    }
    if (item.Style().GetHyphens() == Hyphens::kAuto) {
      return true;
    }
  }
  return false;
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
    const ColumnSpannerPath* column_spanner_path,
    InlineChildLayoutContext* context) const {
  DCHECK(context);
  PrepareLayoutIfNeeded();
  // The first line checks for all of them, whose items and styles stay the
  // same; with no lines reused from the last layout, each layout starts there.
  if (!break_token && HasStandInLayout()) {
    GetLayoutBox()->View()->SetHasStandInLayout();
  }

  InlineLayoutAlgorithm algorithm(*this, space,
                                  To<InlineBreakToken>(break_token),
                                  column_spanner_path, context);
  return algorithm.Layout();
}

namespace {

LayoutUnit ComputeContentSize(InlineNode node,
                              WritingMode container_writing_mode,
                              const ConstraintSpace& space,
                              const MinMaxSizesInput& input,
                              LineBreakerMode mode,
                              LineBreaker::MaxSizeCache* max_size_cache,
                              std::optional<LayoutUnit>* max_size_out,
                              bool* depends_on_block_constraints_out) {
  const ComputedStyle& style = node.Style();
  const LayoutUnit available_inline_size = ([&]() {
    switch (mode) {
      case LineBreakerMode::kMinContent:
        return LayoutUnit();
      case LineBreakerMode::kContent:
        return input.constrained_inline_size;
      case LineBreakerMode::kMaxContent:
        return LayoutUnit::Max();
    }
  })();

  ExclusionSpace empty_exclusion_space;
  LeadingFloats empty_leading_floats;
  LineLayoutOpportunity line_opportunity(available_inline_size);
  LayoutUnit result;
  LineBreaker line_breaker(
      node, mode, space, line_opportunity, empty_leading_floats,
      /* break_token */ nullptr,
      /* column_spanner_path */ nullptr, &empty_exclusion_space);
  if (mode != LineBreakerMode::kContent) {
    line_breaker.SetIntrinsicSizeOutputs(max_size_cache,
                                         depends_on_block_constraints_out);
  }
  const InlineItemsData& items_data = line_breaker.ItemsData();

  // Computes max-size for floats in inline formatting context.
  class FloatsMaxSize {
    CPPGC_STACK_ALLOCATED();

   public:
    explicit FloatsMaxSize(const MinMaxSizesInput& input)
        : floats_inline_size_(input.float_left_inline_size +
                              input.float_right_inline_size) {
      DCHECK_GE(floats_inline_size_, 0);
    }

    void AddFloat(const ComputedStyle& float_style,
                  const ComputedStyle& style,
                  LayoutUnit float_inline_max_size_with_margin) {
      floating_objects_.push_back(
          FloatingObject{raw_ref(float_style), raw_ref(style),
                         float_inline_max_size_with_margin});
    }

    LayoutUnit ComputeMaxSizeForLine(LayoutUnit line_inline_size,
                                     LayoutUnit max_inline_size) {
      if (floating_objects_.empty()) {
        return std::max(max_inline_size, line_inline_size);
      }

      EFloat previous_float_type = EFloat::kNone;
      for (const auto& floating_object : floating_objects_) {
        const EClear float_clear = floating_object.float_style->Clear(
            floating_object.style->Direction());

        // If this float clears the previous float we start a new "line".
        // This is subtly different to block layout which will only reset either
        // the left or the right float size trackers.
        if ((previous_float_type == EFloat::kLeft &&
             (float_clear == EClear::kBoth || float_clear == EClear::kLeft)) ||
            (previous_float_type == EFloat::kRight &&
             (float_clear == EClear::kBoth || float_clear == EClear::kRight))) {
          max_inline_size =
              std::max(max_inline_size, line_inline_size + floats_inline_size_);
          floats_inline_size_ = LayoutUnit();
        }

        // When negative margins move the float outside the content area,
        // such float should not affect the content size.
        floats_inline_size_ += floating_object.float_inline_max_size_with_margin
                                   .ClampNegativeToZero();
        previous_float_type = floating_object.float_style->Floating(
            floating_object.style->Direction());
      }
      max_inline_size =
          std::max(max_inline_size, line_inline_size + floats_inline_size_);
      floats_inline_size_ = LayoutUnit();
      floating_objects_.clear();
      return max_inline_size;
    }

   private:
    struct FloatingObject {
      raw_ref<const ComputedStyle> float_style;
      raw_ref<const ComputedStyle> style;
      LayoutUnit float_inline_max_size_with_margin;
    };

    LayoutUnit floats_inline_size_;
    std::vector<FloatingObject> floating_objects_;
  };

  // This struct computes the max size from the line break results for the min
  // size.
  struct MaxSizeFromMinSize {
    CPPGC_STACK_ALLOCATED();

   public:
    LayoutUnit position;
    LayoutUnit max_size;
    const raw_ref<const InlineItemsData> items_data;
    uint32_t next_item_index = 0;
    // Blink binds a reference to it, which is null for kContent. Only
    // kMinContent reads it.
    const raw_ptr<const LineBreaker::MaxSizeCache> max_size_cache;
    const raw_ref<const InlineNode> node;
    const raw_ptr<FloatsMaxSize> floats;
    bool is_after_break = true;
    uint32_t annotation_nesting_level = 0;

    explicit MaxSizeFromMinSize(const InlineItemsData& items_data,
                                const LineBreaker::MaxSizeCache* max_size_cache,
                                const InlineNode& node,
                                FloatsMaxSize* floats)
        : items_data(items_data),
          max_size_cache(max_size_cache),
          node(node),
          floats(floats) {}

    // Add all text items up to |end|. The line break results for min size
    // may break text into multiple lines, and may remove trailing spaces. For
    // max size, use the original text widths from InlineItem instead.
    void AddTextUntil(uint32_t end_item_index) {
      for (; next_item_index < end_item_index; ++next_item_index) {
        const InlineItem& item = *items_data->items[next_item_index];
        if (item.Type() == InlineItem::kOpenTag &&
            item.GetLayoutObject()->IsInlineRubyText()) {
          ++annotation_nesting_level;
        } else if (item.Type() == InlineItem::kCloseTag &&
                   item.GetLayoutObject()->IsInlineRubyText()) {
          --annotation_nesting_level;
        } else if (item.Type() == InlineItem::kText && item.Length() &&
                   annotation_nesting_level == 0) {
          DCHECK(item.TextShapeResult());
          position +=
              SnappedWidth(item.TextShapeResult()->data).ClampNegativeToZero();
        }
      }
    }

    void ForceLineBreak(const LineInfo& line_info) {
      // Add all text up to the end of the line. There may be spaces that were
      // removed during the line breaking.
      CHECK_LE(line_info.EndItemIndex(), items_data->items.size());
      AddTextUntil(line_info.EndItemIndex());
      max_size = floats->ComputeMaxSizeForLine(position.ClampNegativeToZero(),
                                               max_size);
      position = LayoutUnit();
      is_after_break = true;
    }

    void AddTabulationCharacters(const InlineItem& item, uint32_t length) {
      DCHECK_GE(length, 1u);
      AddTextUntil(item.Index());
      const ComputedStyle& style = item.Style();
      const text::TabSize& tab_size = style.GetTabSize();
      const Font& font = node->FontForTab();
      // Sync with `ShapeResult::CreateForTabulationCharacters()`.
      TextRunLayoutUnit glyph_advance = TextRunLayoutUnit::FromFloatRound(
          font.TabWidth(tab_size, position.ToFloat()));
      InlineLayoutUnit run_advance = glyph_advance;
      DCHECK_GE(length, 1u);
      if (length > 1u) {
        glyph_advance =
            TextRunLayoutUnit::FromFloatRound(font.TabWidth(tab_size));
        run_advance += glyph_advance.To<InlineLayoutUnit>() * (length - 1);
      }
      position += run_advance.ToCeil<LayoutUnit>().ClampNegativeToZero();
    }

    LayoutUnit Finish() {
      AddTextUntil(base::checked_cast<uint32_t>(items_data->items.size()));
      return floats->ComputeMaxSizeForLine(position.ClampNegativeToZero(),
                                           max_size);
    }

    void ComputeFromMinSize(const LineInfo& line_info) {
      if (is_after_break) {
        position += line_info.TextIndent();
        is_after_break = false;
      }

      ComputeFromMinSizeInternal(line_info);

      // Compute the forced break after all results were handled, because
      // when close tags appear after a forced break, they are included in
      // the line, and they may have inline sizes. crbug.com/991320.
      if (line_info.HasForcedBreak()) {
        ForceLineBreak(line_info);
      }
    }

    void ComputeFromMinSizeInternal(const LineInfo& line_info) {
      for (const InlineItemResult& result : line_info.Results()) {
        const InlineItem& item = *result.item;
        if (item.Type() == InlineItem::kText) {
          // Text in InlineItemResult may be wrapped and trailing spaces
          // may be removed. Ignore them, but add text later from
          // InlineItem.
          continue;
        }
#if DCHECK_IS_ON()
        if (item.Type() == InlineItem::kBlockInInline) {
          DCHECK(line_info.HasForcedBreak());
        }
#endif
        if (item.Type() == InlineItem::kAtomicInline ||
            item.Type() == InlineItem::kBlockInInline) {
          // The max-size for atomic inlines are cached in |max_size_cache|.
          const uint32_t item_index = item.Index();
          position += (*max_size_cache)[item_index];
          continue;
        }
        if (item.Type() == InlineItem::kControl) {
          const char16_t c = items_data->text_content[item.StartOffset()];
          DCHECK(c != kLineFeed || line_info.HasForcedBreak());
          // Tabulation characters change the widths by their positions, so
          // their widths for the max size may be different from the widths for
          // the min size. Fall back to 2 pass for now.
          if (c == kTab) {
            AddTabulationCharacters(item, result.Length());
            continue;
          }
        }
        if (result.IsRubyColumn()) {
          ComputeFromMinSizeInternal(result.ruby_column->base_line);
          continue;
        }
        position += result.inline_size;
      }
    }
  };

  // Blink measures an initial letter box here, which mitto lays out as any
  // other box.

  FloatsMaxSize floats_max_size(input);
  bool can_compute_max_size_from_min_size = true;
  MaxSizeFromMinSize max_size_from_min_size(items_data, max_size_cache, node,
                                            &floats_max_size);

  LineInfo line_info;
  do {
    line_breaker.NextLine(&line_info);
    if (line_info.Results().empty()) {
      break;
    }

    LayoutUnit inline_size = line_info.Width();
    for (const InlineItemResult& item_result : line_info.Results()) {
      DCHECK(item_result.item);
      const InlineItem& item = *item_result.item;
      if (item.Type() != InlineItem::kFloating) {
        continue;
      }
      LayoutObject* floating_object = item.GetLayoutObject();
      DCHECK(floating_object && floating_object->IsFloating());

      BlockNode float_node(To<LayoutBox>(floating_object));

      MinMaxConstraintSpaceBuilder builder(space, style, float_node,
                                           /* is_new_fc */ true);
      builder.SetAvailableBlockSize(space.AvailableSize().block_size);
      builder.SetPercentageResolutionBlockSize(
          float_node.IsReplaced()
              ? space.ReplacedChildPercentageResolutionBlockSize()
              : space.PercentageResolutionBlockSize());
      const auto float_space = builder.ToConstraintSpace();

      const MinMaxSizesResult child_result =
          ComputeMinAndMaxContentContribution(
              style, float_node, float_space,
              MinMaxSizesInput::Unconstrained());
      LayoutUnit child_inline_margins =
          ComputeMarginsFor(float_space, float_node.Style(),
                            space.GetWritingDirection())
              .InlineSum();

      if (depends_on_block_constraints_out) {
        *depends_on_block_constraints_out |=
            child_result.depends_on_block_constraints;
      }

      if (mode == LineBreakerMode::kMinContent) {
        result = std::max(result,
                          child_result.sizes.min_size + child_inline_margins);
      }
      floats_max_size.AddFloat(
          float_node.Style(), style,
          child_result.sizes.max_size + child_inline_margins);
    }

    if (mode == LineBreakerMode::kMinContent) {
      result = std::max(result, inline_size);
      can_compute_max_size_from_min_size =
          can_compute_max_size_from_min_size &&
          // `box-decoration-break: clone` clones box decorations to each
          // fragment (line) that we cannot compute max-content from
          // min-content.
          !line_breaker.HasClonedBoxDecorations() &&
          !line_info.MayHaveRubyOverhang();
      if (can_compute_max_size_from_min_size) {
        max_size_from_min_size.ComputeFromMinSize(line_info);
      }
    } else {
      result = floats_max_size.ComputeMaxSizeForLine(inline_size, result);
    }
  } while (!line_breaker.IsFinished());

  if (mode == LineBreakerMode::kMinContent &&
      can_compute_max_size_from_min_size) {
    if (node.IsSvgText()) {
      *max_size_out = result;
      return result;
    }
    *max_size_out = max_size_from_min_size.Finish();

#if EXPENSIVE_DCHECKS_ARE_ON()
    // Check the max size matches to the value computed from 2 pass.
    LayoutUnit content_size = ComputeContentSize(
        node, container_writing_mode, space, input,
        LineBreakerMode::kMaxContent, max_size_cache, nullptr, nullptr);
    bool values_might_be_saturated =
        (*max_size_out)->MightBeSaturated() || content_size.MightBeSaturated();
    if (!values_might_be_saturated) {
      DCHECK_EQ((*max_size_out)->Round(), content_size.Round());
    }
#endif
  }

  return result;
}

// InlineItemSegments::Split(): cuts the segment at `index` at `offset`. Both
// parts keep what it was.
void SplitSegment(std::vector<RunSegmenter::Range>& segments,
                  size_t index,
                  uint32_t offset) {
  RunSegmenter::Range& segment = segments[index];
  DCHECK_LT(offset, segment.end);
  RunSegmenter::Range rest = segment;
  rest.start = offset;
  segment.end = offset;
  segments.insert(segments.begin() + index + 1, rest);
}

// InlineItemSegments::PopulateItemsFromFontOrientation(): gives the segments
// from `start_offset` to `end_offset` the orientation of their characters,
// cutting them where they begin or end within it.
size_t PopulateItemsFromFontOrientation(
    std::vector<RunSegmenter::Range>& segments,
    uint32_t start_offset,
    uint32_t end_offset,
    OrientationIterator::RenderOrientation render_orientation,
    size_t segment_index) {
  DCHECK_LT(start_offset, end_offset);
  DCHECK_LE(end_offset, segments.back().end);

  while (start_offset >= segments[segment_index].end) {
    ++segment_index;
  }
  if (start_offset != segments[segment_index].start) {
    SplitSegment(segments, segment_index, start_offset);
    ++segment_index;
  }

  for (;; ++segment_index) {
    RunSegmenter::Range& segment = segments[segment_index];
    segment.render_orientation = render_orientation;
    if (end_offset == segment.end) {
      ++segment_index;
      break;
    }
    if (end_offset < segment.end) {
      SplitSegment(segments, segment_index, end_offset);
      ++segment_index;
      break;
    }
  }

  return segment_index;
}

// InlineItemSegments::AppendMixedFontOrientation(): cuts the segments of the
// text from `start_offset` to `end_offset` where the orientation of its
// characters in `text-orientation: mixed` changes.
size_t AppendMixedFontOrientation(std::u16string_view text_content,
                                  uint32_t start_offset,
                                  uint32_t end_offset,
                                  size_t segment_index,
                                  std::vector<RunSegmenter::Range>& segments) {
  DCHECK_LT(start_offset, end_offset);
  OrientationIterator iterator(
      text_content.substr(start_offset, end_offset - start_offset),
      FontOrientation::kVerticalMixed);
  const uint32_t original_start_offset = start_offset;
  OrientationIterator::RenderOrientation orientation;
  for (; iterator.Consume(&end_offset, &orientation);
       start_offset = end_offset) {
    end_offset += original_start_offset;
    segment_index = PopulateItemsFromFontOrientation(
        segments, start_offset, end_offset, orientation, segment_index);
  }
  return segment_index;
}

}  // namespace

MinMaxSizesResult InlineNode::ComputeMinMaxSizes(
    WritingMode container_writing_mode,
    const ConstraintSpace& space,
    const MinMaxSizesInput& input) const {
  PrepareLayoutIfNeeded();

  // Compute the max of inline sizes of all line boxes with 0 available inline
  // size. This gives the min-content, the width where lines wrap at every
  // break opportunity.
  LineBreaker::MaxSizeCache max_size_cache;
  MinMaxSizes sizes;
  std::optional<LayoutUnit> max_size;
  bool depends_on_block_constraints = false;
  sizes.min_size = ComputeContentSize(
      *this, container_writing_mode, space, input, LineBreakerMode::kMinContent,
      &max_size_cache, &max_size, &depends_on_block_constraints);
  if (Style().IsInShrinkToFitSubtree()) {
    sizes.max_size =
        input.constrained_inline_size <= sizes.min_size
            ? sizes.min_size
            : ComputeContentSize(*this, container_writing_mode, space, input,
                                 LineBreakerMode::kContent, nullptr, nullptr,
                                 nullptr);
  } else if (max_size) {
    sizes.max_size = *max_size;
  } else {
    sizes.max_size = ComputeContentSize(*this, container_writing_mode, space,
                                        input, LineBreakerMode::kMaxContent,
                                        &max_size_cache, nullptr, nullptr);
  }

  // Negative text-indent can make min > max. Ensure max encompasses the min.
  sizes.max_size = std::max(sizes.min_size, sizes.max_size);

  return MinMaxSizesResult(sizes, depends_on_block_constraints);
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

bool InlineNode::HasRuby() const {
  return EnsureData().has_ruby;
}

bool InlineNode::HasTextEmphasis() const {
  return EnsureData().has_text_emphasis;
}

bool InlineNode::IsBlockLevel() const {
  return EnsureData().is_block_level;
}

bool InlineNode::IsBisectLineBreakDisabled() const {
  return EnsureData().is_bisect_line_break_disabled;
}

bool InlineNode::IsScoreLineBreakDisabled() const {
  // Blink also disables it where `::first-line` gives the first line items of
  // its own, which mitto has none of yet.
  return EnsureData().is_score_line_break_disabled;
}

bool InlineNode::HasStandInLayout() const {
  const InlineNodeData& data = EnsureData();
  if (data.has_stand_in_items) {
    return true;
  }
  // Blink's ShouldApplyTextFit() leaves out the same blocks, and those with an
  // initial letter, which HasStandInItems() has counted.
  if (Style().GetTextFit().type != TextFitType::kNone && !data.has_floats &&
      !data.has_ruby) {
    return true;
  }
  // ::first-line and text-box-trim reach into the first and the last lines of
  // the blocks inside, which this does not tell apart.
  for (const LayoutObject* object = GetLayoutBox(); object;
       object = object->Parent()) {
    const ComputedStyle& object_style = object->Style();
    if (object_style.TextBoxTrim() != ETextBoxTrim::kNone ||
        object_style.HasPseudoElementStyle(kPseudoIdFirstLine)) {
      return true;
    }
  }
  return false;
}

const Font& InlineNode::FontForTab() const {
  const Node* const node = GetLayoutBox()->GetNode();
  const StyleFont* const font =
      node && node->GetPseudoId() == kPseudoIdFirstLetter
          ? Style().ContainerFont()
          : Style().GetFont();
  DCHECK(font);
  return font->GetFont();
}

const InlineNodeData& InlineNode::EnsureData() const {
  LayoutBlockFlow* const block = GetLayoutBlockFlow();
  InlineNodeData* data = block->GetInlineNodeData();
  if (data && !block->NeedsCollectInlines()) {
    return *data;
  }
  data = CollectInlines();
  data->has_stand_in_items = HasStandInItems(*data);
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
  SegmentFontOrientation(*data);
  InlineItem::UpdateIndex(data->items);
  ShapeText(*data);
  block->SetInlineNodeData(data);
  block->ClearNeedsCollectInlines();
  if (IsTextCombine()) [[unlikely]] {
    // Here and not in Layout(), so that FragmentItemsBuilder can ask
    // LayoutTextCombine::UsesScaleX(), as in Blink. A text of
    // `text-combine-upright` takes a font chosen by the width of its text, so
    // its data is not taken over from before either.
    AdjustFontForTextCombineUprightAll(*data);
  }
  return *data;
}

// static
const OffsetMapping* InlineNode::GetOffsetMapping(
    LayoutBlockFlow* layout_block_flow) {
  if (layout_block_flow->NeedsLayout()) [[unlikely]] {
    // TODO(kojii): This shouldn't happen, but is not easy to fix all cases.
    // Return nullptr so that callers can chose to fail gracefully, or
    // null-deref. crbug.com/946004
    return nullptr;
  }
  // The items builder makes the mapping with the items, where Blink makes it
  // when it is first asked for. Blink CHECKs that the data is there. A block
  // whose children are blocks has none, and gets no mapping here.
  //
  // The block may be marked for another collection: here any new style of a
  // text marks it, also one with another color alone, which needs no layout.
  // The mapping still holds then.
  const InlineNodeData* data = layout_block_flow->GetInlineNodeData();
  if (!data) [[unlikely]] {
    return nullptr;
  }
  return data->offset_mapping.Get();
}

void InlineNode::PrepareLayoutIfNeeded() const {
  // The lines clear the layout marks of the texts and inline boxes that they
  // place, as Blink's do, so this touches no box while the data stays.
  EnsureData();
}

const SvgInlineNodeData& InlineNode::SvgNodeData() const {
  return *EnsureData().svg_node_data;
}

InlineNodeData* InlineNode::CollectInlines() const {
  auto* const data = bindings::MakeGarbageCollected<InlineNodeData>();
  if (!IsSvgText()) {
    InlineItemsBuilder builder(data->items, IsTextCombine());
    CollectInlines(builder, *data);
    return data;
  }

  {
    InlineItemsBuilder builder(data->items, /*svg_chunk_offsets=*/nullptr);
    CollectInlines(builder, *data);
  }
  SvgTextLayoutAttributesBuilder svg_attributes(*GetLayoutBlockFlow());
  svg_attributes.Build(data->text_content, data->items);
  SvgInlineNodeData* const svg_data = svg_attributes.CreateSvgInlineNodeData();
  data->svg_node_data = svg_data;
  FindSvgTextChunks(svg_attributes, *data->offset_mapping, *svg_data);
  if (svg_data->chunk_offsets.empty()) {
    return data;
  }

  // The characters that set the chunks apart make other items of the same text.
  auto* const data_of_chunks = bindings::MakeGarbageCollected<InlineNodeData>();
  InlineItemsBuilder builder(data_of_chunks->items, &svg_data->chunk_offsets);
  CollectInlines(builder, *data_of_chunks);
  data_of_chunks->svg_node_data = svg_data;
  return data_of_chunks;
}

void InlineNode::CollectInlines(InlineItemsBuilder& builder,
                                InlineNodeData& data) const {
  LayoutBlockFlow* const block = GetLayoutBlockFlow();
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
      } else if (object->IsLayoutOutsideListMarker()) {
        // LayoutListItem produces the 'outside' list marker as an inline
        // block. This is an out-of-flow item whose position is computed
        // automatically.
        builder.AppendListMarker(*object);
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

// Segment by orientation, only if vertical writing mode and items with
// 'text-orientation: mixed'. The segments of the script runs cover the text.
void InlineNode::SegmentFontOrientation(InlineNodeData& data) const {
  if (IsHorizontalTypographicMode()) {
    return;
  }

  const InlineItems& items = data.items;
  if (items.empty()) {
    return;
  }
  DCHECK_EQ(data.segments.empty() ? 0u : data.segments.back().end,
            data.text_content.size());
  size_t segment_index = 0;

  for (size_t i = 0; i < items.size(); ++i) {
    const InlineItem& item = *items[i];
    if (item.Type() == InlineItem::kText && item.Length() &&
        item.Style().GetFont()->GetFont().description().orientation ==
            FontOrientation::kVerticalMixed) {
      segment_index = AppendMixedFontOrientation(
          data.text_content, item.StartOffset(), item.EndOffset(),
          segment_index, data.segments);
    }
  }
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

void InlineNode::ShapeText(InlineNodeData& data,
                           const Font* override_font) const {
  const std::u16string& text_content = data.text_content;
  const InlineItems& items = data.items;
  const bool allow_word_spacing_anywhere =
      IsSvgText() || Style().ShouldPreserveWhiteSpaces();
  TextAutoSpace auto_space(data);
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
    const Font& font = override_font
                           ? *override_font
                           : start_item.FontWithSvgScaling().GetFont();
#if DCHECK_IS_ON()
    if (!IsTextCombine()) {
      DCHECK(!override_font);
    } else {
      DCHECK_EQ(font.description().orientation,
                fonts::FontOrientation::kHorizontal);
      LayoutTextCombine::AssertStyleIsValid(start_item.Style());
      DCHECK(!override_font || font.description().width_variant !=
                                   fonts::FontWidthVariant::kRegularWidth);
    }
#endif
    // Symbol marker is painted as graphics. Create a ShapeResult of space
    // glyphs with the desired size to make it less special for line breaker.
    if (start_item.IsSymbolMarker()) [[unlikely]] {
      const LayoutUnit symbol_width = list_marker::WidthOfSymbol(
          start_item.Style(),
          To<LayoutText>(start_item.GetLayoutObject())->Symbol());
      items[index++]->SetShapeResult(ToShared(ShapeResult::CreateForSpaces(
          font, start_item.Direction(), start_item.StartOffset(),
          start_item.Length(), symbol_width.ToFloat())));
      is_start_of_paragraph = false;
      continue;
    }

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
      DCHECK(!IsTextCombine()) << GetLayoutBlockFlow();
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

  auto_space.ApplyIfNeeded(*this, data, data.has_ruby);
}

void InlineNode::AdjustFontForTextCombineUprightAll(
    InlineNodeData& data) const {
  DCHECK(IsTextCombine()) << GetLayoutBlockFlow();

  const float content_width = CalculateWidthForTextCombine(data);
  if (content_width == 0.0f) [[unlikely]] {
    return;  // See "fast/css/zero-font-size-crash.html".
  }
  auto& text_combine = *To<LayoutTextCombine>(GetLayoutBlockFlow());
  const float desired_width = text_combine.DesiredWidth();
  text_combine.ResetLayout();
  if (desired_width == 0.0f) [[unlikely]] {
    // See http://crbug.com/1342520
    return;
  }
  if (content_width <= desired_width) {
    return;
  }

  const Font& font = Style().GetFont()->GetFont();
  fonts::FontDescription description = font.description();

  // Try the fonts of a narrower width.
  static constexpr fonts::FontWidthVariant kWidthVariants[] = {
      fonts::FontWidthVariant::kHalfWidth, fonts::FontWidthVariant::kThirdWidth,
      fonts::FontWidthVariant::kQuarterWidth};
  for (const fonts::FontWidthVariant width_variant : kWidthVariants) {
    description.width_variant = width_variant;
    auto compressed_font =
        std::make_unique<Font>(font.cache(), description, font.selector());
    ShapeText(data, compressed_font.get());
    if (CalculateWidthForTextCombine(data) <= desired_width) {
      text_combine.SetCompressedFont(std::move(compressed_font));
      return;
    }
  }

  // No narrower font fits in an em, so the style's font takes a scale.
  ShapeText(data);
  DCHECK_EQ(content_width, CalculateWidthForTextCombine(data));
  DCHECK_NE(content_width, 0.0f);
  text_combine.SetScaleX(desired_width / content_width);
}

}  // namespace mitto
