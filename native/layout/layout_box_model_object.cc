// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2005 Allan Sandfeld Jensen (kde@carewolf.com)
//           (C) 2005, 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2003, 2006, 2007, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc.
//               All rights reserved.
// Copyright (C) 2013 Adobe Systems Incorporated. All rights reserved.
// Copyright (C) 2000 Lars Knoll (knoll@kde.org)
//           (C) 2000 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2006 Graham Dennis (graham.dennis@gmail.com)
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.

#include "mitto/layout/layout_box_model_object.h"

#include <memory>

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object_child_list.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/sticky_position.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/style_anchor_types.h"

namespace mitto {

namespace {

// Takes away the anonymous block that a split left as the only child.
void CollapseLoneAnonymousBlockChild(LayoutBox* parent, LayoutObject* child) {
  auto* const parent_block_flow = DynamicTo<LayoutBlockFlow>(parent);
  if (parent_block_flow && child->IsAnonymousBlockFlow()) {
    parent_block_flow->CollapseAnonymousBlockChild(To<LayoutBlockFlow>(child));
  }
}

// Anchor positioned elements must be absolutely positioned.
bool NeedsAnchorPositionScrollData(const Element& element,
                                   const ComputedStyle& style) {
  if (!style.HasOutOfFlowPosition()) {
    return false;
  }
  switch (style.GetDefaultAnchorData().GetType()) {
    case DefaultAnchorData::Type::kNone:
      return false;
    case DefaultAnchorData::Type::kAuto:
      return element.ImplicitAnchorElement();
    case DefaultAnchorData::Type::kName:
      return true;
  }
}

}  // namespace

LayoutBoxModelObject::LayoutBoxModelObject(Node* node) : LayoutObject(node) {
  AddType(kBoxModelObject);
}

LayoutBoxModelObject::~LayoutBoxModelObject() = default;

void LayoutBoxModelObject::UpdateStickyPosition() {
  sticky_position_ = Style().HasStickyConstrainedPosition()
                         ? std::make_unique<StickyPosition>(*this)
                         : nullptr;
}

void LayoutBoxModelObject::StyleDidChange(const ComputedStyle* old_style,
                                          const ComputedStyle& new_style) {
  const bool could_contain_fixed = CanContainFixedPositionObjects();
  const bool could_contain_absolute = CanContainAbsolutePositionObjects();
  LayoutObject::StyleDidChange(old_style, new_style);
  if (Element* const element = GetElement()) {
    if (NeedsAnchorPositionScrollData(*element, new_style)) {
      element->EnsureAnchorPositionScrollData();
    } else {
      element->RemoveAnchorPositionScrollData();
    }
  }
  UpdateFromStyle();
  if (old_style && Parent()) {
    UpdatePositionedObjects(could_contain_fixed, could_contain_absolute);
  }

  // The place that a positioned box would have had in the flow depends on
  // whether it would have been inline there, and on how it aligns itself, as
  // LayoutBox::UpdateGridPositionAfterStyleChange() has it for any parent.
  if (old_style && IsOutOfFlowPositioned() && Parent() &&
      ((new_style.GetPosition() == old_style->GetPosition() &&
        new_style.IsOriginalDisplayInlineType() !=
            old_style->IsOriginalDisplayInlineType()) ||
       new_style.AlignSelf() != old_style->AlignSelf() ||
       new_style.JustifySelf() != old_style->JustifySelf())) {
    Parent()->SetNeedsLayout();
  }

  if (new_style.GetTextEmphasisMark() != TextEmphasisMark::kNone) {
    // The view itself has no other view before the tree has it.
    if (LayoutView* const view = GetDocument().GetLayoutView()) {
      view->SetContainsAnnotations();
    }
  }
}

void LayoutBoxModelObject::UpdatePositionedObjects(
    bool could_contain_fixed,
    bool could_contain_absolute) {
  const bool can_contain_fixed = CanContainFixedPositionObjects();
  const bool can_contain_absolute = CanContainAbsolutePositionObjects();
  LayoutBox* const container = InclusiveContainingBlock();
  if ((could_contain_fixed && !can_contain_fixed) ||
      (could_contain_absolute && !can_contain_absolute)) {
    container->RemovePositionedObjects(/*stay_within=*/nullptr);
  }
  if (!could_contain_absolute && can_contain_absolute) {
    if (LayoutBox* const containing_block =
            container->ContainingBlockForAbsolutePosition()) {
      containing_block->RemovePositionedObjects(this);
    }
  }
  if (!could_contain_fixed && can_contain_fixed) {
    if (LayoutBox* const containing_block =
            container->ContainingBlockForFixedPosition()) {
      containing_block->RemovePositionedObjects(this);
    }
  }
}

void LayoutBoxModelObject::UpdateFromStyle() {
  const ComputedStyle& style = Style();
  SetInline(ShouldBeHandledAsInline(style));
  SetPositionState(ToPositionedState(style.GetPosition()));
  SetIsHorizontalWritingMode(style.IsHorizontalWritingMode());

  const bool is_fixed_container = ComputeIsFixedContainer(style);
  SetCanContainFixedPositionObjects(is_fixed_container);
  SetCanContainAbsolutePositionObjects(
      ComputeIsAbsoluteContainer(style, is_fixed_container));
}

bool LayoutBoxModelObject::ShouldBeHandledAsInline(
    const ComputedStyle& style) const {
  if (style.IsInBlockifyingDisplay()) {
    return false;
  }
  if (style.IsDisplayInlineType()) {
    return true;
  }
  // A part of a table stays block-level: the anonymous table around it is the
  // inline one. An element of such a display that has a box of its own kind,
  // such as a replaced element, has none.
  return style.IsInInlinifyingDisplay() && !IsTablePart();
}

void LayoutBoxModelObject::MoveChildTo(
    LayoutBoxModelObject* to_box_model_object,
    LayoutObject* child,
    LayoutObject* before_child,
    bool full_remove_insert) {
  DCHECK_EQ(this, child->Parent());
  DCHECK(!before_child || to_box_model_object == before_child->Parent());
  LayoutObjectChildList* const children = VirtualChildren();
  if (full_remove_insert && (to_box_model_object->IsLayoutBlock() ||
                             to_box_model_object->IsLayoutInline())) {
    to_box_model_object->AddChild(children->RemoveChildNode(this, child),
                                  before_child);
    return;
  }
  to_box_model_object->VirtualChildren()->InsertChildNode(
      to_box_model_object,
      children->RemoveChildNode(this, child, full_remove_insert), before_child,
      full_remove_insert);
}

void LayoutBoxModelObject::MoveAllChildrenTo(
    LayoutBoxModelObject* to_box_model_object,
    LayoutObject* before_child,
    bool full_remove_insert) {
  MoveChildrenTo(to_box_model_object, SlowFirstChild(), nullptr, before_child,
                 full_remove_insert);
}

void LayoutBoxModelObject::MoveChildrenTo(
    LayoutBoxModelObject* to_box_model_object,
    LayoutObject* start_child,
    LayoutObject* end_child,
    LayoutObject* before_child,
    bool full_remove_insert) {
  for (LayoutObject* child = start_child; child && child != end_child;) {
    // Taken first, as the child has another one once it moved.
    LayoutObject* const next_sibling = child->NextSibling();
    MoveChildTo(to_box_model_object, child, before_child, full_remove_insert);
    child = next_sibling;
  }
}

LayoutObject* LayoutBoxModelObject::SplitAnonymousBoxesAroundChild(
    LayoutObject* before_child) {
  bool did_split = false;
  while (before_child->Parent() != this) {
    auto* const box_to_split = To<LayoutBox>(before_child->Parent());
    if (box_to_split->SlowFirstChild() == before_child ||
        !box_to_split->IsAnonymous()) {
      before_child = box_to_split;
      continue;
    }

    // Split the box in two, and move what follows into the new one.
    LayoutBox* const post_box = CreateAnonymousBoxToSplit(box_to_split);
    post_box->SetChildrenInline(box_to_split->ChildrenInline());
    auto* const parent_box = To<LayoutBoxModelObject>(box_to_split->Parent());
    parent_box->SetNeedsLayoutAndIntrinsicWidthsRecalc();
    parent_box->VirtualChildren()->InsertChildNode(parent_box, post_box,
                                                   box_to_split->NextSibling());
    box_to_split->MoveChildrenTo(post_box, before_child, nullptr, nullptr,
                                 /*full_remove_insert=*/true);

    LayoutObject* child = post_box->SlowFirstChild();
    CHECK(child);
    if (!child->NextSibling()) {
      CollapseLoneAnonymousBlockChild(post_box, child);
    }
    child = box_to_split->SlowFirstChild();
    CHECK(child);
    if (!child->NextSibling()) {
      CollapseLoneAnonymousBlockChild(box_to_split, child);
    }

    box_to_split->SetNeedsLayoutAndIntrinsicWidthsRecalc();
    post_box->SetNeedsLayoutAndIntrinsicWidthsRecalc();
    did_split = true;
    before_child = post_box;
  }
  if (did_split) {
    SetNeedsLayoutAndIntrinsicWidthsRecalc();
  }
  return before_child;
}

LayoutBox* LayoutBoxModelObject::CreateAnonymousBoxToSplit(
    const LayoutBox* box_to_split) const {
  return box_to_split->CreateAnonymousBoxWithSameTypeAs(this);
}

bool LayoutBoxModelObject::CanMergeWith(
    const LayoutBoxModelObject& other) const {
  return false;
}

void LayoutBoxModelObject::AttemptToMerge(LayoutBoxModelObject* prev,
                                          LayoutBoxModelObject* next) {
  if (!prev || !prev->IsAnonymous() || !next || !next->IsAnonymous()) {
    return;
  }
  DCHECK_EQ(prev->NextSibling(), next);
  DCHECK_EQ(prev->CanMergeWith(*next), next->CanMergeWith(*prev));
  if (!prev->CanMergeWith(*next)) {
    return;
  }

  auto* const last_child =
      DynamicTo<LayoutBoxModelObject>(prev->SlowLastChild());
  auto* const first_child =
      DynamicTo<LayoutBoxModelObject>(next->SlowFirstChild());
  next->MoveAllChildrenTo(prev, nullptr, /*full_remove_insert=*/true);
  next->Destroy();

  // The moved children may bring two anonymous boxes together in turn.
  AttemptToMerge(last_child, first_child);
}

}  // namespace mitto
