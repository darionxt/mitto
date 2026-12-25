// Copyright 2016 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/anchor_evaluator_impl.cc
// Upstream: third_party/blink/renderer/core/layout/out_of_flow_layout_part.cc

#include "mitto/layout/out_of_flow_layout_part.h"

#include <optional>

#include "base/check_op.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/absolute_utils.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/disable_layout_side_effects_scope.h"
#include "mitto/layout/geometry/writing_mode_converter.h"
#include "mitto/layout/grid/grid_data.h"
#include "mitto/layout/grid/grid_item.h"
#include "mitto/layout/grid/grid_layout_algorithm.h"
#include "mitto/layout/grid/layout_grid.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/length_utils.h"
#include "mitto/layout/replaced_size_utils.h"
#include "mitto/layout/scrollbars.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"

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

// Whether an anchor, or a fallback for a box that does not fit, may give the
// box another place or size than its own insets do, which it does not yet.
bool MayGoByAnchorOrFallback(const ComputedStyle& style) {
  return style.HasAnchorFunctions() || !style.GetPositionArea().IsNone() ||
         style.GetPositionTryFallbacks() ||
         style.AlignSelf().GetComputedPosition() ==
             ItemPosition::kAnchorCenter ||
         style.JustifySelf().GetComputedPosition() ==
             ItemPosition::kAnchorCenter;
}

// AnchorEvaluatorImpl::AdjustedContainingBlockRect(), without position-area: a
// grid lays a positioned child out in the area that its lines give.
LogicalRect AdjustedContainingBlockRect(const BoxFragmentBuilder& container,
                                        const BlockNode& node,
                                        const LogicalRect& rect) {
  const auto* const grid = DynamicTo<LayoutGrid>(container.GetLayoutObject());
  if (!grid) {
    return rect;
  }
  const GridLayoutData* const layout_data = container.GetGridLayoutData();
  const ComputedStyle& style = grid->Style();
  return GridLayoutAlgorithm::ComputeOutOfFlowItemContainingRect(
      grid->CachedPlacementData(),
      layout_data ? *layout_data : *grid->LayoutData(), style, rect,
      bindings::MakeGarbageCollected<GridItemData>(node, style));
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
  default_containing_block_ = {
      .writing_direction = writing_direction,
      .rect = LogicalRect(border_scrollbar.StartOffset(), container_size),
      .scroll_direction =
          node.IsScrollContainer()
              ? CalculateScrollDirection(node, writing_direction)
              : LogicalBoxSides(false)};

  if (const auto* const view = DynamicTo<LayoutView>(node.GetLayoutBox())) {
    // We consider all directions to be unscrollable as the fixed-pos won't
    // contribute to the scrollable overflow.
    const LogicalSize viewport_size = ToLogicalSize(
        view->InitialContainingBlockSize(), node.Style().GetWritingMode());
    viewport_containing_block_ = {
        .writing_direction = writing_direction,
        .rect = LogicalRect(border_scrollbar.StartOffset(),
                            ShrinkLogicalSize(viewport_size, border_scrollbar)),
        .scroll_direction = LogicalBoxSides(false)};
  }
}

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
  if (candidate.Node().Style().GetPosition() == EPosition::kFixed &&
      viewport_containing_block_) {
    return *viewport_containing_block_;
  }
  return default_containing_block_;
}

void OutOfFlowLayoutPart::LayoutCandidates(
    const HeapValueVector<LogicalOofPositionedNode>& candidates) {
  for (const LogicalOofPositionedNode& candidate : candidates) {
    SaveStaticPosition(candidate);
    if (!IsContainingBlockForCandidate(candidate)) {
      container_builder_.AddOutOfFlowDescendant(candidate);
      continue;
    }

    DCHECK_EQ(container_builder_.GetLayoutObject(),
              candidate.Node().GetLayoutBox()->ContainingBlock());
    if (MayGoByAnchorOrFallback(candidate.Node().Style())) {
      candidate.Node().GetLayoutBox()->View()->SetHasStandInLayout();
    }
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
  const BlockNode& node = node_info.node;
  const ComputedStyle& style = node.Style();
  const ContainingBlockInfo& container_info = node_info.container_info;
  const LogicalRect container_rect = AdjustedContainingBlockRect(
      container_builder_, node, container_info.rect);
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
      ComputeOutOfFlowInsets(style, space.AvailableSize());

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

  // Determine how much we are allowed to overflow the original
  // containing-block (if applicable).
  // See: https://drafts.csswg.org/css-align-3/#auto-safety-position
  //
  // If we can scroll in the given direction, set the inset to "infinity".
  BoxStrut overflow_limit_insets;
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
      node, style, space, imcb, border_padding, replaced_size,
      overflow_limit_insets, inline_auto_size_behavior,
      block_auto_size_behavior, container_writing_direction, &node_dimensions);
  offset_info.initial_layout_result = ComputeOofBlockDimensions(
      node, style, space, imcb, border_padding, replaced_size,
      overflow_limit_insets, block_auto_size_behavior,
      container_writing_direction, &node_dimensions);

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
