// Copyright 2024 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/inline/logical_line_builder.h"

#include <algorithm>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/fonts/font.h"
#include "mitto/layout/box_fragment_builder.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/inline/inline_box_state.h"
#include "mitto/layout/inline/inline_break_token.h"
#include "mitto/layout/inline/inline_child_layout_context.h"
#include "mitto/layout/inline/inline_item.h"
#include "mitto/layout/inline/inline_item_result_ruby_column.h"
#include "mitto/layout/inline/inline_layout_algorithm.h"
#include "mitto/layout/inline/inline_node_data.h"
#include "mitto/layout/inline/justification_utils.h"
#include "mitto/layout/inline/line_breaker.h"
#include "mitto/layout/inline/line_info.h"
#include "mitto/layout/inline/logical_line_item.h"
#include "mitto/layout/inline/ruby_utils.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/layout_text_combine.h"
#include "mitto/layout/logical_box_fragment.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/style_font.h"
#include "mitto/text/bidi_paragraph.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

LogicalLineBuilder::LogicalLineBuilder(InlineNode node,
                                       const ConstraintSpace& constraint_space,
                                       const InlineBreakToken* break_token,
                                       InlineLayoutStateStack* state_stack,
                                       InlineChildLayoutContext* context)
    : node_(node),
      constraint_space_(constraint_space),
      break_token_(break_token),
      box_states_(state_stack),
      context_(context),
      baseline_type_(node.Style().GetFontBaseline()),
      quirks_mode_(!node.GetDocument().InNoQuirksMode()) {}

LogicalLineBuilder::~LogicalLineBuilder() = default;

void LogicalLineBuilder::CreateLine(LineInfo* line_info,
                                    LogicalLineItems* line_box,
                                    InlineLayoutAlgorithm* main_line_helper) {
  InlineItemResults* line_items = line_info->MutableResults();

  // Compute heights of all inline items by placing the dominant baseline at 0.
  // The baseline is adjusted after the height of the line box is computed.
  const LineHeightMode line_height_mode =
      quirks_mode_ ? LineHeightMode::kQuirk : LineHeightMode::kNormal;
  const ComputedStyle& line_style = line_info->LineStyle();
  box_states_->SetIsEmptyLine(line_info->IsEmptyLine());
  InlineBoxState* box = box_states_->OnBeginPlaceItems(
      node_, *line_info, baseline_type_, line_height_mode, line_box);

  // List items trigger strict line height, i.e. we make room for the line box
  // strut, for *every* line. This matches other browsers. The intention may
  // have been to make sure that there's always room for the list item marker,
  // but that doesn't explain why it's done for every line...
  if (quirks_mode_ && line_style.IsDisplayListItem()) {
    box->ComputeTextMetrics(line_style, *box->font, baseline_type_);
  }

#if DCHECK_IS_ON()
  if (line_info->IsBlockInInline()) {
    DCHECK_EQ(line_items->size(), 1u);
    DCHECK_EQ((*line_items)[0].item->Type(), InlineItem::kBlockInInline);
  }
#endif
  box = HandleItemResults(*line_info, *line_items, line_box, main_line_helper,
                          box);

  box_states_->OnEndPlaceItems(constraint_space_, line_box, baseline_type_);

  if (node_.IsBidiEnabled()) [[unlikely]] {
    box_states_->PrepareForReorder(line_box);
    BidiReorder(line_info->BaseDirection(), line_box,
                box_states_->RubyColumnList());
    box_states_->UpdateAfterReorder(line_box);
  } else {
    DCHECK(IsLtr(line_info->BaseDirection()));
  }

  for (const auto& logical_column : box_states_->RubyColumnList()) {
    const auto& [left_inset, right_inset] = logical_column->base_insets;
    ApplyLeftAndRightExpansion(
        left_inset, right_inset,
        line_box->AsSpan().subspan(logical_column->start_index,
                                   logical_column->size));
  }
}

InlineBoxState* LogicalLineBuilder::HandleItemResults(
    const LineInfo& line_info,
    InlineItemResults& line_items,
    LogicalLineItems* line_box,
    InlineLayoutAlgorithm* main_line_helper,
    InlineBoxState* box) {
  for (uint32_t i = 0; i < line_items.size(); ++i) {
    InlineItemResult& item_result = line_items[i];
    DCHECK(item_result.item);
    const InlineItem& item = *item_result.item;
    if (item.Type() == InlineItem::kText) {
      DCHECK(item.GetLayoutObject());
      DCHECK(item.GetLayoutObject()->IsText());

      if (!item_result.Length()) [[unlikely]] {
        // Empty or fully collapsed text isn't needed for layout, but needs
        // `ClearNeedsLayout()`.
        LayoutObject* layout_object = item.GetLayoutObject();
        if (layout_object->NeedsLayout()) {
          layout_object->ClearNeedsLayout();
        }
        continue;
      }
      DCHECK(item_result.shape_result);

      if (quirks_mode_) [[unlikely]] {
        box->EnsureTextMetrics(item.Style(), *box->font, baseline_type_);
      }

      // Take all used fonts into account if 'line-height: normal'.
      if (box->include_used_fonts) {
        box->AccumulateUsedFonts(item_result.shape_result->data);
      }

      DCHECK(item.TextType() == TextItemType::kNormal || item.IsSymbolMarker());
      if (item_result.is_hyphenated) [[unlikely]] {
        DCHECK(item_result.hyphen);
        const LayoutUnit hyphen_inline_size = item_result.hyphen.InlineSize();
        line_box->AddChild(item, item_result, item_result.TextOffset(),
                           box->text_top,
                           item_result.inline_size - hyphen_inline_size,
                           box->text_height, item.BidiLevel());
        PlaceHyphen(item_result, hyphen_inline_size, line_box, box);
      } else if (node_.IsTextCombine()) [[unlikely]] {
        // We make combined text at block offset 0 with 1em height.
        // Painter paints text at block offset + |font.internal_leading / 2|.
        const LayoutUnit one_em = item.Style().ComputedFontSizeAsFixed();
        const LayoutUnit text_height = one_em;
        const LayoutUnit text_top = LayoutUnit();
        line_box->AddChild(item, item_result, item_result.TextOffset(),
                           text_top, item_result.inline_size, text_height,
                           item.BidiLevel());
      } else {
        line_box->AddChild(item, item_result, item_result.TextOffset(),
                           box->text_top, item_result.inline_size,
                           box->text_height, item.BidiLevel());
      }

      // Text boxes always need full paint invalidations.
      item.GetLayoutObject()->ClearNeedsLayout();

    } else if (item.Type() == InlineItem::kControl) {
      PlaceControlItem(item, line_info.ItemsData().text_content, &item_result,
                       line_box, box);
    } else if (item.Type() == InlineItem::kOpenTag) {
      box = HandleOpenTag(item, item_result, line_box);
    } else if (item.Type() == InlineItem::kCloseTag) {
      box = HandleCloseTag(item, item_result, line_box, box);
    } else if (item.Type() == InlineItem::kAtomicInline) {
      box = PlaceAtomicInline(item, &item_result, line_box);
      has_relative_positioned_items_ |=
          item.Style().GetPosition() == EPosition::kRelative;
    } else if (item.Type() == InlineItem::kBlockInInline) {
      DCHECK(line_info.IsBlockInInline());
      DCHECK(main_line_helper);
      main_line_helper->PlaceBlockInInline(item, &item_result, line_box);
    } else if (item.Type() == InlineItem::kOpenRubyColumn) {
      if (item_result.ruby_column) {
        box = PlaceRubyColumn(line_info, item_result, *line_box, box);
      } else {
        line_box->AddChild(item.BidiLevel());
      }
    } else if (item.Type() == InlineItem::kCloseRubyColumn) {
      line_box->AddChild(item.BidiLevel());
    } else if (item.Type() == InlineItem::kRubyLinePlaceholder) {
      // Overhang values are zero or negative.
      const LayoutUnit start_overhang = item_result.margins.inline_start;
      const LayoutUnit end_overhang = item_result.margins.inline_end;
      // Adds a LogicalLineItem with an InlineItem to check its
      // InlineItemType later.
      line_box->AddChild(
          item, item_result, item_result.TextOffset(),
          /*block_offset=*/LayoutUnit(),
          item_result.inline_size + start_overhang + end_overhang,
          /*text_height=*/LayoutUnit(), item.BidiLevel());
      (*line_box)[line_box->size() - 1].rect.offset.inline_offset =
          start_overhang;
    } else if (item.Type() == InlineItem::kListMarker) {
      PlaceListMarker(item);
    } else if (item.Type() == InlineItem::kOutOfFlowPositioned) {
      // An inline-level OOF child positions itself based on its direction, a
      // block-level OOF child positions itself based on the direction of its
      // block-level container.
      const WritingDirectionMode writing_direction =
          item.GetLayoutObject()->Style().IsOriginalDisplayInlineType()
              ? WritingDirectionMode(constraint_space_.GetWritingMode(),
                                     item.Direction())
              : constraint_space_.GetWritingDirection();

      line_box->AddChild(
          LogicalLineItem::OutOfFlowPositioned(item, writing_direction));
      has_out_of_flow_positioned_items_ = true;
    } else if (item.Type() == InlineItem::kFloating) {
      if (item_result.positioned_float) {
        if (!item_result.positioned_float->break_before_token) {
          line_box->AddChild(LogicalLineItem::PositionedFloat(
              item, item_result.positioned_float));
        }
      } else {
        line_box->AddChild(
            LogicalLineItem::UnpositionedFloat(item, item_result.Start()));
      }
      has_floating_items_ = true;
      has_relative_positioned_items_ |=
          item.Style().GetPosition() == EPosition::kRelative;
    } else if (item.Type() == InlineItem::kBidiControl) {
      line_box->AddChild(item.BidiLevel());
    }
  }
  return box;
}

InlineBoxState* LogicalLineBuilder::HandleOpenTag(
    const InlineItem& item,
    const InlineItemResult& item_result,
    LogicalLineItems* line_box) {
  InlineBoxState* box = box_states_->OnOpenTag(
      constraint_space_, item, item_result, baseline_type_, line_box);
  // Compute text metrics for all inline boxes since even empty inlines
  // influence the line height, except when quirks mode and the box is empty
  // for the purpose of empty block calculation.
  // https://drafts.csswg.org/css2/visudet.html#line-height
  if (!quirks_mode_ || !item.IsEmptyItem()) {
    box->ComputeTextMetrics(item.Style(), *box->font, baseline_type_);
  }
  return box;
}

InlineBoxState* LogicalLineBuilder::HandleCloseTag(
    const InlineItem& item,
    const InlineItemResult& item_result,
    LogicalLineItems* line_box,
    InlineBoxState* box) {
  if (quirks_mode_ && !item.IsEmptyItem()) [[unlikely]] {
    box->EnsureTextMetrics(item.Style(), *box->font, baseline_type_);
  }
  box =
      box_states_->OnCloseTag(constraint_space_, line_box, box, baseline_type_);
  // Just clear |NeedsLayout| flags. Culled inline boxes do not need paint
  // invalidations. If this object produces box fragments,
  // |InlineBoxStateStack| takes care of invalidations.
  item.GetLayoutObject()->ClearNeedsLayout();
  return box;
}

void LogicalLineBuilder::PlaceControlItem(const InlineItem& item,
                                          std::u16string_view text_content,
                                          InlineItemResult* item_result,
                                          LogicalLineItems* line_box,
                                          InlineBoxState* box) {
  DCHECK_EQ(item.Type(), InlineItem::kControl);
  DCHECK_GE(item.Length(), 1u);
  DCHECK(!item.TextShapeResult());
  DCHECK_NE(item.TextType(), TextItemType::kNormal);
#if DCHECK_IS_ON()
  item.CheckTextType(text_content);
#endif

  // Don't generate fragments if this is a generated (not in DOM) break
  // opportunity during the white space collapsing in InlineItemBuilder.
  if (item.IsGeneratedForLineBreak()) [[unlikely]] {
    return;
  }

  DCHECK(item.GetLayoutObject());
  DCHECK(item.GetLayoutObject()->IsText());
  item.GetLayoutObject()->ClearNeedsLayout();

  if (!item_result->Length()) [[unlikely]] {
    // Empty or fully collapsed text isn't needed for layout, but needs
    // `ClearNeedsLayout()`.
    return;
  }

  if (quirks_mode_ && !box->HasMetrics()) [[unlikely]] {
    box->EnsureTextMetrics(item.Style(), *box->font, baseline_type_);
  }

  line_box->AddChild(item, std::move(item_result->shape_result),
                     item_result->TextOffset(), box->text_top,
                     item_result->inline_size, box->text_height,
                     item.BidiLevel());
}

// Place a list marker.
void LogicalLineBuilder::PlaceListMarker(const InlineItem& item) {
  if (quirks_mode_) [[unlikely]] {
    box_states_->LineBoxState().EnsureTextMetrics(
        item.Style(), item.Style().GetFont()->GetFont(), baseline_type_);
  }
}

void LogicalLineBuilder::PlaceHyphen(const InlineItemResult& item_result,
                                     LayoutUnit hyphen_inline_size,
                                     LogicalLineItems* line_box,
                                     InlineBoxState* box) {
  DCHECK(item_result.item);
  DCHECK(item_result.is_hyphenated);
  DCHECK(item_result.hyphen);
  DCHECK_EQ(hyphen_inline_size, item_result.hyphen.InlineSize());
  const InlineItem& item = *item_result.item;
  line_box->AddChild(item, item_result.hyphen.GetSharedShapeResult(),
                     item_result.hyphen.Text(), box->text_top,
                     hyphen_inline_size, box->text_height, item.BidiLevel());
}

// Place a LayoutResult into the line box.
InlineBoxState* LogicalLineBuilder::PlaceAtomicInline(
    const InlineItem& item,
    InlineItemResult* item_result,
    LogicalLineItems* line_box) {
  DCHECK(item_result->layout_result);

  // Reset the ellipsizing state. Atomic inline is monolithic.
  LayoutObject* layout_object = item.GetLayoutObject();
  DCHECK(layout_object);
  DCHECK(layout_object->IsAtomicInline());
  DCHECK(To<LayoutBox>(layout_object)->IsMonolithic());
  layout_object->SetIsTruncated(false);

  InlineBoxState* box = box_states_->OnOpenTag(
      constraint_space_, item, *item_result, baseline_type_, *line_box);

  if (!IsA<LayoutTextCombine>(layout_object)) [[likely]] {
    PlaceLayoutResult(item_result, line_box, box,
                      box->margins.inline_start + item_result->spacing_before);
  } else {
    // The metrics should be as text instead of atomic inline box.
    const ComputedStyle& style = layout_object->Parent()->Style();
    box->ComputeTextMetrics(style, style.GetFont()->GetFont(), baseline_type_);
    // Note: |item_result->spacing_before| is non-zero if this |item_result|
    // is |LayoutTextCombine| and after CJK character.
    // See "text-combine-justify.html".
    const LayoutUnit inline_offset =
        box->margins.inline_start + item_result->spacing_before;
    line_box->AddChild(item_result->layout_result.Get(),
                       LogicalOffset{inline_offset, box->text_top},
                       item_result->inline_size, /*children_count=*/0,
                       item.BidiLevel());
    item_result->layout_result = nullptr;
  }

  return box_states_->OnCloseTag(constraint_space_, line_box, box,
                                 baseline_type_);
}

// Place a LayoutResult into the line box.
void LogicalLineBuilder::PlaceLayoutResult(InlineItemResult* item_result,
                                           LogicalLineItems* line_box,
                                           InlineBoxState* box,
                                           LayoutUnit inline_offset) {
  DCHECK(item_result->layout_result);
  DCHECK(item_result->item);
  const InlineItem& item = *item_result->item;
  const FontHeight metrics =
      LogicalBoxFragment(constraint_space_.GetWritingDirection(),
                         To<PhysicalBoxFragment>(
                             item_result->layout_result->GetPhysicalFragment()))
          .BaselineMetrics(item_result->margins, baseline_type_);
  if (box) {
    box->metrics.Unite(metrics);
  }

  const LayoutUnit line_top = item_result->margins.line_over - metrics.ascent;
  line_box->AddChild(
      item_result->layout_result.Get(), LogicalOffset{inline_offset, line_top},
      item_result->inline_size, /*children_count=*/0, item.BidiLevel());
  item_result->layout_result = nullptr;
}

InlineBoxState* LogicalLineBuilder::PlaceRubyColumn(
    const LineInfo& line_info,
    InlineItemResult& item_result,
    LogicalLineItems& line_box,
    InlineBoxState* box) {
  InlineItemResultRubyColumn& ruby_column = *item_result.ruby_column;
  bool on_start_edge = false;
  bool on_end_edge = false;
  std::optional<LayoutUnit> line_available_size;
  if (!node_.IsBidiEnabled() && !line_info.IsRubyBase() &&
      !line_info.IsRubyText() &&
      (line_info.TextAlign() == ETextAlign::kJustify ||
       (line_info.IsLastLine() &&
        line_info.LineStyle().GetTextAlign(/*is_last_line=*/false) ==
            ETextAlign::kJustify))) {
    on_start_edge = ruby_column.base_line.InflowStartOffset() ==
                    line_info.InflowStartOffset();
    if (line_info.TextAlign() == ETextAlign::kJustify) {
      const uint32_t end_text_offset = ruby_column.base_line.EndTextOffset();
      const uint32_t inflow_end = line_info.InflowEndOffsetWithoutForcedBreak();
      on_end_edge = end_text_offset == inflow_end;

      // If this is the only item in the line and is a base-shorter ruby and
      // the line has text-align:justify, ApplyJustification() did nothing
      // because this item is represented as an OBJECT REPLACEMENT CHARACTER.
      // We expand the item by ruby-align processing.
      if (on_start_edge && on_end_edge &&
          item_result.inline_size > ruby_column.base_line.Width()) {
        line_available_size = line_info.AvailableWidth();
      }
    }
  }
  std::pair<LayoutUnit, LayoutUnit> base_insets =
      ApplyRubyAlign(line_available_size.value_or(item_result.inline_size -
                                                  item_result.spacing_before),
                     on_start_edge, on_end_edge, ruby_column.base_line);

  // Set up LogicalRubyColumns. This should be done before consuming the base
  // InlineItemResults because it might contain ruby columns, and annotation
  // level detection depends on the LogicalRubyColumn creation order.
  const uint32_t start_index = line_box.size();
  const size_t ruby_column_start_index = box_states_->RubyColumnList().size();
  for (const RubyPosition position : ruby_column.position_list) {
    LogicalRubyColumn& logical_column = box_states_->CreateRubyColumn();
    logical_column.start_index = start_index;
    logical_column.ruby_position = position;
  }

  box = HandleItemResults(line_info, *ruby_column.base_line.MutableResults(),
                          &line_box, /*main_line_helper=*/nullptr, box);
  if (start_index == line_box.size() && node_.IsBidiEnabled()) {
    // If the base is empty, we need to add a placeholder so that a ruby column
    // can track the corresponding base position after BiDi reorder.
    line_box.AddChild(item_result.item->BidiLevel());
  }
  const uint32_t column_base_size = line_box.size() - start_index;

  for (uint32_t i = 0; i < ruby_column.annotation_line_list.size(); ++i) {
    LineInfo& annotation_line = ruby_column.annotation_line_list[i];
    LogicalRubyColumn& logical_column =
        *box_states_->RubyColumnList()[ruby_column_start_index + i];
    if (i == 0) {
      logical_column.base_insets = base_insets;
      logical_column.base_insets.first += item_result.spacing_before;
    }
    logical_column.size = column_base_size;
    PlaceRubyAnnotation(item_result, line_available_size, i, annotation_line,
                        logical_column);
  }

  return box;
}

void LogicalLineBuilder::PlaceRubyAnnotation(
    InlineItemResult& item_result,
    std::optional<LayoutUnit> line_available_size,
    uint32_t index,
    LineInfo& annotation_line,
    LogicalRubyColumn& logical_column) {
  const auto [left_inset, right_inset] =
      ApplyRubyAlign(line_available_size.value_or(
                         item_result.inline_size -
                         item_result.ruby_column->last_base_glyph_spacing -
                         item_result.spacing_before),
                     /*on_start_edge=*/false,
                     /*on_end_edge=*/false, annotation_line);

  auto* const line_items = bindings::MakeGarbageCollected<LogicalLineItems>();
  LogicalLineBuilder annotation_builder(node_, constraint_space_,
                                        /*break_token=*/nullptr,
                                        &logical_column.state_stack, context_);
  if (item_result.ruby_column->is_continuation &&
      !annotation_line.Results().empty()) {
    CHECK(break_token_->RubyData());
    annotation_builder.RebuildBoxStates(
        annotation_line,
        break_token_->RubyData()->annotation_data[index].start_item_index,
        annotation_line.Results()[0].item_index);
  }
  annotation_builder.CreateLine(&annotation_line, line_items,
                                /*main_line_helper=*/nullptr);
  ApplyLeftAndRightExpansion(left_inset, right_inset, line_items->AsSpan());

  logical_column.state_stack.ComputeInlinePositions(
      line_items, item_result.spacing_before,
      /*ignore_box_margin_border_padding=*/false);

  logical_column.annotation_items = line_items;
}

void LogicalLineBuilder::BidiReorder(
    TextDirection base_direction,
    LogicalLineItems* line_box,
    HeapValueVector<cppgc::Member<LogicalRubyColumn>>& column_list) {
  if (line_box->IsEmpty()) {
    return;
  }

  // TODO(kojii): UAX#9 L1 is not supported yet. Supporting L1 may change
  // embedding levels of parts of runs, which requires to split items.
  // http://unicode.org/reports/tr9/#L1
  // BidiResolver does not support L1 crbug.com/316409.

  // A sentinel value for items that are opaque to bidi reordering. Should be
  // larger than the maximum resolved level.
  constexpr UBiDiLevel kOpaqueBidiLevel = 0xff;
  static_assert(kOpaqueBidiLevel > UBIDI_MAX_EXPLICIT_LEVEL + 1);

  // The base direction level is used for the items that should ignore its
  // original level and just use the paragraph level, as trailing opaque
  // items and items with only trailing whitespaces.
  const UBiDiLevel base_direction_level = IsLtr(base_direction) ? 0 : 1;

  // Create a list of chunk indices in the visual order.
  // ICU |ubidi_getVisualMap()| works for a run of characters. Since we can
  // handle the direction of each run, we use |ubidi_reorderVisual()| to reorder
  // runs instead of characters.
  std::vector<UBiDiLevel> levels;
  levels.reserve(line_box->size());
  bool has_opaque_items = false;
  for (const LogicalLineItem& item : *line_box) {
    if (item.IsOpaqueToBidiReordering()) {
      levels.push_back(kOpaqueBidiLevel);
      has_opaque_items = true;
      continue;
    }
    DCHECK_NE(item.bidi_level, kOpaqueBidiLevel);
    // UAX#9 L1: trailing whitespaces should use paragraph direction.
    if (item.has_only_bidi_trailing_spaces) {
      levels.push_back(base_direction_level);
      continue;
    }
    levels.push_back(item.bidi_level);
  }

  // For opaque items, copy bidi levels from adjacent items.
  if (has_opaque_items) {
    // Use the paragraph level for trailing opaque items.
    UBiDiLevel last_level = base_direction_level;
    for (size_t i = levels.size(); i > 0; --i) {
      UBiDiLevel& level = levels[i - 1];
      if (level == kOpaqueBidiLevel) {
        level = last_level;
      } else {
        last_level = level;
      }
    }
  }

  const std::vector<int32_t> indices_in_visual_order =
      text::BidiParagraph::IndicesInVisualOrder(levels);

  // Reorder to the visual order.
  LogicalLineItems& visual_items = context_->AcquireTempLogicalLineItems();
  visual_items.ReserveInitialCapacity(line_box->size());
  for (const int32_t logical_index : indices_in_visual_order) {
    visual_items.AddChild(
        std::move((*line_box)[static_cast<uint32_t>(logical_index)]));
  }
  DCHECK_EQ(line_box->size(), visual_items.size());
  for (uint32_t i = 0; i < line_box->size(); ++i) {
    (*line_box)[i] = std::move(visual_items[i]);
  }
  context_->ReleaseTempLogicalLineItems(visual_items);

  // Adjust LogicalRubyColumn::start_index.
  if (column_list.empty()) {
    return;
  }
  std::vector<uint32_t> logical_to_visual(line_box->size());
  for (uint32_t i = 0; i < indices_in_visual_order.size(); ++i) {
    logical_to_visual[static_cast<uint32_t>(indices_in_visual_order[i])] = i;
  }
  for (const auto& column : column_list) {
    // Find the minimum visual index in the logical range
    // [column->start_index, column->EndIndex()).
    //
    // Base items in a ruby column are placed consecutively even after the
    // reorder because they are isolated. There is at least one of them.
    column->start_index =
        std::ranges::min(base::span(logical_to_visual)
                             .subspan(column->start_index, column->size));
  }
  // The order is important for RubyBlockPositionCalculator::HandleRubyLine().
  std::ranges::stable_sort(column_list, [](const auto& a, const auto& b) {
    return a->start_index != b->start_index ? a->start_index < b->start_index
                                            : a->size > b->size;
  });
}

void LogicalLineBuilder::RebuildBoxStates(const LineInfo& line_info,
                                          uint32_t start_item_index,
                                          uint32_t end_item_index) {
  // Compute which tags are not closed at the beginning of this line.
  CPPGC_PLUGIN_IGNORE("The ItemsData() of |line_info| holds the items.")
  InlineItemsData::OpenTagItems open_items;
  line_info.ItemsData().GetOpenTagItems(
      start_item_index, end_item_index - start_item_index, &open_items);

  // Create box states for tags that are not closed yet.
  LogicalLineItems& line_box = context_->AcquireTempLogicalLineItems();
  box_states_->OnBeginPlaceItems(
      node_, line_info, baseline_type_,
      quirks_mode_ ? LineHeightMode::kQuirk : LineHeightMode::kNormal,
      &line_box);
  for (const InlineItem* item : open_items) {
    InlineItemResult item_result;
    LineBreaker::ComputeOpenTagResult(*item, constraint_space_,
                                      node_.IsSvgText(), &item_result);
    HandleOpenTag(*item, item_result, &line_box);
  }
  context_->ReleaseTempLogicalLineItems(line_box);
}

}  // namespace mitto
