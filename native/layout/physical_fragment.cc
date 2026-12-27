// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/physical_fragment.h"

#include "base/check.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/element.h"
#include "mitto/dom/shadow_element_utils.h"
#include "mitto/layout/anchor_map.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/fragment_builder.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/geometry/writing_mode_converter.h"
#include "mitto/layout/oof_node_for_fragmentation.h"
#include "mitto/layout/physical_box_fragment.h"

namespace mitto {

namespace {

OofContainingBlock<PhysicalOffset> PhysicalContainingBlock(
    const WritingModeConverter& converter,
    const OofContainingBlock<LogicalOffset>& containing_block) {
  const PhysicalFragment* const fragment = containing_block.Fragment();
  return OofContainingBlock<PhysicalOffset>(
      converter.ToPhysical(containing_block.Offset(),
                           fragment ? fragment->Size() : converter.OuterSize()),
      RelativeInsetToPhysical(containing_block.RelativeOffset(),
                              converter.GetWritingDirection()),
      fragment, containing_block.ClippedContainerBlockOffset(),
      containing_block.IsInsideColumnSpanner());
}

OofInlineContainer<PhysicalOffset> PhysicalInlineContainer(
    const WritingModeConverter& converter,
    const OofInlineContainer<LogicalOffset>& inline_container) {
  return OofInlineContainer<PhysicalOffset>(
      inline_container.Container(),
      converter.ToPhysical(inline_container.RelativeOffset(), PhysicalSize()));
}

// `offset_converter` is for the offsets of containing blocks, for which Blink
// takes the direction of the style. That of `converter` is the builder's, which
// has always ltr for an inline box.
const FragmentedOofData* FragmentedOofDataFromBuilder(
    const HeapValueVector<LogicalOofNodeForFragmentation>& descendants,
    const HeapValueVector<MulticolWithPendingOofs<LogicalOffset>>& multicols,
    const WritingModeConverter& converter,
    const WritingModeConverter& offset_converter) {
  if (descendants.empty() && multicols.empty()) {
    return nullptr;
  }
  auto* const data = bindings::MakeGarbageCollected<FragmentedOofData>();
  data->oof_positioned_fragmentainer_descendants.reserve(descendants.size());
  for (const LogicalOofNodeForFragmentation& descendant : descendants) {
    // The static position should remain relative to the containing block.
    const PhysicalFragment* const containing_block =
        descendant.containing_block.Fragment();
    const WritingModeConverter containing_block_converter(
        converter.GetWritingDirection(),
        containing_block ? containing_block->Size() : converter.OuterSize());
    data->oof_positioned_fragmentainer_descendants.emplace_back(
        descendant.Node(),
        descendant.StaticPosition().ConvertToPhysical(
            containing_block_converter),
        descendant.RequiresContentBeforeBreaking(),
        PhysicalInlineContainer(converter, descendant.InlineContainerInfo()),
        PhysicalContainingBlock(offset_converter, descendant.containing_block),
        PhysicalContainingBlock(offset_converter,
                                descendant.fixedpos_containing_block),
        PhysicalInlineContainer(converter,
                                descendant.fixedpos_inline_container));
  }
  data->multicols_with_pending_oofs.reserve(multicols.size());
  for (const MulticolWithPendingOofs<LogicalOffset>& multicol : multicols) {
    data->multicols_with_pending_oofs.push_back(
        {multicol.multicol,
         offset_converter.ToPhysical(multicol.multicol_offset, PhysicalSize()),
         PhysicalContainingBlock(offset_converter,
                                 multicol.fixedpos_containing_block),
         PhysicalInlineContainer(converter,
                                 multicol.fixedpos_inline_container)});
  }
  return data;
}

}  // namespace

PhysicalFragment::PhysicalFragment(FragmentBuilder* builder,
                                   FragmentType type,
                                   unsigned sub_type)
    : layout_object_(builder->layout_object_),
      size_(ToPhysicalSize(builder->size_, builder->GetWritingMode())),
      type_(type),
      sub_type_(sub_type),
      style_variant_(builder->style_variant_),
      has_adjoining_object_descendants_(
          builder->has_adjoining_object_descendants_),
      depends_on_percentage_block_size_(DependsOnPercentageBlockSize(*builder)),
      is_block_in_inline_(builder->is_block_in_inline_),
      is_opaque_(builder->is_opaque_),
      is_hidden_due_to_layout_(builder->is_hidden_due_to_layout_),
      may_have_descendant_above_block_start_(
          builder->may_have_descendant_above_block_start_),
      has_out_of_flow_fragment_child_(builder->HasOutOfFlowFragmentChild()),
      has_out_of_flow_in_fragmentainer_subtree_(
          builder->HasOutOfFlowInFragmentainerSubtree()),
      has_running_anchor_transform_animation_(
          builder->has_running_anchor_transform_animation_),
      break_token_(builder->break_token_),
      anchor_map_(builder->anchor_map_) {
  CHECK(layout_object_);
  const WritingModeConverter converter(builder->GetWritingDirection(), size_);
  oof_positioned_descendants_.reserve(
      builder->oof_positioned_descendants_.size());
  for (const LogicalOofPositionedNode& descendant :
       builder->oof_positioned_descendants_) {
    oof_positioned_descendants_.push_back(
        LogicalOofPositionedNodeToPhysical(descendant, converter));
  }
  fragmented_oof_data_ = FragmentedOofDataFromBuilder(
      builder->oof_positioned_fragmentainer_descendants_,
      builder->multicols_with_pending_oofs_, converter,
      WritingModeConverter(builder->Style().GetWritingDirection(), size_));
}

PhysicalFragment::PhysicalFragment(const PhysicalFragment& other) = default;

bool PhysicalFragment::HasNestedMulticolsWithOOFs() const {
  const FragmentedOofData* const oof_data = GetFragmentedOofData();
  return oof_data && !oof_data->multicols_with_pending_oofs.empty();
}

bool PhysicalFragment::IsHiddenDueToLayout() const {
  return is_hidden_due_to_layout_ || layout_object_->IsTruncated();
}

bool PhysicalFragment::IsBlockFlow() const {
  return !IsLineBox() && layout_object_->IsLayoutBlockFlow();
}

bool PhysicalFragment::IsTextControlContainer() const {
  return IsCSSBox() && mitto::IsTextControlContainer(layout_object_->GetNode());
}

bool PhysicalFragment::IsTextControlPlaceholder() const {
  return IsCSSBox() &&
         mitto::IsTextControlPlaceholder(layout_object_->GetNode());
}

bool PhysicalFragment::IsMonolithic() const {
  // Line boxes are monolithic, except for line boxes that are just there to
  // contain a block inside an inline, in which case the anonymous block child
  // wrapper inside the line is breakable.
  if (IsLineBox()) {
    return !IsBlockInInline();
  }
  return To<PhysicalBoxFragment>(this)->IsMonolithic();
}

void PhysicalFragment::CheckType() const {
  switch (Type()) {
    case kFragmentBox:
      if (IsInlineBox()) {
        DCHECK(layout_object_->IsLayoutInline());
      } else {
        DCHECK(layout_object_->IsBox());
      }
      if (IsFragmentainerBox()) {
        // Fragmentainers are associated with the same layout object as their
        // multicol container. The fragments themselves are regular in-flow
        // block container fragments for most purposes.
        DCHECK(layout_object_->IsLayoutBlockFlow());
        DCHECK(IsBox());
        DCHECK(!IsFloating());
        DCHECK(!IsOutOfFlowPositioned());
        DCHECK(!IsAtomicInline());
        DCHECK(!IsFormattingContextRoot());
        break;
      }
      DCHECK_EQ(IsFloating(), layout_object_->IsFloating());
      DCHECK_EQ(IsOutOfFlowPositioned(),
                layout_object_->IsOutOfFlowPositioned());
      DCHECK_EQ(IsAtomicInline(), layout_object_->IsAtomicInline());
      break;
    case kFragmentLineBox:
      DCHECK(layout_object_->IsLayoutBlockFlow());
      DCHECK(!IsFloating());
      DCHECK(!IsOutOfFlowPositioned());
      DCHECK(!IsInlineBox());
      DCHECK(!IsAtomicInline());
      break;
  }
}

void PhysicalFragment::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(layout_object_);
  visitor->Trace(break_token_);
  visitor->Trace(anchor_map_);
  visitor->Trace(oof_positioned_descendants_);
  visitor->Trace(fragmented_oof_data_);
}

bool PhysicalFragment::IsImplicitAnchor() const {
  const Node* const node = GetNode();
  return node && node->IsElementNode() &&
         static_cast<const Element*>(node)->MayBeImplicitAnchor();
}

// static
bool PhysicalFragment::DependsOnPercentageBlockSize(
    const FragmentBuilder& builder) {
  if (!builder.node_ || builder.node_.IsInline()) {
    return builder.has_descendant_that_depends_on_percentage_block_size_;
  }

  // NOTE: If an element is OOF positioned, and has top/bottom constraints
  // which are percentage based, this function will return false.
  //
  // This is fine as the top/bottom constraints are computed *before* layout,
  // and the result is set as a fixed-block-size constraint. (And the caching
  // logic will never check the result of this function).
  //
  // The result of this function still may be used for an OOF positioned
  // element if it has a percentage block-size however, but this will return
  // the correct result from below.

  // In quirks mode, we may need to know about an (arbitrary) descendant which
  // depends on a %-block-size, to relayout if this size changes.
  const BlockNode node = To<BlockNode>(builder.node_);
  if (builder.has_descendant_that_depends_on_percentage_block_size_ &&
      node.UseParentPercentageResolutionBlockSizeForChildren()) {
    return true;
  }

  const ComputedStyle& style = builder.Style();
  if (style.LogicalHeight().MayHavePercentDependence() ||
      style.LogicalMinHeight().MayHavePercentDependence() ||
      style.LogicalMaxHeight().MayHavePercentDependence()) {
    return true;
  }

  return false;
}

}  // namespace mitto
