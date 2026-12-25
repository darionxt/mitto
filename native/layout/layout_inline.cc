// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc.
//               All rights reserved.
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

#include "mitto/layout/layout_inline.h"

#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/layout/inline/inline_cursor.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_view.h"

namespace mitto {

namespace {

// Whether something of the style takes a fragment: what it paints, what it adds
// to the box's size, or the name of an anchor.
bool NeedsBoxFragment(const ComputedStyle& style) {
  if (style.HasBoxDecorationBackground() || style.MayHavePadding() ||
      style.MayHaveMargin() || style.TextBoxTrim() != ETextBoxTrim::kNone ||
      (style.HasOutline() && style.Visibility() == EVisibility::kVisible) ||
      style.AnchorName()) {
    return true;
  }
  switch (style.StyleType()) {
    case kPseudoIdBefore:
    case kPseudoIdCheckMark:
    case kPseudoIdExpandIcon:
    case kPseudoIdPickerIcon:
    case kPseudoIdInterestButton:
    case kPseudoIdAfter:
    case kPseudoIdFirstLetter:
      return true;
    default:
      return false;
  }
}

}  // namespace

LayoutInline::LayoutInline(Node* node) : LayoutBoxModelObject(node) {
  AddType(kInline);
  SetChildrenInline(true);
}

// static
LayoutInline* LayoutInline::CreateAnonymous(
    Document& document,
    scoped_refptr<const ComputedStyle> style) {
  auto* const box = bindings::MakeGarbageCollected<LayoutInline>(nullptr);
  box->SetDocumentForAnonymous(document);
  box->SetStyle(std::move(style));
  return box;
}

void LayoutInline::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(children_);
  LayoutBoxModelObject::Trace(visitor);
}

void LayoutInline::StyleDidChange(const ComputedStyle* old_style,
                                  const ComputedStyle& new_style) {
  LayoutBoxModelObject::StyleDidChange(old_style, new_style);
  if (old_style) {
    SetNeedsCollectInlines();
  }
  if (IsInlineRubyText()) {
    if (LayoutView* const view = GetDocument().GetLayoutView()) {
      view->SetContainsAnnotations();
    }
  }
  PropagateStyleToAnonymousChildren();
}

void LayoutInline::AddChild(LayoutObject* new_child,
                            LayoutObject* before_child) {
  // A part of a table goes before the anonymous table around it.
  while (before_child && before_child->IsTablePart()) {
    before_child = before_child->Parent();
  }

  if (!new_child->IsInline() && !new_child->IsFloatingOrOutOfFlowPositioned() &&
      // LayoutObject::AddChild() wraps a part of a table in an anonymous one.
      !new_child->IsTablePart()) {
    AddChildAsBlockInInline(new_child, before_child);
    return;
  }

  if (before_child && before_child->Parent() != this) {
    DCHECK(before_child->Parent()->IsBlockInInline());
    DCHECK_EQ(before_child->Parent()->Parent(), this);
    before_child = SplitAnonymousBoxesAroundChild(before_child);
  }
  LayoutBoxModelObject::AddChild(new_child, before_child);
  new_child->SetNeedsLayoutAndIntrinsicWidthsRecalc();
}

void LayoutInline::AddChildAsBlockInInline(LayoutObject* new_child,
                                           LayoutObject* before_child) {
  DCHECK(!new_child->IsInline());
  LayoutObject* sibling = nullptr;
  if (!before_child) {
    sibling = LastChild();
  } else if (before_child->IsInline() ||
             before_child->IsFloatingOrOutOfFlowPositioned()) {
    sibling = before_child->PreviousSibling();
  } else {
    // `before_child` is block-level, so that it is in an anonymous block.
    LayoutObject* const anonymous_box = before_child->Parent();
    CHECK(anonymous_box->IsBlockInInline());
    anonymous_box->AddChild(new_child, before_child);
    return;
  }

  if (sibling && sibling->IsBlockInInline()) {
    sibling->AddChild(new_child);
    return;
  }
  LayoutBlockFlow* const anonymous_box =
      CreateAnonymousContainerForBlockChildren();
  LayoutBoxModelObject::AddChild(anonymous_box, before_child);
  anonymous_box->AddChild(new_child);
}

LayoutBlockFlow* LayoutInline::CreateAnonymousContainerForBlockChildren()
    const {
  // The block is as wide as the containing block, so that it has the latter's
  // direction.
  ComputedStyleBuilder builder(
      *CreateAnonymousStyle(Style(), EDisplay::kBlock));
  builder.SetDirection(ContainingBlock()->Style().Direction());
  return LayoutBlockFlow::CreateAnonymous(GetDocument(), builder.BuildStyle());
}

LayoutBox* LayoutInline::CreateAnonymousBoxToSplit(
    const LayoutBox* box_to_split) const {
  DCHECK(box_to_split->IsBlockInInline());
  return CreateAnonymousContainerForBlockChildren();
}

void LayoutInline::UpdateShouldCreateBoxFragment() {
  // Once it has a fragment in its lines, it keeps one until it goes into
  // others.
  if (!IsInInlineFormattingContext()) {
    SetIsInInlineFormattingContext(true);
    should_create_box_fragment_ = false;
  }
  if (!should_create_box_fragment_) {
    should_create_box_fragment_ = ComputeInitialShouldCreateBoxFragment();
  }
}

void LayoutInline::MarkMayContainAnchor() {
  LayoutBoxModelObject::MarkMayContainAnchor();
  // An anchor needs a fragment that hands up its place. The lines ask for the
  // flag at each layout, also when they keep the items that they have.
  UpdateShouldCreateBoxFragment();
}

bool LayoutInline::ComputeInitialShouldCreateBoxFragment() const {
  if (const Node* const node = GetNode();
      node && node->IsElementNode() &&
      static_cast<const Element*>(node)->MayBeImplicitAnchor()) {
    return true;
  }
  // The first three have a layer of their own.
  return IsRelPositioned() || IsStickyPositioned() ||
         Style().HasStackingGroupingProperty(/*has_box_reflection=*/false) ||
         CanContainAbsolutePositionObjects() || NeedsBoxFragment(Style()) ||
         NeedsBoxFragment(FirstLineStyleRef());
}

const char* LayoutInline::GetName() const {
  return "LayoutInline";
}

LayoutObjectChildList* LayoutInline::VirtualChildren() {
  return &children_;
}

const LayoutObjectChildList* LayoutInline::VirtualChildren() const {
  return &children_;
}

bool LayoutInline::AnonymousHasStylePropagationOverride() const {
  return true;
}

bool LayoutInline::ShouldBeHandledAsInline(const ComputedStyle& style) const {
  return true;
}

bool LayoutInline::HasInlineFragments() const {
  return first_fragment_item_index_ != 0u;
}

uint32_t LayoutInline::FirstInlineFragmentItemIndex() const {
  return first_fragment_item_index_;
}

void LayoutInline::ClearFirstInlineFragmentItemIndex() {
  CHECK(IsInInlineFormattingContext());
  first_fragment_item_index_ = 0u;
}

void LayoutInline::SetFirstInlineFragmentItemIndex(uint32_t index) {
  CHECK(IsInInlineFormattingContext());
  DCHECK_NE(index, 0u);
  first_fragment_item_index_ = index;
}

PhysicalRect LayoutInline::PhysicalLinesBoundingBox() const {
  if (IsInInlineFormattingContext()) {
    InlineCursor cursor;
    cursor.MoveToIncludingCulledInline(*this);
    PhysicalRect bounding_box;
    // TODO(layout-dev): Current().RectInContainerFragment() is unsuitable when
    // there are multiple container fragments (block fragmentation). Use
    // CurrentRectInFirstContainerFragment() instead.
    for (; cursor; cursor.MoveToNextForSameLayoutObject()) {
      bounding_box.UniteIfNonZero(cursor.Current().RectInContainerFragment());
    }
    return bounding_box;
  }
  return PhysicalRect();
}

}  // namespace mitto
