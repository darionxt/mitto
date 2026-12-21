// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/box_fragment_builder.h"

#include <algorithm>

#include "base/types/pass_key.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/layout/disable_layout_side_effects_scope.h"
#include "mitto/layout/inline/fragment_items_builder.h"
#include "mitto/layout/inline/physical_line_box_fragment.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/length_utils.h"
#include "mitto/layout/logical_fragment.h"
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
        border_padding_ + initial_fragment_geometry.scrollbar;
  }
  original_border_scrollbar_padding_block_start_ =
      border_scrollbar_padding_.block_start;
  if (node_) {
    child_available_size_ = CalculateChildAvailableSize(
        space_, To<BlockNode>(node_), size_,
        border_padding_ + initial_fragment_geometry.scrollbar);
  }
}

void BoxFragmentBuilder::AddResult(const LayoutResult& child_layout_result,
                                   LogicalOffset offset,
                                   std::optional<const BoxStrut> margins,
                                   std::optional<LogicalOffset> relative_offset,
                                   const LayoutInline* inline_container) {
  const PhysicalFragment& fragment = child_layout_result.GetPhysicalFragment();

  if (!fragment.IsBox() && items_builder_) {
    if (const auto* line = DynamicTo<PhysicalLineBoxFragment>(&fragment)) {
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

  PropagateFromLayoutResult(child_layout_result);
}

void BoxFragmentBuilder::AddChild(const PhysicalFragment& child,
                                  LogicalOffset child_offset,
                                  const MarginStrut* margin_strut,
                                  bool is_self_collapsing,
                                  std::optional<LogicalOffset> relative_offset,
                                  const LayoutInline* inline_container) {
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
  children_.emplace_back(child, child_offset + *relative_offset);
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
  for (LogicalOofPositionedNode& candidate : oof_positioned_candidates_) {
    candidate.IncreaseStaticPositionOffset(increase);
  }

  if (FragmentItemsBuilder* items_builder = ItemsBuilder()) {
    items_builder->MoveChildrenInDirection(offset, is_block_direction);
  }
}

void BoxFragmentBuilder::HandleOofsAndSpecialDescendants() {
  has_final_size_ = true;

  // A layout that only measures leaves them as the last real one set them.
  if (DisableLayoutSideEffectsScope::IsDisabled()) {
    return;
  }
  // Simplified layout starts from these.
  for (const LogicalOofPositionedNode& candidate : oof_positioned_candidates_) {
    LayoutBox* const box = candidate.Node().GetLayoutBox();
    const LayoutObject* const parent = box->Parent();
    if (parent == layout_object_ ||
        (parent->IsLayoutInline() &&
         parent->ContainingBlock() == layout_object_)) {
      box->SetStaticPosition(candidate.StaticPosition());
    }
  }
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

const LayoutResult* BoxFragmentBuilder::ToBoxFragment(
    WritingMode block_or_line_writing_mode) {
  Finalize();

  if (box_type_ == PhysicalFragment::kNormalBox && node_ &&
      node_.IsBlockInInline()) {
    SetIsBlockInInline();
  }

  const PhysicalBoxFragment* const fragment =
      PhysicalBoxFragment::Create(this, block_or_line_writing_mode);
  fragment->CheckType();

  return bindings::MakeGarbageCollected<LayoutResult>(
      base::PassKey<BoxFragmentBuilder>(), fragment, this);
}

}  // namespace mitto
