// Copyright (C) 2013 Google Inc. All rights reserved.
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2007 David Smith (catfish.man@gmail.com)
// Copyright (C) 2003-2013 Apple Inc. All rights reserved.
// Copyright (C) Research In Motion Limited 2010. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/layout_block_flow.h"

#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/node.h"
#include "mitto/layout/forms/layout_text_control_inner_editor.h"
#include "mitto/layout/inline/inline_node_data.h"

namespace mitto {

namespace {

// Return true if this block container allows inline children. If false is
// returned, and there are inline children, an anonymous block wrapper needs to
// be created.
bool AllowsInlineChildren(const LayoutBlockFlow& block) {
  const auto* const inner_editor =
      DynamicTo<LayoutTextControlInnerEditor>(block);
  return !block.IsMulticolContainer() &&
         !(inner_editor && inner_editor->IsMultiline());
}

bool IsInnerEditorChild(const LayoutBlockFlow& block) {
  return block.Parent() && block.Parent()->IsTextControlInnerEditor();
}

bool IsMergeableAnonymousBlock(const LayoutBlockFlow& block) {
  return block.IsAnonymousBlockFlow() && !block.BeingDestroyed() &&
         !IsInnerEditorChild(block);
}

const LayoutObject* PreviousSiblingIgnoringOutsideListMarker(
    const LayoutObject& object) {
  const LayoutObject* sibling = object.PreviousSibling();
  while (sibling && sibling->IsLayoutOutsideListMarker()) {
    sibling = sibling->PreviousSibling();
  }
  return sibling;
}

// Moves the floats and positioned boxes from `next` on to the end of `to`.
void ReparentSubsequentFloatingOrOutOfFlow(LayoutBlockFlow* from,
                                           LayoutBlockFlow* to,
                                           LayoutObject* next) {
  while (next && next->IsFloatingOrOutOfFlowPositioned()) {
    LayoutObject* const sibling = next->NextSibling();
    from->MoveChildTo(to, next, nullptr, /*full_remove_insert=*/true);
    next = sibling;
  }
}

// Moves `prev` to the start of `to` where it is a float or a positioned box,
// and what follows it until one that is neither. Blink goes forwards here too:
// `prev` is the box right before `to`, so that it moves that box alone, and
// those before it stay.
void ReparentPrecedingFloatingOrOutOfFlow(LayoutBlockFlow* from,
                                          LayoutBlockFlow* to,
                                          LayoutObject* prev) {
  while (prev && prev->IsFloatingOrOutOfFlowPositioned()) {
    LayoutObject* const sibling = prev->NextSibling();
    from->MoveChildTo(to, prev, to->FirstChild(), /*full_remove_insert=*/true);
    prev = sibling;
  }
}

// Finds the first run of children from `start` on that holds something inline,
// and may hold floats and positioned boxes too. It ends before `boundary`.
// Both ends are null where there is no such run.
// Whether an anonymous block has to hold it among block-level boxes. An outside
// marker stands there as a positioned box does, though it is an inline one.
bool IsInlineLevel(const LayoutObject& object) {
  return object.IsInline() && !object.IsLayoutOutsideListMarker();
}

void GetInlineRun(LayoutObject* start,
                  LayoutObject* boundary,
                  LayoutObject*& inline_run_start,
                  LayoutObject*& inline_run_end) {
  LayoutObject* current = start;
  // An outside marker, the first child, is none of the inline ones.
  if (current && current->IsLayoutOutsideListMarker()) {
    current = current->NextSibling();
  }
  bool saw_inline = false;
  do {
    while (current && !current->IsInline() &&
           !current->IsFloatingOrOutOfFlowPositioned()) {
      current = current->NextSibling();
    }
    inline_run_start = inline_run_end = current;
    if (!current) {
      return;
    }
    saw_inline = current->IsInline();
    current = current->NextSibling();
    while (
        current &&
        (current->IsInline() || current->IsFloatingOrOutOfFlowPositioned()) &&
        current != boundary) {
      inline_run_end = current;
      saw_inline |= current->IsInline();
      current = current->NextSibling();
    }
  } while (!saw_inline);
}

}  // namespace

LayoutBlockFlow::LayoutBlockFlow(Node* node) : LayoutBlock(node) {
  AddType(kBlockFlow);
  SetChildrenInline(true);
}

// static
LayoutBlockFlow* LayoutBlockFlow::CreateAnonymous(
    Document& document,
    scoped_refptr<const ComputedStyle> style) {
  auto* const block = bindings::MakeGarbageCollected<LayoutBlockFlow>(nullptr);
  block->SetDocumentForAnonymous(document);
  block->SetStyle(std::move(style));
  return block;
}

void LayoutBlockFlow::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(inline_node_data_);
  LayoutBlock::Trace(visitor);
}

const char* LayoutBlockFlow::GetName() const {
  return "LayoutBlockFlow";
}

void LayoutBlockFlow::SetInlineNodeData(InlineNodeData* data) {
  inline_node_data_ = data;
}

void LayoutBlockFlow::StyleDidChange(const ComputedStyle* old_style,
                                     const ComputedStyle& new_style) {
  LayoutBlock::StyleDidChange(old_style, new_style);
  UpdateForMulticol();
  // The direction of the block's text and the white space in it go by the
  // block's style.
  if (old_style && ChildrenInline()) {
    SetChildNeedsCollectInlines();
  }
}

void LayoutBlockFlow::AddChild(LayoutObject* new_child,
                               LayoutObject* before_child) {
  if (before_child && before_child->Parent() != this) {
    AddChildBeforeDescendant(new_child, before_child);
    return;
  }

  bool made_boxes_non_inline = false;
  const bool child_is_block_level =
      !new_child->IsInline() && !new_child->IsFloatingOrOutOfFlowPositioned();
  if (ChildrenInline()) {
    if (child_is_block_level) {
      MakeChildrenNonInline(before_child);
      made_boxes_non_inline = true;
      if (before_child && before_child->Parent() != this) {
        before_child = before_child->Parent();
        DCHECK(before_child->IsAnonymousBlockFlow());
        DCHECK_EQ(before_child->Parent(), this);
      }
    }
  } else if (!child_is_block_level) {
    // A float or a positioned box may stand among blocks, but goes into an
    // anonymous block that is there. An inline child has to be in one.
    LayoutObject* const after_child =
        before_child ? before_child->PreviousSibling() : LastChild();
    if (after_child && after_child->IsAnonymousBlockFlow()) {
      after_child->AddChild(new_child);
      return;
    }
    if (IsInlineLevel(*new_child)) {
      auto* const new_block = To<LayoutBlockFlow>(CreateAnonymousBlock());
      LayoutBox::AddChild(new_block, before_child);
      // The floats and positioned boxes beside it go with the lines.
      ReparentPrecedingFloatingOrOutOfFlow(this, new_block,
                                           new_block->PreviousSibling());
      new_block->AddChild(new_child);
      ReparentSubsequentFloatingOrOutOfFlow(this, new_block,
                                            new_block->NextSibling());
      return;
    }
  }

  // Not LayoutBlock's, which makes anonymous boxes in its own way.
  LayoutBox::AddChild(new_child, before_child);

  // An anonymous block whose children became block-level is of no use any more:
  // they go into its parent.
  auto* const parent = DynamicTo<LayoutBlockFlow>(Parent());
  if (parent && made_boxes_non_inline && IsMergeableAnonymousBlock(*this)) {
    LayoutObject* const next_sibling = NextSibling();
    // Not RemoveChild(), which may destroy the parent.
    parent->Children()->RemoveChildNode(parent, this);
    MoveAllChildrenTo(parent, next_sibling, /*full_remove_insert=*/true);
    Destroy();
  }
}

void LayoutBlockFlow::AddChildBeforeDescendant(
    LayoutObject* new_child,
    LayoutObject* before_descendant) {
  DCHECK_NE(before_descendant->Parent(), this);
  LayoutObject* container = before_descendant->Parent();
  while (container->Parent() != this) {
    container = container->Parent();
  }
  // Going on with a box that is not anonymous would put the child into some
  // other element's.
  CHECK(container->IsAnonymous());

  if (container->IsAnonymousBlockFlow()) {
    if (IsInlineLevel(*new_child) ||
        new_child->IsFloatingOrOutOfFlowPositioned() ||
        before_descendant->PreviousSibling()) {
      container->AddChild(new_child, before_descendant);
    } else {
      AddChild(new_child, before_descendant->Parent());
    }
    return;
  }

  DCHECK(container->IsTable());
  if (new_child->IsTablePart()) {
    container->AddChild(new_child, before_descendant);
    return;
  }
  AddChild(new_child, SplitAnonymousBoxesAroundChild(before_descendant));
}

void LayoutBlockFlow::RemoveChild(LayoutObject* old_child) {
  // The floats and positioned boxes beside a block-level child go into the
  // anonymous block that is next to them once the child is gone.
  LayoutObject* const prev = old_child->PreviousSibling();
  LayoutObject* const next = old_child->NextSibling();
  if (prev && next && !old_child->IsInline()) {
    auto* const prev_block = DynamicTo<LayoutBlockFlow>(prev);
    if (prev_block && IsMergeableAnonymousBlock(*prev_block)) {
      ReparentSubsequentFloatingOrOutOfFlow(this, prev_block, next);
    }
    auto* const next_block = DynamicTo<LayoutBlockFlow>(prev->NextSibling());
    if (next_block && IsMergeableAnonymousBlock(*next_block)) {
      ReparentPrecedingFloatingOrOutOfFlow(this, next_block, prev);
    }
  }

  LayoutBlock::RemoveChild(old_child);

  // A single anonymous block is not needed.
  if (FirstChild() == LastChild()) {
    auto* const child_block = DynamicTo<LayoutBlockFlow>(FirstChild());
    if (child_block && IsMergeableAnonymousBlock(*child_block)) {
      CollapseAnonymousBlockChild(child_block);
    }
  }

  if (FirstChild() && !BeingDestroyed() &&
      !old_child->IsFloatingOrOutOfFlowPositioned() &&
      !old_child->IsAnonymousBlockFlow()) {
    MakeChildrenInlineIfPossible();
  }

  // Nor is an empty one.
  if (!FirstChild() && IsMergeableAnonymousBlock(*this)) {
    Destroy();
  }
}

bool LayoutBlockFlow::CanContainFirstFormattedLine() const {
  // The 'text-indent' only affects a line if it is the first formatted
  // line of an element. For example, the first line of an anonymous block
  // box is only affected if it is the first child of its parent element.
  // https://drafts.csswg.org/css-text-3/#text-indent-property
  return !IsAnonymousBlockFlow() ||
         !PreviousSiblingIgnoringOutsideListMarker(*this) || IsFlexItem() ||
         IsGridItem();
}

bool LayoutBlockFlow::CreatesNewFormattingContext() const {
  // https://drafts.csswg.org/css-align/#distribution-block
  // All values other than normal force the block container to establish an
  // independent formatting context.
  const StyleContentAlignmentData& align_content = Style().AlignContent();
  if (align_content.GetComputedPosition() != ContentPosition::kNormal ||
      align_content.Distribution() != ContentDistributionType::kDefault) {
    return true;
  }
  // The specs require this object to establish a new formatting context.
  return IsInline() || IsFloatingOrOutOfFlowPositioned() ||
         IsScrollContainer() || IsFlexItem() || IsDocumentElement() ||
         IsGridItem() || IsWritingModeRoot() ||
         Style().Display() == EDisplay::kFlowRoot ||
         Style().Display() == EDisplay::kFlowRootListItem ||
         ShouldApplyPaintContainment() || ShouldApplyLayoutContainment() ||
         Style().IsContainerForSizeContainerQueries() ||
         Style().HasLineClamp() || Style().SpecifiesColumns() ||
         Style().GetColumnSpan() == EColumnSpan::kAll || IsSemiReplaced() ||
         IsRenderedLegend();
}

bool LayoutBlockFlow::CanMergeWith(const LayoutBoxModelObject& other) const {
  const auto* const other_block = DynamicTo<LayoutBlockFlow>(other);
  return other_block && IsMergeableAnonymousBlock(*this) &&
         IsMergeableAnonymousBlock(*other_block);
}

void LayoutBlockFlow::CollapseAnonymousBlockChild(LayoutBlockFlow* child) {
  // The removal of one of its children may have led here from its own
  // destruction.
  if (child->BeingDestroyed() ||
      (child->ChildrenInline() && !AllowsInlineChildren(*this))) {
    return;
  }
  LayoutObject* const next_sibling = child->NextSibling();
  Children()->RemoveChildNode(this, child);
  SetChildrenInline(child->ChildrenInline());
  child->MoveAllChildrenTo(this, next_sibling, /*full_remove_insert=*/true);
  child->Destroy();
}

void LayoutBlockFlow::MakeChildrenInlineIfPossible() {
  // An anonymous block goes away as a whole where its parent no longer needs
  // it.
  if (!AllowsInlineChildren(*this) || IsAnonymousBlockFlow()) {
    return;
  }
  // Blink keeps the anonymous blocks of an item with an outside marker, which
  // are laid out the same.
  const auto may_stay = [](const LayoutObject& child) {
    return child.IsFloatingOrOutOfFlowPositioned() ||
           child.IsLayoutOutsideListMarker();
  };
  for (LayoutObject* child = FirstChild(); child;
       child = child->NextSibling()) {
    if (may_stay(*child)) {
      continue;
    }
    if (!child->IsAnonymousBlockFlow() || child->BeingDestroyed() ||
        !child->ChildrenInline()) {
      return;
    }
  }

  for (LayoutObject* child = FirstChild(); child;) {
    LayoutObject* const next_sibling = child->NextSibling();
    if (!may_stay(*child)) {
      CollapseAnonymousBlockChild(To<LayoutBlockFlow>(child));
    }
    child = next_sibling;
  }
  SetChildrenInline(true);
}

void LayoutBlockFlow::MakeChildrenNonInline(LayoutObject* insertion_point) {
  DCHECK(!insertion_point || insertion_point->Parent() == this);
  SetChildrenInline(false);
  inline_node_data_ = nullptr;

  LayoutObject* child = FirstChild();
  while (child) {
    LayoutObject* inline_run_start = nullptr;
    LayoutObject* inline_run_end = nullptr;
    GetInlineRun(child, insertion_point, inline_run_start, inline_run_end);
    if (!inline_run_start) {
      break;
    }
    child = inline_run_end->NextSibling();
    LayoutBlock* const block = CreateAnonymousBlock();
    Children()->InsertChildNode(this, block, inline_run_start);
    MoveChildrenTo(block, inline_run_start, child, nullptr,
                   /*full_remove_insert=*/true);
  }
}

bool LayoutBlockFlow::AllowsColumns() const {
  // Ruby elements manage child insertion in a special way. The block of an
  // image's alternative text should not become a multicol container.
  const Element* const element = GetElement();
  return !IsRuby() && !(element && element->HasHTMLTagName(u"img"));
}

void LayoutBlockFlow::UpdateForMulticol() {
  const auto ShouldBeMulticol = [this]() -> bool {
    if (!Style().SpecifiesColumns() || !AllowsColumns()) {
      return false;
    }

    // Multicol is applied to the anonymous content box child of a fieldset, not
    // the fieldset itself, and the fieldset code will make sure that any
    // relevant multicol properties are copied to said child.
    if (IsFieldset()) {
      return false;
    }

    // Form controls are replaced content (also when implemented as a regular
    // block), and are therefore not supposed to support multicol. Buttons
    // contain regular flow content, though, so columns apply there.
    const Element* const element = GetElement();
    return !element || !element->IsHTMLElement() ||
           !static_cast<const HTMLElement*>(element)->IsFormControlElement() ||
           element->HasHTMLTagName(u"button");
  };

  const bool should_be_multicol = ShouldBeMulticol();
  if (should_be_multicol == IsMulticolContainer()) {
    return;
  }
  SetIsMulticolContainer(should_be_multicol);

  // Descendants are inside multicol if this is now a multicol container, or if
  // this ex-multicol container is inside an outer multicol container.
  const bool is_inside_multicol = should_be_multicol || IsInsideMulticol();
  for (LayoutObject* child = FirstChild(); child;
       child = child->NextSibling()) {
    child->SetIsInsideMulticolIncludingDescendants(is_inside_multicol);
  }

  if (should_be_multicol) {
    // Inline children need to be wrapped inside an anonymous block. This
    // anonymous block will participate in the fragmentation context established
    // by `this`, whereas `this` (the multicol container itself) won't.
    MakeChildrenNonInline();
  } else {
    // No longer a multicol, so no need to force anonymous blocks around all
    // inline children.
    MakeChildrenInlineIfPossible();
  }
}

}  // namespace mitto
