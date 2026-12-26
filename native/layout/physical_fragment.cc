// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/physical_fragment.h"

#include "base/check.h"
#include "mitto/dom/element.h"
#include "mitto/layout/anchor_map.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/fragment_builder.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/physical_box_fragment.h"

namespace mitto {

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
}

bool PhysicalFragment::IsHiddenDueToLayout() const {
  return is_hidden_due_to_layout_ || layout_object_->IsTruncated();
}

bool PhysicalFragment::IsBlockFlow() const {
  return !IsLineBox() && layout_object_->IsLayoutBlockFlow();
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
