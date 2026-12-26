// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/out_of_flow_layout_part.cc

#include "mitto/layout/out_of_flow_layout_part.h"

#include <stddef.h>

#include <algorithm>
#include <functional>
#include <map>
#include <optional>
#include <vector>

#include "base/check.h"
#include "base/check_op.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/out_of_flow_data.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/absolute_utils.h"
#include "mitto/layout/anchor_evaluator_impl.h"
#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/disable_layout_side_effects_scope.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/geometry/writing_mode_converter.h"
#include "mitto/layout/inline/fragment_items_builder.h"
#include "mitto/layout/inline_containing_block_utils.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/length_utils.h"
#include "mitto/layout/replaced_size_utils.h"
#include "mitto/layout/scrollbars.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/style_anchor_types.h"

namespace mitto {

namespace {

LogicalBoxSides CalculateScrollDirection(
    const BlockNode& node,
    WritingDirectionMode writing_direction) {
  const bool has_top_overflow = node.HasTopOverflow();
  const bool has_left_overflow = node.HasLeftOverflow();
  return PhysicalBoxSides(has_top_overflow, !has_left_overflow,
                          !has_top_overflow, has_left_overflow)
      .ToLogical(writing_direction);
}

LogicalRect CalculateScrollRect(LogicalBoxSides scroll_direction,
                                const LogicalRect& container_rect,
                                const BoxStrut& padding,
                                const LogicalRect& inflow_bounds) {
  // The `inflow_bounds` is roughly the size of the content-rect within a
  // scrollable container. We want to *expand* the default rectangle - so take
  // the direction of the scrollable area, and try and expand it in that
  // direction if possible.
  LogicalRect rect = container_rect;

  if (scroll_direction.inline_start) {
    const LayoutUnit offset =
        inflow_bounds.InlineStartOffset() - padding.inline_start;
    rect.ShiftInlineStartEdgeTo(std::min(offset, rect.InlineStartOffset()));
  } else {
    const LayoutUnit offset =
        inflow_bounds.InlineEndOffset() + padding.inline_end;
    rect.ShiftInlineEndEdgeTo(std::max(offset, rect.InlineEndOffset()));
  }

  if (scroll_direction.block_start) {
    const LayoutUnit offset =
        inflow_bounds.BlockStartOffset() - padding.block_start;
    rect.ShiftBlockStartEdgeTo(std::min(offset, rect.BlockStartOffset()));
  } else {
    const LayoutUnit offset =
        inflow_bounds.BlockEndOffset() + padding.block_end;
    rect.ShiftBlockEndEdgeTo(std::max(offset, rect.BlockEndOffset()));
  }

  return rect;
}

// The styles that a positioned box can take: its own for a start, and then that
// of each of its position-try-fallbacks. Where an anchor or a fallback has a
// part in one, it is made when the turn comes, for which the box gets it.
class OOFCandidateStyleIterator {
  CPPGC_STACK_ALLOCATED();

 public:
  OOFCandidateStyleIterator(const LayoutBox& box,
                            AnchorEvaluatorImpl& anchor_evaluator)
      : box_(box),
        element_(box.GetElement()),
        fallbacks_(element_ ? box.Style().GetPositionTryFallbacks() : nullptr),
        anchor_evaluator_(anchor_evaluator) {
    // If the base styles contain anchor*() queries, or depend on other
    // information produced by the AnchorEvaluator, then the ComputedStyle
    // produced by the main style recalc pass (which has no AnchorEvaluator) is
    // incorrect. Now that we have an AnchorEvaluator, we can fix this.
    //
    // The style may be the result of a fallback too.
    if (fallbacks_ || (element_ && StyleDependsOnAnchor())) {
      const bool is_updated = UpdateStyle(/*fallback=*/nullptr);
      DCHECK(is_updated);
    }
  }

  // Null for none.
  const PositionTryFallbacks* Fallbacks() const { return fallbacks_.get(); }
  // Nullopt while the box has its own style.
  std::optional<size_t> TryFallbackIndex() const { return index_; }

  // Goes on to the next fallback whose @position-try rule is there, if any.
  bool MoveToNextStyle() {
    for (size_t i = index_ ? *index_ + 1 : 0;
         i < fallbacks_->Fallbacks().size(); ++i) {
      if (UpdateStyle(&fallbacks_->Fallbacks()[i])) {
        index_ = i;
        return true;
      }
    }
    return false;
  }

  // For where nothing fits.
  void MoveToLastSuccessfulOrStyleWithoutFallbacks() {
    std::optional<size_t> index;
    if (OutOfFlowData* const data = element_->GetOutOfFlowData()) {
      data->ClearPendingFallback();
      if (data->HasLastSuccessfulFallback(box_.Style())) {
        index = data->LastSuccessfulIndex();
      }
    }
    // There is nothing to remember, but after a later change something may fit.
    box_.GetDocument().RequestLayoutInFrame(LayoutReason::kPositionFallbacks);
    MoveTo(index);
  }

  void MoveToChosenTryFallbackIndex(std::optional<size_t> index) {
    box_.View()->GetBoxTree()->SetChosenFallback(*element_, *fallbacks_, index);
    MoveTo(index);
  }

 private:
  bool StyleDependsOnAnchor() const {
    const ComputedStyle& style = box_.Style();
    if (style.HasAnchorFunctions()) {
      return true;
    }
    // anchor-center offsets may need to be updated since the layout of the
    // anchor may have changed. anchor-center offsets are computed when a
    // default anchor is present.
    switch (style.GetDefaultAnchorData().GetType()) {
      case DefaultAnchorData::Type::kNone:
        return false;
      case DefaultAnchorData::Type::kAuto:
        return element_->ImplicitAnchorElement();
      case DefaultAnchorData::Type::kName:
        return true;
    }
  }

  void MoveTo(std::optional<size_t> index) {
    if (index == index_) {
      return;
    }
    if (index && !UpdateStyle(&fallbacks_->Fallbacks()[*index])) {
      // The rule is gone since it was chosen.
      index = std::nullopt;
    }
    if (!index) {
      UpdateStyle(/*fallback=*/nullptr);
    }
    index_ = index;
  }

  // Returns false if `fallback` has no rule.
  bool UpdateStyle(const PositionTryFallback* fallback) {
    if (!box_.View()->GetBoxTree()->UpdateForOutOfFlow(*element_, fallback,
                                                       anchor_evaluator_)) {
      return false;
    }
    // In order to avoid invalid cache hits, as the style isn't part of the
    // LayoutResult cache key.
    DCHECK_EQ(element_->GetLayoutObject(), &box_);
    element_->GetLayoutObject()->SetNeedsLayout(kMarkOnlyThis);
    return true;
  }

  const LayoutBox& box_;
  // Null for a box that no element has.
  Element* const element_;
  // Those of the box's own style, as a fallback cannot change them.
  const scoped_refptr<const PositionTryFallbacks> fallbacks_;
  AnchorEvaluatorImpl& anchor_evaluator_;
  std::optional<size_t> index_;
};

// The spec says:
// "Implementations may choose to impose an implementation-defined limit on the
// length of position fallbacks lists, to limit the amount of excess layout work
// that may be required. This limit must be at least five."
// The "+1" is because the first attempt is without anything from the position
// fallbacks list applied.
constexpr unsigned kMaxTryAttempts = 5 + 1;

// CalculateNonOverflowingRangeInOneAxis(), without the range of scrolling.
bool FitsInOneAxis(LayoutUnit margin_box_start,
                   LayoutUnit margin_box_end,
                   LayoutUnit imcb_start,
                   LayoutUnit imcb_end) {
  return margin_box_start - imcb_start >= LayoutUnit() &&
         imcb_end - margin_box_end >= LayoutUnit();
}

// A style with which the box fits.
struct NonOverflowingCandidate {
  // Nullopt for the style without a fallback.
  std::optional<size_t> try_fallback_index;
  PhysicalSize imcb_size;
};

// https://drafts.csswg.org/css-anchor-position-1/#position-try-order-property
// Puts the one to choose first.
void SortNonOverflowingCandidates(
    EPositionTryOrder position_try_order,
    WritingDirectionMode writing_direction,
    std::vector<NonOverflowingCandidate>& candidates) {
  bool is_by_width = false;
  switch (position_try_order) {
    case EPositionTryOrder::kNormal:
      return;
    case EPositionTryOrder::kMostWidth:
      is_by_width = true;
      break;
    case EPositionTryOrder::kMostHeight:
      break;
    case EPositionTryOrder::kMostBlockSize:
      is_by_width = !writing_direction.IsHorizontal();
      break;
    case EPositionTryOrder::kMostInlineSize:
      is_by_width = writing_direction.IsHorizontal();
      break;
  }
  std::ranges::stable_sort(
      candidates, std::ranges::greater(),
      [is_by_width](const NonOverflowingCandidate& candidate) {
        return is_by_width ? candidate.imcb_size.width
                           : candidate.imcb_size.height;
      });
}

}  // namespace

OutOfFlowLayoutPart::OutOfFlowLayoutPart(BoxFragmentBuilder* container_builder)
    : container_builder_(*container_builder),
      is_absolute_container_(Node().IsAbsoluteContainer()),
      is_fixed_container_(Node().IsFixedContainer()) {
  const BlockNode node = Node();
  const WritingDirectionMode writing_direction =
      GetConstraintSpace().GetWritingDirection();

  const BoxStrut border_scrollbar =
      container_builder_.Borders() + container_builder_.Scrollbar();
  const LogicalSize container_size =
      container_builder_.HasBlockSize()
          ? ShrinkLogicalSize(container_builder_.Size(), border_scrollbar)
          : LogicalSize();
  const LogicalRect container_rect(border_scrollbar.StartOffset(),
                                   container_size);
  const bool is_scroll_container = node.IsScrollContainer();
  const LogicalBoxSides scroll_direction =
      is_scroll_container ? CalculateScrollDirection(node, writing_direction)
                          : LogicalBoxSides(false);

  // Compute the scrollable containing-block. See:
  // https://drafts.csswg.org/css-position-4/#scrollable-containing-block
  std::optional<LogicalRect> scroll_rect;
  const std::optional<LogicalRect>& inflow_bounds =
      container_builder_.InflowBounds();
  if (is_scroll_container && container_builder_.HasBlockSize() &&
      inflow_bounds) {
    scroll_rect =
        CalculateScrollRect(scroll_direction, container_rect,
                            container_builder_.Padding(), *inflow_bounds);
  }

  default_containing_block_ = {.writing_direction = writing_direction,
                               .rect = container_rect,
                               .scroll_rect = scroll_rect,
                               .scroll_direction = scroll_direction};

  if (const auto* const view = DynamicTo<LayoutView>(node.GetLayoutBox())) {
    // "position: fixed" at the viewport doesn't ever use the `scroll_rect`.
    // Additionally we consider all directions to be unscrollable as the
    // fixed-pos won't contribute to the scrollable overflow.
    const LogicalSize viewport_size = ToLogicalSize(
        view->InitialContainingBlockSize(), node.Style().GetWritingMode());
    viewport_containing_block_ = {
        .writing_direction = writing_direction,
        .rect = LogicalRect(border_scrollbar.StartOffset(),
                            ShrinkLogicalSize(viewport_size, border_scrollbar)),
        .scroll_limit_rect = scroll_rect,
        .scroll_direction = LogicalBoxSides(false)};
  }
}

OutOfFlowLayoutPart::~OutOfFlowLayoutPart() = default;

void OutOfFlowLayoutPart::Run() {
  if (DisableLayoutSideEffectsScope::IsDisabled()) {
    // Given that layout with side-effects disabled is only used for size
    // measurements, and not actual layout, out-of-flow positioned elements
    // shouldn't affect the result. So don't waste time on something that cannot
    // affect the result.
    return;
  }

  // If the container is display-locked, then we skip the layout of descendants,
  // so we can early out immediately.
  const BlockNode node = Node();
  if (node.ChildLayoutBlockedByDisplayLock()) {
    return;
  }

  LayoutCandidates(container_builder_.TakeOutOfFlowPositionedCandidates());

  // If this is for the root fragment, now process top-layer elements.
  // We do this last as:
  //  - Additions/removals may occur while processing normal out-of-flow
  //    positioned elements (e.g. via a container-query).
  //  - They correctly reference any anchor()s from preceding elements.
  if (!container_builder_.IsRoot()) {
    return;
  }
  for (LayoutInputNode child = node.FirstChild(); child;
       child = child.NextSibling()) {
    if (!child.IsBlock()) {
      continue;
    }
    const BlockNode block_child = To<BlockNode>(child);
    if (!block_child.IsInTopLayer() || !block_child.IsOutOfFlowPositioned()) {
      continue;
    }

    // https://drafts.csswg.org/css-position-4/#top-styling
    // The static position for top-layer elements is just 0x0.
    container_builder_.AddOutOfFlowChildCandidate(
        block_child, LogicalStaticPosition(), /*allow_top_layer_nodes=*/true);

    // With one top-layer node added, run through the machinery again. Note
    // that we need to do this separately for each node, as laying out a node
    // may cause top-layer nodes to be added or removed.
    LayoutCandidates(container_builder_.TakeOutOfFlowPositionedCandidates());
  }
}

const OutOfFlowLayoutPart::ContainingBlockInfo&
OutOfFlowLayoutPart::GetContainingBlockInfo(
    const LogicalOofPositionedNode& candidate) const {
  if (const LayoutInline* const container = candidate.InlineContainer()) {
    const auto it = inline_containing_blocks_.find(container);
    CHECK(it != inline_containing_blocks_.end());
    return it->second;
  }
  if (candidate.Node().Style().GetPosition() == EPosition::kFixed &&
      viewport_containing_block_) {
    return *viewport_containing_block_;
  }
  return default_containing_block_;
}

void OutOfFlowLayoutPart::ComputeInlineContainingBlocks(
    const HeapValueVector<LogicalOofPositionedNode>& candidates) {
  InlineContainingBlockMap inline_container_fragments;
  for (const LogicalOofPositionedNode& candidate : candidates) {
    const LayoutInline* const inline_container = candidate.InlineContainer();
    if (inline_container &&
        !inline_containing_blocks_.contains(inline_container)) {
      inline_container_fragments.try_emplace(inline_container);
    }
  }
  if (inline_container_fragments.empty()) {
    return;
  }

  FragmentItemsBuilder* const items_builder = container_builder_.ItemsBuilder();
  DCHECK(items_builder);
  const PhysicalSize container_size = ToPhysicalSize(
      container_builder_.Size(), GetConstraintSpace().GetWritingMode());
  items_builder->ConvertToPhysical(container_size);

  // Fetch the inline start/end fragment geometry.
  ComputeInlineContainerGeometry(*items_builder, inline_container_fragments);
  for (const auto& [inline_container, geometry] : inline_container_fragments) {
    inline_containing_blocks_.emplace(
        inline_container, InlineContainingBlockInfo(inline_container->Style(),
                                                    geometry, container_size));
  }
}

OutOfFlowLayoutPart::ContainingBlockInfo
OutOfFlowLayoutPart::InlineContainingBlockInfo(
    const ComputedStyle& inline_style,
    const InlineContainingBlockGeometry& geometry,
    const PhysicalSize& container_size) const {
  // The calculation below determines the size of the inline containing block
  // rect.
  //
  // To perform this calculation we:
  // 1. Determine the start_offset "^", this is at the logical-start (wrt.
  //    default containing block), of the start fragment rect.
  // 2. Determine the end_offset "$", this is at the logical-end (wrt.
  //    default containing block), of the end  fragment rect.
  // 3. Determine the logical rectangle defined by these two offsets.
  //
  // Case 1a: Same direction, overlapping fragments.
  //      +---------------
  // ---> |^*****-------->
  //      +*----*---------
  //       *    *
  // ------*----*+
  // ----> *****$| --->
  // ------------+
  //
  // Case 1b: Different direction, overlapping fragments.
  //      +---------------
  // ---> ^******* <-----|
  //      *------*--------
  //      *      *
  // -----*------*
  // |<-- *******$ --->
  // ------------+
  //
  // Case 2a: Same direction, non-overlapping fragments.
  //             +--------
  // --------->  |^ ----->
  //             +*-------
  //              *
  // --------+    *
  // ------->|    $ --->
  // --------+
  //
  // Case 2b: Different direction, non-overlapping fragments.
  //             +--------
  // --------->  ^ <-----|
  //             *--------
  //             *
  // --------+   *
  // | <------   $  --->
  // --------+
  //
  // Note in cases [1a, 2a] we need to account for the inline borders of the
  // rectangles, where-as in [1b, 2b] we do not. This is handled by the check of
  // the two directions.
  //
  // Note in cases [2a, 2b] we don't allow a "negative" containing block size,
  // we clamp negative sizes to zero.
  const WritingDirectionMode container_writing_direction =
      default_containing_block_.writing_direction;
  const WritingDirectionMode inline_writing_direction =
      inline_style.GetWritingDirection();
  DCHECK_EQ(container_writing_direction.GetWritingMode(),
            inline_writing_direction.GetWritingMode());

  BoxStrut borders = ComputeBordersForInline(inline_style);
  if (container_writing_direction.Direction() !=
      inline_writing_direction.Direction()) {
    // Ignore inline borders if the blocks are in opposite directions.
    borders.inline_start = borders.inline_end = LayoutUnit();
  }

  const WritingModeConverter converter(container_writing_direction,
                                       container_size);

  // Step 1 - determine the start_offset.
  const LogicalOffset start_offset =
      converter.ToLogical(geometry.start_fragment_union_rect).offset +
      borders.StartOffset();

  // Step 2 - determine the end_offset.
  const LogicalOffset end_offset =
      converter.ToLogical(geometry.end_fragment_union_rect).EndOffset() -
      borders.EndOffset();

  // Step 3 - determine the logical rectangle.
  const LogicalSize inline_cb_size =
      LogicalDelta(end_offset - start_offset).ClampNegativeToZero();

  return {.writing_direction = inline_writing_direction,
          .rect = LogicalRect(start_offset, inline_cb_size)};
}

void OutOfFlowLayoutPart::LayoutCandidates(
    const HeapValueVector<LogicalOofPositionedNode>& candidates) {
  ComputeInlineContainingBlocks(candidates);
  for (const LogicalOofPositionedNode& candidate : candidates) {
    SaveStaticPosition(candidate);
    if (!IsContainingBlockForCandidate(candidate)) {
      container_builder_.AddOutOfFlowDescendant(candidate);
      continue;
    }

    DCHECK_EQ(container_builder_.GetLayoutObject(),
              candidate.Node().GetLayoutBox()->ContainingBlock());
    const NodeInfo node_info = {
        .node = candidate.Node(),
        .static_position = candidate.StaticPosition(),
        .container_info = GetContainingBlockInfo(candidate)};
    OffsetInfo offset_info = CalculateOffset(node_info);
    const LayoutResult* const result = LayoutOOFNode(node_info, offset_info);

    const BoxStrut margins =
        offset_info.node_dimensions.margins
            .ConvertToPhysical(node_info.node.Style().GetWritingDirection())
            .ConvertToLogical(container_builder_.GetWritingDirection());
    container_builder_.AddResult(*result, result->OutOfFlowPositionedOffset(),
                                 margins, /*relative_offset=*/std::nullopt,
                                 candidate.InlineContainer());

    // Sweep and lay out any candidates that might have been added as part of
    // laying out this child. This happens when a child has descendants that it
    // doesn't contain (typically fixed-positioned descendants).
    //
    // This needs to be done before handling layout siblings of this child, to
    // keep things in tree order, which is important for anchor positioning.
    LayoutCandidates(container_builder_.TakeOutOfFlowPositionedCandidates());
  }

  DCHECK(!container_builder_.HasOutOfFlowPositionedCandidates());
}

const LayoutResult* OutOfFlowLayoutPart::LayoutOOFNode(
    const NodeInfo& node_info,
    OffsetInfo& offset_info) {
  const BlockNode& node = node_info.node;
  BoxStrut scrollbars_before = ComputeScrollbars(GetConstraintSpace(), node);
  const LayoutResult* layout_result = Layout(node_info, offset_info);

  // Since out-of-flow positioning sets up a constraint space with fixed
  // inline-size, the regular layout code (|BlockNode::Layout()|) cannot
  // re-layout if it discovers that a scrollbar was added or removed. Handle
  // that situation here. The assumption is that if intrinsic logical widths are
  // dirty after layout, AND its inline-size depends on the intrinsic logical
  // widths, it means that scrollbars appeared or disappeared.
  if (!node.GetLayoutBox()->IntrinsicLogicalWidthsDirty() ||
      !offset_info.inline_size_depends_on_min_max_sizes) {
    return layout_result;
  }

  const WritingDirectionMode writing_direction =
      node.Style().GetWritingDirection();
  bool freeze_horizontal = false;
  bool freeze_vertical = false;
  BoxStrut scrollbars_after = ComputeScrollbars(GetConstraintSpace(), node);
  bool ignore_first_inline_freeze =
      scrollbars_after.InlineSum() && scrollbars_after.BlockSum();
  // If we're in a measure pass, freeze both scrollbars right away, to avoid
  // quadratic time complexity for deeply nested flexboxes.
  if (GetConstraintSpace().CacheSlot() == LayoutResultCacheSlot::kMeasure) {
    freeze_horizontal = freeze_vertical = true;
    ignore_first_inline_freeze = false;
  }
  do {
    // Freeze any scrollbars that appeared, and relayout. Repeat until both
    // have appeared, or until the scrollbar situation doesn't change,
    // whichever comes first.
    AddScrollbarFreeze(scrollbars_before, scrollbars_after, writing_direction,
                       &freeze_horizontal, &freeze_vertical);
    if (ignore_first_inline_freeze) {
      ignore_first_inline_freeze = false;
      // We allow to remove the inline-direction scrollbar only once
      // because the box might have unnecessary scrollbar due to
      // SetIsFixedInlineSize(true).
      if (writing_direction.IsHorizontal()) {
        freeze_horizontal = false;
      } else {
        freeze_vertical = false;
      }
    }
    scrollbars_before = scrollbars_after;
    const Scrollbars::FreezeScope freeze_scope(
        node.GetLayoutBox()->GetScrollbars(), freeze_horizontal,
        freeze_vertical);

    // The offset itself does not need to be recalculated. However, the
    // |node_dimensions| and |initial_layout_result| may need to be updated,
    // so recompute the OffsetInfo.
    offset_info = CalculateOffset(node_info);
    layout_result = Layout(node_info, offset_info);

    scrollbars_after = ComputeScrollbars(GetConstraintSpace(), node);
    DCHECK(!freeze_horizontal || !freeze_vertical ||
           scrollbars_after == scrollbars_before);
  } while (scrollbars_after != scrollbars_before);
  return layout_result;
}

OutOfFlowLayoutPart::OffsetInfo OutOfFlowLayoutPart::CalculateOffset(
    const NodeInfo& node_info) {
  const LayoutBox& box = *node_info.node.GetLayoutBox();
  const ContainingBlockInfo& container_info = node_info.container_info;
  // SizeForAnchorQueries().
  const LogicalSize container_size(container_builder_.InlineSize(),
                                   container_builder_.HasBlockSize()
                                       ? container_builder_.FragmentBlockSize()
                                       : LayoutUnit());
  // Note: This assumes @position-try rounds can't affect
  // writing-mode/position-anchor.
  AnchorEvaluatorImpl anchor_evaluator(
      box, container_builder_.GetAnchorMap(),
      *container_builder_.GetLayoutObject(),
      container_builder_.GetGridLayoutData(), container_info.writing_direction,
      container_size, container_info.rect, container_info.scroll_rect);
  OOFCandidateStyleIterator iter(box, anchor_evaluator);
  if (!iter.Fallbacks()) {
    return *TryCalculateOffset(node_info, box.Style(), anchor_evaluator,
                               /*try_fit_available_space=*/false);
  }

  // Unless `position-try-fallbacks` has changed, prefer the last successful
  // option.
  const OutOfFlowData* const oof_data = box.GetElement()->GetOutOfFlowData();
  const bool has_last_successful_option =
      oof_data && oof_data->HasLastSuccessfulFallback(box.Style());
  const EPositionTryOrder position_try_order = box.Style().PositionTryOrder();

  // If position-try-order is non-normal, then we collect *all* successfully
  // placed candidates, and sort them according to position-try-order.
  std::vector<NonOverflowingCandidate> candidates;
  bool is_last_successful_option_found = false;
  unsigned attempts_left = kMaxTryAttempts;
  do {
    const std::optional<OffsetInfo> offset_info =
        TryCalculateOffset(node_info, box.Style(), anchor_evaluator,
                           /*try_fit_available_space=*/true);
    if (offset_info) {
      const NonOverflowingCandidate candidate = {
          iter.TryFallbackIndex(), *offset_info->imcb_size_for_try_order};
      if (has_last_successful_option &&
          candidate.try_fallback_index == oof_data->LastSuccessfulIndex()) {
        // The last successful option still fits.
        candidates = {candidate};
        is_last_successful_option_found = true;
        break;
      }
      candidates.push_back(candidate);
    }
  } while ((candidates.empty() || has_last_successful_option ||
            position_try_order != EPositionTryOrder::kNormal) &&
           --attempts_left != 0 && iter.MoveToNextStyle());

  if (!is_last_successful_option_found) {
    SortNonOverflowingCandidates(position_try_order,
                                 container_info.writing_direction, candidates);
  }
  if (candidates.empty()) {
    // None of the fallbacks worked out.
    iter.MoveToLastSuccessfulOrStyleWithoutFallbacks();
  } else {
    iter.MoveToChosenTryFallbackIndex(candidates.front().try_fallback_index);
  }
  return *TryCalculateOffset(node_info, box.Style(), anchor_evaluator,
                             /*try_fit_available_space=*/false);
}

std::optional<OutOfFlowLayoutPart::OffsetInfo>
OutOfFlowLayoutPart::TryCalculateOffset(
    const NodeInfo& node_info,
    const ComputedStyle& style,
    const AnchorEvaluatorImpl& anchor_evaluator,
    bool try_fit_available_space) {
  const BlockNode& node = node_info.node;
  const ContainingBlockInfo& container_info = node_info.container_info;

  // If we have a valid default anchor, we use the scrollable containing-block:
  // https://drafts.csswg.org/css-position-4/#scrollable-containing-block
  const bool has_default_anchor =
      anchor_evaluator.DefaultAnchor(style.GetDefaultAnchorData());
  const LogicalRect base_rect = has_default_anchor && container_info.scroll_rect
                                    ? *container_info.scroll_rect
                                    : container_info.rect;
  const LogicalRect container_rect =
      anchor_evaluator.AdjustedContainingBlockRect(style.PositionAreaOffsets(),
                                                   has_default_anchor);

  const WritingDirectionMode default_writing_direction =
      GetConstraintSpace().GetWritingDirection();
  const WritingDirectionMode candidate_writing_direction =
      style.GetWritingDirection();
  const WritingDirectionMode container_writing_direction =
      container_info.writing_direction;

  const PhysicalSize container_physical_content_size = ToPhysicalSize(
      container_rect.size, default_writing_direction.GetWritingMode());

  // Create a constraint space to resolve border/padding/insets.
  ConstraintSpaceBuilder space_builder(GetConstraintSpace(),
                                       candidate_writing_direction,
                                       /*is_new_fc=*/true);
  space_builder.SetAvailableSize(container_rect.size);
  space_builder.SetPercentageResolutionSize(container_rect.size);
  const ConstraintSpace space = space_builder.ToConstraintSpace();

  const LogicalAlignment alignment = ComputeAlignment(
      style, container_writing_direction, candidate_writing_direction);

  const LogicalOofInsets insets =
      ComputeOutOfFlowInsets(style, space.AvailableSize(), alignment);

  // Adjust the |static_position| (which is currently relative to the default
  // container's border-box) to be relative to the padding-box.
  LogicalStaticPosition static_position = node_info.static_position;
  static_position.offset -= container_rect.offset;

  // Convert to the candidate's writing-direction.
  static_position = static_position
                        .ConvertToPhysical({default_writing_direction,
                                            container_physical_content_size})
                        .ConvertToLogical({candidate_writing_direction,
                                           container_physical_content_size});

  const InsetModifiedContainingBlock imcb = ComputeInsetModifiedContainingBlock(
      node, space.AvailableSize(), alignment, insets, static_position,
      container_writing_direction, candidate_writing_direction);

  const BoxStrut border_padding =
      ComputeBorders(space, node) + ComputePadding(space, style);

  const auto auto_size_behavior = [&](ItemPosition position,
                                      bool has_auto_inset) {
    // Any auto inset will trigger shrink-to-fit.
    if (has_auto_inset) {
      return AutoSizeBehavior::kFitContent;
    }

    // An explicit stretch will always win.
    if (position == ItemPosition::kStretch) {
      return AutoSizeBehavior::kStretchExplicit;
    }

    // Replaced/tables don't stretch in abspos.
    if (node.IsTable() || node.IsReplaced()) {
      return AutoSizeBehavior::kFitContent;
    }

    return position == ItemPosition::kNormal
               ? AutoSizeBehavior::kStretchImplicit
               : AutoSizeBehavior::kFitContent;
  };
  const AutoSizeBehavior inline_auto_size_behavior =
      auto_size_behavior(alignment.inline_alignment.GetComputedPosition(),
                         imcb.has_auto_inline_inset);
  const AutoSizeBehavior block_auto_size_behavior =
      auto_size_behavior(alignment.block_alignment.GetComputedPosition(),
                         imcb.has_auto_block_inset);

  std::optional<LogicalSize> replaced_size;
  if (node.IsReplaced()) {
    // Create a new space with the IMCB size, and stretch constraints.
    ConstraintSpaceBuilder builder(style.GetWritingMode(),
                                   style.GetWritingDirection(),
                                   /*is_new_fc=*/true);
    builder.SetAvailableSize(imcb.Size());
    builder.SetPercentageResolutionSize(space.PercentageResolutionSize());
    builder.SetInlineAutoBehavior(inline_auto_size_behavior);
    builder.SetBlockAutoBehavior(block_auto_size_behavior);
    replaced_size =
        ComputeReplacedSize(node, builder.ToConstraintSpace(), border_padding);
  }

  const LogicalAnchorCenterPosition anchor_center_position =
      ComputeAnchorCenterPosition(style, alignment, space.AvailableSize());

  // Determine how much we are allowed to overflow the original
  // containing-block (if applicable).
  // See: https://drafts.csswg.org/css-align-3/#auto-safety-position
  //
  // If we are fixed-pos, and have a default anchor - use the scroll-rect
  // instead of the original-rect as we can overflow *up to* that rectangle.
  // NOTE: We can't exceed as fixed-pos don't contribute to the overflow.
  // See: https://github.com/w3c/csswg-drafts/issues/14008
  BoxStrut overflow_limit_insets(
      container_rect, has_default_anchor && container_info.scroll_limit_rect
                          ? *container_info.scroll_limit_rect
                          : base_rect);
  // If we can scroll in the given direction, set the inset to "infinity".
  if (container_info.scroll_direction.inline_start) {
    overflow_limit_insets.inline_start = LayoutUnit::Min();
  }
  if (container_info.scroll_direction.inline_end) {
    overflow_limit_insets.inline_end = LayoutUnit::Min();
  }
  if (container_info.scroll_direction.block_start) {
    overflow_limit_insets.block_start = LayoutUnit::Min();
  }
  if (container_info.scroll_direction.block_end) {
    overflow_limit_insets.block_end = LayoutUnit::Min();
  }
  // Convert into the candidate writing-direction.
  overflow_limit_insets =
      overflow_limit_insets.ConvertToPhysical(default_writing_direction)
          .ConvertToLogical(candidate_writing_direction);

  OffsetInfo offset_info;
  LogicalOofDimensions& node_dimensions = offset_info.node_dimensions;
  offset_info.inline_size_depends_on_min_max_sizes = ComputeOofInlineDimensions(
      node, style, space, imcb, anchor_center_position, border_padding,
      replaced_size, overflow_limit_insets, inline_auto_size_behavior,
      block_auto_size_behavior, container_writing_direction, &node_dimensions);
  offset_info.initial_layout_result = ComputeOofBlockDimensions(
      node, style, space, imcb, anchor_center_position, border_padding,
      replaced_size, overflow_limit_insets, block_auto_size_behavior,
      container_writing_direction, &node_dimensions);

  if (try_fit_available_space) {
    const InsetModifiedContainingBlock imcb_for_position_fallback =
        ComputeIMCBForPositionFallback(
            space.AvailableSize(), alignment, insets, static_position,
            container_writing_direction, candidate_writing_direction);
    if (!FitsInOneAxis(node_dimensions.MarginBoxInlineStart(),
                       node_dimensions.MarginBoxInlineEnd(),
                       imcb_for_position_fallback.inline_start,
                       imcb_for_position_fallback.InlineEndOffset()) ||
        !FitsInOneAxis(node_dimensions.MarginBoxBlockStart(),
                       node_dimensions.MarginBoxBlockEnd(),
                       imcb_for_position_fallback.block_start,
                       imcb_for_position_fallback.BlockEndOffset())) {
      return std::nullopt;
    }
    offset_info.imcb_size_for_try_order =
        ToPhysicalSize(imcb_for_position_fallback.Size(),
                       candidate_writing_direction.GetWritingMode());
  }

  offset_info.container_content_size =
      ToLogicalSize(container_physical_content_size,
                    candidate_writing_direction.GetWritingMode());
  offset_info.imcb_block_size = imcb.BlockSize();
  offset_info.block_auto_size_behavior = block_auto_size_behavior;

  const BoxStrut inset =
      node_dimensions.inset.ConvertToPhysical(candidate_writing_direction)
          .ConvertToLogical(default_writing_direction);

  // |inset| is relative to the container's padding-box. Convert this to being
  // relative to the default container's border-box.
  offset_info.offset = container_rect.offset;
  offset_info.offset.inline_offset += inset.inline_start;
  offset_info.offset.block_offset += inset.block_start;

  // Calculate the absolutized insets to be stored on |LayoutResult|.
  // |node_dimensions.inset| includes the margins, but |insets| don't. We take
  // the margins out of |used_insets| for the calculation.
  const BoxStrut used_insets = node_dimensions.inset - node_dimensions.margins;
  const BoxStrut insets_to_store(
      insets.inline_start.value_or(used_insets.inline_start),
      insets.inline_end.value_or(used_insets.inline_end),
      insets.block_start.value_or(used_insets.block_start),
      insets.block_end.value_or(used_insets.block_end));
  offset_info.insets_for_get_computed_style =
      insets_to_store.ConvertToPhysical(candidate_writing_direction)
          .ConvertToLogical(default_writing_direction);
  return offset_info;
}

const LayoutResult* OutOfFlowLayoutPart::Layout(const NodeInfo& node_info,
                                                const OffsetInfo& offset_info) {
  // Skip this step if we produced a fragment that can be reused when
  // estimating the block-size.
  const LayoutResult* layout_result = offset_info.initial_layout_result;
  if (!layout_result) {
    layout_result = GenerateFragment(node_info, offset_info);
  }
  DCHECK_EQ(layout_result->Status(), LayoutResult::kSuccess);

  layout_result->SetOutOfFlowPosition(
      offset_info.offset, offset_info.insets_for_get_computed_style);
  return layout_result;
}

bool OutOfFlowLayoutPart::IsContainingBlockForCandidate(
    const LogicalOofPositionedNode& candidate) const {
  const EPosition position = candidate.Node().Style().GetPosition();

  // Candidates whose containing block is inline are always positioned inside
  // closest parent block flow.
  if (candidate.InlineContainer()) {
    DCHECK(candidate.InlineContainer()->CanContainOutOfFlowPositionedElement(
        position));
    return container_builder_.GetLayoutObject() ==
           candidate.Node().GetLayoutBox()->ContainingBlock();
  }
  return (is_absolute_container_ && position == EPosition::kAbsolute) ||
         (is_fixed_container_ && position == EPosition::kFixed);
}

const LayoutResult* OutOfFlowLayoutPart::GenerateFragment(
    const NodeInfo& node_info,
    const OffsetInfo& offset_info) {
  const BlockNode& node = node_info.node;
  const ComputedStyle& style = node.Style();
  const bool is_replaced = node.IsReplaced();

  const bool force_orthogonal_writing_mode_root = !IsParallelWritingMode(
      GetConstraintSpace().GetWritingMode(), style.GetWritingMode());

  // Build the constraint space in the writing-direction of the candidate.
  ConstraintSpaceBuilder builder(
      GetConstraintSpace(), style.GetWritingMode(), style.GetWritingDirection(),
      /*is_new_fc=*/true, /*adjust_inline_size_if_needed=*/true,
      force_orthogonal_writing_mode_root);
  builder.SetAvailableSize({offset_info.node_dimensions.size.inline_size,
                            is_replaced
                                ? offset_info.node_dimensions.size.block_size
                                : offset_info.imcb_block_size});
  builder.SetPercentageResolutionSize(offset_info.container_content_size);
  builder.SetIsHiddenDueToLayout(GetConstraintSpace().IsHiddenDueToLayout());
  builder.SetIsFixedInlineSize(true);
  if (is_replaced) {
    builder.SetIsFixedBlockSize(true);
  } else {
    builder.SetBlockAutoBehavior(offset_info.block_auto_size_behavior);
  }
  return node.Layout(builder.ToConstraintSpace());
}

void OutOfFlowLayoutPart::SaveStaticPosition(
    const LogicalOofPositionedNode& candidate) const {
  LayoutBox* const box = candidate.Node().GetLayoutBox();
  const LayoutObject* const parent = box->Parent();
  const LayoutObject* const container = container_builder_.GetLayoutObject();
  if (parent == container ||
      (parent->IsLayoutInline() && parent->ContainingBlock() == container)) {
    box->SetStaticPosition(candidate.StaticPosition());
  }
}

}  // namespace mitto
