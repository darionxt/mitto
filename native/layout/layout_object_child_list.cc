// Copyright (C) 2009, 2010 Apple Inc. All rights reserved.
// Copyright (C) Research In Motion Limited 2010. All rights reserved.
// Copyright (C) 2009 Apple Inc.  All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/layout/layout_object_child_list.h"

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/dom/node.h"
#include "mitto/layout/layout_object.h"

namespace mitto {

namespace {

// Takes `object`, and the inline boxes and texts in it, out of the lines that
// the last layout put them in.
void LeaveInlineFormattingContext(LayoutObject* object) {
  DCHECK(object->IsInInlineFormattingContext());
  if (object->IsLayoutInline()) {
    for (LayoutObject* child = object->SlowFirstChild(); child;
         child = child->NextSibling()) {
      if (child->IsInInlineFormattingContext()) {
        LeaveInlineFormattingContext(child);
      }
    }
  }
  object->SetIsInInlineFormattingContext(false);
}

}  // namespace

void LayoutObjectChildList::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(first_child_);
  visitor->Trace(last_child_);
}

void LayoutObjectChildList::DestroyLeftoverChildren() {
  // Destroy any anonymous children remaining in the layout tree, as well as
  // implicit (shadow) DOM elements like those used in the engine-based text
  // fields. A node's box can be here too, as the ::first-letter of a block
  // around this one has its box where its text is.
  while (LayoutObject* const child = FirstChild()) {
    if (Node* const child_node = child->GetNode()) {
      child_node->BoxState().box = nullptr;
    }
    // Destroy() takes the child out of this list.
    child->Destroy();
  }
}

LayoutObject* LayoutObjectChildList::RemoveChildNode(
    LayoutObject* owner,
    LayoutObject* old_child,
    bool notify_layout_object) {
  DCHECK_EQ(old_child->Parent(), owner);
  DCHECK_EQ(this, owner->VirtualChildren());

  // The containers need a layout to lose the child, which their marks still
  // reach from here, while it is in the tree.
  if (notify_layout_object && old_child->EverHadLayout()) {
    old_child->SetNeedsLayoutAndIntrinsicWidthsRecalc();
    if (old_child->IsOutOfFlowPositioned() || old_child->IsColumnSpanAll()) {
      old_child->MarkParentForSpannerOrOutOfFlowPositionedChange();
    }
  }

  if (notify_layout_object) {
    old_child->WillBeRemovedFromTree();
  }

  if (old_child->IsInInlineFormattingContext()) {
    owner->SetChildNeedsCollectInlines();
    LeaveInlineFormattingContext(old_child);
  }

  if (old_child->PreviousSibling()) {
    old_child->PreviousSibling()->SetNextSibling(old_child->NextSibling());
  }
  if (old_child->NextSibling()) {
    old_child->NextSibling()->SetPreviousSibling(old_child->PreviousSibling());
  }
  if (FirstChild() == old_child) {
    first_child_ = old_child->NextSibling();
  }
  if (LastChild() == old_child) {
    last_child_ = old_child->PreviousSibling();
  }
  old_child->SetPreviousSibling(nullptr);
  old_child->SetNextSibling(nullptr);
  old_child->SetParent(nullptr);
  return old_child;
}

void LayoutObjectChildList::InsertChildNode(LayoutObject* owner,
                                            LayoutObject* new_child,
                                            LayoutObject* before_child,
                                            bool notify_layout_object) {
  DCHECK(!new_child->Parent());
  DCHECK_EQ(this, owner->VirtualChildren());
  DCHECK(!owner->IsLayoutBlockFlow() ||
         (!new_child->IsTableSection() && !new_child->IsTableRow() &&
          !new_child->IsTableCell()));

  while (before_child && before_child->Parent() &&
         before_child->Parent() != owner) {
    before_child = before_child->Parent();
  }
  // A child before one of another tree would corrupt this list.
  CHECK(!before_child || before_child->Parent() == owner);

  if (new_child->IsInInlineFormattingContext()) {
    LeaveInlineFormattingContext(new_child);
  }

  new_child->SetParent(owner);
  if (FirstChild() == before_child) {
    first_child_ = new_child;
  }
  if (before_child) {
    LayoutObject* const previous_sibling = before_child->PreviousSibling();
    if (previous_sibling) {
      previous_sibling->SetNextSibling(new_child);
    }
    new_child->SetPreviousSibling(previous_sibling);
    new_child->SetNextSibling(before_child);
    before_child->SetPreviousSibling(new_child);
  } else {
    if (LastChild()) {
      LastChild()->SetNextSibling(new_child);
    }
    new_child->SetPreviousSibling(LastChild());
    last_child_ = new_child;
  }

  if (notify_layout_object) {
    new_child->InsertedIntoTree();
  }

  if (owner->IsInInlineFormattingContext() ||
      (owner->EverHadLayout() && owner->ChildrenInline())) {
    owner->SetChildNeedsCollectInlines();
  }

  new_child->SetNeedsLayoutAndIntrinsicWidthsRecalc();
  if (new_child->IsOutOfFlowPositioned() || new_child->IsColumnSpanAll()) {
    new_child->MarkParentForSpannerOrOutOfFlowPositionedChange();
  }
  // The owner may supply the static position of a positioned child whose
  // containing block is further up.
  if (!owner->ChildNeedsFullLayout()) {
    owner->SetChildNeedsLayout();
  }
}

}  // namespace mitto
