// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/box_fragment_builder.h"

#include <algorithm>

#include "base/types/pass_key.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/column_spanner_path.h"
#include "mitto/layout/disable_layout_side_effects_scope.h"
#include "mitto/layout/fragmentation_utils.h"
#include "mitto/layout/inline/fragment_items_builder.h"
#include "mitto/layout/inline/inline_break_token.h"
#include "mitto/layout/inline/inline_node.h"
#include "mitto/layout/inline/logical_line_item.h"
#include "mitto/layout/inline/physical_line_box_fragment.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/length_utils.h"
#include "mitto/layout/logical_fragment.h"
#include "mitto/layout/out_of_flow_layout_part.h"
#include "mitto/layout/relative_utils.h"

namespace mitto {

BoxFragmentBuilder::BoxFragmentBuilder(
    LayoutInputNode node,
    const ComputedStyle* style,
    const ConstraintSpace& space,
    WritingDirectionMode writing_direction,
    const BlockBreakToken* previous_break_token)
    : FragmentBuilder(node,
                      style,
                      space,
                      writing_direction,
                      previous_break_token),
      is_inline_formatting_context_(node.IsInline()) {}

BoxFragmentBuilder::BoxFragmentBuilder(LayoutObject* layout_object,
                                       const ComputedStyle* style,
                                       const ConstraintSpace& space,
                                       WritingDirectionMode writing_direction)
    : FragmentBuilder(/*node=*/nullptr,
                      style,
                      space,
                      writing_direction,
                      /*previous_break_token=*/nullptr),
      is_inline_formatting_context_(true) {
  layout_object_ = layout_object;
}

BoxFragmentBuilder::~BoxFragmentBuilder() = default;

void BoxFragmentBuilder::SetInitialFragmentGeometry(
    const FragmentGeometry& initial_fragment_geometry) {
  initial_fragment_geometry_ = &initial_fragment_geometry;
  size_ = initial_fragment_geometry_->border_box_size;
  is_initial_block_size_indefinite_ = size_.block_size == kIndefiniteSize;

  border_padding_ =
      initial_fragment_geometry.border + initial_fragment_geometry.padding;

  // Table rows and sections have no borders or padding of their own.
  if (!node_ || (!node_.IsTableSection() && !node_.IsTableRow())) {
    border_scrollbar_padding_ =
        initial_fragment_geometry.border + initial_fragment_geometry.scrollbar;
    // Padding doesn't take up layout space in fieldset containers (that's
    // done inside the anonymous child wrapper).
    if (!node_ || !node_.IsFieldsetContainer()) {
      border_scrollbar_padding_ += initial_fragment_geometry.padding;
    }
  }
  original_border_scrollbar_padding_block_start_ =
      border_scrollbar_padding_.block_start;
  if (node_) {
    child_available_size_ = CalculateChildAvailableSize(
        space_, To<BlockNode>(node_), size_,
        border_padding_ + initial_fragment_geometry.scrollbar);
  }
}

void BoxFragmentBuilder::UpdateBorderPaddingForClonedBoxDecorations() {
  const BlockBreakToken* const break_token = PreviousBreakToken();
  if (!IsBreakInside(break_token)) {
    return;
  }
  // BorderPadding() is used for resolving the box size, and it needs to include
  // the border/padding space taken up by this new fragment (to be created),
  // plus all preceding ones.
  const unsigned fragment_count_including_this =
      break_token->SequenceNumber() + 2;
  border_padding_.block_start *= fragment_count_including_this;
  border_padding_.block_end *= fragment_count_including_this;
}

const LayoutResult& BoxFragmentBuilder::LayoutResultForPropagation(
    const LayoutResult& layout_result) const {
  if (layout_result.Status() != LayoutResult::kSuccess) {
    return layout_result;
  }
  const auto* const line =
      DynamicTo<PhysicalLineBoxFragment>(&layout_result.GetPhysicalFragment());
  if (!line || !line->IsBlockInInline() || !items_builder_) {
    return layout_result;
  }

  const LayoutResult* const block_result =
      items_builder_->GetLogicalLineItems(*line).BlockInInlineLayoutResult();
  DCHECK(block_result);
  return *block_result;
}

void BoxFragmentBuilder::AddBreakBeforeChild(LayoutInputNode child,
                                             std::optional<BreakAppeal> appeal,
                                             bool is_forced_break) {
  // If there's a pre-set break token, we shouldn't be here.
  DCHECK(!break_token_);

  if (is_forced_break) {
    SetHasForcedBreak();
    // A forced break is considered to always have perfect appeal; they should
    // never be weighed against other potential breakpoints.
    DCHECK(!appeal || *appeal == kBreakAppealPerfect);
  } else if (appeal) {
    ClampBreakAppeal(*appeal);
  }

  DCHECK(GetConstraintSpace().HasBlockFragmentation());

  if (!has_inflow_child_break_inside_) {
    has_inflow_child_break_inside_ = !child.IsFloatingOrOutOfFlowPositioned();
  }

  if (!child.IsInline()) {
    child_break_tokens_.push_back(
        BlockBreakToken::CreateBreakBefore(child, is_forced_break));
    return;
  }
  if (last_inline_break_token_) {
    return;
  }

  // In some cases we may want to break before the first line in the
  // fragment. This happens if there's a tall float before the line, or, as
  // a last resort, when there are no better breakpoints to choose from, and
  // we're out of space. When laying out, we store the inline break token
  // from the last line added to the builder, but if we haven't added any
  // lines at all, we are still going to need a break token, so that the we
  // can tell where to resume in the inline formatting context in the next
  // fragmentainer.
  if (PreviousBreakToken()) {
    // If there's an incoming break token, see if it has a child inline
    // break token, and use that one. We may be past floats or lines that
    // were laid out in earlier fragments.
    const auto child_tokens = PreviousBreakToken()->ChildBreakTokens();
    if (!child_tokens.empty()) {
      // If there is an inline break token, it will always be the last child.
      last_inline_break_token_ =
          DynamicTo<InlineBreakToken>(child_tokens.back().Get());
      if (last_inline_break_token_) {
        return;
      }
    }
  }

  // We're at the beginning of the inline formatting context.
  last_inline_break_token_ = InlineBreakToken::Create(
      To<InlineNode>(child), /*style=*/nullptr, InlineItemTextIndex(),
      InlineBreakToken::kDefault);
}

void BoxFragmentBuilder::AddResult(
    const LayoutResult& child_layout_result,
    LogicalOffset offset,
    std::optional<const BoxStrut> margins,
    std::optional<LogicalOffset> relative_offset,
    const OofInlineContainer<LogicalOffset>* inline_container) {
  const PhysicalFragment& fragment = child_layout_result.GetPhysicalFragment();

  // We'll normally propagate info from child_layout_result here, but if that's
  // a line box with a block inside, we'll use the result for that block
  // instead. The fact that we create a line box at all in such cases is just an
  // implementation detail -- anything of interest is stored on the child block
  // fragment.
  const LayoutResult* result_for_propagation = &child_layout_result;

  if (!fragment.IsBox() && items_builder_) {
    if (const auto* line = DynamicTo<PhysicalLineBoxFragment>(&fragment)) {
      if (GetConstraintSpace().HasBlockFragmentation()) {
        result_for_propagation =
            &LayoutResultForPropagation(child_layout_result);
      }

      items_builder_->AddLine(*line, offset);
      // TODO(kojii): We probably don't need to AddChild this line, but there
      // maybe OOF objects. Investigate how to handle them.
    }
  }

  const MarginStrut end_margin_strut = child_layout_result.EndMarginStrut();
  // No margins should pierce outside formatting-context roots.
  DCHECK(!fragment.IsFormattingContextRoot() || end_margin_strut.IsEmpty());

  AddChild(fragment, offset, &end_margin_strut,
           child_layout_result.IsSelfCollapsing(), relative_offset,
           inline_container);
  if (margins) {
    const auto& box_fragment = To<PhysicalBoxFragment>(fragment);
    if (!margins->IsEmpty() || !box_fragment.Margins().IsZero()) {
      box_fragment.SetMarginsFromContainer(
          margins->ConvertToPhysical(GetWritingDirection()));
    }
  }

  if (GetConstraintSpace().HasBlockFragmentation()) {
    PropagateBreakInfo(*result_for_propagation, offset);
  }
  if (GetConstraintSpace().ShouldPropagateChildBreakValues()) {
    PropagateChildBreakValues(*result_for_propagation);
  }

  PropagateFromLayoutResult(*result_for_propagation);
}

void BoxFragmentBuilder::AddChild(
    const PhysicalFragment& child,
    LogicalOffset child_offset,
    const MarginStrut* margin_strut,
    bool is_self_collapsing,
    std::optional<LogicalOffset> relative_offset,
    const OofInlineContainer<LogicalOffset>* inline_container) {
#if DCHECK_IS_ON()
  needs_inflow_bounds_explicitly_set_ = !!relative_offset;
  needs_may_have_descendant_above_block_start_explicitly_set_ =
      !!relative_offset;
#endif

  if (!relative_offset) {
    relative_offset = LogicalOffset();
    if (box_type_ != PhysicalFragment::BoxType::kInlineBox) {
      if (child.IsLineBox()) {
        if (child.MayHaveDescendantAboveBlockStart()) {
          may_have_descendant_above_block_start_ = true;
        }
      } else if (child.IsCSSBox()) {
        // Apply the relative position offset.
        const auto& box_child = To<PhysicalBoxFragment>(child);
        if (box_child.Style().GetPosition() == EPosition::kRelative) {
          relative_offset = ComputeRelativeOffsetForBoxFragment(
              box_child, GetWritingDirection(), child_available_size_);
        }

        // The |may_have_descendant_above_block_start_| flag is used to
        // determine if a fragment can be re-used when preceding floats are
        // present. This is relatively rare, and is true if:
        //  - An inflow child is positioned above our block-start edge.
        //  - Any inflow descendants (within the same formatting-context) which
        //    *may* have a child positioned above our block-start edge.
        if ((child_offset.block_offset < LayoutUnit() &&
             !box_child.IsOutOfFlowPositioned()) ||
            (!box_child.IsFormattingContextRoot() &&
             box_child.MayHaveDescendantAboveBlockStart())) {
          may_have_descendant_above_block_start_ = true;
        }
      }

      if (node_.IsScrollContainer() && !IsFragmentainerBoxType() &&
          !child.IsOutOfFlowPositioned()) {
        UniteInflowBounds(child, child_offset, margin_strut,
                          is_self_collapsing);
      }
    }
  }

  PropagateFromFragment(child, child_offset, *relative_offset,
                        inline_container);
  // In order to know where list-markers are within the children list (for the
  // |SimplifiedLayoutAlgorithm|) we always place them as the first child.
  size_t index = child.IsListMarker() ? 0 : children_.size();
  if (index > 0 && child.IsTextControlPlaceholder()) {
    // ::placeholder should be followed by another block in order to paint
    // ::placeholder earlier.
    --index;
  }
  children_.insert(index,
                   LogicalFragmentLink(child, child_offset + *relative_offset));

  // We have got some content, so follow normal breaking rules from now on.
  SetRequiresContentBeforeBreaking(false);
}

bool BoxFragmentBuilder::HasInsertedChildBreak() const {
  return std::ranges::any_of(child_break_tokens_, [](const auto& token) {
    const auto* const block_token = DynamicTo<BlockBreakToken>(token.Get());
    return !block_token || !block_token->IsRepeated();
  });
}

void BoxFragmentBuilder::AddBreakToken(const BreakToken* token,
                                       bool is_in_parallel_flow) {
  // If there's a pre-set break token, we shouldn't be here.
  DCHECK(!break_token_);

  DCHECK(token);
  child_break_tokens_.push_back(token);
  has_inflow_child_break_inside_ |= !is_in_parallel_flow;
}

EBreakBetween BoxFragmentBuilder::JoinedBreakBetweenValue(
    EBreakBetween break_before) const {
  return JoinFragmentainerBreakValues(previous_break_after_, break_before);
}

// If we are a scroll container, we need to track the maximum bounds of
// any inflow children (including line-boxes) to calculate the
// scrollable-overflow.
//
// This is used for determining the "padding-box" of the scroll container
// which is *sometimes* considered as part of the scrollable area. Inflow
// children contribute to this area, out-of-flow positioned children
// don't.
//
// Out-of-flow positioned children still contribute to the
// scrollable-overflow, but just don't influence where this padding is.
void BoxFragmentBuilder::UniteInflowBounds(const PhysicalFragment& child,
                                           LogicalOffset child_offset,
                                           const MarginStrut* margin_strut,
                                           bool is_self_collapsing) {
  BoxStrut margins;
  if (child.IsCSSBox()) {
    margins =
        ComputeMarginsFor(child.Style(), child_available_size_.inline_size,
                          GetWritingDirection());
  }

  // If we are in block-flow layout we use the end *margin-strut* as the
  // block-end "margin" (instead of just the block-end margin).
  if (margin_strut) {
    MarginStrut end_margin_strut = *margin_strut;
    end_margin_strut.Append(margins.block_end, /* is_quirky */ false);

    // Self-collapsing blocks are special, their end margin-strut is part
    // of their inflow position. To correctly determine the "end" margin,
    // we need to the "final" margin-strut from their end margin-strut.
    margins.block_end = is_self_collapsing
                            ? end_margin_strut.Sum() - margin_strut->Sum()
                            : end_margin_strut.Sum();
  }

  // Use the original offset (*without* relative-positioning applied).
  LogicalFragment fragment(GetWritingDirection(), child);
  LogicalRect bounds = {child_offset, fragment.Size()};

  // Margins affect the inflow-bounds in interesting ways.
  //
  // For the margin which is closest to the direction which we are
  // scrolling, we allow negative margins, but only up to the size of the
  // fragment. For the margin furthest away we disallow negative margins.
  if (!margins.IsEmpty()) {
    // Convert the physical overflow directions to logical.
    const bool has_top_overflow = node_.HasTopOverflow();
    const bool has_left_overflow = node_.HasLeftOverflow();
    PhysicalToLogical<bool> converter(GetWritingDirection(), has_top_overflow,
                                      !has_left_overflow, !has_top_overflow,
                                      has_left_overflow);

    if (converter.InlineStart()) {
      margins.inline_end = margins.inline_end.ClampNegativeToZero();
      margins.inline_start =
          std::max(margins.inline_start, -fragment.InlineSize());
    } else {
      margins.inline_start = margins.inline_start.ClampNegativeToZero();
      margins.inline_end = std::max(margins.inline_end, -fragment.InlineSize());
    }
    if (converter.BlockStart()) {
      margins.block_end = margins.block_end.ClampNegativeToZero();
      margins.block_start =
          std::max(margins.block_start, -fragment.BlockSize());
    } else {
      margins.block_start = margins.block_start.ClampNegativeToZero();
      margins.block_end = std::max(margins.block_end, -fragment.BlockSize());
    }

    // Shift the bounds by the (potentially clamped) margins.
    bounds.offset -= {margins.inline_start, margins.block_start};
    bounds.size.inline_size += margins.InlineSum();
    bounds.size.block_size += margins.BlockSum();

    // Our bounds size should never go negative.
    DCHECK_GE(bounds.size.inline_size, LayoutUnit());
    DCHECK_GE(bounds.size.block_size, LayoutUnit());
  }

  // Even an empty (0x0) fragment contributes to the inflow-bounds.
  if (!inflow_bounds_) {
    inflow_bounds_ = bounds;
  } else {
    inflow_bounds_->UniteEvenIfEmpty(bounds);
  }
}

void BoxFragmentBuilder::MoveChildrenInDirection(LayoutUnit offset,
                                                 bool is_block_direction) {
  if (!offset) {
    return;
  }
  DCHECK(is_new_fc_);
  DCHECK_NE(is_block_direction ? FragmentBlockSize() : FragmentInlineSize(),
            kIndefiniteSize);
  DCHECK(oof_positioned_descendants_.empty());

  has_moved_children_ = true;

  // Baselines do not apply in the inline direction.
  if (is_block_direction) {
    if (first_baseline_) {
      *first_baseline_ += offset;
    }
    if (last_baseline_) {
      *last_baseline_ += offset;
    }
  }

  const LogicalOffset increase = is_block_direction
                                     ? LogicalOffset(LayoutUnit(), offset)
                                     : LogicalOffset(offset, LayoutUnit());
  if (inflow_bounds_) {
    inflow_bounds_->offset += increase;
  }
  for (LogicalFragmentLink& child : children_) {
    child.offset += increase;
  }
  for (LogicalFragmentLink& child : children_with_size_dependent_propagation_) {
    child.offset += increase;
  }
  for (LogicalOofPositionedNode& candidate : oof_positioned_candidates_) {
    candidate.IncreaseStaticPositionOffset(increase);
  }
  for (LogicalOofNodeForFragmentation& descendant :
       oof_positioned_fragmentainer_descendants_) {
    // If we have already returned past (above) the containing block of the OOF
    // (but not all the way the outermost fragmentainer), the containing block
    // is affected by this shift that we just decided to make. This shift wasn't
    // known at the time of normal propagation. So shift accordingly now.
    descendant.containing_block.IncreaseBlockOffset(increase.block_offset);
    descendant.containing_block.IncreaseInlineOffset(increase.inline_offset);
    descendant.fixedpos_containing_block.IncreaseBlockOffset(
        increase.block_offset);
    descendant.fixedpos_containing_block.IncreaseInlineOffset(
        increase.inline_offset);
  }

  if (FragmentItemsBuilder* items_builder = ItemsBuilder()) {
    items_builder->MoveChildrenInDirection(offset, is_block_direction);
  }
}

#if DCHECK_IS_ON()
void BoxFragmentBuilder::CheckNoBlockFragmentation() const {
  DCHECK(!ShouldBreakInsideForContent());
  DCHECK(!HasInflowChildBreakInside());
  DCHECK(!DidBreakSelf());
  DCHECK(!has_forced_break_);
  DCHECK_EQ(minimal_space_shortage_, kIndefiniteSize);
  if (!GetConstraintSpace().ShouldPropagateChildBreakValues()) {
    DCHECK(!initial_break_before_);
    DCHECK_EQ(previous_break_after_, EBreakBetween::kAuto);
  }
}
#endif

void BoxFragmentBuilder::PropagateBreakInfo(
    const LayoutResult& child_layout_result,
    LogicalOffset offset) {
  const ConstraintSpace& space = GetConstraintSpace();
  DCHECK(space.HasBlockFragmentation());

  // Include the bounds of this child (in the block direction).
  const LayoutUnit block_end_in_container =
      offset.block_offset -
      child_layout_result.AnnotationBlockOffsetAdjustment() +
      BlockSizeForFragmentation(child_layout_result, GetWritingDirection());

  block_size_for_fragmentation_ =
      std::max(block_size_for_fragmentation_, block_end_in_container);

  if (space.RequiresContentBeforeBreaking() &&
      child_layout_result.IsBlockSizeForFragmentationClamped()) {
    is_block_size_for_fragmentation_clamped_ = true;
  }

  const PhysicalFragment& child_fragment =
      child_layout_result.GetPhysicalFragment();
  const auto* const child_box_fragment =
      DynamicTo<PhysicalBoxFragment>(&child_fragment);
  const BlockBreakToken* const token =
      child_box_fragment ? child_box_fragment->GetBreakToken() : nullptr;

  // Figure out if this child break is in the same flow as this parent. If it's
  // a floating or out-of-flow positioned box, it's not. If it's in a parallel
  // flow, it's also not.
  const bool child_is_in_same_flow =
      ((!token || !token->IsAtBlockEnd()) &&
       !child_fragment.IsFloatingOrOutOfFlowPositioned()) ||
      child_layout_result.ShouldForceSameFragmentationFlow();

  if (IsBreakInside(token)) {
    if (child_is_in_same_flow) {
      has_inflow_child_break_inside_ = true;
    }

    if (!child_fragment.IsOutOfFlowPositioned()) {
      // Downgrade the appeal of breaking inside this container, if the break
      // inside the child is less appealing than what we've found so far.
      ClampBreakAppeal(CalculateBreakAppealInside(space, child_layout_result));
    }
  }

  if (space.IsInitialColumnBalancingPass()) {
    PropagateTallestUnbreakableBlockSize(
        child_layout_result.TallestUnbreakableBlockSize());
  }

  if (child_layout_result.HasForcedBreak()) {
    SetHasForcedBreak();
  } else if (!space.IsInitialColumnBalancingPass()) {
    PropagateSpaceShortage(child_layout_result.MinimalSpaceShortage());
  }

  if (!child_box_fragment) {
    return;
  }

  // If a spanner was found inside the child, we need to finish up and propagate
  // the spanner to the column layout algorithm, so that it can take care of it.
  if (space.IsInColumnBfc()) {
    if (const ColumnSpannerPath* const child_spanner_path =
            child_layout_result.GetColumnSpannerPath()) {
      SetColumnSpannerPath(*bindings::MakeGarbageCollected<ColumnSpannerPath>(
          Node(), child_spanner_path));
      SetIsEmptySpannerParent(child_layout_result.IsEmptySpannerParent());
    }
  } else {
    DCHECK(!child_layout_result.GetColumnSpannerPath());
  }

  if (!child_box_fragment->IsFragmentainerBox() &&
      child_box_fragment->HasOutOfFlowInFragmentainerSubtree()) {
    SetHasOutOfFlowInFragmentainerSubtree(true);
  }
}

void BoxFragmentBuilder::PropagateChildBreakValues(
    const LayoutResult& child_layout_result) {
  if (child_layout_result.Status() != LayoutResult::kSuccess) {
    return;
  }

  // Propagate from regular in-flow child blocks.
  const PhysicalFragment& fragment = child_layout_result.GetPhysicalFragment();
  if (fragment.IsInline() || !fragment.IsBox() || fragment.IsColumnBox() ||
      fragment.IsFloatingOrOutOfFlowPositioned()) {
    return;
  }

  const ComputedStyle& child_style = fragment.Style();

  // We need to propagate the initial break-before value up our container
  // chain, until we reach a container that's not a first child. If we get all
  // the way to the root of the fragmentation context without finding any such
  // container, we have no valid class A break point, and if a forced break
  // was requested, none will be inserted.
  SetInitialBreakBeforeIfNeeded(JoinFragmentainerBreakValues(
      child_layout_result.InitialBreakBefore(), child_style.BreakBefore()));

  // We also need to store the previous break-after value we've seen, since it
  // will serve as input to the next breakpoint (where we will combine the
  // break-after value of the previous child and the break-before value of the
  // next child, to figure out what to do at the breakpoint). The break-after
  // value of the last child will also be propagated up our container chain,
  // until we reach a container that's not a last child. This will be the
  // class A break point that it affects.
  SetPreviousBreakAfter(JoinFragmentainerBreakValues(
      child_layout_result.FinalBreakAfter(), child_style.BreakAfter()));
}

void BoxFragmentBuilder::AdjustFragmentainerDescendant(
    LogicalOofNodeForFragmentation& descendant,
    bool only_fixedpos_containing_block) {
  LayoutUnit previous_consumed_block_size;
  if (PreviousBreakToken()) {
    previous_consumed_block_size = PreviousBreakToken()->ConsumedBlockSize();
  }

  // If the containing block is fragmented, adjust the offset to be from the
  // first containing block fragment to the fragmentation context root. Also,
  // adjust the static position to be relative to the adjusted containing block
  // offset.
  if (!only_fixedpos_containing_block &&
      !descendant.containing_block.Fragment()) {
    descendant.containing_block.IncreaseBlockOffset(
        -previous_consumed_block_size);
    descendant.IncreaseStaticPositionOffset(
        LogicalOffset(LayoutUnit(), previous_consumed_block_size));
  }

  // If the fixedpos containing block is fragmented, adjust the offset to be
  // from the first containing block fragment to the fragmentation context root.
  if (!descendant.fixedpos_containing_block.Fragment() &&
      (node_.IsFixedContainer() ||
       descendant.fixedpos_inline_container.Container())) {
    descendant.fixedpos_containing_block.IncreaseBlockOffset(
        -previous_consumed_block_size);
  }
}

void BoxFragmentBuilder::
    AdjustFixedposContainingBlockForFragmentainerDescendants() {
  for (LogicalOofNodeForFragmentation& descendant :
       oof_positioned_fragmentainer_descendants_) {
    AdjustFragmentainerDescendant(descendant,
                                  /*only_fixedpos_containing_block=*/true);
  }
}

void BoxFragmentBuilder::AdjustFixedposContainingBlockForInnerMulticols() {
  if (!PreviousBreakToken()) {
    return;
  }

  // If the fixedpos containing block is fragmented, adjust the offset to be
  // from the first containing block fragment to the fragmentation context root.
  // Also, update the multicol offset such that it is relative to the fixedpos
  // containing block.
  const LayoutUnit previous_consumed_block_size =
      PreviousBreakToken()->ConsumedBlockSize();
  for (MulticolWithPendingOofs<LogicalOffset>& multicol :
       multicols_with_pending_oofs_) {
    if (!multicol.fixedpos_containing_block.Fragment() &&
        (node_.IsFixedContainer() ||
         multicol.fixedpos_inline_container.Container())) {
      multicol.fixedpos_containing_block.IncreaseBlockOffset(
          -previous_consumed_block_size);
      multicol.multicol_offset.block_offset += previous_consumed_block_size;
    }
  }
}

void BoxFragmentBuilder::HandleOofsAndSpecialDescendants() {
  has_final_size_ = true;
  // The positioned boxes may have anchors in the flow.
  PropagateSizeDependentData();
  OutOfFlowLayoutPart::Run(this);
}

const LayoutResult* BoxFragmentBuilder::ToInlineBoxFragment() {
  DCHECK_EQ(GetBoxType(), PhysicalFragment::kInlineBox);
  return ToBoxFragment(ToLineWritingMode(GetWritingMode()));
}

BoxStrut BoxFragmentBuilder::ExcludedSidesTruncated(
    const BoxStrut& strut) const {
  return BoxStrut(
      strut.inline_start, strut.inline_end,
      sides_to_include_.block_start ? strut.block_start : LayoutUnit(),
      sides_to_include_.block_end ? strut.block_end : LayoutUnit());
}

void BoxFragmentBuilder::FinishBreakInfo() {
  const ConstraintSpace& space = GetConstraintSpace();
  const BlockBreakToken* const previous_break_token = PreviousBreakToken();
  if (previous_break_token && previous_break_token->IsAtBlockEnd()) {
    // Avoid trailing margin propagation from a node that just has overflowing
    // content here in the current fragmentainer. It's in a parallel flow. If
    // we don't prevent such propagation, the trailing margin may push down
    // subsequent nodes that are being resumed after a break, rather than
    // resuming at the block-start of the fragmentainer.
    end_margin_strut_ = MarginStrut();
  }

  if (!break_token_) {
    if (last_inline_break_token_) {
      child_break_tokens_.push_back(last_inline_break_token_);
      last_inline_break_token_ = nullptr;
    }
    if (ShouldBreak()) {
      break_token_ = BlockBreakToken::Create(this);
    }
  }

  if (IsFragmentainerBoxType()) {
    return;
  }

  if (break_token_ && !is_at_block_end_ && space.IsInsideBalancedColumns() &&
      IsAvoidBreakValue(space, Style().BreakInside()) &&
      !space.IsInsideBreakAvoid() && space.HasKnownFragmentainerBlockSize()) {
    // This is a `break-inside:avoid` root that we ended up breaking inside
    // (the column wasn't tall enough for its border box to fit), and we're
    // performing column balancing. Propagating space shortage from content
    // inside is rather meaningless, since that won't necessarily be enough
    // for this node to fit in an unbroken manner, so that we risk stretching
    // the column size by a tiny amount over and over again until the entire
    // thing fits, which would be bad for performance. Therefore discard
    // what's been propagated from children. If this is the first fragment
    // generated by the node, set space shortage based on the total unbroken
    // block-size of the node.
    minimal_space_shortage_ = kIndefiniteSize;
    if (!IsBreakInside(previous_break_token)) {
      const DisableLayoutSideEffectsScope nothing_happened_here;
      const ConstraintSpace measure_space = space.CloneWithoutFragmentation();
      const LayoutResult* const measure_result = Node().Layout(measure_space);
      if (measure_result->Status() == LayoutResult::kSuccess) {
        const LogicalFragment fragment(measure_space.GetWritingDirection(),
                                       measure_result->GetPhysicalFragment());
        const LayoutUnit space_left =
            FragmentainerSpaceLeft(*this, /*is_for_children=*/false);
        minimal_space_shortage_ = fragment.BlockSize() - space_left;
        DCHECK_GT(minimal_space_shortage_, LayoutUnit());
      }
    }
  }

  // Make some final adjustments to block-size for fragmentation.
  const OverflowClipAxes block_axis =
      GetWritingDirection().IsHorizontal() ? kOverflowClipY : kOverflowClipX;
  if ((Node().GetOverflowClipAxes() & block_axis) ||
      is_block_size_for_fragmentation_clamped_) {
    // If block-axis overflow is clipped, ignore child overflow and just use
    // the border-box size of the fragment itself. Also do this if the node
    // was forced to stay in the current fragmentainer. We'll ignore
    // overflow in such cases, because children are allowed to overflow
    // without affecting fragmentation then.
    block_size_for_fragmentation_ = FragmentBlockSize();
  } else {
    // Include the border-box size of the fragment itself.
    block_size_for_fragmentation_ =
        std::max(block_size_for_fragmentation_, FragmentBlockSize());
  }

  // If the node fits inside the current fragmentainer, any break inside it
  // will establish a parallel flow, which means that breaking early inside
  // it isn't going to help honor any break avoidance requests on content
  // that comes after this node. So don't propagate it.
  if (IsKnownToFitInFragmentainer()) {
    early_break_ = nullptr;
  }
}

const LayoutResult* BoxFragmentBuilder::ToBoxFragment(
    WritingMode block_or_line_writing_mode) {
  Finalize();

  if (box_type_ == PhysicalFragment::kNormalBox && node_ &&
      node_.IsBlockInInline()) {
    SetIsBlockInInline();
  }

  if (GetConstraintSpace().HasBlockFragmentation() && node_) {
    FinishBreakInfo();
  }

  const PhysicalBoxFragment* const fragment =
      PhysicalBoxFragment::Create(this, block_or_line_writing_mode);
  fragment->CheckType();

  return bindings::MakeGarbageCollected<LayoutResult>(
      base::PassKey<BoxFragmentBuilder>(), fragment, this);
}

}  // namespace mitto
