// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2007 David Smith (catfish.man@gmail.com)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc.
//               All rights reserved.
// Copyright (C) Research In Motion Limited 2010. All rights reserved.
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc.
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

#include "mitto/layout/layout_block.h"

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/layout/flex/layout_flexible_box.h"
#include "mitto/layout/grid/layout_grid.h"
#include "mitto/layout/layout_block_flow.h"

namespace mitto {

LayoutBlock::LayoutBlock(Node* node) : LayoutBox(node) {
  AddType(kBlock);
}

void LayoutBlock::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(children_);
  LayoutBox::Trace(visitor);
}

void LayoutBlock::AddChild(LayoutObject* new_child,
                           LayoutObject* before_child) {
  if (before_child && before_child->Parent() != this) {
    AddChildBeforeDescendant(new_child, before_child);
    return;
  }

  // Only LayoutBlockFlow has inline children.
  DCHECK(!ChildrenInline());

  if (!new_child->IsInline() && !new_child->IsTablePart()) {
    LayoutBox::AddChild(new_child, before_child);
    return;
  }

  LayoutObject* const after_child =
      before_child ? before_child->PreviousSibling() : LastChild();
  if (after_child && after_child->IsAnonymousBlockFlow()) {
    after_child->AddChild(new_child);
    return;
  }
  LayoutBlock* const new_box = CreateAnonymousBlock();
  LayoutBox::AddChild(new_box, before_child);
  new_box->AddChild(new_child);
}

bool LayoutBlock::HasLineIfEmpty() const {
  if (const Element* const element = GetElement();
      element && IsRootEditableElement(*element)) {
    return true;
  }
  return FirstLineStyleRef().HasLineIfEmpty();
}

bool LayoutBlock::RespectsCSSOverflow() const {
  // If overflow has been propagated to the viewport, it has no effect here.
  return (!IsDocumentElement() && !IsBody()) ||
         GetElement() != GetDocument().ViewportDefiningElement();
}

void LayoutBlock::AddChildBeforeDescendant(LayoutObject* new_child,
                                           LayoutObject* before_descendant) {
  DCHECK(!IsLayoutBlockFlow());
  DCHECK_NE(before_descendant->Parent(), this);

  if (!new_child->IsInline() && !new_child->IsTablePart()) {
    AddChild(new_child, SplitAnonymousBoxesAroundChild(before_descendant));
    return;
  }

  LayoutObject* container = before_descendant->Parent();
  while (container->Parent() != this) {
    container = container->Parent();
  }
  // Going on with a box that is not anonymous would put the child into some
  // other element's.
  CHECK(container->IsAnonymous());
  CHECK(container->IsLayoutBlockFlow());
  container->AddChild(new_child, before_descendant);
}

// static
LayoutBlock* LayoutBlock::CreateAnonymousWithParentAndDisplay(
    const LayoutObject* parent,
    EDisplay display) {
  LayoutBlock* block = nullptr;
  switch (display) {
    case EDisplay::kFlex:
    case EDisplay::kInlineFlex:
      display = EDisplay::kFlex;
      block = bindings::MakeGarbageCollected<LayoutFlexibleBox>(nullptr);
      break;
    case EDisplay::kGrid:
    case EDisplay::kInlineGrid:
      display = EDisplay::kGrid;
      block = bindings::MakeGarbageCollected<LayoutGrid>(nullptr);
      break;
    default:
      if (display != EDisplay::kFlowRoot) {
        display = EDisplay::kBlock;
      }
      block = bindings::MakeGarbageCollected<LayoutBlockFlow>(nullptr);
      break;
  }
  block->SetDocumentForAnonymous(parent->GetDocument());
  block->SetStyle(CreateAnonymousStyle(parent->Style(), display));
  return block;
}

LayoutBox* LayoutBlock::CreateAnonymousBoxWithSameTypeAs(
    const LayoutObject* parent) const {
  return CreateAnonymousWithParentAndDisplay(parent, Style().Display());
}

LayoutObjectChildList* LayoutBlock::VirtualChildren() {
  return &children_;
}

const LayoutObjectChildList* LayoutBlock::VirtualChildren() const {
  return &children_;
}

void LayoutBlock::StyleDidChange(const ComputedStyle* old_style,
                                 const ComputedStyle& new_style) {
  LayoutBox::StyleDidChange(old_style, new_style);
  PropagateStyleToAnonymousChildren();
}

}  // namespace mitto
