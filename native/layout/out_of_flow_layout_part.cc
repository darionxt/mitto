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
#include <set>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/check_op.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/display_lock_document_state.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/out_of_flow_data.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/absolute_utils.h"
#include "mitto/layout/anchor_evaluator_impl.h"
#include "mitto/layout/anchor_map.h"
#include "mitto/layout/anchor_position_scroll_data.h"
#include "mitto/layout/block_break_token.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/column_layout_algorithm.h"
#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/disable_layout_side_effects_scope.h"
#include "mitto/layout/fragmentation_utils.h"
#include "mitto/layout/geometry/fragment_geometry.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/geometry/scroll_offset_range.h"
#include "mitto/layout/geometry/writing_mode_converter.h"
#include "mitto/layout/inline/fragment_items_builder.h"
#include "mitto/layout/inline_containing_block_utils.h"
#include "mitto/layout/layout_algorithm.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_box_utils.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/length_utils.h"
#include "mitto/layout/logical_fragment.h"
#include "mitto/layout/logical_fragment_link.h"
#include "mitto/layout/non_overflowing_scroll_range.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/physical_fragment_link.h"
#include "mitto/layout/replaced_size_utils.h"
#include "mitto/layout/scrollbars.h"
#include "mitto/layout/simplified_oof_layout_algorithm.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/length.h"
#include "mitto/style/style_anchor_types.h"
#include "v8/include/cppgc/macros.h"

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
  OOFCandidateStyleIterator(
      const LayoutBox& box,
      const OutOfFlowData::RememberedScrollOffsets* remembered_scroll_offsets,
      AnchorEvaluatorImpl& anchor_evaluator)
      : box_(box),
        element_(box.GetElement()),
        fallbacks_(element_ ? box.Style().GetPositionTryFallbacks() : nullptr),
        anchor_evaluator_(anchor_evaluator) {
    anchor_evaluator_.SetRememberedScrollOffsets(remembered_scroll_offsets);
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

  // Begins again with its own style, and goes by the scroll offsets of now.
  void Reset() {
    anchor_evaluator_.SetRememberedScrollOffsets(nullptr);
    index_ = std::nullopt;
    UpdateStyle(/*fallback=*/nullptr);
  }

  // For where nothing fits.
  void MoveToLastSuccessfulOrStyleWithoutFallbacks() {
    anchor_evaluator_.SetRememberedScrollOffsets(nullptr);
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
    OutOfFlowData::RememberedScrollOffsets* const used_offsets =
        anchor_evaluator_.UsedScrollOffsets();
    anchor_evaluator_.SetUsedScrollOffsets(nullptr);
    if (!box_.View()->GetBoxTree()->UpdateForOutOfFlow(*element_, fallback,
                                                       anchor_evaluator_)) {
      // The box still has the style that went by these.
      anchor_evaluator_.SetUsedScrollOffsets(used_offsets);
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

// CalculateNonOverflowingRangeInOneAxis(). Returns whether the box fits. The
// range is how far a scroll can move it until its margin box hits the edge of
// the container at a side where its inset is `auto`.
bool FitsInOneAxis(LayoutUnit margin_box_start,
                   LayoutUnit margin_box_end,
                   LayoutUnit imcb_start,
                   LayoutUnit imcb_end,
                   bool has_non_auto_inset_start,
                   bool has_non_auto_inset_end,
                   std::optional<LayoutUnit>* out_scroll_min,
                   std::optional<LayoutUnit>* out_scroll_max) {
  const LayoutUnit start_available_space = margin_box_start - imcb_start;
  const LayoutUnit end_available_space = imcb_end - margin_box_end;
  if (!has_non_auto_inset_start) {
    *out_scroll_max = start_available_space;
  }
  if (!has_non_auto_inset_end) {
    *out_scroll_min = -end_available_space;
  }
  return start_available_space >= LayoutUnit() &&
         end_available_space >= LayoutUnit();
}

// ComputedStyle::IsTopInsetNonAuto() and the like, for the inset at `side`.
bool IsInsetNonAuto(const Length& inset,
                    const std::optional<PositionAreaOffsets>& area,
                    PositionAreaOffsets::Side PositionAreaOffsets::* side) {
  return !inset.IsAuto() || (area && !((*area).*side).behaves_as_auto);
}

// A style with which the box fits.
struct NonOverflowingCandidate {
  // Nullopt for the style without a fallback.
  std::optional<size_t> try_fallback_index;
  PhysicalSize imcb_size;
  // Which of the ranges is its one.
  size_t range_index;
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
      is_fixed_container_(Node().IsFixedContainer()),
      should_add_outer_fragmentainer_children_(
          InvolvedInBlockFragmentation(container_builder_)) {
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
  const bool is_hidden_due_to_layout =
      GetConstraintSpace().IsHiddenDueToLayout();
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

  default_containing_block_ = {
      .writing_direction = writing_direction,
      .rect = container_rect,
      .scroll_rect = scroll_rect,
      .scroll_direction = scroll_direction,
      .is_hidden_due_to_layout = is_hidden_due_to_layout};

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
        .scroll_direction = LogicalBoxSides(false),
        .is_hidden_due_to_layout = is_hidden_due_to_layout};
  }
}

OutOfFlowLayoutPart::~OutOfFlowLayoutPart() = default;

void OutOfFlowLayoutPart::Run() {
  if (DisableLayoutSideEffectsScope::IsDisabled()) {
    // OOF fragmentation depends on LayoutBox data being up-to-date, which isn't
    // the case if side-effects are disabled. Given that layout with
    // side-effects disabled is only used for size measurements, and not actual
    // layout, out-of-flow positioned elements shouldn't affect the result. So
    // don't waste time on something that cannot affect the result.
    return;
  }

  HandleFragmentation();

  // If the container is display-locked, then we skip the layout of descendants,
  // so we can early out immediately.
  const BlockNode node = Node();
  if (node.ChildLayoutBlockedByDisplayLock()) {
    return;
  }

  if (container_builder_.HasOutOfFlowPositionedCandidates()) {
    LayoutCandidates(container_builder_.TakeOutOfFlowPositionedCandidates());
  } else {
    container_builder_
        .AdjustFixedposContainingBlockForFragmentainerDescendants();
    container_builder_.AdjustFixedposContainingBlockForInnerMulticols();
  }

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
    HandleFragmentation();
    LayoutCandidates(container_builder_.TakeOutOfFlowPositionedCandidates());
  }
}

void OutOfFlowLayoutPart::HandleFragmentation() {
  // OOF fragmentation depends on LayoutBox data being up-to-date, which isn't
  // the case if side-effects are disabled. So we cannot safely do anything
  // here.
  if (DisableLayoutSideEffectsScope::IsDisabled()) {
    return;
  }

  if (!column_balancing_info_ &&
      (!container_builder_.IsBlockFragmentationContextRoot() ||
       should_add_outer_fragmentainer_children_)) {
    return;
  }

  DCHECK(!child_fragment_storage_ || !child_fragment_storage_->empty());
  const LogicalOffset fragmentainer_progression(
      ColumnInlineProgression(
          container_builder_.Style(),
          container_builder_.ChildAvailableSize().inline_size),
      LayoutUnit());

  if (column_balancing_info_) {
    // Nested OOFs are not propagated in this case, so that there are no others
    // to find.
    DCHECK(!column_balancing_info_->fragmentainer_descendants.empty());
    LayoutFragmentainerDescendants(
        std::exchange(column_balancing_info_->fragmentainer_descendants, {}),
        fragmentainer_progression);
    return;
  }

  while (container_builder_.HasOutOfFlowFragmentainerDescendants() ||
         container_builder_.HasMulticolsWithPendingOOFs()) {
    HandleMulticolsWithPendingOOFs();
    if (container_builder_.HasOutOfFlowFragmentainerDescendants()) {
      LayoutFragmentainerDescendants(
          container_builder_.TakeOutOfFlowFragmentainerDescendants(),
          fragmentainer_progression);
    }
  }
  for (const LogicalOofNodeForFragmentation& descendant :
       delayed_descendants_) {
    container_builder_.AddOutOfFlowFragmentainerDescendant(descendant);
  }
}

// Retrieve the stored ContainingBlockInfo needed for placing positioned nodes.
// When fragmenting, the ContainingBlockInfo is not stored ahead of time and
// must be generated on demand. The reason being that during fragmentation, we
// wait to place positioned nodes until they've reached the fragmentation
// context root. In such cases, we cannot use default |ContainingBlockInfo|
// since the fragmentation root is not the containing block of the positioned
// nodes. Rather, we must generate their ContainingBlockInfo based on the
// |candidate.containing_block.fragment|.
const OutOfFlowLayoutPart::ContainingBlockInfo&
OutOfFlowLayoutPart::GetContainingBlockInfo(
    const LogicalOofPositionedNode& candidate) {
  if (const LayoutInline* const container = candidate.InlineContainer()) {
    const auto it = containing_blocks_map_.find(container);
    CHECK(it != containing_blocks_map_.end());
    return it->second;
  }

  if (candidate.IsForFragmentation()) {
    const auto& containing_block =
        To<LogicalOofNodeForFragmentation>(candidate).containing_block;
    if (const PhysicalFragment* const fragment = containing_block.Fragment()) {
      DCHECK(container_builder_.IsBlockFragmentationContextRoot());

      const LayoutBox* const box = To<LayoutBox>(fragment->GetLayoutObject());
      const auto it = containing_blocks_map_.find(box);
      if (it != containing_blocks_map_.end()) {
        return it->second;
      }

      const WritingDirectionMode writing_direction =
          box->Style().GetWritingDirection();
      LogicalRect padding_box_rect;
      padding_box_rect.size =
          ToLogicalSize(fragment->Size(), writing_direction.GetWritingMode());
      padding_box_rect.size.block_size = BoxTotalBlockSize(*box);

      // Blink leaves out the scrollbars here too.
      padding_box_rect.Contract(
          To<PhysicalBoxFragment>(fragment)->Borders().ConvertToLogical(
              writing_direction));

      padding_box_rect.offset += containing_block.Offset();

      return containing_blocks_map_
          .emplace(
              box,
              ContainingBlockInfo{
                  .writing_direction = writing_direction,
                  .rect = padding_box_rect,
                  .relative_offset = containing_block.RelativeOffset(),
                  .is_hidden_due_to_layout = fragment->IsHiddenDueToLayout()})
          .first->second;
    }
  }

  if (candidate.Node().Style().GetPosition() == EPosition::kFixed &&
      viewport_containing_block_) {
    return *viewport_containing_block_;
  }
  return default_containing_block_;
}

void OutOfFlowLayoutPart::ComputeInlineContainingBlocks(
    const HeapValueVector<LogicalOofPositionedNode>& candidates) {
  CPPGC_PLUGIN_IGNORE("The layout tree holds the boxes.")
  InlineContainingBlockMap inline_container_fragments;
  for (const LogicalOofPositionedNode& candidate : candidates) {
    const LayoutInline* const inline_container = candidate.InlineContainer();
    if (inline_container &&
        !containing_blocks_map_.contains(inline_container)) {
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
  AddInlineContainingBlockInfo(
      inline_container_fragments,
      {.writing_direction = default_containing_block_.writing_direction,
       .size = container_size,
       .is_hidden_due_to_layout =
           default_containing_block_.is_hidden_due_to_layout});
}

void OutOfFlowLayoutPart::ComputeInlineContainingBlocksForFragmentainer(
    const HeapValueVector<LogicalOofNodeForFragmentation>& descendants) {
  // Collect the inline containers by shared containing block.
  struct BlockWithInlineContainers {
    CPPGC_STACK_ALLOCATED();

   public:
    CPPGC_PLUGIN_IGNORE("The layout tree holds the boxes.")
    InlineContainingBlockMap inline_container_fragments;
    InlineContainerBlock block;
  };
  CPPGC_PLUGIN_IGNORE("The layout tree holds the boxes.")
  std::map<const LayoutBox*, BlockWithInlineContainers> blocks;
  for (const LogicalOofNodeForFragmentation& descendant : descendants) {
    const LayoutInline* const inline_container = descendant.InlineContainer();
    if (!inline_container ||
        containing_blocks_map_.contains(inline_container)) {
      continue;
    }
    const PhysicalFragment& fragment = *descendant.containing_block.Fragment();
    const LayoutBox* const box = To<LayoutBox>(fragment.GetLayoutObject());
    auto it = blocks.find(box);
    if (it == blocks.end()) {
      const WritingDirectionMode writing_direction =
          box->Style().GetWritingDirection();
      const LogicalSize size(BoxInlineSize(*box), BoxTotalBlockSize(*box));
      it = blocks
               .try_emplace(
                   box,
                   BlockWithInlineContainers{
                       .block = {.writing_direction = writing_direction,
                                 .size = ToPhysicalSize(
                                     size, writing_direction.GetWritingMode()),
                                 .is_hidden_due_to_layout =
                                     fragment.IsHiddenDueToLayout(),
                                 .relative_offset = descendant.containing_block
                                                        .RelativeOffset(),
                                 .offset = descendant.containing_block.Offset(),
                                 .is_in_columns = true}})
               .first;
    }
    it->second.inline_container_fragments.try_emplace(
        inline_container,
        InlineContainingBlockGeometry{
            .relative_offset =
                descendant.InlineContainerInfo().RelativeOffset()});
  }

  for (auto& [box, info] : blocks) {
    // Fetch the inline start/end fragment geometry.
    ComputeInlineContainerGeometryForFragmentainer(
        *box, info.block.size, info.inline_container_fragments);
    AddInlineContainingBlockInfo(info.inline_container_fragments, info.block);
  }
}

void OutOfFlowLayoutPart::AddInlineContainingBlockInfo(
    const InlineContainingBlockMap& inline_container_fragments,
    const InlineContainerBlock& block) {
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
  const WritingModeConverter converter(block.writing_direction, block.size);
  for (const auto& [inline_container, geometry] : inline_container_fragments) {
    const ComputedStyle& inline_style = inline_container->Style();
    const WritingDirectionMode inline_writing_direction =
        inline_style.GetWritingDirection();
    DCHECK_EQ(block.writing_direction.GetWritingMode(),
              inline_writing_direction.GetWritingMode());

    BoxStrut borders = ComputeBordersForInline(inline_style);
    if (block.writing_direction.Direction() !=
        inline_writing_direction.Direction()) {
      // Ignore inline borders if the blocks are in opposite directions.
      borders.inline_start = borders.inline_end = LayoutUnit();
    }

    // Step 1 - determine the start_offset.
    LogicalOffset start_offset =
        converter.ToLogical(geometry.start_fragment_union_rect).offset +
        borders.StartOffset();

    // Step 2 - determine the end_offset.
    const LogicalOffset end_offset =
        converter.ToLogical(geometry.end_fragment_union_rect).EndOffset() -
        borders.EndOffset();

    // Step 3 - determine the logical rectangle.
    const LogicalSize inline_cb_size =
        LogicalDelta(end_offset - start_offset).ClampNegativeToZero();

    if (block.is_in_columns) {
      // When fragmenting, the containing block will not be associated with the
      // current builder. Thus, we need to adjust the start offset to take the
      // writing mode of the builder into account.
      const PhysicalSize physical_size =
          ToPhysicalSize(inline_cb_size, GetConstraintSpace().GetWritingMode());
      start_offset =
          WritingModeConverter(GetConstraintSpace().GetWritingDirection(),
                               block.size)
              .ToLogical(converter.ToPhysical(start_offset, physical_size),
                         physical_size);
    }

    // Subtract out the inline relative offset, if set, so that it can be
    // applied after fragmentation is performed on the fragmentainer
    // descendants. The offset of the container is relative to the containing
    // block. Add the offset of the containing block to the fragmentation
    // context root so that it is relative to the fragmentation context root,
    // instead.
    containing_blocks_map_.emplace(
        inline_container,
        ContainingBlockInfo{
            .writing_direction = inline_writing_direction,
            .rect = LogicalRect(
                start_offset + block.offset - geometry.relative_offset,
                inline_cb_size),
            .relative_offset = block.relative_offset + geometry.relative_offset,
            .is_hidden_due_to_layout = block.is_hidden_due_to_layout});
  }
}

void OutOfFlowLayoutPart::LayoutCandidates(
    const HeapValueVector<LogicalOofPositionedNode>& candidates) {
  const bool is_initial_column_balancing_pass =
      GetConstraintSpace().IsInitialColumnBalancingPass();
  const bool is_for_outer_fragmentainer =
      should_add_outer_fragmentainer_children_ &&
      !is_initial_column_balancing_pass;
  if (!is_for_outer_fragmentainer) {
    ComputeInlineContainingBlocks(candidates);
  }
  for (const LogicalOofPositionedNode& candidate : candidates) {
    if (!container_builder_.IsBlockFragmentationContextRoot()) {
      SaveStaticPosition(candidate);
    }
    if (!IsContainingBlockForCandidate(candidate)) {
      container_builder_.AddOutOfFlowDescendant(candidate);
      continue;
    }

    if (should_add_outer_fragmentainer_children_) {
      container_builder_.SetHasOutOfFlowInFragmentainerSubtree(true);
    }
    if (is_for_outer_fragmentainer) {
      LogicalOofNodeForFragmentation fragmentainer_descendant(candidate);
      container_builder_.AdjustFragmentainerDescendant(
          fragmentainer_descendant);
      container_builder_.AdjustFixedposContainingBlockForInnerMulticols();
      container_builder_.AddOutOfFlowFragmentainerDescendant(
          fragmentainer_descendant);
      continue;
    }

    const NodeInfo node_info = SetupNodeInfo(candidate);
    NodeToLayout node_to_layout(
        node_info, CalculateOffset(node_info,
                                   /*is_inside_fragmentation_context=*/false));
    const LayoutResult* const result = LayoutOOFNode(node_to_layout);

    const BoxStrut margins =
        node_to_layout.offset_info.node_dimensions.margins
            .ConvertToPhysical(candidate.Node().Style().GetWritingDirection())
            .ConvertToLogical(container_builder_.GetWritingDirection());
    container_builder_.AddResult(*result, result->OutOfFlowPositionedOffset(),
                                 margins, /*relative_offset=*/std::nullopt,
                                 &candidate.InlineContainerInfo());
    container_builder_.SetHasOutOfFlowFragmentChild(true);
    if (is_initial_column_balancing_pass) {
      container_builder_.PropagateTallestUnbreakableBlockSize(
          result->TallestUnbreakableBlockSize());
    }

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

void OutOfFlowLayoutPart::HandleMulticolsWithPendingOOFs() {
  CPPGC_PLUGIN_IGNORE("The layout tree holds the boxes.")
  std::set<const LayoutBox*> multicols_handled;
  HeapValueVector<MulticolWithPendingOofs<LogicalOffset>> multicols =
      container_builder_.TakeMulticolsWithPendingOOFs();
  while (!multicols.empty()) {
    for (const MulticolWithPendingOofs<LogicalOffset>& multicol : multicols) {
      LayoutOOFsInMulticol(multicol);
      multicols_handled.insert(multicol.multicol.Get());
    }

    // Additional inner multicols may have been added while handling outer
    // ones. Add those that we haven't seen yet, and handle them.
    multicols.clear();
    for (const MulticolWithPendingOofs<LogicalOffset>& multicol :
         container_builder_.TakeMulticolsWithPendingOOFs()) {
      if (!multicols_handled.contains(multicol.multicol.Get())) {
        multicols.push_back(multicol);
      }
    }
  }
}

void OutOfFlowLayoutPart::LayoutOOFsInMulticol(
    const MulticolWithPendingOofs<LogicalOffset>& multicol_info) {
  const BlockNode multicol(multicol_info.multicol.Get());
  LogicalOffset multicol_offset = multicol_info.multicol_offset;
  HeapValueVector<LogicalOofNodeForFragmentation> oof_nodes_to_layout;
  HeapValueVector<MulticolChildInfo> multicol_children;

  const BlockBreakToken* current_column_break_token = nullptr;
  const BlockBreakToken* previous_multicol_break_token = nullptr;

  LayoutUnit column_inline_progression = kIndefiniteSize;

  // Create a simplified container builder for multicol children. It cannot be
  // used to generate a fragment (since no size has been set, for one), but is
  // suitable for holding child fragmentainers while we're cloning them.
  //
  // This constraint space isn't going to be used for actual sizing. Yet,
  // someone will use it for initial geometry calculation, and if the multicol
  // has percentage sizes, DCHECKs will fail if we don't set any available size
  // at all.
  const ComputedStyle& style = multicol.Style();
  const WritingDirectionMode writing_direction = style.GetWritingDirection();
  ConstraintSpaceBuilder space_builder(writing_direction.GetWritingMode(),
                                       writing_direction, /*is_new_fc=*/true);
  space_builder.SetAvailableSize(LogicalSize());
  const ConstraintSpace limited_space = space_builder.ToConstraintSpace();
  const FragmentGeometry limited_fragment_geometry =
      CalculateInitialFragmentGeometry(limited_space, multicol,
                                       /*break_token=*/nullptr);
  BoxFragmentBuilder limited_builder(multicol, &style, limited_space,
                                     writing_direction,
                                     /*previous_break_token=*/nullptr);
  limited_builder.SetIsNewFormattingContext(true);
  limited_builder.SetInitialFragmentGeometry(limited_fragment_geometry);
  limited_builder.SetIsBlockFragmentationContextRoot();
  // The block size that we set on the multicol builder doesn't matter since
  // we only care about the size of the fragmentainer children when laying out
  // the remaining OOFs.
  limited_builder.SetFragmentsTotalBlockSize(LayoutUnit());

  const PhysicalBoxFragment* last_fragment_with_fragmentainer = nullptr;

  // Accumulate all of the pending OOF positioned nodes that are stored inside
  // |multicol|.
  const LayoutBox& box = *multicol.GetLayoutBox();
  for (size_t i = 0; i < box.PhysicalFragmentCount(); ++i) {
    const PhysicalBoxFragment& multicol_fragment = *box.GetPhysicalFragment(i);
    const WritingModeConverter converter(writing_direction,
                                         multicol_fragment.Size());
    std::optional<size_t> current_column_index;

    if (column_inline_progression == kIndefiniteSize) {
      // Blink leaves out the scrollbars here too.
      const LayoutUnit available_inline_size =
          ToLogicalSize(multicol_fragment.Size(),
                        writing_direction.GetWritingMode())
              .inline_size -
          multicol_fragment.Borders()
              .ConvertToLogical(writing_direction)
              .InlineSum() -
          multicol_fragment.Padding()
              .ConvertToLogical(writing_direction)
              .InlineSum();
      column_inline_progression =
          ColumnInlineProgression(style, available_inline_size);
    }

    // Collect the children of the multicol fragments.
    for (const PhysicalFragmentLink& child : multicol_fragment.Children()) {
      const PhysicalFragment& fragment = *child.fragment;
      if (fragment.IsFragmentainerBox()) {
        current_column_break_token =
            To<BlockBreakToken>(fragment.GetBreakToken());
        current_column_index = multicol_children.size();
        last_fragment_with_fragmentainer = &multicol_fragment;
      }
      limited_builder.AddChild(
          fragment, converter.ToLogical(child.offset, fragment.Size()));
      multicol_children.push_back(MulticolChildInfo());
    }

    // If a column fragment is updated with OOF children, we may need to update
    // the reference to its break token in its parent's break token. There
    // should be at most one column break token per parent break token
    // (representing the last column laid out in that fragment). Thus, search
    // for |current_column_break_token| in |multicol_fragment|'s list of child
    // break tokens and update the stored MulticolChildInfo if found.
    const BlockBreakToken* const break_token =
        multicol_fragment.GetBreakToken();
    if (current_column_index && break_token &&
        !break_token->ChildBreakTokens().empty()) {
      // If there is a column break token, it will be the last item in its
      // parent's list of break tokens.
      if (break_token->ChildBreakTokens().back().Get() ==
          current_column_break_token) {
        multicol_children[*current_column_index].parent_break_token =
            break_token;
      }
    }

    // Convert the OOF fragmentainer descendants to the logical coordinate space
    // and store the resulting nodes inside |oof_nodes_to_layout|.
    for (const LogicalOofNodeForFragmentation& descendant :
         limited_builder.TakeOutOfFlowFragmentainerDescendants()) {
      if (oof_nodes_to_layout.empty() &&
          multicol_info.fixedpos_containing_block.Fragment() &&
          previous_multicol_break_token) {
        // At this point, the multicol offset is the offset from the fixedpos
        // containing block to the first multicol fragment holding OOF
        // fragmentainer descendants. Update this offset such that it is the
        // offset from the fixedpos containing block to the top of the first
        // multicol fragment.
        multicol_offset.block_offset -=
            previous_multicol_break_token->ConsumedBlockSize();
      }

      // If the containing block is not set, that means that the inner multicol
      // was its containing block, and the OOF will be laid out elsewhere. Also
      // skip descendants whose containing block is a column spanner, because
      // those need to be laid out further up in the tree.
      if (!descendant.containing_block.Fragment() ||
          descendant.containing_block.IsInsideColumnSpanner()) {
        continue;
      }
      oof_nodes_to_layout.push_back(descendant);
    }
    previous_multicol_break_token = break_token;
  }
  // When an OOF's CB is a spanner (or a descendant of a spanner), we will lay
  // out the OOF at the next fragmentation context root ancestor. As such, we
  // remove any such OOF nodes from the nearest multicol's list of OOF
  // descendants during OOF node propagation, which may cause
  // |oof_nodes_to_layout| to be empty. Return early if this is the case.
  if (oof_nodes_to_layout.empty()) {
    return;
  }

  // Any candidates in the children of the inner multicol have already been
  // propagated properly when the inner multicol was laid out.
  //
  // During layout of the OOF positioned descendants, which is about to take
  // place, new candidates may be discovered (when there's a fixedpos inside an
  // abspos, for instance), that will be transferred to the actual fragment
  // builder further below.
  limited_builder.ClearOutOfFlowPositionedCandidates();

  const size_t old_fragment_count = limited_builder.Children().size();

  // Layout the OOF positioned elements inside the inner multicol.
  OutOfFlowLayoutPart inner_part(&limited_builder);
  inner_part.LayoutFragmentainerDescendants(
      std::move(oof_nodes_to_layout),
      LogicalOffset(column_inline_progression, LayoutUnit()),
      multicol_info.fixedpos_containing_block.Fragment() != nullptr,
      &multicol_children);

  const size_t new_fragment_count = limited_builder.Children().size();
  if (old_fragment_count != new_fragment_count) {
    DCHECK_GT(new_fragment_count, old_fragment_count);
    // We created additional fragmentainers to hold OOFs, and this is in a
    // nested fragmentation context. This means that the multicol fragment has
    // already been created, and we will therefore need to update one of those
    // fragments. Take the last multicol container fragment that already has
    // fragmentainers, and append all new fragmentainers there. Note that this
    // means that we may end up with more inner fragmentainers than what we
    // actually have room for (so that they'll overflow in the inline
    // direction), because we don't attempt to put fragmentainers into
    // additional multicol fragments in outer fragmentainers. Blink has this
    // limitation too.
    DCHECK(last_fragment_with_fragmentainer);
    for (size_t i = old_fragment_count; i < new_fragment_count; ++i) {
      const LogicalFragmentLink& child = limited_builder.Children()[i];
      last_fragment_with_fragmentainer->AddColumn(
          To<PhysicalBoxFragment>(*child), child.offset);
    }
    last_fragment_with_fragmentainer->UpdateScrollableOverflow();
  }

  // Any descendants should have been handled in
  // LayoutFragmentainerDescendants(). However, if there were any candidates
  // found, pass them back to |container_builder_| so they can continue
  // propagating up the tree.
  DCHECK(!limited_builder.HasOutOfFlowPositionedDescendants());
  DCHECK(!limited_builder.HasOutOfFlowFragmentainerDescendants());
  limited_builder.TransferOutOfFlowCandidates(&container_builder_,
                                              multicol_offset, &multicol_info);

  // Add any inner multicols with OOF descendants that may have propagated up
  // while laying out the direct OOF descendants of the current multicol.
  for (const MulticolWithPendingOofs<LogicalOffset>& inner_multicol :
       limited_builder.TakeMulticolsWithPendingOOFs()) {
    container_builder_.AddMulticolWithPendingOOFs(inner_multicol);
  }
}

void OutOfFlowLayoutPart::LayoutFragmentainerDescendants(
    HeapValueVector<LogicalOofNodeForFragmentation> descendants,
    LogicalOffset fragmentainer_progression,
    bool outer_context_has_fixedpos_container,
    const HeapValueVector<MulticolChildInfo>* multicol_children) {
  multicol_children_ = multicol_children;
  outer_context_has_fixedpos_container_ = outer_context_has_fixedpos_container;
  DCHECK(multicol_children_ || !outer_context_has_fixedpos_container_);

  while (!descendants.empty()) {
    ComputeInlineContainingBlocksForFragmentainer(descendants);
    for (size_t next = 0; next < descendants.size();) {
      next = LayoutNextFragmentainerDescendants(descendants, next,
                                                fragmentainer_progression);
    }

    // Sweep any descendants that might have been bubbled up from the fragment
    // to the |container_builder_|. This happens when we have nested absolute
    // position elements.
    //
    // Don't do this if we are in a column balancing pass, though, since we
    // won't propagate OOF info of nested OOFs in this case. Any OOFs already
    // added to the builder should remain there so that they can be handled
    // later.
    descendants.clear();
    if (!column_balancing_info_) {
      descendants = container_builder_.TakeOutOfFlowFragmentainerDescendants();
    }
  }
}

size_t OutOfFlowLayoutPart::LayoutNextFragmentainerDescendants(
    const HeapValueVector<LogicalOofNodeForFragmentation>& descendants,
    size_t next,
    LogicalOffset fragmentainer_progression) {
  // Sort the descendants by fragmentainer index. This will ensure that the
  // descendants are laid out in the correct order.
  HeapValueVector<HeapValueVector<NodeToLayout>> descendants_to_layout;

  // If there are anchors, the objects containing them need to be laid out
  // before proceeding to successors (since they may have references to such
  // anchors). Each time we encounter an OOF that is an anchor and/or has
  // anchors inside, we need to lay out all the OOFs we have gathered so far,
  // before resuming with any remaining OOFs following it.
  //
  // Do this only when needed, to avoid rebuilding fragmentainers more times
  // than necessary.
  for (bool may_contain_anchor = false;
       next < descendants.size() && !may_contain_anchor; ++next) {
    const LogicalOofNodeForFragmentation& descendant = descendants[next];
    const LayoutBox& containing_block = To<LayoutBox>(
        *descendant.containing_block.Fragment()->GetLayoutObject());

    // We may try to lay out an OOF once we reach a column spanner or when
    // column balancing. However, if the containing block has not finished
    // layout, we should wait to lay out the OOF in case its position is
    // dependent on its containing block's final size.
    if (containing_block
            .GetPhysicalFragment(containing_block.PhysicalFragmentCount() - 1)
            ->GetBreakToken()) {
      delayed_descendants_.push_back(descendant);
      continue;
    }

    may_contain_anchor = descendant.Node().MayContainAnchor();

    const NodeInfo node_info = SetupNodeInfo(descendant);
    NodeToLayout node_to_layout(
        node_info, CalculateOffset(node_info,
                                   /*is_inside_fragmentation_context=*/true));
    OffsetInfo& offset_info = node_to_layout.offset_info;
    offset_info.original_offset = offset_info.offset;

    // Determine in which fragmentainer this OOF element will start its
    // layout and adjust the offset to be relative to that fragmentainer.
    const size_t start_index = ComputeStartFragmentIndexAndRelativeOffset(
        offset_info.node_dimensions.size.block_size, &offset_info.offset);
    if (start_index >= descendants_to_layout.size()) {
      descendants_to_layout.resize(start_index + 1);
    }
    descendants_to_layout[start_index].push_back(node_to_layout);
  }

  // Those that have broken in the fragmentainer before.
  HeapValueVector<NodeToLayout> fragmented_descendants;
  fragmentainer_consumed_block_size_ = LayoutUnit();

  // Layout the OOF descendants in order of fragmentainer index.
  for (size_t index = 0; index < descendants_to_layout.size(); ++index) {
    if (index >= ChildCount() && column_balancing_info_) {
      ++column_balancing_info_->num_new_columns;
    }

    // Skip over any column spanners.
    if (index >= ChildCount() || GetChildFragment(index).IsFragmentainerBox()) {
      LayoutOOFsInFragmentainer(descendants_to_layout[index], index,
                                fragmentainer_progression,
                                /*has_oofs_in_later_fragmentainer=*/index + 1 <
                                    descendants_to_layout.size(),
                                &fragmented_descendants);

      // Retrieve the updated or newly added fragmentainer, and add its
      // block contribution to the consumed block size. Skip this if we are
      // column balancing, though, since this is only needed when adding
      // OOFs to the builder in the true layout pass.
      if (!column_balancing_info_) {
        fragmentainer_consumed_block_size_ +=
            ToLogicalSize(GetChildFragment(index).Size(),
                          container_builder_.Style().GetWritingMode())
                .block_size;
      }
    }

    // Extend |descendants_to_layout| if an OOF element fragments into a
    // fragmentainer at an index that does not yet exist in
    // |descendants_to_layout|.
    if (index + 1 == descendants_to_layout.size() &&
        !fragmented_descendants.empty()) {
      descendants_to_layout.resize(index + 2);
    }
  }
  return next;
}

AnchorEvaluatorImpl OutOfFlowLayoutPart::CreateAnchorEvaluator(
    const NodeInfo& node_info,
    bool is_inside_fragmentation_context) const {
  const ContainingBlockInfo& container_info = node_info.container_info;
  if (!is_inside_fragmentation_context) {
    // SizeForAnchorQueries().
    const LogicalSize container_size(
        container_builder_.InlineSize(),
        container_builder_.HasBlockSize()
            ? container_builder_.FragmentBlockSize()
            : LayoutUnit());
    return AnchorEvaluatorImpl(*node_info.box,
                               container_builder_.GetAnchorMap(),
                               *container_builder_.GetLayoutObject(),
                               /*actual_containing_block=*/nullptr,
                               container_builder_.GetGridLayoutData(),
                               container_info.writing_direction, container_size,
                               container_info.rect, container_info.scroll_rect);
  }

  // The containing block of the OOF is part of the fragmentation context
  // established by this container. Imagine that fragmentainers are stitched
  // together, for the purpose of calculating the bounding box of anchors.
  // This is similar to how OOF insets are treated, and this is why we have to
  // do the same here, in order to resolve `anchor()` correctly.
  //
  // Non-fragmentainers, such as column spanners, are not part of the
  // fragmentation context, and must therefore be ignored here.
  DCHECK(container_builder_.IsBlockFragmentationContextRoot());

  // First calculate the size of all the fragmentainers stitched together.
  // This is needed in order to convert between physical and logical values.
  // Note that we only need the block-size. Let's not calculate a bogus
  // inline-size (the inline-size may not be uniform across all
  // fragmentainers).
  LogicalSize stitched_container_size;
  for (size_t i = 0; i < ChildCount(); ++i) {
    const PhysicalBoxFragment& fragment = GetChildFragment(i);
    if (fragment.IsFragmentainerBox()) {
      stitched_container_size.block_size +=
          LogicalFragment(container_info.writing_direction, fragment)
              .BlockSize();
    }
  }

  // Then propagate all descendant anchors to a temporary AnchorMap, that will
  // be used in place of the AnchorMap of the builder (which is in the visual
  // coordinate space, which would be wrong here, since this OOF is contained
  // within the fragmentation context).
  AnchorMap* stitched_anchor_map = nullptr;
  LogicalOffset stitched_offset;
  for (size_t i = 0; i < ChildCount(); ++i) {
    const PhysicalBoxFragment& fragment = GetChildFragment(i);
    if (!fragment.IsFragmentainerBox()) {
      continue;
    }
    if (fragment.HasAnchorsToPropagate()) {
      FragmentBuilder::PropagateChildAnchors(
          fragment, stitched_offset, *container_builder_.GetLayoutObject(),
          container_builder_.Style().GetWritingDirection(),
          stitched_container_size,
          container_builder_.AnchorOptionsForChild(fragment),
          &stitched_anchor_map);
    }
    if (const BlockBreakToken* const break_token = fragment.GetBreakToken()) {
      stitched_offset.block_offset = break_token->ConsumedBlockSize();
    }
  }

  // Scrollable containers are monolithic, so don't have a `scroll_rect`.
  const LayoutObject* const containing_block = node_info.box->Container();
  return AnchorEvaluatorImpl(
      *node_info.box, stitched_anchor_map, *containing_block,
      /*actual_containing_block=*/containing_block,
      /*grid_layout_data=*/nullptr, container_info.writing_direction,
      stitched_container_size, container_info.rect,
      /*scroll_rect=*/std::nullopt);
}

OutOfFlowLayoutPart::NodeInfo OutOfFlowLayoutPart::SetupNodeInfo(
    const LogicalOofPositionedNode& oof_node) {
  NodeInfo node_info;
  node_info.box = oof_node.Node().GetLayoutBox();
  node_info.static_position = oof_node.StaticPosition();
  node_info.container_info = GetContainingBlockInfo(oof_node);
  node_info.requires_content_before_breaking =
      oof_node.RequiresContentBeforeBreaking();
  if (oof_node.IsForFragmentation()) {
    const auto& node_for_fragmentation =
        To<LogicalOofNodeForFragmentation>(oof_node);
    node_info.containing_block = node_for_fragmentation.containing_block;
    node_info.fixedpos_containing_block =
        node_for_fragmentation.fixedpos_containing_block;
    node_info.fixedpos_inline_container =
        node_for_fragmentation.fixedpos_inline_container;
    DCHECK_EQ(node_info.containing_block.Fragment()->GetLayoutObject(),
              node_info.box->ContainingBlock());
  } else {
    DCHECK_EQ(container_builder_.GetLayoutObject(),
              node_info.box->ContainingBlock());
  }
  return node_info;
}

const LayoutResult* OutOfFlowLayoutPart::LayoutOOFNode(
    NodeToLayout& oof_node_to_layout,
    const ConstraintSpace* fragmentainer_constraint_space,
    bool is_last_fragmentainer_so_far) {
  const NodeInfo& node_info = oof_node_to_layout.node_info;
  OffsetInfo& offset_info = oof_node_to_layout.offset_info;
  const BlockNode node = node_info.Node();
  BoxStrut scrollbars_before = ComputeScrollbars(GetConstraintSpace(), node);
  const LayoutResult* layout_result =
      Layout(oof_node_to_layout, fragmentainer_constraint_space,
             is_last_fragmentainer_so_far);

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

    if (!IsBreakInside(node_info.break_token.Get())) {
      // The offset itself does not need to be recalculated. However, the
      // |node_dimensions| and |initial_layout_result| may need to be updated,
      // so recompute the OffsetInfo.
      //
      // Only do this if we're currently building the first fragment of the
      // OOF. If we're resuming after a fragmentainer break, we can't update
      // our intrinsic inline-size. First of all, the intrinsic inline-size
      // should be the same across all fragments [1], and besides, this
      // operation would lead to performing a non-fragmented layout pass (to
      // measure intrinsic block-size), which in turn would overwrite the
      // result of the first fragment entry in LayoutBox without a break
      // token, causing major confusion everywhere.
      //
      // [1] https://drafts.csswg.org/css-break/#varying-size-boxes
      offset_info = CalculateOffset(node_info,
                                    /*is_inside_fragmentation_context=*/
                                    fragmentainer_constraint_space != nullptr);
    }
    layout_result = Layout(oof_node_to_layout, fragmentainer_constraint_space,
                           is_last_fragmentainer_so_far);

    scrollbars_after = ComputeScrollbars(GetConstraintSpace(), node);
    DCHECK(!freeze_horizontal || !freeze_vertical ||
           scrollbars_after == scrollbars_before);
  } while (scrollbars_after != scrollbars_before);
  return layout_result;
}

OutOfFlowLayoutPart::OffsetInfo OutOfFlowLayoutPart::CalculateOffset(
    const NodeInfo& node_info,
    bool is_inside_fragmentation_context) {
  // Note: This assumes @position-try rounds can't affect
  // writing-mode/position-anchor.
  AnchorEvaluatorImpl anchor_evaluator =
      CreateAnchorEvaluator(node_info, is_inside_fragmentation_context);
  const OffsetInfo offset_info = CalculateOffset(
      node_info, is_inside_fragmentation_context, anchor_evaluator);
  // Most boxes use none and have none to forget. All are like that in the
  // native tests of the layout, whose boxes have no box tree to tell.
  if (Element* const element = node_info.box->GetElement();
      element &&
      (anchor_evaluator.UsedScrollOffsets() || element->GetOutOfFlowData())) {
    node_info.box->View()->GetBoxTree()->SetUsedScrollOffsets(
        *element, anchor_evaluator.UsedScrollOffsets());
  }
  if (anchor_evaluator.DidResolveAnchorWithRunningTransformAnimation()) {
    container_builder_.SetHasRunningAnchorTransformAnimation();
  }
  // LayoutBox::NotifyContainingDisplayLocksForAnchorPositioning().
  DisplayLockDocumentState* const locks =
      node_info.box->GetDocument().GetDisplayLockDocumentState();
  if (Element* const element = node_info.box->GetElement(); locks && element) {
    locks->SetLocksOfAnchors(*element,
                             anchor_evaluator.ElementsWithLockOfAnchors());
  }
  return offset_info;
}

OutOfFlowLayoutPart::OffsetInfo OutOfFlowLayoutPart::CalculateOffset(
    const NodeInfo& node_info,
    bool is_inside_fragmentation_context,
    AnchorEvaluatorImpl& anchor_evaluator) {
  const LayoutBox& box = *node_info.box;
  const Element* const element = box.GetElement();
  const OutOfFlowData* const oof_data =
      element ? element->GetOutOfFlowData() : nullptr;
  OOFCandidateStyleIterator iter(
      box, oof_data ? oof_data->GetRememberedScrollOffsets() : nullptr,
      anchor_evaluator);
  if (!iter.Fallbacks()) {
    return *TryCalculateOffset(node_info, box.Style(), anchor_evaluator);
  }

  // Unless `position-try-fallbacks` has changed, prefer the last successful
  // option.
  bool finds_last_successful_option =
      oof_data && oof_data->HasLastSuccessfulFallback(box.Style());
  const EPositionTryOrder position_try_order = box.Style().PositionTryOrder();

  // If position-try-order is non-normal, then we collect *all* successfully
  // placed candidates, and sort them according to position-try-order.
  std::vector<NonOverflowingCandidate> candidates;
  HeapValueVector<NonOverflowingScrollRange> ranges;
  while (true) {
    unsigned attempts_left = kMaxTryAttempts;
    do {
      NonOverflowingScrollRange range;
      const std::optional<OffsetInfo> offset_info =
          TryCalculateOffset(node_info, box.Style(), anchor_evaluator, &range);
      // The scroll-range is currently just a delta from the current scroll
      // offset, adjust it so we can directly compare to total offset later.
      if (const OutOfFlowData::RememberedScrollOffsets* const used_offsets =
              anchor_evaluator.UsedScrollOffsets()) {
        range.containing_block_range.Move(used_offsets->GetOffset(
            range.anchor_element.Get(),
            RememberedScrollOffsetType::kRangeAdjustment,
            anchor_evaluator.NeedsScrollAdjustmentInX(),
            anchor_evaluator.NeedsScrollAdjustmentInY()));
      }
      ranges.push_back(range);
      if (offset_info) {
        const NonOverflowingCandidate candidate = {
            iter.TryFallbackIndex(), *offset_info->imcb_size_for_try_order,
            ranges.size() - 1};
        if (finds_last_successful_option &&
            candidate.try_fallback_index == oof_data->LastSuccessfulIndex()) {
          // The last successful option still fits.
          candidates = {candidate};
          finds_last_successful_option = false;
          break;
        }
        candidates.push_back(candidate);
      }
    } while ((candidates.empty() || finds_last_successful_option ||
              position_try_order != EPositionTryOrder::kNormal) &&
             --attempts_left != 0 && iter.MoveToNextStyle());
    if (!finds_last_successful_option) {
      break;
    }

    // We were trying to fit the last successful option, but it would no longer
    // fit. Go through the options over again, but this time using the current
    // scroll offset (not the last remembered scroll offset).
    finds_last_successful_option = false;
    candidates.clear();
    ranges.clear();
    iter.Reset();
  }

  SortNonOverflowingCandidates(position_try_order,
                               node_info.container_info.writing_direction,
                               candidates);
  if (candidates.empty()) {
    // None of the fallbacks worked out.
    iter.MoveToLastSuccessfulOrStyleWithoutFallbacks();
  } else {
    iter.MoveToChosenTryFallbackIndex(candidates.front().try_fallback_index);
    // We only want to invalidate when this candidate becomes invalid.
    const NonOverflowingScrollRange range =
        ranges[candidates.front().range_index];
    ranges.clear();
    ranges.push_back(range);
  }
  OffsetInfo offset_info =
      *TryCalculateOffset(node_info, box.Style(), anchor_evaluator);
  // Scrolling cannot affect anchor positioning for elements inside a
  // fragmentation context, since scrollable containers are monolithic.
  if (!is_inside_fragmentation_context) {
    offset_info.non_overflowing_scroll_ranges = ranges;
  }
  return offset_info;
}

std::optional<OutOfFlowLayoutPart::OffsetInfo>
OutOfFlowLayoutPart::TryCalculateOffset(
    const NodeInfo& node_info,
    const ComputedStyle& style,
    const AnchorEvaluatorImpl& anchor_evaluator,
    NonOverflowingScrollRange* out_range) {
  const BlockNode node = node_info.Node();
  const ContainingBlockInfo& container_info = node_info.container_info;

  // If we have a valid default anchor, we use the scrollable containing-block:
  // https://drafts.csswg.org/css-position-4/#scrollable-containing-block
  const LayoutObject* const default_anchor =
      anchor_evaluator.DefaultAnchor(style.GetDefaultAnchorData());
  const bool has_default_anchor = default_anchor;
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
  if (GetConstraintSpace().IsInitialColumnBalancingPass()) {
    // The fragmentainer offset will not make a difference in the initial column
    // balancing pass.
    SetupSpaceBuilderForFragmentation(
        GetConstraintSpace(), node, /*fragmentainer_offset=*/LayoutUnit(),
        GetConstraintSpace().FragmentainerBlockSize(),
        /*requires_content_before_breaking=*/false, &space_builder);
  }
  const ConstraintSpace space = space_builder.ToConstraintSpace();

  const LogicalAlignment alignment = ComputeAlignment(
      style, container_writing_direction, candidate_writing_direction);

  const LogicalOofInsets insets =
      ComputeOutOfFlowInsets(style, space.AvailableSize(), alignment);

  // Adjust the |static_position| (which is currently relative to the default
  // container's border-box) to be relative to the padding-box.
  // Since |container_rect.offset| is relative to its fragmentainer in this
  // case, we also need to adjust the offset to account for this.
  LogicalStaticPosition static_position = node_info.static_position;
  static_position.offset +=
      node_info.containing_block.Offset() - container_rect.offset;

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

  if (out_range) {
    const InsetModifiedContainingBlock imcb_for_position_fallback =
        ComputeIMCBForPositionFallback(
            space.AvailableSize(), alignment, insets, static_position,
            container_writing_direction, candidate_writing_direction);
    const std::optional<PositionAreaOffsets>& area =
        style.PositionAreaOffsets();
    const PhysicalToLogical<bool> has_non_auto_inset(
        candidate_writing_direction,
        IsInsetNonAuto(style.Top(), area, &PositionAreaOffsets::top),
        IsInsetNonAuto(style.Right(), area, &PositionAreaOffsets::right),
        IsInsetNonAuto(style.Bottom(), area, &PositionAreaOffsets::bottom),
        IsInsetNonAuto(style.Left(), area, &PositionAreaOffsets::left));
    LogicalScrollRange scroll_range;
    const bool fits_inline = FitsInOneAxis(
        node_dimensions.MarginBoxInlineStart(),
        node_dimensions.MarginBoxInlineEnd(),
        imcb_for_position_fallback.inline_start,
        imcb_for_position_fallback.InlineEndOffset(),
        has_non_auto_inset.InlineStart(), has_non_auto_inset.InlineEnd(),
        &scroll_range.inline_min, &scroll_range.inline_max);
    const bool fits_block = FitsInOneAxis(
        node_dimensions.MarginBoxBlockStart(),
        node_dimensions.MarginBoxBlockEnd(),
        imcb_for_position_fallback.block_start,
        imcb_for_position_fallback.BlockEndOffset(),
        has_non_auto_inset.BlockStart(), has_non_auto_inset.BlockEnd(),
        &scroll_range.block_min, &scroll_range.block_max);
    // Even if we fail to fit in within the IMCB, we need to provide the
    // scroll-range for which we might need to re-calculate the geometry of the
    // element as it may fit again at that point.
    out_range->containing_block_range =
        scroll_range.ToPhysical(candidate_writing_direction);
    out_range->anchor_element =
        default_anchor ? default_anchor->GetElement() : nullptr;
    if (!fits_inline || !fits_block) {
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

  bool is_anchor_center_x = anchor_center_position.inline_offset.has_value();
  bool is_anchor_center_y = anchor_center_position.block_offset.has_value();
  if (!candidate_writing_direction.IsHorizontal()) {
    std::swap(is_anchor_center_x, is_anchor_center_y);
  }
  offset_info.needs_scroll_adjustment_in_x =
      is_anchor_center_x || anchor_evaluator.NeedsScrollAdjustmentInX();
  offset_info.needs_scroll_adjustment_in_y =
      is_anchor_center_y || anchor_evaluator.NeedsScrollAdjustmentInY();
  return offset_info;
}

const LayoutResult* OutOfFlowLayoutPart::Layout(
    const NodeToLayout& oof_node_to_layout,
    const ConstraintSpace* fragmentainer_constraint_space,
    bool is_last_fragmentainer_so_far) {
  const OffsetInfo& offset_info = oof_node_to_layout.offset_info;
  // Skip this step if we produced a fragment that can be reused when
  // estimating the block-size. In a column, the layout result computed earlier
  // has to give way to one that allows fragmentation. It is unusable inside
  // repeatable content as well.
  const LayoutResult* layout_result =
      fragmentainer_constraint_space ||
              GetConstraintSpace().IsInsideRepeatableContent()
          ? nullptr
          : offset_info.initial_layout_result.Get();
  if (!layout_result) {
    layout_result =
        GenerateFragment(oof_node_to_layout, fragmentainer_constraint_space,
                         is_last_fragmentainer_so_far);
  }
  DCHECK_EQ(layout_result->Status(), LayoutResult::kSuccess);

  layout_result->SetOutOfFlowPosition(
      offset_info.offset, offset_info.insets_for_get_computed_style);
  const Element* const element = oof_node_to_layout.node_info.box->GetElement();
  if (AnchorPositionScrollData* const scroll_data =
          element ? element->GetAnchorPositionScrollData() : nullptr) {
    scroll_data->DidLayout(offset_info.needs_scroll_adjustment_in_x,
                           offset_info.needs_scroll_adjustment_in_y,
                           offset_info.non_overflowing_scroll_ranges);
  }
  return layout_result;
}

bool OutOfFlowLayoutPart::IsContainingBlockForCandidate(
    const LogicalOofPositionedNode& candidate) const {
  // Fragmentainers are not allowed to be containing blocks.
  if (container_builder_.IsFragmentainerBoxType()) {
    return false;
  }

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
    const NodeToLayout& oof_node_to_layout,
    const ConstraintSpace* fragmentainer_constraint_space,
    bool is_last_fragmentainer_so_far) {
  const NodeInfo& node_info = oof_node_to_layout.node_info;
  const OffsetInfo& offset_info = oof_node_to_layout.offset_info;
  const BlockNode node = node_info.Node();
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
  builder.SetIsHiddenDueToLayout(
      node_info.container_info.is_hidden_due_to_layout);
  builder.SetIsFixedInlineSize(true);
  if (is_replaced) {
    builder.SetIsFixedBlockSize(true);
  } else {
    builder.SetBlockAutoBehavior(offset_info.block_auto_size_behavior);
  }

  const LayoutUnit block_offset = offset_info.offset.block_offset;
  if (fragmentainer_constraint_space) {
    // Note that we pass the pristine size of the fragmentainer here, which
    // means that we're not going to make room for any cloned borders that
    // might exist in the containing block chain of the OOF. This is
    // reasonable in a way, since they are out of flow after all, but, then
    // again, it's not really defined how out of flow positioned descendants
    // should behave when contained by something with cloned box decorations.
    //
    // See https://github.com/w3c/csswg-drafts/issues/10553
    SetupSpaceBuilderForFragmentation(
        *fragmentainer_constraint_space, node,
        fragmentainer_constraint_space->FragmentainerOffset() + block_offset,
        fragmentainer_constraint_space->FragmentainerBlockSize(),
        node_info.requires_content_before_breaking, &builder);

    if (is_last_fragmentainer_so_far) {
      // Out-of-flow positioned elements whose containing block is inside
      // clipped overflow shouldn't generate any additional fragmentainers. Just
      // place everything in the last fragmentainer. This is similar to what
      // LayoutAlgorithm::RelayoutWithoutFragmentation() does for in-flow
      // content overflowing a clipped ancestor, except that in this case we
      // know up front that we should disable fragmentation.
      //
      // Note that this approach isn't perfect. We don't know where (in which
      // fragmentainer) the clipped container ends. It may have ended in some
      // fragmentainer earlier than the last one, in which case we should have
      // finished this OOF there. But we have no (easy) way of telling where
      // that might be. But as long as the OOF doesn't contribute to any
      // additional fragmentainers, we should be (pretty) good.
      if (node_info.containing_block.IsFragmentedInsideClippedContainer()) {
        builder.DisableFurtherFragmentation();
      }

      LayoutView& view = *node.GetLayoutBox()->View();
      if (*view.ColumnsMade() >= kMaxColumns) {
        view.SetHasStandInLayout();
        builder.DisableFurtherFragmentation();
      }
    }
  } else if (GetConstraintSpace().IsInitialColumnBalancingPass()) {
    SetupSpaceBuilderForFragmentation(
        GetConstraintSpace(), node,
        GetConstraintSpace().FragmentainerOffset() + block_offset,
        GetConstraintSpace().FragmentainerBlockSize(),
        /*requires_content_before_breaking=*/false, &builder);
  }

  return node.Layout(builder.ToConstraintSpace(), node_info.break_token.Get());
}

void OutOfFlowLayoutPart::LayoutOOFsInFragmentainer(
    HeapValueVector<NodeToLayout>& pending_descendants,
    size_t index,
    LogicalOffset fragmentainer_progression,
    bool has_oofs_in_later_fragmentainer,
    HeapValueVector<NodeToLayout>* fragmented_descendants) {
  const size_t num_children = ChildCount();
  const bool is_new_fragment = index >= num_children;
  const bool is_last_fragmentainer_so_far = index + 1 >= num_children;

  HeapValueVector<NodeToLayout> descendants_continued =
      std::exchange(*fragmented_descendants, {});

  // If |index| is greater than the number of current children, and there are no
  // OOF children to be added, we will still need to add an empty fragmentainer
  // in its place. We also need to update the fragmentainer if this is the
  // hitherto last fragmentainer (it needs to be updated with an outgoing break
  // token, if nothing else).
  //
  // Otherwise, return early since there is no work to do.
  if (pending_descendants.empty() && descendants_continued.empty() &&
      !is_last_fragmentainer_so_far) {
    return;
  }

  // If we are a new fragment, find a non-spanner fragmentainer as a basis.
  size_t last_fragmentainer_index = index;
  while (last_fragmentainer_index >= num_children ||
         !GetChildFragment(last_fragmentainer_index).IsFragmentainerBox()) {
    DCHECK_GT(num_children, 0u);
    last_fragmentainer_index--;
  }

  const BlockNode node = Node();
  LogicalOffset fragmentainer_offset =
      FragmentationContextChildren()[last_fragmentainer_index].offset;
  if (is_new_fragment) {
    // The fragmentainer being requested doesn't exist yet. This just means that
    // there are OOFs past the last fragmentainer that hold in-flow content.
    // Create and append an empty fragmentainer. Creating a fragmentainer is
    // algorithm-specific and not necessarily a trivial job, so leave it to the
    // fragmentation context algorithms.
    //
    // Afterwards we'll run SimplifiedOofLayoutAlgorithm and merge the results
    // from that algorithm into the new empty fragmentainer.
    const PhysicalBoxFragment& new_fragmentainer =
        ColumnLayoutAlgorithm::CreateEmptyColumn(
            node, GetConstraintSpace(),
            GetChildFragment(last_fragmentainer_index));
    ++*node.GetLayoutBox()->View()->ColumnsMade();
    fragmentainer_offset += fragmentainer_progression;
    AddFragmentainer(new_fragmentainer, fragmentainer_offset);
    DCHECK_EQ(index + 1, ChildCount());
  }

  const ConstraintSpace space = GetFragmentainerConstraintSpace(index);
  const PhysicalBoxFragment& fragmentainer = GetChildFragment(index);
  const FragmentGeometry fragment_geometry =
      CalculateInitialFragmentGeometry(space, node, /*break_token=*/nullptr);
  LayoutAlgorithmParams params(node, fragment_geometry, space);
  params.break_token = PreviousFragmentainerBreakToken(index);
  // This algorithm will be used to add new OOFs. The existing fragment passed
  // is the last fragmentainer created so far.
  SimplifiedOofLayoutAlgorithm algorithm(params, fragmentainer);

  if (has_oofs_in_later_fragmentainer) {
    algorithm.SetHasSubsequentChildren();
  }

  // Layout any OOF elements that are a continuation of layout first.
  for (NodeToLayout& descendant : descendants_continued) {
    AddOOFToFragmentainer(descendant, space, fragmentainer_offset, index,
                          is_last_fragmentainer_so_far, &algorithm,
                          fragmented_descendants);
  }
  // Once we've laid out the OOF elements that are a continuation of layout,
  // we can layout the OOF elements that start layout in the current
  // fragmentainer.
  for (NodeToLayout& descendant : pending_descendants) {
    AddOOFToFragmentainer(descendant, space, fragmentainer_offset, index,
                          is_last_fragmentainer_so_far, &algorithm,
                          fragmented_descendants);
  }

  // Don't update the builder when performing column balancing.
  if (column_balancing_info_) {
    return;
  }

  // The new fragmentainer was just prepared by the algorithm as a temporary
  // placeholder fragmentainer which will be "poured" into the existing one, and
  // then forgotten. This will add new OOFs (and whatever relevant info they
  // propagated).
  fragmentainer.MergeOutOfFlow(
      To<PhysicalBoxFragment>(algorithm.Layout()->GetPhysicalFragment()));
}

void OutOfFlowLayoutPart::AddOOFToFragmentainer(
    NodeToLayout& descendant,
    const ConstraintSpace& fragmentainer_space,
    LogicalOffset fragmentainer_offset,
    size_t index,
    bool is_last_fragmentainer_so_far,
    SimplifiedOofLayoutAlgorithm* algorithm,
    HeapValueVector<NodeToLayout>* fragmented_descendants) {
  const LayoutResult* const result = LayoutOOFNode(
      descendant, &fragmentainer_space, is_last_fragmentainer_so_far);
  DCHECK_EQ(result->Status(), LayoutResult::kSuccess);

  // Apply the relative positioned offset now that fragmentation is complete.
  const NodeInfo& node_info = descendant.node_info;
  const LogicalOffset oof_offset = result->OutOfFlowPositionedOffset();
  if (node_info.box->LacksBreaks() &&
      oof_offset.block_offset +
              BlockSizeForFragmentation(
                  *result, fragmentainer_space.GetWritingDirection()) >
          fragmentainer_space.FragmentainerBlockSize()) {
    node_info.box->View()->SetHasStandInLayout();
  }
  const LogicalOffset relative_offset =
      node_info.container_info.relative_offset;
  result->SetOutOfFlowPosition(
      oof_offset + relative_offset,
      descendant.offset_info.insets_for_get_computed_style);

  // In the case where an OOF descendant of |descendant| has its containing
  // block outside the current fragmentation context, we will want to apply an
  // additional offset to |oof_offset| in PropagateOOFPositionedInfo() such that
  // it's the offset relative to the current builder rather than the offset such
  // that all fragmentainers are stacked on top of each other.
  const LogicalOffset offset_adjustment = fragmentainer_offset;

  LogicalOffset additional_fixedpos_offset;
  if (node_info.fixedpos_containing_block.Fragment()) {
    additional_fixedpos_offset = descendant.offset_info.original_offset -
                                 node_info.fixedpos_containing_block.Offset();
    // Currently, |additional_fixedpos_offset| is the offset from the top of
    // |descendant| to the fixedpos containing block. Adjust this so that it
    // includes the block contribution of |descendant| from previous
    // fragmentainers. This ensures that any fixedpos descendants in the current
    // fragmentainer have the correct static position.
    if (node_info.break_token) {
      additional_fixedpos_offset.block_offset +=
          node_info.break_token->ConsumedBlockSize();
    }
  } else if (outer_context_has_fixedpos_container_) {
    // If the fixedpos containing block is in an outer fragmentation context,
    // we should adjust any fixedpos static positions such that they are
    // relative to the top of the inner multicol. These will eventually be
    // updated again with the offset from the multicol to the fixedpos
    // containing block such that the static positions are relative to the
    // containing block.
    DCHECK(multicol_children_);
    for (size_t i = std::min(index, multicol_children_->size()); i > 0u; --i) {
      if (const BlockBreakToken* const break_token =
              (*multicol_children_)[i - 1].parent_break_token.Get()) {
        additional_fixedpos_offset.block_offset +=
            break_token->ConsumedBlockSize();
        break;
      }
    }
  }

  const auto& fragment = To<PhysicalBoxFragment>(result->GetPhysicalFragment());
  if (const BlockBreakToken* const break_token = fragment.GetBreakToken()) {
    // We must continue layout in the next fragmentainer. Update any information
    // in NodeToLayout, and add the node to |fragmented_descendants|. It resumes
    // at the block-start of the next fragmentainer.
    NodeToLayout fragmented_descendant = descendant;
    fragmented_descendant.node_info.break_token = break_token;
    fragmented_descendant.offset_info.offset.block_offset = LayoutUnit();
    fragmented_descendants->push_back(fragmented_descendant);
  }

  // Figure out if the current OOF affects column balancing. Then return since
  // we don't want to add the OOFs to the builder until the current columns have
  // completed layout.
  if (column_balancing_info_) {
    const LayoutUnit space_shortage = CalculateSpaceShortage(
        fragmentainer_space, result, oof_offset.block_offset,
        fragmentainer_space.FragmentainerBlockSize());
    UpdateMinimalSpaceShortage(space_shortage,
                               &column_balancing_info_->minimal_space_shortage);
    // We don't check the break appeal of the layout result to determine if
    // there is a violating break because OOFs aren't affected by the various
    // break rules. However, OOFs aren't pushed to the next fragmentainer if
    // they don't fit (when they are monolithic). Use |has_violating_break| to
    // tell the column algorithm when this happens so that it knows to attempt
    // to expand the columns in such cases.
    if (space_shortage > LayoutUnit() && !fragment.GetBreakToken()) {
      column_balancing_info_->has_violating_break = true;
    }
    return;
  }

  // Propagate new data to the |container_builder_| manually. Unlike when in
  // regular layout, SimplifiedOofLayoutAlgorithm won't do this for us.
  container_builder_.PropagateChildAnchors(
      fragment, oof_offset + relative_offset + offset_adjustment);
  if (fragment.NeedsOOFPositionedInfoPropagation()) {
    container_builder_.PropagateOOFPositionedInfo(
        fragment, oof_offset, relative_offset, offset_adjustment,
        /*inline_container=*/nullptr,
        container_builder_.BlockOffsetAdjustmentForFragmentainer(
            fragmentainer_consumed_block_size_),
        &node_info.containing_block, &node_info.fixedpos_containing_block,
        &node_info.fixedpos_inline_container, additional_fixedpos_offset);
  }
  algorithm->AppendOutOfFlowResult(result);
}

ConstraintSpace OutOfFlowLayoutPart::GetFragmentainerConstraintSpace(
    size_t index) const {
  const PhysicalBoxFragment& fragment = GetChildFragment(index);
  DCHECK(fragment.IsFragmentainerBox());
  const LogicalSize fragmentainer_size = ToLogicalSize(
      fragment.Size(), container_builder_.Style().GetWritingMode());
  const LogicalSize percentage_resolution_size(
      fragmentainer_size.inline_size,
      container_builder_.ChildAvailableSize().block_size);

  // In the current implementation it doesn't make sense to restrict imperfect
  // breaks inside OOFs, since we never break and resume OOFs in a subsequent
  // outer fragmentainer anyway (we'll always stay in the current outer
  // fragmentainer and just create overflowing columns in the current row,
  // rather than moving to the next one).
  return CreateConstraintSpaceForFragmentainer(
      GetConstraintSpace(), kFragmentColumn, fragmentainer_size,
      percentage_resolution_size, /*balance_columns=*/false,
      /*min_break_appeal=*/kBreakAppealLastResort);
}

size_t OutOfFlowLayoutPart::ComputeStartFragmentIndexAndRelativeOffset(
    LayoutUnit block_estimate,
    LogicalOffset* offset) const {
  // The sum of all previous fragmentainers' block size.
  LayoutUnit used_block_size;
  // The sum of all previous fragmentainers' block size + the current one.
  LayoutUnit current_max_block_size;
  // The block size for the last fragmentainer we encountered.
  LayoutUnit fragmentainer_block_size;

  const LayoutUnit target_block_offset = offset->block_offset;
  const size_t child_count = ChildCount();
  for (size_t child_index = 0; child_index < child_count; ++child_index) {
    const PhysicalBoxFragment& child_fragment = GetChildFragment(child_index);
    if (!child_fragment.IsFragmentainerBox()) {
      continue;
    }
    fragmentainer_block_size = ClampedToValidFragmentainerCapacity(
        ToLogicalSize(child_fragment.Size(),
                      GetConstraintSpace().GetWritingMode())
            .block_size);
    current_max_block_size += fragmentainer_block_size;

    // Edge case: an abspos with an height of 0 positioned exactly at the
    // |current_max_block_size| won't be fragmented, so no break token will be
    // produced - as we'd expect. However, the break token is used to compute
    // the |fragmentainer_consumed_block_size_| stored on the
    // |container_builder_| when we have a nested abspos. Because we use that
    // value to position the nested abspos, its start offset would be off by
    // exactly one fragmentainer block size.
    if (target_block_offset < current_max_block_size ||
        (target_block_offset == current_max_block_size &&
         block_estimate == LayoutUnit())) {
      offset->block_offset -= used_block_size;
      return child_index;
    }
    used_block_size = current_max_block_size;
  }

  // If the right fragmentainer hasn't been found yet, the OOF element will
  // start its layout in a proxy fragment.
  const LayoutUnit remaining_block_offset =
      offset->block_offset - used_block_size;
  int additional_fragment_count =
      (remaining_block_offset / fragmentainer_block_size).Floor();

  // A box with a large `top` would need more columns than there may be. It goes
  // into the last one then.
  LayoutView& view = *Node().GetLayoutBox()->View();
  const int max_additional_fragment_count =
      std::max(kMaxColumns - *view.ColumnsMade(), 1) - 1;
  if (additional_fragment_count > max_additional_fragment_count) {
    view.SetHasStandInLayout();
    additional_fragment_count = max_additional_fragment_count;
  }
  offset->block_offset = remaining_block_offset -
                         additional_fragment_count * fragmentainer_block_size;
  return child_count + static_cast<size_t>(additional_fragment_count);
}

const PhysicalBoxFragment& OutOfFlowLayoutPart::GetChildFragment(
    size_t index) const {
  return To<PhysicalBoxFragment>(*FragmentationContextChildren()[index]);
}

void OutOfFlowLayoutPart::AddFragmentainer(
    const PhysicalBoxFragment& fragmentainer,
    LogicalOffset fragmentainer_offset) {
  if (child_fragment_storage_) {
    child_fragment_storage_->push_back(
        LogicalFragmentLink(fragmentainer, fragmentainer_offset));
  } else {
    container_builder_.AddChild(fragmentainer, fragmentainer_offset);
  }
}

const BlockBreakToken* OutOfFlowLayoutPart::PreviousFragmentainerBreakToken(
    size_t index) const {
  for (size_t i = index; i > 0; --i) {
    const PhysicalBoxFragment& previous_fragment = GetChildFragment(i - 1);
    if (previous_fragment.IsFragmentainerBox()) {
      return previous_fragment.GetBreakToken();
    }
  }
  return nullptr;
}

void OutOfFlowLayoutPart::SaveStaticPosition(
    const LogicalOofPositionedNode& candidate) const {
  LayoutBox* const box = candidate.Node().GetLayoutBox();
  const LayoutObject* const parent = box->Parent();
  const LayoutObject* const container = container_builder_.GetLayoutObject();
  if (parent == container ||
      (parent->IsLayoutInline() && parent->ContainingBlock() == container)) {
    LogicalStaticPosition static_position = candidate.StaticPosition();
    if (const BlockBreakToken* const break_token =
            container_builder_.PreviousBreakToken()) {
      // Include the block contribution from previous columns.
      static_position.offset.block_offset += break_token->ConsumedBlockSize();
    }
    box->SetStaticPosition(static_position);
  }
}

OutOfFlowLayoutPart::ColumnBalancingInfo::ColumnBalancingInfo() = default;
OutOfFlowLayoutPart::ColumnBalancingInfo::~ColumnBalancingInfo() = default;

OutOfFlowLayoutPart::NodeInfo::NodeInfo() = default;
OutOfFlowLayoutPart::NodeInfo::NodeInfo(const NodeInfo&) = default;
OutOfFlowLayoutPart::NodeInfo& OutOfFlowLayoutPart::NodeInfo::operator=(
    const NodeInfo&) = default;
OutOfFlowLayoutPart::NodeInfo::~NodeInfo() = default;

void OutOfFlowLayoutPart::NodeInfo::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(box);
  visitor->Trace(containing_block);
  visitor->Trace(fixedpos_containing_block);
  visitor->Trace(fixedpos_inline_container);
  visitor->Trace(break_token);
}

OutOfFlowLayoutPart::OffsetInfo::OffsetInfo() = default;
OutOfFlowLayoutPart::OffsetInfo::OffsetInfo(const OffsetInfo&) = default;
OutOfFlowLayoutPart::OffsetInfo& OutOfFlowLayoutPart::OffsetInfo::operator=(
    const OffsetInfo&) = default;
OutOfFlowLayoutPart::OffsetInfo::~OffsetInfo() = default;

OutOfFlowLayoutPart::NodeToLayout::NodeToLayout() = default;
OutOfFlowLayoutPart::NodeToLayout::NodeToLayout(const NodeInfo& node_info,
                                                const OffsetInfo& offset_info)
    : node_info(node_info), offset_info(offset_info) {}
OutOfFlowLayoutPart::NodeToLayout::NodeToLayout(const NodeToLayout&) = default;
OutOfFlowLayoutPart::NodeToLayout& OutOfFlowLayoutPart::NodeToLayout::operator=(
    const NodeToLayout&) = default;
OutOfFlowLayoutPart::NodeToLayout::~NodeToLayout() = default;

}  // namespace mitto
