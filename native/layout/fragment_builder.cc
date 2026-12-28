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
  if (layout_object_->IsRenderedLegend()) {
    return PhysicalFragment::BoxType::kRenderedLegend;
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
  oof_positioned_candidates_.emplace_back(child, static_position,
                                          RequiresContentBeforeBreaking());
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
    LogicalOffset relative_offset,
    const OofInlineContainer<LogicalOffset>* inline_container) {
  PropagateFromLayoutResult(child_result);
  PropagateFromFragment(child_result.GetPhysicalFragment(), child_offset,
                        relative_offset, inline_container);
}

void FragmentBuilder::AddOutOfFlowFragmentainerDescendant(
    const LogicalOofNodeForFragmentation& descendant) {
  oof_fragmentainer_descendants_may_have_anchors_ |=
      descendant.Node().MayContainAnchor();
  oof_positioned_fragmentainer_descendants_.push_back(descendant);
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

void FragmentBuilder::ClearOutOfFlowPositionedCandidates() {
  oof_candidates_may_have_anchors_ = false;
  oof_positioned_candidates_.clear();
}

void FragmentBuilder::AddMulticolWithPendingOOFs(
    const MulticolWithPendingOofs<LogicalOffset>& multicol) {
  DCHECK(multicol.multicol->IsMulticolContainer());
  if (std::ranges::find(multicols_with_pending_oofs_, multicol.multicol,
                        &MulticolWithPendingOofs<LogicalOffset>::multicol) ==
      multicols_with_pending_oofs_.end()) {
    multicols_with_pending_oofs_.push_back(multicol);
  }
}

HeapValueVector<MulticolWithPendingOofs<LogicalOffset>>
FragmentBuilder::TakeMulticolsWithPendingOOFs() {
  return std::move(multicols_with_pending_oofs_);
}

HeapValueVector<LogicalOofNodeForFragmentation>
FragmentBuilder::TakeOutOfFlowFragmentainerDescendants() {
  // If we have anchors *somewhere* in below the OOFs we need to ensure they
  // are in pre-order so we perform layout in the correct order.
  if (oof_fragmentainer_descendants_may_have_anchors_) {
    std::sort(oof_positioned_fragmentainer_descendants_.begin(),
              oof_positioned_fragmentainer_descendants_.end(),
              [](const LogicalOofNodeForFragmentation& a,
                 const LogicalOofNodeForFragmentation& b) {
                const LayoutBox* const a_box = a.Node().GetLayoutBox();
                const LayoutBox* const b_box = b.Node().GetLayoutBox();
                return a_box != b_box && a_box->IsBeforeInPreOrder(*b_box);
              });
    oof_fragmentainer_descendants_may_have_anchors_ = false;
  }
  return std::move(oof_positioned_fragmentainer_descendants_);
}

void FragmentBuilder::TransferOutOfFlowCandidates(
    FragmentBuilder* destination_builder,
    LogicalOffset additional_offset,
    const MulticolWithPendingOofs<LogicalOffset>* multicol) {
  for (LogicalOofPositionedNode& candidate : oof_positioned_candidates_) {
    const BlockNode node = candidate.Node();
    candidate.IncreaseStaticPositionOffset(additional_offset);
    if (multicol && multicol->fixedpos_containing_block.Fragment() &&
        node.Style().GetPosition() == EPosition::kFixed) {
      // A fixedpos containing block was found in |multicol|. Add the fixedpos
      // as a fragmentainer descendant instead.
      DCHECK(!candidate.InlineContainer());
      destination_builder->AddOutOfFlowFragmentainerDescendant(
          LogicalOofNodeForFragmentation(
              node, candidate.StaticPosition(),
              candidate.RequiresContentBeforeBreaking(),
              multicol->fixedpos_inline_container,
              multicol->fixedpos_containing_block,
              multicol->fixedpos_containing_block,
              multicol->fixedpos_inline_container));
      continue;
    }
    destination_builder->oof_positioned_candidates_.push_back(candidate);
  }
  destination_builder->oof_candidates_may_have_anchors_ |=
      oof_candidates_may_have_anchors_;

  ClearOutOfFlowPositionedCandidates();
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

LayoutUnit FragmentBuilder::BlockOffsetAdjustmentForFragmentainer(
    LayoutUnit fragmentainer_consumed_block_size) const {
  if (IsFragmentainerBoxType() && PreviousBreakToken()) {
    return To<BlockBreakToken>(PreviousBreakToken())->ConsumedBlockSize();
  }
  return fragmentainer_consumed_block_size;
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

  PropagateChildAnchors(child, child_offset, *GetLayoutObject(),
                        GetWritingDirection(), size_,
                        AnchorOptionsForChild(child), &anchor_map_);
}

AnchorMap::SetOptions FragmentBuilder::AnchorOptionsForChild(
    const PhysicalFragment& fragment) const {
  // If the |fragment| is not absolutely positioned, it's an in-flow anchor.
  // https://drafts.csswg.org/css-anchor-1/#determining
  if (!fragment.IsOutOfFlowPositioned()) {
    return AnchorMap::SetOptions::kInFlow;
  }

  // Such a box is a child of its containing block, except for one whose
  // containing block is an inline box, and for one in columns, which is a child
  // of a column. The first is laid out with the lines, and the second when
  // those in the containing block are.
  const LayoutBox* const container = node_ ? node_.GetLayoutBox() : nullptr;
  if ((IsBlockFragmentationContextRoot() || HasItems()) && container &&
      fragment.GetLayoutObject()->Container() != container) {
    return AnchorMap::SetOptions::kInFlow;
  }
  return AnchorMap::SetOptions::kOutOfFlow;
}

// static
void FragmentBuilder::PropagateChildAnchors(
    const PhysicalFragment& child,
    const LogicalOffset& child_offset,
    const LayoutObject& container_object,
    WritingDirectionMode writing_direction,
    const LogicalSize& container_size,
    AnchorMap::SetOptions options,
    AnchorMap** out_anchor_map) {
  const LayoutObject* const layout_object = child.GetLayoutObject();
  if (const auto* const box = DynamicTo<LayoutBox>(layout_object);
      box && (box->ChildLayoutBlockedByDisplayLock() ||
              box->ChildPaintBlockedByDisplayLock())) {
    // An element can't anchor to the skipped contents of an element.
    // https://drafts.csswg.org/css-anchor-position-1/#target
    // Blink leaves out the element itself too.
    return;
  }

  if (!*out_anchor_map) {
    *out_anchor_map = bindings::MakeGarbageCollected<AnchorMap>();
  }
  AnchorMap& anchor_map = **out_anchor_map;
  const PhysicalSize physical_container_size =
      ToPhysicalSize(container_size, writing_direction.GetWritingMode());
  const WritingModeConverter converter(writing_direction,
                                       physical_container_size);
  const PhysicalOffset offset =
      converter.ToPhysical(child_offset, child.Size());

  // Set the child's `anchor-name` before propagating its descendants', so
  // that ancestors have precedence over their descendants.
  if (child.IsExplicitAnchor() || child.IsImplicitAnchor()) {
    TransformState transform_state(
        TransformState::kApplyTransformDirection,
        gfx::QuadF(gfx::RectF(gfx::SizeF(child.Size()))));
    UpdateTransformState(child, offset, container_object,
                         physical_container_size, transform_state);
    if (child.IsExplicitAnchor()) {
      const StyleNameList& names = *child.Style().AnchorName();
      for (const std::u16string& name : names.Names()) {
        anchor_map.Set(AnchorKey::ForName(
                           ScopedCssName{.name = name, .tree = names.Tree()},
                           *layout_object),
                       *layout_object, transform_state, options);
      }
    }
    if (child.IsImplicitAnchor()) {
      anchor_map.Set(AnchorKey::ForImplicitAnchor(
                         *static_cast<const Element*>(child.GetNode())),
                     *layout_object, transform_state, options);
    }
  }
  if (child.GetAnchorMap()) {
    anchor_map.SetFromChild(child, offset, container_object,
                            physical_container_size, options);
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
    const OofInlineContainer<LogicalOffset>* inline_container) {
  PropagateChildAnchors(child, child_offset + relative_offset);
  has_running_anchor_transform_animation_ |=
      child.HasRunningAnchorTransformAnimation();

  // Propagate info about OOF descendants if necessary. This part must be
  // skipped when adding OOF children to fragmentainers, as propagation is
  // special and performed manually from the OOF code in such cases, and cannot
  // be done as part of adding child fragments. First of all, the parameters to
  // PropagateOOFPositionedInfo() will be different from what we can provide
  // here, and furthermore, OOFs in fragmentation are added by recreating
  // fragmentainers, by adding old children and then appending new OOF
  // children. This may take place in several passes (if there are nested OOFs
  // that are discovered as part of laying out an outer OOF), and repropagating
  // for OOFs that were laid out previously over and over again would be wrong.
  if (child.NeedsOOFPositionedInfoPropagation() &&
      (!IsFragmentainerBoxType() || !child.IsOutOfFlowPositioned())) {
    PropagateOOFPositionedInfo(child, child_offset, relative_offset,
                               /*offset_adjustment=*/LogicalOffset(),
                               inline_container,
                               BlockOffsetAdjustmentForFragmentainer());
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

void FragmentBuilder::PropagateOOFPositionedInfo(
    const PhysicalFragment& fragment,
    LogicalOffset offset,
    LogicalOffset relative_offset,
    LogicalOffset offset_adjustment,
    const OofInlineContainer<LogicalOffset>* inline_container,
    LayoutUnit containing_block_adjustment,
    const OofContainingBlock<LogicalOffset>* containing_block,
    const OofContainingBlock<LogicalOffset>* fixedpos_containing_block,
    const OofInlineContainer<LogicalOffset>* fixedpos_inline_container,
    LogicalOffset additional_fixedpos_offset) {
  // Calling this method without any work to do is expensive, even if it ends up
  // skipping all its parts (probably due to its size). Make sure that we have a
  // reason to be here.
  DCHECK(fragment.NeedsOOFPositionedInfoPropagation());

  const LogicalOffset adjusted_offset =
      offset + offset_adjustment + relative_offset;

  // Collect the child's out of flow descendants.
  const WritingModeConverter converter(GetWritingDirection(), fragment.Size());
  for (const PhysicalOofPositionedNode& descendant :
       fragment.OutOfFlowPositionedDescendants()) {
    const BlockNode node = descendant.Node();
    LogicalOofPositionedNode logical_descendant =
        PhysicalOofPositionedNodeToLogical(descendant, converter);
    LogicalStaticPosition static_position = logical_descendant.StaticPosition();

    OofInlineContainer<LogicalOffset>& new_inline_container =
        logical_descendant.InlineContainerInfo();
    if (!new_inline_container.Container() && inline_container &&
        IsInlineContainerForNode(node, inline_container->Container())) {
      // Found an inline container for this OOF.
      new_inline_container = *inline_container;
    } else if (new_inline_container.Container()) {
      new_inline_container.IncreaseRelativeOffset(relative_offset);
    }

    // If an OOF element is inside a fragmentation context, it will be laid out
    // once it reaches the fragmentation context root. However, if such OOF
    // elements have fixedpos descendants, those descendants will not find their
    // containing block if the containing block lives inside the fragmentation
    // context root. In this case, the containing block will be passed in via
    // |fixedpos_containing_block|. If one exists, add the fixedpos as a
    // fragmentainer descendant with the correct containing block and static
    // position. In the case of nested fragmentation, the fixedpos containing
    // block may be in an outer fragmentation context root. In such cases,
    // the fixedpos will be added as a fragmentainer descendant at a later time.
    // However, an |additional_fixedpos_offset| should be applied if one is
    // provided.
    if ((fixedpos_containing_block ||
         additional_fixedpos_offset != LogicalOffset()) &&
        node.Style().GetPosition() == EPosition::kFixed) {
      static_position.offset += additional_fixedpos_offset;
      // Relative offsets should be applied after fragmentation. However, if
      // there is any relative offset that occurrend before the fixedpos reached
      // its containing block, that relative offset should be applied to the
      // static position (before fragmentation). Blink takes it for granted
      // here that there is a |fixedpos_containing_block|.
      static_position.offset += relative_offset;
      if (fixedpos_containing_block) {
        static_position.offset -= fixedpos_containing_block->RelativeOffset();
      }
      if (fixedpos_inline_container) {
        static_position.offset -= fixedpos_inline_container->RelativeOffset();
      }
      // The containing block for fixed-positioned elements should normally
      // already be laid out, and therefore have a fragment.
      if (fixedpos_containing_block && fixedpos_containing_block->Fragment()) {
        OofInlineContainer<LogicalOffset> new_fixedpos_inline_container;
        if (fixedpos_inline_container) {
          new_fixedpos_inline_container = *fixedpos_inline_container;
        }
        AddOutOfFlowFragmentainerDescendant(LogicalOofNodeForFragmentation(
            node, static_position, descendant.RequiresContentBeforeBreaking(),
            new_fixedpos_inline_container, *fixedpos_containing_block,
            *fixedpos_containing_block, new_fixedpos_inline_container));
        continue;
      }
    }
    static_position.offset += adjusted_offset;

    // |oof_positioned_candidates_| should not have duplicated entries.
    DCHECK(std::ranges::find(oof_positioned_candidates_, node,
                             &LogicalOofPositionedNode::Node) ==
           oof_positioned_candidates_.end());
    oof_candidates_may_have_anchors_ |= node.MayContainAnchor();
    logical_descendant.SetStaticPositionOffset(static_position.offset);
    oof_positioned_candidates_.push_back(logical_descendant);
  }

  const FragmentedOofData* const oof_data = fragment.GetFragmentedOofData();
  if (!oof_data) {
    return;
  }
  const auto* const box_fragment = DynamicTo<PhysicalBoxFragment>(&fragment);
  const bool is_column_spanner =
      box_fragment && box_fragment->IsColumnSpanAll();

  for (const MulticolWithPendingOofs<PhysicalOffset>& multicol :
       oof_data->multicols_with_pending_oofs) {
    LogicalOffset multicol_offset =
        converter.ToLogical(multicol.multicol_offset, PhysicalSize());

    OofInlineContainer<LogicalOffset> new_fixedpos_inline_container(
        multicol.fixedpos_inline_container.Container(),
        converter.ToLogical(multicol.fixedpos_inline_container.RelativeOffset(),
                            PhysicalSize()));
    const PhysicalFragment* fixedpos_containing_block_fragment =
        multicol.fixedpos_containing_block.Fragment();

    AdjustFixedposContainerInfo(box_fragment, relative_offset,
                                &new_fixedpos_inline_container,
                                &fixedpos_containing_block_fragment);

    // If a fixedpos containing block was found, the |multicol_offset| should
    // remain relative to the fixedpos containing block. Otherwise, continue to
    // adjust the |multicol_offset| to be relative to the current |fragment|.
    LogicalOffset fixedpos_containing_block_offset;
    LogicalOffset fixedpos_containing_block_rel_offset;
    bool is_inside_column_spanner =
        multicol.fixedpos_containing_block.IsInsideColumnSpanner();
    if (fixedpos_containing_block_fragment) {
      fixedpos_containing_block_offset =
          converter.ToLogical(multicol.fixedpos_containing_block.Offset(),
                              fixedpos_containing_block_fragment->Size());
      fixedpos_containing_block_rel_offset = RelativeInsetToLogical(
          multicol.fixedpos_containing_block.RelativeOffset(),
          GetWritingDirection());
      fixedpos_containing_block_rel_offset += relative_offset;
      // We want the fixedpos containing block offset to be the offset from the
      // containing block to the top of the fragmentation context root, such
      // that it includes the block offset contributions of previous
      // fragmentainers. The block contribution from previous fragmentainers has
      // already been applied. As such, avoid unnecessarily adding an additional
      // inline/block offset of any fragmentainers.
      if (!fragment.IsFragmentainerBox()) {
        fixedpos_containing_block_offset += offset;
      }
      fixedpos_containing_block_offset.block_offset +=
          containing_block_adjustment;

      if (is_column_spanner) {
        is_inside_column_spanner = true;
      }
    } else {
      multicol_offset += adjusted_offset;
    }

    // As Blink does, leave out how far a clipped container is, rather than pass
    // an incorrect value.
    AddMulticolWithPendingOOFs(
        {multicol.multicol, multicol_offset,
         OofContainingBlock<LogicalOffset>(
             fixedpos_containing_block_offset,
             fixedpos_containing_block_rel_offset,
             fixedpos_containing_block_fragment,
             /*clipped_container_block_offset=*/std::nullopt,
             is_inside_column_spanner),
         new_fixedpos_inline_container});
  }

  PropagateOOFFragmentainerDescendants(
      fragment, offset, relative_offset, containing_block_adjustment,
      containing_block, fixedpos_containing_block);
}

void FragmentBuilder::PropagateOOFFragmentainerDescendants(
    const PhysicalFragment& fragment,
    LogicalOffset offset,
    LogicalOffset relative_offset,
    LayoutUnit containing_block_adjustment,
    const OofContainingBlock<LogicalOffset>* containing_block,
    const OofContainingBlock<LogicalOffset>* fixedpos_containing_block,
    HeapValueVector<LogicalOofNodeForFragmentation>* out_list) {
  const FragmentedOofData* const oof_data = fragment.GetFragmentedOofData();
  if (!oof_data) {
    return;
  }

  const WritingModeConverter converter(GetWritingDirection(), fragment.Size());
  const auto* const box_fragment = DynamicTo<PhysicalBoxFragment>(&fragment);
  const bool is_column_spanner =
      box_fragment && box_fragment->IsColumnSpanAll();

  for (const PhysicalOofNodeForFragmentation& descendant :
       oof_data->oof_positioned_fragmentainer_descendants) {
    const PhysicalFragment* containing_block_fragment =
        descendant.containing_block.Fragment();
    bool container_inside_column_spanner =
        descendant.containing_block.IsInsideColumnSpanner();
    bool fixedpos_container_inside_column_spanner =
        descendant.fixedpos_containing_block.IsInsideColumnSpanner();

    if (!containing_block_fragment) {
      DCHECK(box_fragment);
      containing_block_fragment = box_fragment;
    } else if (box_fragment && box_fragment->IsFragmentationContextRoot()) {
      // If we find a multicol with OOF positioned fragmentainer descendants,
      // then that multicol is an inner multicol with pending OOFs. Those OOFs
      // will be laid out inside the inner multicol when we reach the outermost
      // fragmentation context, so we should not propagate those OOFs up the
      // tree any further. However, if the containing block is inside a column
      // spanner contained by the current fragmentation root, we should continue
      // to propagate that OOF up the tree so it can be laid out in the next
      // fragmentation context.
      if (!container_inside_column_spanner) {
        DCHECK(!fixedpos_container_inside_column_spanner);
        continue;
      }
      // Reset the OOF node's column spanner tags so that we don't propagate the
      // OOF past the next fragmentation context root ancestor.
      container_inside_column_spanner = false;
      fixedpos_container_inside_column_spanner = false;
    }

    if (is_column_spanner) {
      container_inside_column_spanner = true;
    }

    LogicalOffset containing_block_offset =
        converter.ToLogical(descendant.containing_block.Offset(),
                            containing_block_fragment->Size());
    LogicalOffset containing_block_rel_offset = RelativeInsetToLogical(
        descendant.containing_block.RelativeOffset(), GetWritingDirection());
    containing_block_rel_offset += relative_offset;
    if (!fragment.IsFragmentainerBox()) {
      containing_block_offset += offset;
    }
    containing_block_offset.block_offset += containing_block_adjustment;

    // If the containing block of the OOF is inside a clipped container, update
    // this offset.
    const auto updated_clipped_container_block_offset =
        [&](const OofContainingBlock<PhysicalOffset>&
                descendant_containing_block) {
          std::optional<LayoutUnit> clipped_container_offset =
              descendant_containing_block.ClippedContainerBlockOffset();
          if (!clipped_container_offset &&
              fragment.HasNonVisibleBlockOverflow()) {
            // We just found a clipped container.
            clipped_container_offset.emplace();
          }
          if (clipped_container_offset) {
            // We're inside a clipped container. Adjust the offset.
            if (!fragment.IsFragmentainerBox()) {
              *clipped_container_offset += offset.block_offset;
            }
            *clipped_container_offset += containing_block_adjustment;
          } else if (containing_block) {
            // We were not inside a clipped container, but we may be contained
            // by an OOF which is inside one. E.g.:
            // <clipped><relpos><abspos><abspos>
            // This happens when we're at the inner abspos in this example.
            clipped_container_offset =
                containing_block->ClippedContainerBlockOffset();
          }
          return clipped_container_offset;
        };

    const std::optional<LayoutUnit> clipped_container_block_offset =
        updated_clipped_container_block_offset(descendant.containing_block);

    const LogicalOffset inline_relative_offset = converter.ToLogical(
        descendant.InlineContainerInfo().RelativeOffset(), PhysicalSize());
    const OofInlineContainer<LogicalOffset> new_inline_container(
        descendant.InlineContainer(), inline_relative_offset);

    // The static position should remain relative to its containing block
    // fragment.
    const WritingModeConverter containing_block_converter(
        GetWritingDirection(), containing_block_fragment->Size());
    LogicalStaticPosition static_position =
        descendant.StaticPosition().ConvertToLogical(
            containing_block_converter);

    // The relative offset should be applied after fragmentation. Subtract out
    // the accumulated relative offset from the inline container to the
    // containing block so that it can be re-applied at the correct time.
    if (new_inline_container.Container() && box_fragment &&
        containing_block_fragment == box_fragment) {
      static_position.offset -= inline_relative_offset;
    }

    OofInlineContainer<LogicalOffset> new_fixedpos_inline_container(
        descendant.fixedpos_inline_container.Container(),
        converter.ToLogical(
            descendant.fixedpos_inline_container.RelativeOffset(),
            PhysicalSize()));
    const PhysicalFragment* fixedpos_containing_block_fragment =
        descendant.fixedpos_containing_block.Fragment();

    AdjustFixedposContainerInfo(
        box_fragment, relative_offset, &new_fixedpos_inline_container,
        &fixedpos_containing_block_fragment, &new_inline_container);

    LogicalOffset fixedpos_containing_block_offset;
    LogicalOffset fixedpos_containing_block_rel_offset;
    std::optional<LayoutUnit> fixedpos_clipped_container_block_offset;
    if (fixedpos_containing_block_fragment) {
      fixedpos_containing_block_offset =
          converter.ToLogical(descendant.fixedpos_containing_block.Offset(),
                              fixedpos_containing_block_fragment->Size());
      fixedpos_containing_block_rel_offset = RelativeInsetToLogical(
          descendant.fixedpos_containing_block.RelativeOffset(),
          GetWritingDirection());
      fixedpos_containing_block_rel_offset += relative_offset;
      if (!fragment.IsFragmentainerBox()) {
        fixedpos_containing_block_offset += offset;
      }
      fixedpos_containing_block_offset.block_offset +=
          containing_block_adjustment;

      fixedpos_clipped_container_block_offset =
          updated_clipped_container_block_offset(
              descendant.fixedpos_containing_block);

      if (is_column_spanner) {
        fixedpos_container_inside_column_spanner = true;
      }
    }

    if (!fixedpos_containing_block_fragment && fixedpos_containing_block) {
      fixedpos_containing_block_fragment =
          fixedpos_containing_block->Fragment();
      fixedpos_containing_block_offset = fixedpos_containing_block->Offset();
      fixedpos_containing_block_rel_offset =
          fixedpos_containing_block->RelativeOffset();
    }
    const LogicalOofNodeForFragmentation oof_node(
        descendant.Node(), static_position,
        descendant.RequiresContentBeforeBreaking(), new_inline_container,
        OofContainingBlock<LogicalOffset>(
            containing_block_offset, containing_block_rel_offset,
            containing_block_fragment, clipped_container_block_offset,
            container_inside_column_spanner),
        OofContainingBlock<LogicalOffset>(
            fixedpos_containing_block_offset,
            fixedpos_containing_block_rel_offset,
            fixedpos_containing_block_fragment,
            fixedpos_clipped_container_block_offset,
            fixedpos_container_inside_column_spanner),
        new_fixedpos_inline_container);

    if (out_list) {
      out_list->push_back(oof_node);
    } else {
      AddOutOfFlowFragmentainerDescendant(oof_node);
    }
  }
}

void FragmentBuilder::AdjustFixedposContainerInfo(
    const PhysicalFragment* box_fragment,
    LogicalOffset relative_offset,
    OofInlineContainer<LogicalOffset>* fixedpos_inline_container,
    const PhysicalFragment** fixedpos_containing_block_fragment,
    const OofInlineContainer<LogicalOffset>* current_inline_container) const {
  DCHECK(fixedpos_inline_container);
  DCHECK(fixedpos_containing_block_fragment);
  const LayoutObject* const layout_object =
      box_fragment ? box_fragment->GetLayoutObject() : nullptr;
  if (*fixedpos_containing_block_fragment || !layout_object) {
    return;
  }

  if (current_inline_container && current_inline_container->Container() &&
      current_inline_container->Container()->CanContainFixedPositionObjects()) {
    *fixedpos_inline_container = *current_inline_container;
    *fixedpos_containing_block_fragment = box_fragment;
  } else if (layout_object->CanContainFixedPositionObjects()) {
    if (const auto* const layout_inline =
            DynamicTo<LayoutInline>(layout_object)) {
      if (!fixedpos_inline_container->Container()) {
        *fixedpos_inline_container =
            OofInlineContainer<LogicalOffset>(layout_inline, relative_offset);
      }
    } else {
      *fixedpos_containing_block_fragment = box_fragment;
    }
  } else if (fixedpos_inline_container->Container() &&
             layout_object ==
                 fixedpos_inline_container->Container()->ContainingBlock()) {
    // Candidates whose containing block is inline are always positioned inside
    // closest parent block flow.
    *fixedpos_containing_block_fragment = box_fragment;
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
