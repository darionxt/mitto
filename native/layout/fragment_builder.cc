// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/fragment_builder.h"

#include <algorithm>
#include <utility>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/element.h"
#include "mitto/layout/anchor_map.h"
#include "mitto/layout/block_layout_algorithm_utils.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/fragmentation_utils.h"
#include "mitto/layout/geometry/writing_mode_converter.h"
#include "mitto/layout/inline/inline_break_token.h"
#include "mitto/layout/inline/physical_line_box_fragment.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/layout/map_coordinates.h"
#include "ui/gfx/geometry/quad_f.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size_f.h"

namespace mitto {

namespace {

bool IsInlineContainerForNode(const BlockNode& node,
                              const LayoutInline* inline_container) {
  return inline_container &&
         inline_container->CanContainOutOfFlowPositionedElement(
             node.Style().GetPosition());
}

int Depth(const LayoutObject* object) {
  int depth = 0;
  for (; object; object = object->Parent()) {
    ++depth;
  }
  return depth;
}

}  // namespace

FragmentBuilder::FragmentBuilder(const LayoutInputNode& node,
                                 const ComputedStyle* style,
                                 const ConstraintSpace& space,
                                 WritingDirectionMode writing_direction,
                                 const BreakToken* previous_break_token)
    : node_(node),
      space_(space),
      style_(style),
      writing_direction_(writing_direction),
      layout_object_(node.GetLayoutBox()),
      previous_break_token_(previous_break_token),
      is_hidden_due_to_layout_(space.IsHiddenDueToLayout()) {
  DCHECK(style_);
}

FragmentBuilder::~FragmentBuilder() = default;

bool FragmentBuilder::IsRoot() const {
  return node_ && node_.IsView() && !space_.IsAnonymous();
}

PhysicalFragment::BoxType FragmentBuilder::GetBoxType() const {
  if (box_type_ != PhysicalFragment::BoxType::kNormalBox) {
    return box_type_;
  }

  // When implicit, compute from LayoutObject.
  DCHECK(layout_object_);
  if (layout_object_->IsFloating()) {
    return PhysicalFragment::BoxType::kFloating;
  }
  if (layout_object_->IsOutOfFlowPositioned()) {
    return PhysicalFragment::BoxType::kOutOfFlowPositioned;
  }
  if (layout_object_->IsAtomicInline()) {
    return PhysicalFragment::BoxType::kAtomicInline;
  }
  if (layout_object_->IsInline()) {
    return PhysicalFragment::BoxType::kInlineBox;
  }
  DCHECK(node_) << "Must call SetBoxType if there is no node";
  DCHECK_EQ(is_new_fc_, node_.CreatesNewFormattingContext())
      << "Forgot to call builder.SetIsNewFormattingContext";
  if (is_new_fc_) {
    return PhysicalFragment::BoxType::kBlockFlowRoot;
  }
  return PhysicalFragment::BoxType::kNormalBox;
}

void FragmentBuilder::ReplaceChild(size_t index,
                                   const PhysicalFragment& new_child,
                                   LogicalOffset offset) {
  children_[index] = LogicalFragmentLink(new_child, offset);
}

void FragmentBuilder::AddOutOfFlowChildCandidate(
    const BlockNode& child,
    const LogicalStaticPosition& static_position,
    bool allow_top_layer_nodes) {
  DCHECK(child);
  // The view lays out the boxes in the top layer by itself.
  if (child.IsInTopLayer() && !allow_top_layer_nodes) {
    return;
  }
  oof_candidates_may_have_anchors_ |= child.MayContainAnchor();
  oof_positioned_candidates_.emplace_back(child, static_position);
}

void FragmentBuilder::AddOutOfFlowInlineChildCandidate(
    BlockNode child,
    const LogicalOffset& child_offset,
    WritingDirectionMode inline_container_writing_direction,
    LayoutUnit line_box_block_size) {
  DCHECK(node_.IsInline() || layout_object_->IsLayoutInline());

  // As all inline-level fragments are built in the line-logical coordinate
  // system (Direction() is kLtr), we need to know the direction of the
  // parent element to correctly determine an OOF childs static position.
  LogicalStaticPosition static_pos(child_offset);

  // 'align-items' and 'justify-items' don't apply in inline layout, so don't
  // apply them to OOF items.
  static_pos.inline_edge = InlineStaticPositionEdge(
      child, /*justify_items_style=*/nullptr,
      inline_container_writing_direction,
      /*should_swap_inline_axis=*/
      !IsLtr(inline_container_writing_direction.Direction()));
  static_pos.block_edge = BlockStaticPositionEdge(
      child, /*align_items_style=*/nullptr, inline_container_writing_direction);
  switch (static_pos.block_edge) {
    case LogicalStaticPosition::BlockEdge::kBlockCenter:
      static_pos.offset.block_offset += line_box_block_size / 2;
      break;
    case LogicalStaticPosition::BlockEdge::kBlockEnd:
      static_pos.offset.block_offset += line_box_block_size;
      break;
    case LogicalStaticPosition::BlockEdge::kBlockStart:
      break;
  }

  AddOutOfFlowChildCandidate(child, static_pos);
}

void FragmentBuilder::PropagateFromLayoutResultAndFragment(
    const LayoutResult& child_result,
    LogicalOffset child_offset,
    LogicalOffset relative_offset) {
  PropagateFromLayoutResult(child_result);
  PropagateFromFragment(child_result.GetPhysicalFragment(), child_offset,
                        relative_offset);
}

void FragmentBuilder::AddOutOfFlowDescendant(
    const LogicalOofPositionedNode& descendant) {
  oof_positioned_descendants_.push_back(descendant);
}

HeapValueVector<LogicalOofPositionedNode>
FragmentBuilder::TakeOutOfFlowPositionedCandidates() {
  if (oof_candidates_may_have_anchors_) {
    // An anchor counts for the boxes that are laid out after it.
    const auto compare = [](const LogicalOofPositionedNode& a,
                            const LogicalOofPositionedNode& b) {
      // Positioned elements with the deepest inline containing-block should
      // have layout performed first.
      const int a_depth = Depth(a.InlineContainer());
      const int b_depth = Depth(b.InlineContainer());
      if (a.InlineContainer() != b.InlineContainer() && a_depth != b_depth) {
        return a_depth > b_depth;
      }
      const LayoutBox* const a_box = a.Node().GetLayoutBox();
      const LayoutBox* const b_box = b.Node().GetLayoutBox();
      return a_box != b_box && a_box->IsBeforeInPreOrder(*b_box);
    };
    std::sort(oof_positioned_candidates_.begin(),
              oof_positioned_candidates_.end(), compare);
    oof_candidates_may_have_anchors_ = false;
  }
  return std::move(oof_positioned_candidates_);
}

void FragmentBuilder::MoveOutOfFlowDescendantCandidatesToDescendants() {
  DCHECK(oof_positioned_descendants_.empty());

  // If we are inside the inline algorithm, (and creating a fragment for a
  // <span> or similar), we may add a child (e.g. an atomic-inline) which has
  // OOF descandants.
  //
  // This checks if the object creating this box will be the container for the
  // given descendant.
  if (const auto* const layout_inline =
          DynamicTo<LayoutInline>(layout_object_)) {
    for (LogicalOofPositionedNode& candidate : oof_positioned_candidates_) {
      if (!candidate.InlineContainer() &&
          IsInlineContainerForNode(candidate.Node(), layout_inline)) {
        candidate.SetInlineContainer(layout_inline);
      }
    }
  }

  oof_positioned_descendants_ = TakeOutOfFlowPositionedCandidates();
}

const LayoutResult* FragmentBuilder::Abort(LayoutResult::EStatus status) {
  return bindings::MakeGarbageCollected<LayoutResult>(
      base::PassKey<FragmentBuilder>(), status, this);
}

void FragmentBuilder::PropagateFromLayoutResult(
    const LayoutResult& child_result) {
  has_orthogonal_fallback_size_descendant_ |=
      child_result.HasOrthogonalFallbackInlineSize() ||
      child_result.HasOrthogonalFallbackSizeDescendant();
}

void FragmentBuilder::PropagateChildAnchors(const PhysicalFragment& child,
                                            LogicalOffset child_offset) {
  if (!child.HasAnchorsToPropagate()) {
    return;
  }
  if (!has_final_size_) {
    children_with_size_dependent_propagation_.emplace_back(child, child_offset);
    return;
  }

  const LayoutObject* const layout_object = child.GetLayoutObject();
  if (const auto* const box = DynamicTo<LayoutBox>(layout_object);
      box && box->ChildLayoutBlockedByDisplayLock()) {
    // An element can't anchor to the skipped contents of an element.
    // https://drafts.csswg.org/css-anchor-position-1/#target
    // Blink leaves out the element itself too.
    return;
  }

  // If the |child| is not absolutely positioned, it's an in-flow anchor.
  // https://drafts.csswg.org/css-anchor-1/#determining
  // One that a box in this one contains is in the flow here too: an inline box
  // contains it, and it was laid out with the lines.
  const AnchorMap::SetOptions options =
      child.IsOutOfFlowPositioned() &&
              layout_object->Container() == GetLayoutObject()
          ? AnchorMap::SetOptions::kOutOfFlow
          : AnchorMap::SetOptions::kInFlow;
  if (!anchor_map_) {
    anchor_map_ = bindings::MakeGarbageCollected<AnchorMap>();
  }
  const LayoutObject& container_object = *GetLayoutObject();
  const PhysicalSize container_size = ToPhysicalSize(size_, GetWritingMode());
  const WritingModeConverter converter(GetWritingDirection(), container_size);
  const PhysicalOffset offset =
      converter.ToPhysical(child_offset, child.Size());

  // Set the child's `anchor-name` before propagating its descendants', so
  // that ancestors have precedence over their descendants.
  if (child.IsExplicitAnchor() || child.IsImplicitAnchor()) {
    TransformState transform_state(
        TransformState::kApplyTransformDirection,
        gfx::QuadF(gfx::RectF(gfx::SizeF(child.Size()))));
    UpdateTransformState(child, offset, container_object, container_size,
                         transform_state);
    if (child.IsExplicitAnchor()) {
      const StyleNameList& names = *child.Style().AnchorName();
      for (const std::u16string& name : names.Names()) {
        anchor_map_->Set(AnchorKey::ForName(
                             ScopedCssName{.name = name, .tree = names.Tree()},
                             *layout_object),
                         *layout_object, transform_state, options);
      }
    }
    if (child.IsImplicitAnchor()) {
      anchor_map_->Set(AnchorKey::ForImplicitAnchor(
                           *static_cast<const Element*>(child.GetNode())),
                       *layout_object, transform_state, options);
    }
  }
  if (child.GetAnchorMap()) {
    anchor_map_->SetFromChild(child, offset, container_object, container_size,
                              options);
  }
}

void FragmentBuilder::PropagateSizeDependentData() {
  DCHECK(has_final_size_);
  for (const LogicalFragmentLink& link :
       children_with_size_dependent_propagation_) {
    PropagateChildAnchors(*link.fragment, link.offset);
  }
  children_with_size_dependent_propagation_.clear();
}

void FragmentBuilder::PropagateFromFragment(
    const PhysicalFragment& child,
    LogicalOffset child_offset,
    LogicalOffset relative_offset,
    const LayoutInline* inline_container) {
  PropagateChildAnchors(child, child_offset + relative_offset);

  // Collect the child's out of flow descendants.
  if (child.HasOutOfFlowPositionedDescendants()) {
    const WritingModeConverter converter(GetWritingDirection(), child.Size());
    for (const PhysicalOofPositionedNode& descendant :
         child.OutOfFlowPositionedDescendants()) {
      LogicalOofPositionedNode logical_descendant =
          PhysicalOofPositionedNodeToLogical(descendant, converter);
      if (!logical_descendant.InlineContainer() &&
          IsInlineContainerForNode(logical_descendant.Node(),
                                   inline_container)) {
        // Found an inline container for this OOF.
        logical_descendant.SetInlineContainer(inline_container);
      }
      logical_descendant.IncreaseStaticPositionOffset(child_offset +
                                                      relative_offset);
      oof_candidates_may_have_anchors_ |=
          logical_descendant.Node().MayContainAnchor();

      // |oof_positioned_candidates_| should not have duplicated entries.
      DCHECK(std::ranges::find(oof_positioned_candidates_,
                               logical_descendant.Node(),
                               &LogicalOofPositionedNode::Node) ==
             oof_positioned_candidates_.end());
      oof_positioned_candidates_.push_back(logical_descendant);
    }
  }

  // We only need to report if inflow or floating elements depend on the
  // percentage resolution block-size. OOF-positioned children resolve their
  // percentages against the "final" size of their parent.
  if (!has_descendant_that_depends_on_percentage_block_size_) {
    if (child.DependsOnPercentageBlockSize() &&
        !child.IsOutOfFlowPositioned()) {
      has_descendant_that_depends_on_percentage_block_size_ = true;
    }

    // We may have a child which has the following style:
    // <div style="position: relative; top: 50%;"></div>
    // We need to mark this as depending on our %-block-size for the its offset
    // to be correctly calculated. This is *slightly* too broad as it only
    // depends on the available block-size, rather than the %-block-size.
    const ComputedStyle& child_style = child.Style();
    if (child.IsCSSBox() && child_style.GetPosition() == EPosition::kRelative) {
      const bool is_horizontal = Style().IsHorizontalWritingMode();
      const Length& start =
          is_horizontal ? child_style.Top() : child_style.Left();
      const Length& end =
          is_horizontal ? child_style.Bottom() : child_style.Right();
      if (start.HasPercent() || end.HasPercent()) {
        has_descendant_that_depends_on_percentage_block_size_ = true;
      }
    }
  }

  // The |has_adjoining_object_descendants_| is used to determine if a fragment
  // can be re-used when preceding floats are present.
  // If a fragment doesn't have any adjoining object descendants, and is
  // self-collapsing, it can be "shifted" anywhere.
  if (!child.IsFormattingContextRoot() &&
      child.HasAdjoiningObjectDescendants()) {
    has_adjoining_object_descendants_ = true;
  }

  // Collect any (block) break tokens, but skip break tokens for fragmentainers,
  // as they should only escape a fragmentation context at the discretion of the
  // fragmentation context. Also skip this if there's a pre-set break token.
  if (GetConstraintSpace().HasBlockFragmentation() &&
      !child.IsFragmentainerBox() && !break_token_) {
    if (const auto* line = DynamicTo<PhysicalLineBoxFragment>(&child)) {
      // A line that only contains a resumed float / block after a
      // fragmentation break should not affect orphans / widows calculation.
      if (!line->IsLineForParallelFlow()) {
        // We only care about the break token from the last line box added. This
        // is where we'll resume if we decide to block-fragment. Note that it
        // is nullptr if this is the last line to be generated from the node.
        last_inline_break_token_ = To<InlineBreakToken>(line->GetBreakToken());

        // Count the line unless it's an empty one. Floats may trigger creation
        // of empty lines, and they should not affect the line count, because
        // that would incorrectly affect orphans / widows calculation.
        if (!line->IsEmptyLineBox()) {
          ++line_count_;
        }
      }
    } else if (const BreakToken* child_break_token = child.GetBreakToken()) {
      child_break_tokens_.push_back(child_break_token);
    }
  }
}

void FragmentBuilder::PropagateSpaceShortage(
    std::optional<LayoutUnit> space_shortage) {
  // Space shortage should only be reported when we already have a tentative
  // fragmentainer block-size. It's meaningless to talk about space shortage
  // in the initial column balancing pass, because then we have no
  // fragmentainer block-size at all, so who's to tell what's too short or
  // not?
  DCHECK(!GetConstraintSpace().IsInitialColumnBalancingPass());
  UpdateMinimalSpaceShortage(space_shortage, &minimal_space_shortage_);
}

void FragmentBuilder::Finalize() {
#if DCHECK_IS_ON()
  DCHECK(!is_finalized_);
  is_finalized_ = true;
#endif
  has_final_size_ = true;
  PropagateSizeDependentData();
}

}  // namespace mitto
