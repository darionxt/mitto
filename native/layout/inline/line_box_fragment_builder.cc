// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/inline/line_box_fragment_builder.h"

#include "base/types/pass_key.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/inline/logical_line_container.h"
#include "mitto/layout/inline/logical_line_item.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/physical_fragment.h"
#include "mitto/layout/relative_utils.h"
#include "mitto/style/computed_style.h"

namespace mitto {

LineBoxFragmentBuilder::LineBoxFragmentBuilder(
    InlineNode node,
    const ComputedStyle* style,
    const ConstraintSpace& space,
    WritingDirectionMode writing_direction,
    const InlineBreakToken* break_token)
    : FragmentBuilder(node,
                      style,
                      space,
                      // Always use LTR because line items are in visual order.
                      {writing_direction.GetWritingMode(), TextDirection::kLtr},
                      break_token) {}

LineBoxFragmentBuilder::~LineBoxFragmentBuilder() = default;

void LineBoxFragmentBuilder::Reset() {
  children_.clear();
  child_break_tokens_.clear();
  last_inline_break_token_ = nullptr;
  oof_positioned_candidates_.clear();

  bfc_block_offset_.reset();
  line_box_bfc_block_offset_.reset();
  is_pushed_by_floats_ = false;
  subtree_modified_margin_strut_ = false;
  annotation_overflow_ = LayoutUnit();

  size_.inline_size = LayoutUnit();
  metrics_ = FontHeight::Empty();
  line_box_type_ = PhysicalLineBoxFragment::kNormalLineBox;

  has_descendant_that_depends_on_percentage_block_size_ = false;
}

void LineBoxFragmentBuilder::PropagateChildrenData(
    LogicalLineContainer& container) {
  PropagateChildrenDataFromLineItems(container.BaseLine());
  // Propagate annotation box fragments which are not in base box fragment
  // items. Annotation box fragments inside base box fragments were propagated
  // through the base box fragments. See BoxData::CreateBoxFragment().
  for (const LogicalLineContainer::AnnotationLine& annotation :
       container.AnnotationLineList()) {
    if (!annotation->WasPropagated()) {
      PropagateChildrenDataFromLineItems(*annotation.line_items);
      annotation->SetPropagated();
    }
  }
  DCHECK(oof_positioned_descendants_.empty());
  MoveOutOfFlowDescendantCandidatesToDescendants();
}

void LineBoxFragmentBuilder::PropagateChildrenDataFromLineItems(
    LogicalLineItems& children) {
  for (uint32_t index = 0; index < children.size(); ++index) {
    LogicalLineItem& child = children[index];
    if (child.layout_result) {
      // An accumulated relative offset is applied to an OOF once it reaches
      // its inline container.
      const ComputedStyle& child_style = child.GetPhysicalFragment()->Style();
      PropagateFromLayoutResultAndFragment(
          *child.layout_result,
          child.Offset() -
              ComputeRelativeOffsetForInline(GetConstraintSpace(), child_style),
          ComputeRelativeOffsetForOOFInInline(GetConstraintSpace(),
                                              child_style));

      // Skip over any children, the information should have already been
      // propagated into this layout result.
      if (child.children_count) {
        index += child.children_count - 1;
      }

      continue;
    }
    if (child.out_of_flow_positioned_box) {
      AddOutOfFlowInlineChildCandidate(
          BlockNode(To<LayoutBox>(child.out_of_flow_positioned_box.Get())),
          child.Offset(), child.container_writing_direction, LineHeight());
      child.out_of_flow_positioned_box = nullptr;
    }
  }
}

const LayoutResult* LineBoxFragmentBuilder::ToLineBoxFragment() {
  Finalize();
  writing_direction_.SetWritingMode(ToLineWritingMode(GetWritingMode()));
  return bindings::MakeGarbageCollected<LayoutResult>(
      base::PassKey<LineBoxFragmentBuilder>(),
      PhysicalLineBoxFragment::Create(this), this);
}

}  // namespace mitto
