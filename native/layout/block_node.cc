// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/block_node.h"

#include <algorithm>
#include <optional>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "base/compiler_specific.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/input_type.h"
#include "mitto/layout/block_break_token.h"
#include "mitto/layout/block_layout_algorithm.h"
#include "mitto/layout/column_layout_algorithm.h"
#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/disable_layout_side_effects_scope.h"
#include "mitto/layout/flex/flex_layout_algorithm.h"
#include "mitto/layout/forms/fieldset_layout_algorithm.h"
#include "mitto/layout/forms/layout_fieldset.h"
#include "mitto/layout/fragment_repeater.h"
#include "mitto/layout/fragmentation_utils.h"
#include "mitto/layout/frame_set_layout_algorithm.h"
#include "mitto/layout/grid/grid_layout_algorithm.h"
#include "mitto/layout/inline/fragment_item.h"
#include "mitto/layout/inline/fragment_items.h"
#include "mitto/layout/inline/inline_node.h"
#include "mitto/layout/layout_algorithm.h"
#include "mitto/layout/layout_block.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_box_utils.h"
#include "mitto/layout/layout_replaced.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/layout_utils.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/length_utils.h"
#include "mitto/layout/logical_fragment.h"
#include "mitto/layout/natural_sizing_info.h"
#include "mitto/layout/parts_without_boxes.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/replaced_layout_algorithm.h"
#include "mitto/layout/scrollable_area.h"
#include "mitto/layout/scrollbars.h"
#include "mitto/layout/simplified_layout_algorithm.h"
#include "mitto/layout/space_utils.h"
#include "mitto/layout/svg/layout_svg_root.h"
#include "mitto/layout/table/layout_table_cell.h"
#include "mitto/layout/table/table_layout_algorithm.h"
#include "mitto/layout/table/table_row_layout_algorithm.h"
#include "mitto/layout/table/table_section_layout_algorithm.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/length_functions.h"

namespace mitto {

namespace {

// The entire purpose of this function is to avoid allocating space on the stack
// for all layout algorithms for each node we lay out. Therefore it must not be
// inline.
template <typename Algorithm, typename Callback>
NOINLINE void CreateAlgorithmAndRun(const LayoutAlgorithmParams& params,
                                    const Callback& callback) {
  Algorithm algorithm(params);
  callback(&algorithm);
}

// Whether the min-content size of the control goes by its percentage.
bool IsCompressible(const BlockNode& block_node, EFieldSizing field_sizing) {
  const bool is_fixed_size = field_sizing == EFieldSizing::kFixed;
  if (block_node.IsTextControl()) {
    return is_fixed_size;
  }
  const Node* const node = block_node.GetDOMNode();
  if (!node || !node->IsElementNode()) {
    return false;
  }
  const auto& element = static_cast<const Element&>(*node);
  if (element.HasHTMLTagName(u"select")) {
    return is_fixed_size;
  }
  if (!element.HasHTMLTagName(u"input")) {
    return false;
  }
  const InputType::Type type =
      static_cast<const HTMLInputElement&>(element).GetInputType().type();
  return type == InputType::Type::kRange ||
         (type == InputType::Type::kFile && is_fixed_size);
}

// What the min-content size of a control is that a percentage of its container
// makes as narrow as that is. Blink's horizontal `marquee`, which is of the
// kind too, has no size here yet.
std::optional<LayoutUnit> ContentMinimumInlineSize(
    const BlockNode& block_node,
    const BoxStrut& border_padding) {
  const ComputedStyle& style = block_node.Style();
  const Length& main_inline_size = style.LogicalWidth();
  if (!main_inline_size.HasPercent() ||
      !IsCompressible(block_node, style.FieldSizing())) {
    return std::nullopt;
  }

  // Manually resolve the main-length against zero. calc() expressions may
  // resolve to something greater than "zero".
  const LayoutUnit inline_size =
      MinimumValueForLength(main_inline_size, LayoutUnit());
  return style.BoxSizing() == EBoxSizing::kBorderBox
             ? std::max(border_padding.InlineSum(), inline_size)
             : inline_size + border_padding.InlineSum();
}

template <typename Callback>
NOINLINE void DetermineAlgorithmAndRun(const LayoutAlgorithmParams& params,
                                       const Callback& callback) {
  const LayoutBox& box = *params.node.GetLayoutBox();
  if ((box.IsFlexibleBox() || box.IsLayoutGrid()) &&
      HasPartsWithoutBoxes(box)) {
    // The box lacks the parts that Chrome lays out in it.
    box.View()->SetHasStandInLayout();
  }
  if (box.IsFlexibleBox()) {
    CreateAlgorithmAndRun<FlexLayoutAlgorithm>(params, callback);
  } else if (box.IsTable()) {
    CreateAlgorithmAndRun<TableLayoutAlgorithm>(params, callback);
  } else if (box.IsTableRow()) {
    CreateAlgorithmAndRun<TableRowLayoutAlgorithm>(params, callback);
  } else if (box.IsTableSection()) {
    CreateAlgorithmAndRun<TableSectionLayoutAlgorithm>(params, callback);
  } else if (box.IsLayoutGrid()) {
    CreateAlgorithmAndRun<GridLayoutAlgorithm>(params, callback);
  } else if (box.IsLayoutReplaced()) {
    CreateAlgorithmAndRun<ReplacedLayoutAlgorithm>(params, callback);
  } else if (box.IsFieldset()) {
    CreateAlgorithmAndRun<FieldsetLayoutAlgorithm>(params, callback);
  } else if (box.IsFrameSet()) {
    CreateAlgorithmAndRun<FrameSetLayoutAlgorithm>(params, callback);
  } else if (box.IsMulticolContainer()) {
    CreateAlgorithmAndRun<ColumnLayoutAlgorithm>(params, callback);
  } else {
    CreateAlgorithmAndRun<BlockLayoutAlgorithm>(params, callback);
  }
}

const LayoutResult* LayoutWithAlgorithm(const LayoutAlgorithmParams& params) {
  const LayoutResult* result = nullptr;
  DetermineAlgorithmAndRun(params,
                           [&result]<typename Algorithm>(Algorithm* algorithm) {
                             result = algorithm->Layout();
                           });
  return result;
}

MinMaxSizesResult ComputeMinMaxSizesWithAlgorithm(
    const LayoutAlgorithmParams& params,
    const MinMaxSizesInput& input) {
  MinMaxSizesResult result;
  DetermineAlgorithmAndRun(
      params, [&result, &input]<typename Algorithm>(Algorithm* algorithm) {
        result = algorithm->ComputeMinMaxSizes(input);
      });
  return result;
}

bool CanUseCachedIntrinsicInlineSizes(const ConstraintSpace& constraint_space,
                                      const MinMaxSizesInput& input,
                                      const BlockNode& node) {
  // Obviously can't use the cache if our intrinsic logical widths are dirty.
  if (node.GetLayoutBox()->IntrinsicLogicalWidthsDirty()) {
    return false;
  }

  // We don't store the float inline sizes or constrained inline size for
  // comparison, always skip the cache in this case.
  const ComputedStyle& style = node.Style();
  if (input.float_left_inline_size || input.float_right_inline_size ||
      style.IsInShrinkToFitSubtree()) {
    return false;
  }

  // Check if we have any percentage padding.
  if (style.MayHavePadding() &&
      (style.PaddingTop().HasPercent() || style.PaddingRight().HasPercent() ||
       style.PaddingBottom().HasPercent() ||
       style.PaddingLeft().HasPercent())) {
    return false;
  }

  if (const auto* const cell =
          DynamicTo<LayoutTableCell>(node.GetLayoutBox())) {
    if (cell->IntrinsicLogicalWidthsBorderSizes() !=
        constraint_space.TableCellBorders()) {
      return false;
    }
  }

  // We may have something like:
  // "grid-template-columns: repeat(auto-fill, 50px); min-width: 50%;"
  // In this specific case our min/max sizes are now dependent on what
  // "min-width" resolves to - which is unique to grid.
  if (node.IsGrid()) {
    if (style.LogicalMinWidth().HasPercentOrStretch() ||
        style.LogicalMaxWidth().HasPercentOrStretch()) {
      return false;
    }
    // Also consider transferred min/max sizes.
    if (!style.AspectRatio().IsAuto() &&
        (style.LogicalMinHeight().HasPercentOrStretch() ||
         style.LogicalMaxHeight().HasPercentOrStretch())) {
      return false;
    }
  }

  // A column wrapping flexbox will use the its min-block-size/max-block-size
  // to wrap its flex-lines. The value of this "line-break-size" isn't part of
  // the cache key (it could be if needed) so miss the cache for this case.
  if (node.IsFlexibleBox() && style.ResolvedIsColumnFlexDirection() &&
      !style.ResolvedIsFlexNowrap()) {
    if (style.LogicalMinHeight().HasPercentOrStretch() ||
        style.LogicalMaxHeight().HasPercentOrStretch()) {
      return false;
    }
  }
  return true;
}

}  // namespace

const LayoutResult* BlockNode::Layout(
    const ConstraintSpace& constraint_space,
    const BlockBreakToken* break_token,
    const EarlyBreak* early_break,
    const ColumnSpannerPath* column_spanner_path) const {
  // The exclusion space internally is a pointer to a shared vector, and
  // equality of exclusion spaces is performed using pointer comparison on this
  // internal shared vector.
  // In order for the caching logic to work correctly we need to set the
  // pointer to the value previous shared vector.
  if (const LayoutResult* previous_result =
          box_->GetCachedLayoutResult(break_token)) {
    constraint_space.GetExclusionSpace().PreInitialize(
        previous_result->GetConstraintSpaceForCaching().GetExclusionSpace());
  }

  LayoutCacheStatus cache_status;

  // We may be able to hit the cache without calculating fragment geometry
  // (calculating that isn't necessarily very cheap). So, start off without it.
  std::optional<FragmentGeometry> fragment_geometry;
  const LayoutResult* layout_result = box_->CachedLayoutResult(
      constraint_space, break_token, early_break, column_spanner_path,
      &fragment_geometry, &cache_status);

  if (cache_status == LayoutCacheStatus::kHit) {
    DCHECK(layout_result);

    // We may have to update the margins on box_; we reuse the layout result
    // even if a percentage margin may have changed.
    UpdateMarginPaddingInfoIfNeeded(constraint_space,
                                    layout_result->GetPhysicalFragment());

    // Return the cached result unless we're marked for layout.
    if (!box_->NeedsLayout()) {
      return layout_result;
    }
  }

  if (!fragment_geometry) {
    fragment_geometry =
        CalculateInitialFragmentGeometry(constraint_space, *this, break_token);
  }

  // Only consider the size of the first container fragment.
  BoxTree* const box_tree =
      !IsBreakInside(break_token) && CanMatchSizeContainerQueries()
          ? box_->View()->GetBoxTree()
          : nullptr;
  if (box_tree) {
    // Consider scrollbars if they are stable (reset any auto scrollbars).
    BoxStrut scrollbar = fragment_geometry->scrollbar;
    const ComputedStyle& style = Style();
    if (style.IsScrollbarGutterAuto() &&
        style.OverflowBlockDirection() == EOverflow::kAuto) {
      scrollbar.inline_start = LayoutUnit();
      scrollbar.inline_end = LayoutUnit();
    }
    if (style.OverflowInlineDirection() == EOverflow::kAuto) {
      scrollbar.block_start = LayoutUnit();
      scrollbar.block_end = LayoutUnit();
    }

    const LogicalSize available_size = CalculateChildAvailableSize(
        constraint_space, *this, fragment_geometry->border_box_size,
        fragment_geometry->border + scrollbar + fragment_geometry->padding);
    box_tree->UpdateForSizeContainer(static_cast<Element&>(*GetDOMNode()),
                                     available_size, ContainedAxes());

    // Try the cache again. Container query matching may have affected elements
    // in the subtree, so that we need full layout instead of simplified layout,
    // for instance.
    layout_result = box_->CachedLayoutResult(constraint_space, break_token,
                                             early_break, column_spanner_path,
                                             &fragment_geometry, &cache_status);
  }

  // A change of style may have turned scroll anchoring off for it or in its
  // lines, and a reading flow has an order that may have to stay.
  if (box_->NeedsLayoutButNotInBlink() &&
      (box_->ScrollAnchorDisablingStyleChanged() || box_->ChildrenInline() ||
       box_->IsReadingFlowContainer()) &&
      !DisableLayoutSideEffectsScope::IsDisabled()) {
    box_->View()->WillLayOutButNotInBlink(*box_);
  }

  // PrepareForLayout().
  if (ScrollableArea* const area = box_->GetScrollableArea()) {
    area->NotifyBeforeLayout();
  }

  LayoutAlgorithmParams params(*this, *fragment_geometry, constraint_space);
  params.break_token = break_token;
  params.early_break = early_break;
  params.column_spanner_path = column_spanner_path;

  // Try to perform "simplified" layout, unless it's a fragmentation context
  // root (the simplified layout algorithm doesn't support fragmentainers).
  if (cache_status == LayoutCacheStatus::kNeedsSimplifiedLayout &&
      !box_->IsMulticolContainer()) {
    DCHECK(layout_result);
#if DCHECK_IS_ON()
    const LayoutResult* const previous_result = layout_result;
#endif

    // A child may have changed size while performing "simplified" layout (it
    // may have gained or removed scrollbars, changing its size). In these
    // cases "simplified" layout will return a null layout-result, indicating
    // we need to perform a full layout.
    layout_result = SimplifiedLayoutAlgorithm(params, *layout_result).Layout();

#if DCHECK_IS_ON()
    if (layout_result) {
      layout_result->CheckSameForSimplifiedLayout(*previous_result);
    }
#endif
  } else {
    layout_result = nullptr;
  }

  // All these variables may change after layout due to scrollbars changing.
  BoxStrut scrollbars_before = ComputeScrollbars(constraint_space, *this);
  const LayoutUnit inline_size_before =
      fragment_geometry->border_box_size.inline_size;
  const bool intrinsic_logical_widths_dirty_before =
      box_->IntrinsicLogicalWidthsDirty();

  if (!layout_result) {
    layout_result = LayoutWithAlgorithm(params);
  }
  FinishLayout(constraint_space, break_token, layout_result);

  // We may be intrinsicly sized (shrink-to-fit), if our intrinsic logical
  // widths are now dirty, re-calculate our inline-size for comparison.
  if (!intrinsic_logical_widths_dirty_before &&
      box_->IntrinsicLogicalWidthsDirty()) {
    fragment_geometry =
        CalculateInitialFragmentGeometry(constraint_space, *this, break_token);
  }

  // If our scrollbars have changed, or our inline-size has changed, we need to
  // perform another layout.
  BoxStrut scrollbars_after = ComputeScrollbars(constraint_space, *this);
  if ((scrollbars_before == scrollbars_after &&
       inline_size_before == fragment_geometry->border_box_size.inline_size) ||
      DisableLayoutSideEffectsScope::IsDisabled() ||
      IsBreakInside(break_token)) {
    return layout_result;
  }

  bool freeze_horizontal = false;
  bool freeze_vertical = false;
  // If we're in a measure pass, freeze both scrollbars right away, to avoid
  // quadratic time complexity for deeply nested flexboxes.
  if (constraint_space.CacheSlot() == LayoutResultCacheSlot::kMeasure) {
    freeze_horizontal = true;
    freeze_vertical = true;
  }
  do {
    // Freeze any scrollbars that appeared, and relayout. Repeat until both
    // have appeared, or until the scrollbar situation doesn't change,
    // whichever comes first.
    AddScrollbarFreeze(scrollbars_before, scrollbars_after,
                       constraint_space.GetWritingDirection(),
                       &freeze_horizontal, &freeze_vertical);
    scrollbars_before = scrollbars_after;
    const Scrollbars::FreezeScope freeze_scope(
        box_->GetScrollbars(), freeze_horizontal, freeze_vertical);

    // We need to clear any previous results when scrollbars change. For
    // example - we may have stored a "measure" layout result which will be
    // incorrect if we try and reuse it.
    box_->SetShouldSkipLayoutCache(true);

    // Scrollbar changes are hard to detect. Make sure everyone gets the
    // message.
    box_->SetNeedsLayout(kMarkOnlyThis);

    fragment_geometry =
        CalculateInitialFragmentGeometry(constraint_space, *this, break_token);
    layout_result = LayoutWithAlgorithm(params);
    FinishLayout(constraint_space, break_token, layout_result);

    scrollbars_after = ComputeScrollbars(constraint_space, *this);
    DCHECK(!freeze_horizontal || !freeze_vertical ||
           scrollbars_after == scrollbars_before);
  } while (scrollbars_after != scrollbars_before);
  return layout_result;
}

const LayoutResult* BlockNode::SimplifiedLayout(
    const PhysicalFragment& previous_fragment) const {
  const LayoutResult* previous_result = box_->GetSingleCachedLayoutResult();
  DCHECK(previous_result);

  // We might be trying to perform simplified layout on a fragment in the
  // "measure" cache slot, abort if this is the case.
  if (&previous_result->GetPhysicalFragment() != &previous_fragment) {
    return nullptr;
  }

  if (!box_->NeedsLayout()) {
    return previous_result;
  }

  DCHECK(box_->NeedsSimplifiedLayoutOnly() ||
         box_->ChildLayoutBlockedByDisplayLock());

  // Perform layout on ourselves using the previous constraint space.
  const ConstraintSpace& space =
      previous_result->GetConstraintSpaceForCaching();
  const LayoutResult* result = Layout(space);

  if (result->Status() != LayoutResult::kSuccess) {
    return nullptr;
  }

  const auto& old_fragment =
      To<PhysicalBoxFragment>(previous_result->GetPhysicalFragment());
  const auto& new_fragment =
      To<PhysicalBoxFragment>(result->GetPhysicalFragment());

  // Simplified layout has the ability to add/remove scrollbars, this can cause
  // a couple (rare) edge-cases which will make the fragment different enough
  // that the parent should perform a full layout.
  //  - The size has changed.
  //  - The alignment baseline has shifted.
  // We return a nullptr in these cases indicating to our parent that it needs
  // to perform a full layout.
  if (old_fragment.Size() != new_fragment.Size() ||
      old_fragment.FirstBaseline() != new_fragment.FirstBaseline() ||
      old_fragment.LastBaseline() != new_fragment.LastBaseline()) {
    return nullptr;
  }

#if DCHECK_IS_ON()
  result->CheckSameForSimplifiedLayout(*previous_result);
#endif

  return result;
}

const LayoutResult* BlockNode::LayoutRepeatableRoot(
    const ConstraintSpace& constraint_space,
    const BlockBreakToken* break_token) const {
  // We read and write the physical fragments vector in LayoutBox here, which
  // isn't allowed if side-effects are disabled. Call-sites must make sure that
  // we don't attempt to repeat content if side-effects are disabled.
  DCHECK(!DisableLayoutSideEffectsScope::IsDisabled());

  // When laying out repeatable content, we cannot at the same time allow it to
  // break inside.
  DCHECK(!constraint_space.HasBlockFragmentation());

  // We can't both resume and repeat!
  DCHECK(!IsBreakInside(break_token));

  const bool is_first = !break_token || !break_token->IsRepeated();
  const LayoutResult* result;
  if (is_first) {
    // We're generating the first fragment for repeated content. Perform regular
    // layout.
    result = Layout(constraint_space, break_token);
    DCHECK(!result->GetPhysicalFragment().GetBreakToken());
  } else {
    // We're repeating. Create a shallow clone of the first result. Once we're
    // at the last fragment, we'll actually create a deep clone.
    result = LayoutResult::Clone(*box_->GetLayoutResult(0));
  }

  // We need to create a special "repeat" break token, which will be the
  // incoming break token when generating the next fragment. This is needed in
  // order to get the sequence numbers right, which is important when adding the
  // result to the LayoutBox.
  const size_t index = FragmentIndex(break_token);
  auto mutator = To<PhysicalBoxFragment>(result->GetPhysicalFragment())
                     .GetMutableForCloning();
  mutator.SetBreakToken(BlockBreakToken::CreateRepeated(
      *this, base::checked_cast<unsigned>(index)));
  if (!is_first) {
    mutator.ClearIsFirstForNode();

    // Any OOFs whose containing block is an ancestor of the repeated section is
    // not to be repeated.
    mutator.ClearPropagatedOOFs();

    box_->SetLayoutResult(result, index);
  }

  if (!constraint_space.ShouldRepeat()) {
    // This is the last fragment. It won't be repeated again. The last result
    // has no break token, which is not this one if an attempt at balancing
    // columns left more copies. Blink keeps those. The copies were shallow, and
    // all of them become deep now.
    box_->GetPhysicalFragment(box_->PhysicalFragmentCount() - 1)
        ->GetMutableForCloning()
        .SetBreakToken(nullptr);
    box_->FinalizeLayoutResults();
    box_->ClearNeedsLayout();
    FragmentRepeater::DeepCloneRepeatableRoot(*box_);
  }

  return result;
}

void BlockNode::FinishLayout(const ConstraintSpace& constraint_space,
                             const BlockBreakToken* break_token,
                             const LayoutResult* layout_result) const {
  // Computing MinMax after layout. Do not modify the |LayoutObject| tree and
  // other global states.
  if (DisableLayoutSideEffectsScope::IsDisabled()) {
    box_->AddMeasureLayoutResult(layout_result);
    return;
  }

  if (layout_result->Status() != LayoutResult::kSuccess) {
    // Layout aborted, but there may be results from a previous layout lying
    // around. They are fine to keep, but since we aborted, it means that we
    // want to attempt layout again. Be sure to miss the cache.
    box_->SetShouldSkipLayoutCache(true);
    return;
  }

  const auto& physical_fragment =
      To<PhysicalBoxFragment>(layout_result->GetPhysicalFragment());

  // The boxes in an svg are laid out here, once its size is known, which does
  // not go by them.
  if (auto* const svg_root = DynamicTo<LayoutSVGRoot>(box_.Get())) {
    // Calculate the new content rect for SVG roots.
    PhysicalRect content_rect = physical_fragment.LocalRect();
    content_rect.Contract(physical_fragment.Borders() +
                          physical_fragment.Padding());
    if (!svg_root->NeedsLayout()) {
      svg_root->SetNeedsLayout(kMarkOnlyThis);
    }
    svg_root->LayoutRoot(content_rect);
  }

  // If we miss the cache for one result (fragment), we need to clear the
  // remaining ones, to make sure that we don't hit the cache for subsequent
  // fragments. If we re-lay out (which is what we just did), there's no way to
  // tell what happened in this subtree. Some fragment vector in the subtree may
  // have been tampered with, which would cause trouble if we start hitting the
  // cache again later on.
  const bool clear_trailing_results =
      break_token || box_->PhysicalFragmentCount() > 1;
  StoreResultInLayoutBox(layout_result, break_token, clear_trailing_results);
  UpdateMarginPaddingInfoIfNeeded(constraint_space, physical_fragment);

  // If this node doesn't participate in block fragmentation (either because
  // there's no outer fragmentation context, or because we're in a monolithic
  // subtree), update the box offset right away. Otherwise, we need to wait
  // until layout of the outer fragmentation context is finished, in order to
  // tell where the fragments are placed relatively to each other.
  if (!constraint_space.HasBlockFragmentation() && !break_token &&
      !physical_fragment.GetBreakToken()) {
    UpdateChildLayoutBoxLocations(physical_fragment);
  }

  auto* const block = DynamicTo<LayoutBlockFlow>(box_.Get());
  if (block && !block->FirstChild()) {
    // The items are of children that it has no more.
    block->SetInlineNodeData(nullptr);
  }

  if (!physical_fragment.GetBreakToken()) {
    box_->UpdateAfterLayout();
  }
}

void BlockNode::StoreResultInLayoutBox(const LayoutResult* result,
                                       const BlockBreakToken* break_token,
                                       bool clear_trailing_results) const {
  const auto& fragment = To<PhysicalBoxFragment>(result->GetPhysicalFragment());
  size_t fragment_index = 0;
  if (fragment.IsOnlyForNode()) {
    box_->SetCachedLayoutResult(result, 0);
  } else {
    // Add all layout results (and fragments) generated from a node to a list in
    // the layout object. Some extra care is required to correctly overwrite
    // intermediate layout results: The sequence number of an incoming break
    // token corresponds with the fragment index in the layout object (off by 1,
    // though). When writing back a layout result, we remove any fragments in
    // the layout box at higher indices than that of the one we're writing back.
    fragment_index = FragmentIndex(break_token);
    box_->SetLayoutResult(result, fragment_index);
  }

  if (clear_trailing_results) {
    box_->ShrinkLayoutResults(fragment_index + 1);
  }
}

void BlockNode::UpdateMarginPaddingInfoIfNeeded(
    const ConstraintSpace& space,
    const PhysicalFragment& fragment) const {
  // Table-cells don't have margins, and aren't grid-items.
  if (space.IsTableCell()) {
    return;
  }
  if (Style().MayHaveMargin()) {
    // The builder of the parent may set other ones when it adds the result,
    // which it does not where the box is an atomic inline.
    To<PhysicalBoxFragment>(fragment).SetMarginsFromContainer(
        ComputePhysicalMargins(space, Style()));
  }
  if (Style().MayHaveMargin() || Style().MayHavePadding()) {
    // For getComputedStyle(). Blink takes the percentages of a box with neither
    // of the whole grid.
    const LayoutBox* const containing_block = box_->ContainingBlock();
    if (containing_block && containing_block->IsLayoutGrid()) [[unlikely]] {
      box_->SetOverrideContainingBlockContentLogicalWidth(
          space.MarginPaddingPercentageResolutionSize());
    }
  }
}

MinMaxSizesResult BlockNode::ComputeMinMaxSizes(
    WritingMode container_writing_mode,
    const SizeType type,
    const ConstraintSpace& constraint_space,
    const MinMaxSizesInput& input) const {
  // There is a path below for which we don't need to compute the (relatively)
  // expensive geometry.
  std::optional<FragmentGeometry> cached_fragment_geometry;
  auto IntrinsicFragmentGeometry = [&]() -> FragmentGeometry& {
    if (!cached_fragment_geometry) {
      cached_fragment_geometry =
          CalculateInitialFragmentGeometry(constraint_space, *this,
                                           /*break_token=*/nullptr,
                                           /*is_intrinsic=*/true);
    }
    return *cached_fragment_geometry;
  };

  // If we're orthogonal, run layout to compute the sizes.
  if (!IsParallelWritingMode(container_writing_mode,
                             Style().GetWritingMode())) {
    // If we're computing MinMax after layout, we need to disable side effects
    // so that |Layout| does not update the |LayoutObject| tree and other global
    // states.
    std::optional<DisableLayoutSideEffectsScope> disable_side_effects;
    if (!GetLayoutBox()->NeedsLayout()) {
      disable_side_effects.emplace();
    }

    const LayoutResult* layout_result = Layout(constraint_space);
    DCHECK_EQ(layout_result->Status(), LayoutResult::kSuccess);
    const LayoutUnit inline_size =
        LogicalFragment({container_writing_mode, TextDirection::kLtr},
                        layout_result->GetPhysicalFragment())
            .InlineSize();
    const bool depends_on_block_constraints =
        Style().LogicalWidth().HasAuto() ||
        Style().LogicalWidth().HasPercentOrStretch() ||
        Style().LogicalMinWidth().HasPercentOrStretch() ||
        Style().LogicalMaxWidth().HasPercentOrStretch();
    return MinMaxSizesResult({inline_size, inline_size},
                             depends_on_block_constraints);
  }

  // Returns if we are (directly) dependent on any block constraints.
  auto DependsOnBlockConstraints = [&]() -> bool {
    return Style().LogicalHeight().HasPercentOrStretch() ||
           Style().LogicalMinHeight().HasPercentOrStretch() ||
           Style().LogicalMaxHeight().HasPercentOrStretch() ||
           (Style().LogicalHeight().HasAuto() &&
            constraint_space.IsBlockAutoBehaviorStretch());
  };

  // Directly handle replaced elements, caching doesn't have substantial gains
  // as most layouts are interested in the min/max content contribution which
  // calls `ComputeReplacedSize` directly. This is mainly used by flex.
  if (IsReplaced()) {
    MinMaxSizes sizes;
    sizes = IntrinsicFragmentGeometry().border_box_size.inline_size;
    return {sizes, DependsOnBlockConstraints()};
  }

  const bool has_aspect_ratio = !Style().AspectRatio().IsAuto();
  if (has_aspect_ratio && type == SizeType::kContent) {
    const FragmentGeometry& fragment_geometry = IntrinsicFragmentGeometry();
    const BoxStrut border_padding =
        fragment_geometry.border + fragment_geometry.padding;
    if (fragment_geometry.border_box_size.block_size != kIndefiniteSize) {
      const LayoutUnit inline_size_from_ar = InlineSizeFromAspectRatio(
          border_padding, LogicalAspectRatio(Style()),
          Style().BoxSizingForAspectRatio(),
          fragment_geometry.border_box_size.block_size);
      return MinMaxSizesResult({inline_size_from_ar, inline_size_from_ar},
                               DependsOnBlockConstraints(),
                               /*applied_aspect_ratio=*/true);
    }
  }

  MinMaxSizesInput updated_input = input;
  if (Style().IsInShrinkToFitSubtree()) {
    const FragmentGeometry& fragment_geometry = IntrinsicFragmentGeometry();
    const BoxStrut border_padding =
        fragment_geometry.border + fragment_geometry.padding;
    const BoxStrut margins = ComputeMarginsForSelf(constraint_space, Style());
    const MinMaxSizes min_max = ComputeMinMaxInlineSizes(
        constraint_space, *this, border_padding,
        /*auto_min_length=*/nullptr, [](SizeType) -> MinMaxSizesResult {
          return {{kIndefiniteSize, kIndefiniteSize},
                  /*depends_on_block_constraints=*/false};
        });
    const LayoutUnit available_inline_size =
        constraint_space.AvailableSize().inline_size == kIndefiniteSize
            ? input.constrained_inline_size
            : constraint_space.AvailableSize().inline_size;
    updated_input.constrained_inline_size =
        (min_max.ClampSizeToMinAndMax(available_inline_size) -
         (border_padding + fragment_geometry.scrollbar).InlineSum() -
         margins.InlineSum())
            .ClampNegativeToZero();
  }

  std::optional<MinMaxSizesResult> result;
  if (CanUseCachedIntrinsicInlineSizes(constraint_space, updated_input,
                                       *this)) {
    if (!box_->IntrinsicLogicalWidthsDependsOnBlockConstraints()) {
      // If we don't have a descendant which depends on our block constraints,
      // we can use the cached sizes directly. This means we can avoid
      // calculating the (expensive) initial block-size for this case.
      result = box_->CachedIndefiniteIntrinsicLogicalWidths();
    } else {
      const LayoutUnit initial_block_size =
          IntrinsicFragmentGeometry().border_box_size.block_size;
      const bool will_use_parent_percent_size =
          initial_block_size == kIndefiniteSize &&
          UseParentPercentageResolutionBlockSizeForChildren();
      // We still might be able to find a cache value for a specific block-size.
      // Skip this if we have an indefinite initial block-size, and we'll use a
      // parent percent size (we don't store this as part of the cache key).
      if (!will_use_parent_percent_size) {
        result = box_->CachedIntrinsicLogicalWidths(initial_block_size);
      }
    }
  } else {
    // Ensure we invalidate the cache if we can't use our cached sizes.
    box_->SetIntrinsicLogicalWidthsDirty(kMarkOnlyThis);
  }

  if (!result) {
    const FragmentGeometry& fragment_geometry = IntrinsicFragmentGeometry();
    result = ComputeMinMaxSizesWithAlgorithm(
        LayoutAlgorithmParams(*this, fragment_geometry, constraint_space),
        updated_input);

    const BoxStrut border_padding =
        fragment_geometry.border + fragment_geometry.padding;
    if (const std::optional<LayoutUnit> min_size =
            ContentMinimumInlineSize(*this, border_padding)) {
      result->sizes.min_size = *min_size;
    }

    // Update the cache with this intermediate value.
    box_->SetIntrinsicLogicalWidths(
        fragment_geometry.border_box_size.block_size, *result);
    if (auto* const cell = DynamicTo<LayoutTableCell>(box_.Get())) {
      cell->SetIntrinsicLogicalWidthsBorderSizes(
          constraint_space.TableCellBorders());
    }
  }

  if (has_aspect_ratio) {
    const FragmentGeometry& fragment_geometry = IntrinsicFragmentGeometry();
    if (fragment_geometry.border_box_size.block_size == kIndefiniteSize) {
      // If the block size will be computed from the aspect ratio, we need
      // to take the max-block-size into account.
      // https://drafts.csswg.org/css-sizing-4/#aspect-ratio
      const BoxStrut border_padding =
          fragment_geometry.border + fragment_geometry.padding;
      const MinMaxSizes min_max = ComputeMinMaxInlineSizesFromAspectRatio(
          constraint_space, *this, border_padding);
      result->sizes.min_size =
          min_max.ClampSizeToMinAndMax(result->sizes.min_size);
      result->sizes.max_size =
          min_max.ClampSizeToMinAndMax(result->sizes.max_size);
    }
  }

  // Determine if we are dependent on the block-constraints.
  // We report to our parent if we depend on the %-block-size if we used the
  // input %-block-size, or one of children said it depended on this.
  result->depends_on_block_constraints =
      (DependsOnBlockConstraints() ||
       UseParentPercentageResolutionBlockSizeForChildren()) &&
      (result->depends_on_block_constraints || has_aspect_ratio);
  return *result;
}

BlockNode BlockNode::GetRenderedLegend() const {
  const auto* const fieldset = DynamicTo<LayoutFieldset>(box_.Get());
  return BlockNode(fieldset ? fieldset->FindInFlowLegend() : nullptr);
}

BlockNode BlockNode::GetFieldsetContent() const {
  const auto* const fieldset = DynamicTo<LayoutFieldset>(box_.Get());
  return BlockNode(fieldset ? fieldset->FindAnonymousFieldsetContentBox()
                            : nullptr);
}

BlockNode BlockNode::NextBlockSibling() const {
  LayoutObject* next_sibling = box_->NextSibling();

  // We may have some text still within the tree (due to treating inline-level
  // floats and/or OOF-positioned nodes as block-level), we need to skip it and
  // clear layout.
  while (next_sibling && next_sibling->IsInline()) {
    DCHECK(next_sibling->IsText());
    next_sibling->ClearNeedsLayout();
    next_sibling = next_sibling->NextSibling();
  }

  return next_sibling ? BlockNode(To<LayoutBox>(next_sibling)) : nullptr;
}

LayoutInputNode BlockNode::FirstChild() const {
  // If this layout is blocked by a display-lock, then we pretend this node has
  // no children.
  if (ChildLayoutBlockedByDisplayLock()) {
    return nullptr;
  }
  LayoutBlock* block = DynamicTo<LayoutBlock>(box_.Get());
  if (!block) {
    return BlockNode(To<LayoutBox>(box_->SlowFirstChild()));
  }
  LayoutObject* child = block->FirstChild();
  if (!child) {
    return nullptr;
  }
  if (!block->ChildrenInline()) {
    return BlockNode(To<LayoutBox>(child));
  }

  InlineNode inline_node(To<LayoutBlockFlow>(block));
  if (!inline_node.IsBlockLevel()) {
    return inline_node;
  }

  // At this point we have a node which is empty or only has floats and
  // OOF-positioned nodes. We treat all children as block-level, even though
  // they are within a inline-level LayoutBlockFlow.

  // We may have some text still within the tree (due to treating inline-level
  // floats and/or OOF-positioned nodes as block-level), we need to skip it and
  // clear layout.
  while (child && child->IsInline()) {
    DCHECK(child->IsText());
    child->ClearNeedsLayout();
    child = child->NextSibling();
  }

  if (!child) {
    return nullptr;
  }

  DCHECK(child->IsFloatingOrOutOfFlowPositioned());
  return BlockNode(To<LayoutBox>(child));
}

LayoutUnit BlockNode::EmptyLineBlockSize(
    const BlockBreakToken* incoming_break_token) const {
  // Only return a line-height for the first fragment.
  if (IsBreakInside(incoming_break_token)) {
    return LayoutUnit();
  }
  return box_->FirstLineStyleRef().ComputedLineHeightAsFixed();
}

bool BlockNode::UseParentPercentageResolutionBlockSizeForChildren() const {
  if (!box_->IsLayoutBlock()) {
    return false;
  }

  const ComputedStyle& style = Style();
  const bool in_quirks_mode = GetDocument().InQuirksMode();
  // Anonymous blocks should not impede percentage resolution on a child.
  // Examples of such anonymous blocks are blocks wrapped around inlines that
  // have block siblings (from the CSS spec). An implementation detail, ruby
  // columns, create anonymous inline-blocks, so skip those too. All other types
  // of anonymous objects, such as table-cells, will be treated just as if they
  // were non-anonymous.
  if (box_->IsAnonymous()) {
    if (!in_quirks_mode && box_->Parent() && box_->Parent()->IsFieldset()) {
      return false;
    }
    const EDisplay display = style.Display();
    return display == EDisplay::kBlock || display == EDisplay::kInlineBlock ||
           display == EDisplay::kFlowRoot;
  }

  // For quirks mode, we skip most auto-height containing blocks when computing
  // percentages.
  if (!in_quirks_mode || !style.LogicalHeight().IsAuto()) {
    return false;
  }

  // A quirky <body> with "height:auto" will have a definite height.
  if (IsQuirkyAndFillsViewport()) {
    return false;
  }

  return !box_->IsTableCell() && !box_->IsOutOfFlowPositioned() &&
         !box_->IsLayoutGrid() && !box_->IsFlexibleBox();
}

LogicalSize BlockNode::GetReplacedAspectRatio() const {
  DCHECK(IsReplaced());

  const EAspectRatioType ar_type = Style().AspectRatio().GetType();
  if (ar_type == EAspectRatioType::kRatio) {
    return LogicalAspectRatio(Style());
  }

  // Any size containment should drop the aspect-ratio, however update once the
  // following CSSWG issue is resolved.
  //
  // https://github.com/w3c/csswg-drafts/issues/7583
  if (!ShouldApplyInlineSizeContainment() &&
      !ShouldApplyBlockSizeContainment()) {
    const PhysicalNaturalSizingInfo sizing_info =
        To<LayoutReplaced>(*box_).ComputeNaturalSizingInfo();
    if (!sizing_info.aspect_ratio.IsEmpty()) {
      return ToLogicalSize(sizing_info.aspect_ratio, Style().GetWritingMode());
    }
  }

  if (ar_type == EAspectRatioType::kAutoAndRatio) {
    return LogicalAspectRatio(Style());
  }
  return LogicalSize();
}

bool BlockNode::IsInlineFormattingContextRoot(
    InlineNode* first_child_out) const {
  const auto* block = DynamicTo<LayoutBlockFlow>(box_.Get());
  if (!block || !block->ChildrenInline()) {
    return false;
  }
  LayoutInputNode first_child = FirstChild();
  if (!first_child || !first_child.IsInline()) {
    return false;
  }
  if (first_child_out) {
    *first_child_out = To<InlineNode>(first_child);
  }
  return true;
}

bool BlockNode::IsInlineLevel() const {
  return GetLayoutBox()->IsInline();
}

bool BlockNode::IsQuirkyAndFillsViewport() const {
  return GetDocument().InQuirksMode() && !IsOutOfFlowPositioned() &&
         !IsFloating() && !IsInlineLevel() && (IsDocumentElement() || IsBody());
}

bool BlockNode::HasNonVisibleBlockOverflow() const {
  return GetOverflowClipAxes() &
         (Style().IsHorizontalWritingMode() ? kOverflowClipY : kOverflowClipX);
}

const LayoutResult* BlockNode::LayoutAtomicInline(
    const ConstraintSpace& parent_constraint_space,
    const ComputedStyle& parent_style,
    bool use_first_line_style,
    BaselineAlgorithmType baseline_algorithm_type) {
  ConstraintSpaceBuilder builder(parent_constraint_space,
                                 Style().GetWritingDirection(),
                                 /*is_new_fc=*/true);
  SetOrthogonalFallbackInlineSizeIfNeeded(parent_style, *this, &builder);

  builder.SetIsPaintedAtomically(true);
  builder.SetUseFirstLineStyle(use_first_line_style);
  builder.SetIsHiddenDueToLayout(parent_constraint_space.IsHiddenDueToLayout());
  builder.SetBaselineAlgorithmType(baseline_algorithm_type);

  builder.SetAvailableSize(parent_constraint_space.AvailableSize());
  builder.SetPercentageResolutionSize(
      IsReplaced()
          ? parent_constraint_space.ReplacedChildPercentageResolutionSize()
          : parent_constraint_space.PercentageResolutionSize());
  const ConstraintSpace constraint_space = builder.ToConstraintSpace();
  const LayoutResult* result = Layout(constraint_space);
  if (!DisableLayoutSideEffectsScope::IsDisabled()) {
    GetLayoutBox()->ClearNeedsLayout();
  }
  return result;
}

}  // namespace mitto
