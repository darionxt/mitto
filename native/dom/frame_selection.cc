// Copyright (C) 2004, 2008, 2009, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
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
//
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011, 2012 Apple Inc.
// All rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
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
//
// Copyright (C) 2011 Google Inc. All Rights Reserved.
// Copyright (C) 2012 Apple Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/frame_selection.h"

#include <vector>

#include "mitto/dom/character_data.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/range.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/text.h"
#include "mitto/dom/window.h"

namespace mitto {

namespace {

uint32_t NodeIndex(const Node& node) {
  uint32_t index = 0;
  for (const Node* sibling = node.PreviousSibling(); sibling;
       sibling = sibling->PreviousSibling()) {
    ++index;
  }
  return index;
}

// Blink's tree scope of a node: the shadow root whose tree holds it, or its
// document, which a node of no shadow tree has even out of the document.
const Node& TreeScopeOf(const Node& node) {
  if (const ShadowRoot* const root = node.ContainingShadowRoot()) {
    return *root;
  }
  return node.GetDocument();
}

// TreeScope::ParentTreeScope(): a shadow root's host's, or none.
const Node* ParentTreeScope(const Node& scope) {
  const Element* const host = scope.OwnerShadowHost();
  return host ? &TreeScopeOf(*host) : nullptr;
}

// TreeScope::CommonAncestorTreeScope(): the innermost scope that holds both.
const Node* CommonAncestorTreeScope(const Node& a, const Node& b) {
  std::vector<const Node*> a_chain;
  for (const Node* scope = &a; scope; scope = ParentTreeScope(*scope)) {
    a_chain.push_back(scope);
  }
  std::vector<const Node*> b_chain;
  for (const Node* scope = &b; scope; scope = ParentTreeScope(*scope)) {
    b_chain.push_back(scope);
  }
  const Node* last_ancestor = nullptr;
  while (!a_chain.empty() && !b_chain.empty() &&
         a_chain.back() == b_chain.back()) {
    last_ancestor = a_chain.back();
    a_chain.pop_back();
    b_chain.pop_back();
  }
  return last_ancestor;
}

// The child of `parent` that is `node` or holds it, or null if `parent` is no
// ancestor of `node`, which it is not.
const Node* FindChildInAncestors(const Node& node, const Node& parent) {
  const Node* candidate = &node;
  for (const Node* ancestor = node.ParentNode(); ancestor;
       ancestor = ancestor->ParentNode()) {
    if (ancestor == &parent) {
      return candidate;
    }
    candidate = ancestor;
  }
  return nullptr;
}

// NodeTraversal::CommonAncestor(): the walk up from the deeper node to the
// other's depth, then up from both at once.
const Node* CommonAncestor(const Node& a, const Node& b) {
  if (&a == &b) {
    return &a;
  }
  if (&a.GetDocument() != &b.GetDocument()) {
    return nullptr;
  }
  int depth_a = 0;
  for (const Node* node = &a; node; node = node->ParentNode()) {
    if (node == &b) {
      return node;
    }
    ++depth_a;
  }
  int depth_b = 0;
  for (const Node* node = &b; node; node = node->ParentNode()) {
    if (node == &a) {
      return node;
    }
    ++depth_b;
  }
  const Node* iterator_a = &a;
  const Node* iterator_b = &b;
  for (; depth_a > depth_b; --depth_a) {
    iterator_a = iterator_a->ParentNode();
  }
  for (; depth_b > depth_a; --depth_b) {
    iterator_b = iterator_b->ParentNode();
  }
  while (iterator_a) {
    if (iterator_a == iterator_b) {
      return iterator_a;
    }
    iterator_a = iterator_a->ParentNode();
    iterator_b = iterator_b->ParentNode();
  }
  return nullptr;
}

// Comparator<NodeTraversal>::ComparePositions() of two offsets in their
// containers, in the DOM's tree: -1, 0 or 1, and 0 and `disconnected` for
// different trees.
int16_t ComparePoints(const Node& container_a,
                      uint32_t offset_a,
                      const Node& container_b,
                      uint32_t offset_b,
                      bool& disconnected) {
  disconnected = false;
  if (&container_a == &container_b) {
    return offset_a == offset_b ? 0 : (offset_a < offset_b ? -1 : 1);
  }
  // The point in an ancestor before the child that holds the other one comes
  // first.
  if (const Node* const child =
          FindChildInAncestors(container_b, container_a)) {
    return offset_a <= NodeIndex(*child) ? -1 : 1;
  }
  if (const Node* const child =
          FindChildInAncestors(container_a, container_b)) {
    return offset_b <= NodeIndex(*child) ? 1 : -1;
  }
  const Node* const common_ancestor = CommonAncestor(container_a, container_b);
  if (!common_ancestor) {
    disconnected = true;
    return 0;
  }
  const Node* const child_a =
      FindChildInAncestors(container_a, *common_ancestor);
  const Node* const child_b =
      FindChildInAncestors(container_b, *common_ancestor);
  return NodeIndex(*child_a) < NodeIndex(*child_b) ? -1 : 1;
}

// ComputePositionForNodeRemoval() of an offset in its container: one in the
// parent of `node` past it moves back by one, and one in `node`, or in a
// tree that `node` holds or hosts, goes to the parent, before `node`.
SelectionPosition ComputePositionForNodeRemoval(
    const SelectionPosition& position,
    const Node& node) {
  if (position.IsNull()) {
    return position;
  }
  Node* const parent = node.ParentNode();
  if (position.node == parent && position.offset > NodeIndex(node)) {
    return {position.node, position.offset - 1};
  }
  if (!node.IsShadowIncludingInclusiveAncestorOf(*position.node)) {
    return position;
  }
  return {parent, NodeIndex(node)};
}

// UpdatePositionAfterAdoptingTextReplacement(): a point in the replaced
// data goes to its start, and one past it moves by the change of length.
SelectionPosition UpdatePositionAfterAdoptingTextReplacement(
    const SelectionPosition& position,
    CharacterData& node,
    uint32_t offset,
    uint32_t old_length,
    uint32_t new_length) {
  if (position.node != &node) {
    return position;
  }
  uint32_t position_offset = position.offset;
  if (position_offset >= offset && position_offset <= offset + old_length) {
    position_offset = offset;
  }
  if (position_offset > offset + old_length) {
    position_offset = position_offset - old_length + new_length;
  }
  const uint32_t length = AbstractRange::LengthOfContents(node);
  if (position_offset > length) {
    position_offset = length;
  }
  return {&node, position_offset};
}

// UpdatePostionAfterAdoptingTextNodesMerged(): a point in `removed` goes to
// the same data in `merged`, and the point before `removed` to the end of
// `merged`'s old data.
SelectionPosition UpdatePositionAfterAdoptingTextNodesMerged(
    const SelectionPosition& position,
    Text& merged,
    const Text& removed,
    uint32_t removed_index,
    uint32_t old_length) {
  if (position.node == &removed) {
    return {&merged, old_length + position.offset};
  }
  if (position.node == removed.ParentNode() &&
      position.offset == removed_index) {
    return {&merged, old_length};
  }
  return position;
}

// UpdatePostionAfterAdoptingTextNodeSplit(): a point past the data that
// `old_node` keeps goes to its next sibling, which holds the rest.
SelectionPosition UpdatePositionAfterAdoptingTextNodeSplit(
    const SelectionPosition& position,
    Text& old_node) {
  if (position.node != &old_node) {
    return position;
  }
  const uint32_t old_length = AbstractRange::LengthOfContents(old_node);
  if (position.offset <= old_length) {
    return position;
  }
  return {old_node.NextSibling(), position.offset - old_length};
}

// Position::BeforeNode() and Position::AfterNode() of `node`, as offsets in
// its parent.
SelectionPosition BeforeNode(Node& node) {
  return {node.ParentNode(), NodeIndex(node)};
}
SelectionPosition AfterNode(Node& node) {
  return {node.ParentNode(), NodeIndex(node) + 1};
}

}  // namespace

bool SelectionPosition::IsConnected() const {
  return node && node->IsConnected();
}

Node* AncestorInTreeScope(const Node& scope, Node* node) {
  while (node) {
    if (&TreeScopeOf(*node) == &scope) {
      return node;
    }
    if (!node->IsInShadowTree()) {
      return nullptr;
    }
    node = node->OwnerShadowHost();
  }
  return nullptr;
}

int16_t ComparePositionsInDomTree(const SelectionPosition& a,
                                  const SelectionPosition& b,
                                  bool& disconnected) {
  return ComparePoints(*a.node, a.offset, *b.node, b.offset, disconnected);
}

int16_t ComparePositions(const SelectionPosition& a,
                         const SelectionPosition& b) {
  const Node* const common_scope =
      CommonAncestorTreeScope(TreeScopeOf(*a.node), TreeScopeOf(*b.node));
  if (!common_scope) {
    return 0;
  }
  Node* const node_a = AncestorInTreeScope(*common_scope, a.node);
  Node* const node_b = AncestorInTreeScope(*common_scope, b.node);
  if (!node_a || !node_b) {
    return 0;
  }
  // A point in a shadow tree stands for the place before its host's first
  // child, and comes after it if both are the same.
  const bool has_descendant_a = node_a != a.node;
  const bool has_descendant_b = node_b != b.node;
  const int16_t bias = node_a != node_b   ? 0
                       : has_descendant_a ? 1
                       : has_descendant_b ? -1
                                          : 0;
  bool disconnected;
  const int16_t result =
      ComparePoints(*node_a, has_descendant_a ? 0 : a.offset, *node_b,
                    has_descendant_b ? 0 : b.offset, disconnected);
  return result ? result : bias;
}

SelectionInDomTree SelectionInDomTree::Collapsed(
    const SelectionPosition& position) {
  return {position, position};
}

SelectionInDomTree SelectionInDomTree::FromBaseAndExtent(
    const SelectionPosition& anchor,
    const SelectionPosition& focus) {
  if (anchor.IsNull()) {
    return Collapsed(focus);
  }
  if (focus.IsNull()) {
    return Collapsed(anchor);
  }
  return {anchor, focus};
}

bool SelectionInDomTree::IsAnchorFirst() const {
  // Position's operator<=(), which takes points of different trees as the
  // same.
  return anchor == focus || ComparePositions(anchor, focus) <= 0;
}

FrameSelection::FrameSelection(Document& document) : document_(&document) {}

FrameSelection::~FrameSelection() = default;

void FrameSelection::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(document_);
  visitor->Trace(anchor_node_);
  visitor->Trace(focus_node_);
  visitor->Trace(cached_range_);
}

bool FrameSelection::IsAvailable() const {
  const Window* const window = document_->DefaultView();
  return window && window->Document() == document_ && window->GetFrame() &&
         window->HasContext();
}

SelectionInDomTree FrameSelection::GetSelectionInDomTree() const {
  return {{anchor_node_.Get(), anchor_offset_},
          {focus_node_.Get(), focus_offset_}};
}

SelectionInDomTree FrameSelection::ComputeVisibleSelectionInDomTree() const {
  const SelectionInDomTree selection = GetSelectionInDomTree();
  // ShadowBoundaryAdjuster::AdjustSelection() of a range.
  if (selection.IsNone() || selection.IsCaret()) {
    return selection;
  }
  const SelectionPosition start = selection.ComputeStartPosition();
  const SelectionPosition end = selection.ComputeEndPosition();
  // IsCrossingShadowBoundaries().
  if (&TreeScopeOf(*start.node) == &TreeScopeOf(*end.node)) {
    return selection;
  }
  SelectionPosition adjusted_start = start;
  SelectionPosition adjusted_end = end;
  if (selection.IsAnchorFirst()) {
    // AdjustPositionForEnd(): the end in the start's tree scope.
    const Node& scope = TreeScopeOf(*start.node);
    if (Node* const ancestor = AncestorInTreeScope(scope, end.node)) {
      adjusted_end = ancestor->Contains(start.node) ? AfterNode(*ancestor)
                                                    : BeforeNode(*ancestor);
    } else if (Node* const last_child = scope.LastChild()) {
      adjusted_end = AfterNode(*last_child);
    } else {
      adjusted_end = start;
    }
  } else {
    // AdjustPositionForStart(): the start in the end's tree scope.
    const Node& scope = TreeScopeOf(*end.node);
    if (Node* const ancestor = AncestorInTreeScope(scope, start.node)) {
      adjusted_start = ancestor->Contains(end.node) ? BeforeNode(*ancestor)
                                                    : AfterNode(*ancestor);
    } else if (Node* const first_child = scope.FirstChild()) {
      adjusted_start = BeforeNode(*first_child);
    } else {
      adjusted_start = end;
    }
  }
  // ComputeAdjustedSelection().
  if (ComparePositions(adjusted_start, adjusted_end) == 0) {
    return SelectionInDomTree::Collapsed(
        selection.IsAnchorFirst() ? adjusted_start : adjusted_end);
  }
  return selection.IsAnchorFirst()
             ? SelectionInDomTree{adjusted_start, adjusted_end}
             : SelectionInDomTree{adjusted_end, adjusted_start};
}

bool FrameSelection::SetSelectionDeprecated(
    const SelectionInDomTree& selection) {
  // A selection is directional already, and the handles that Blink tells of
  // apart from it are never shown in a Page.
  if (GetSelectionInDomTree() == selection) {
    return false;
  }
  // SelectionEditor::SetSelectionAndEndTyping().
  ClearDocumentCachedRange();
  SetPositions(selection.anchor, selection.focus);
  return true;
}

void FrameSelection::DidSetSelectionDeprecated() {
  // What Blink does first needs focus, layout or its parent frame (the
  // header). The event goes to the document: a text control of a Page has no
  // shadow tree of its own that a selection could be in.
  GetDocument().ScheduleSelectionchangeEvent();
}

void FrameSelection::SetSelection(const SelectionInDomTree& selection) {
  if (SetSelectionDeprecated(selection)) {
    DidSetSelectionDeprecated();
  }
}

void FrameSelection::Clear() {
  SetSelection(SelectionInDomTree());
}

void FrameSelection::ContextDestroyed() {
  ClearDocumentCachedRange();
  SetPositions({}, {});
}

void FrameSelection::NodeWillBeRemoved(Node& node) {
  const SelectionInDomTree old_selection = GetSelectionInDomTree();
  if (old_selection.IsNone()) {
    return;
  }
  const SelectionPosition new_anchor =
      ComputePositionForNodeRemoval(old_selection.anchor, node);
  const SelectionPosition new_focus =
      ComputePositionForNodeRemoval(old_selection.focus, node);
  SetPositions(new_anchor, new_focus);
}

void FrameSelection::DidUpdateCharacterData(CharacterData& node,
                                            uint32_t offset,
                                            uint32_t old_length,
                                            uint32_t new_length) {
  const SelectionInDomTree selection = GetSelectionInDomTree();
  if (selection.IsNone() || !node.IsConnected()) {
    return;
  }
  DidFinishTextChange(
      UpdatePositionAfterAdoptingTextReplacement(selection.anchor, node, offset,
                                                 old_length, new_length),
      UpdatePositionAfterAdoptingTextReplacement(selection.focus, node, offset,
                                                 old_length, new_length));
}

void FrameSelection::DidMergeTextNodes(Text& merged,
                                       Text& removed,
                                       uint32_t old_length) {
  const SelectionInDomTree selection = GetSelectionInDomTree();
  if (selection.IsNone()) {
    return;
  }
  const uint32_t removed_index = NodeIndex(removed);
  DidFinishTextChange(
      UpdatePositionAfterAdoptingTextNodesMerged(
          selection.anchor, merged, removed, removed_index, old_length),
      UpdatePositionAfterAdoptingTextNodesMerged(
          selection.focus, merged, removed, removed_index, old_length));
}

void FrameSelection::DidSplitTextNode(Text& old_node) {
  const SelectionInDomTree selection = GetSelectionInDomTree();
  if (selection.IsNone() || !old_node.IsConnected()) {
    return;
  }
  DidFinishTextChange(
      UpdatePositionAfterAdoptingTextNodeSplit(selection.anchor, old_node),
      UpdatePositionAfterAdoptingTextNodeSplit(selection.focus, old_node));
}

void FrameSelection::SetPositions(const SelectionPosition& anchor,
                                  const SelectionPosition& focus) {
  anchor_node_ = anchor.node;
  anchor_offset_ = anchor.offset;
  focus_node_ = focus.node;
  focus_offset_ = focus.offset;
}

void FrameSelection::DidFinishTextChange(const SelectionPosition& anchor,
                                         const SelectionPosition& focus) {
  const SelectionInDomTree selection = GetSelectionInDomTree();
  if (anchor == selection.anchor && focus == selection.focus) {
    return;
  }
  SetPositions(anchor, focus);
  GetDocument().ScheduleSelectionchangeEvent();
}

}  // namespace mitto
