// Copyright (C) 2004, 2005, 2006, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2006, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2004 Apple Computer, Inc.  All rights reserved.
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
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/position.h"

#include <algorithm>
#include <type_traits>

#include "base/check_op.h"
#include "base/notreached.h"
#include "mitto/dom/character_data.h"
#include "mitto/dom/document.h"
#include "mitto/dom/editing_strategy.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/flat_tree.h"
#include "mitto/dom/node.h"
#include "mitto/dom/node_traversal.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

namespace {

// `offset` clamped to what `anchor_node` has.
template <typename Strategy>
uint32_t MinOffsetForNode(const Node& anchor_node, uint32_t offset) {
  if (anchor_node.IsCharacterDataNode()) {
    return std::min(offset,
                    static_cast<const CharacterData&>(anchor_node).Length());
  }

  return offset && !Strategy::ChildAt(anchor_node, offset - 1)
             ? Strategy::CountChildren(anchor_node)
             : offset;
}

// Whether a position may be anchored in `node`. None may in a pseudo-element,
// nor one in the flat tree in a shadow root.
template <typename Strategy>
bool CanBeAnchorNode(const Node& node) {
  if (node.GetPseudoId() != kPseudoIdNone) {
    return false;
  }
  return std::is_same_v<Strategy, EditingStrategy> || !node.IsShadowRoot();
}

bool IsPositionConnected(const Position& position) {
  return position.IsNotNull() && position.AnchorNode()->IsConnected();
}

bool IsPositionConnected(const PositionInFlatTree& position) {
  return position.IsNotNull() &&
         FlatTreeTraversal::Contains(*position.GetDocument(),
                                     *position.AnchorNode());
}

}  // namespace

template <typename Strategy>
PositionTemplate<Strategy> PositionTemplate<Strategy>::EditingPositionOf(
    const Node* anchor_node,
    uint32_t offset) {
  if (!anchor_node || anchor_node->IsTextNode()) {
    return PositionTemplate(anchor_node, offset);
  }

  if (!EditingIgnoresContent(*anchor_node)) {
    return CreateWithoutValidation(*anchor_node, offset);
  }

  // Note: `offset` can be >= 1, if `anchor_node` have child nodes, e.g.
  // using Node.appendChild() to add a child node TEXTAREA.
  return offset == 0 ? BeforeNode(*anchor_node) : AfterNode(*anchor_node);
}

template <typename Strategy>
PositionTemplate<Strategy> PositionTemplate<Strategy>::CreateWithoutValidation(
    const Node& container,
    uint32_t offset) {
  PositionTemplate result(container, 0);
  result.offset_ = offset;
  return result;
}

template <typename Strategy>
PositionTemplate<Strategy> PositionTemplate<Strategy>::CreateWithoutValidation(
    const Node& anchor_node,
    PositionAnchorType anchor_type) {
  DCHECK_NE(anchor_type, PositionAnchorType::kOffsetInAnchor);
  PositionTemplate result(anchor_node, 0);
  result.anchor_type_ = anchor_type;
  return result;
}

template <typename Strategy>
PositionTemplate<Strategy>::PositionTemplate(const Node* anchor_node,
                                             PositionAnchorType anchor_type)
    : anchor_node_(const_cast<Node*>(anchor_node)), anchor_type_(anchor_type) {
  DCHECK(anchor_node_);
  DCHECK_NE(anchor_type_, PositionAnchorType::kOffsetInAnchor);
  DCHECK(CanBeAnchorNode<Strategy>(*anchor_node_));
  if (anchor_node_->IsTextNode()) {
    DCHECK(IsBeforeAnchor() || IsAfterAnchor());
    return;
  }
  // Before or after a node, it should have a parent, to take the position to
  // an offset in its anchor. Before one of no tree is its start, as
  // FirstPositionInOrBeforeNode() gives it.
  DCHECK(IsAfterChildren() || Strategy::Parent(*anchor_node_) ||
         (IsBeforeAnchor() && !Strategy::PreviousSibling(*anchor_node_)));
}

template <typename Strategy>
PositionTemplate<Strategy>::PositionTemplate(const Node* anchor_node,
                                             uint32_t offset)
    : anchor_node_(const_cast<Node*>(anchor_node)), offset_(offset) {
  if (!anchor_node_) {
    DCHECK_EQ(offset, 0u);
    return;
  }
  DCHECK(CanBeAnchorNode<Strategy>(*anchor_node_));
  DCHECK_LE(offset, LastOffsetInNode(*anchor_node_));
}

template <typename Strategy>
PositionTemplate<Strategy>::PositionTemplate(const Node& anchor_node,
                                             uint32_t offset)
    : PositionTemplate(&anchor_node, offset) {}

template <typename Strategy>
Node* PositionTemplate<Strategy>::ComputeContainerNode() const {
  if (!anchor_node_) {
    return nullptr;
  }

  switch (AnchorType()) {
    case PositionAnchorType::kAfterChildren:
    case PositionAnchorType::kOffsetInAnchor:
      return anchor_node_;
    case PositionAnchorType::kBeforeAnchor:
    case PositionAnchorType::kAfterAnchor:
      return Strategy::Parent(*anchor_node_);
  }
  NOTREACHED();
}

template <typename Strategy>
uint32_t PositionTemplate<Strategy>::ComputeOffsetInContainerNode() const {
  if (!anchor_node_) {
    return 0;
  }

  switch (AnchorType()) {
    case PositionAnchorType::kAfterChildren:
      return LastOffsetInNode(*anchor_node_);
    case PositionAnchorType::kOffsetInAnchor:
      return MinOffsetForNode<Strategy>(*anchor_node_, offset_);
    case PositionAnchorType::kBeforeAnchor:
      return Strategy::Index(*anchor_node_);
    case PositionAnchorType::kAfterAnchor:
      return Strategy::Index(*anchor_node_) + 1;
  }
  NOTREACHED();
}

template <typename Strategy>
PositionTemplate<Strategy>
PositionTemplate<Strategy>::ParentAnchoredEquivalent() const {
  if (!anchor_node_) {
    return PositionTemplate();
  }

  // FIXME: This should only be necessary for legacy positions, but is also
  // needed for positions before and after Tables
  if (offset_ == 0 && !IsAfterAnchorOrAfterChildren()) {
    if (Strategy::Parent(*anchor_node_) &&
        (EditingIgnoresContent(*anchor_node_) ||
         IsDisplayInsideTable(anchor_node_))) {
      return InParentBeforeNode(*anchor_node_);
    }
    return PositionTemplate(anchor_node_, 0);
  }
  // Blink asks for the container here, which is the node itself after its
  // children, and so there even where the node has no parent.
  if (!anchor_node_->IsCharacterDataNode() &&
      (IsAfterAnchorOrAfterChildren() ||
       offset_ == NodeTraversal::CountChildren(*anchor_node_)) &&
      (EditingIgnoresContent(*anchor_node_) ||
       IsDisplayInsideTable(anchor_node_)) &&
      Strategy::Parent(*anchor_node_)) {
    return InParentAfterNode(*anchor_node_);
  }

  return PositionTemplate(ComputeContainerNode(),
                          ComputeOffsetInContainerNode());
}

template <typename Strategy>
PositionTemplate<Strategy> PositionTemplate<Strategy>::ToOffsetInAnchor()
    const {
  if (IsNull()) {
    return PositionTemplate();
  }

  return PositionTemplate(ComputeContainerNode(),
                          ComputeOffsetInContainerNode());
}

template <typename Strategy>
uint32_t PositionTemplate<Strategy>::ComputeEditingOffset() const {
  if (IsAfterAnchorOrAfterChildren()) {
    return Strategy::LastOffsetForEditing(*anchor_node_);
  }
  return offset_;
}

template <typename Strategy>
Node* PositionTemplate<Strategy>::NodeAsRangeFirstNode() const {
  if (!anchor_node_) {
    return nullptr;
  }
  if (!IsOffsetInAnchor()) {
    return ToOffsetInAnchor().NodeAsRangeFirstNode();
  }
  if (anchor_node_->IsCharacterDataNode()) {
    return anchor_node_;
  }
  if (Node* const child = Strategy::ChildAt(*anchor_node_, offset_)) {
    return child;
  }
  if (!offset_) {
    return anchor_node_;
  }
  return Strategy::NextSkippingChildren(*anchor_node_);
}

template <typename Strategy>
Node* PositionTemplate<Strategy>::NodeAsRangePastLastNode() const {
  if (!anchor_node_) {
    return nullptr;
  }
  if (!IsOffsetInAnchor()) {
    return ToOffsetInAnchor().NodeAsRangePastLastNode();
  }
  if (anchor_node_->IsCharacterDataNode()) {
    return Strategy::NextSkippingChildren(*anchor_node_);
  }
  if (Node* const child = Strategy::ChildAt(*anchor_node_, offset_)) {
    return child;
  }
  return Strategy::NextSkippingChildren(*anchor_node_);
}

template <typename Strategy>
Node* PositionTemplate<Strategy>::ComputeNodeBeforePosition() const {
  if (!anchor_node_) {
    return nullptr;
  }
  switch (AnchorType()) {
    case PositionAnchorType::kAfterChildren:
      return Strategy::LastChild(*anchor_node_);
    case PositionAnchorType::kOffsetInAnchor:
      return offset_ ? Strategy::ChildAt(*anchor_node_, offset_ - 1) : nullptr;
    case PositionAnchorType::kBeforeAnchor:
      return Strategy::PreviousSibling(*anchor_node_);
    case PositionAnchorType::kAfterAnchor:
      return anchor_node_;
  }
  NOTREACHED();
}

template <typename Strategy>
Node* PositionTemplate<Strategy>::ComputeNodeAfterPosition() const {
  if (!anchor_node_) {
    return nullptr;
  }
  switch (AnchorType()) {
    case PositionAnchorType::kAfterChildren:
      return nullptr;
    case PositionAnchorType::kOffsetInAnchor:
      return Strategy::ChildAt(*anchor_node_, offset_);
    case PositionAnchorType::kBeforeAnchor:
      return anchor_node_;
    case PositionAnchorType::kAfterAnchor:
      return Strategy::NextSibling(*anchor_node_);
  }
  NOTREACHED();
}

template <typename Strategy>
Node* PositionTemplate<Strategy>::NodeAsRangeLastNode() const {
  if (!anchor_node_) {
    return nullptr;
  }
  if (const Node* const past_last_node = NodeAsRangePastLastNode()) {
    return Strategy::Previous(*past_last_node);
  }
  Node* last = ComputeContainerNode();
  while (Node* const child = Strategy::LastChild(*last)) {
    last = child;
  }
  return last;
}

template <typename Strategy>
bool PositionTemplate<Strategy>::IsBeforeChildren() const {
  if (IsBeforeAnchor()) {
    return !Strategy::PreviousSibling(*anchor_node_);
  }
  return IsOffsetInAnchor() && !offset_;
}

template <typename Strategy>
Document* PositionTemplate<Strategy>::GetDocument() const {
  return anchor_node_ ? &anchor_node_->GetDocument() : nullptr;
}

template <typename Strategy>
bool PositionTemplate<Strategy>::IsConnected() const {
  return IsPositionConnected(*this);
}

template <typename Strategy>
bool PositionTemplate<Strategy>::IsValidFor(const Document& document) const {
  if (IsNull()) {
    return true;
  }
  if (GetDocument() != &document) {
    return false;
  }
  if (!IsConnected()) {
    return false;
  }
  return !IsOffsetInAnchor() ||
         OffsetInContainerNode() <= LastOffsetInNode(*AnchorNode());
}

template <typename Strategy>
bool PositionTemplate<Strategy>::IsEquivalent(
    const PositionTemplate& other) const {
  if (IsNull()) {
    return other.IsNull();
  }
  if (anchor_type_ == other.anchor_type_) {
    return *this == other;
  }
  return ToOffsetInAnchor() == other.ToOffsetInAnchor();
}

template <typename Strategy>
bool PositionTemplate<Strategy>::AtStartOfTree() const {
  if (!anchor_node_) {
    return true;
  }
  return !Strategy::Parent(*anchor_node_) && !ComputeNodeBeforePosition();
}

template <typename Strategy>
bool PositionTemplate<Strategy>::AtFirstEditingPositionForNode() const {
  if (IsNull()) {
    return true;
  }
  // FIXME: Position before anchor shouldn't be considered as at the first
  // editing position for node since that position resides outside of the node.
  switch (anchor_type_) {
    case PositionAnchorType::kOffsetInAnchor:
      return offset_ == 0;
    case PositionAnchorType::kBeforeAnchor:
      return true;
    case PositionAnchorType::kAfterChildren:
    case PositionAnchorType::kAfterAnchor:
      // TODO(yosin) We should use `Strategy::LastOffsetForEditing()` instead
      // of DOM tree version.
      return !EditingStrategy::LastOffsetForEditing(*AnchorNode());
  }
  NOTREACHED();
}

template <typename Strategy>
bool PositionTemplate<Strategy>::AtLastEditingPositionForNode() const {
  if (IsNull()) {
    return true;
  }
  // TODO(yosin): Position after anchor shouldn't be considered as at the
  // first editing position for node since that position resides outside of
  // the node.
  // TODO(yosin) We should use `Strategy::LastOffsetForEditing()` instead of
  // DOM tree version.
  return IsAfterAnchorOrAfterChildren() ||
         offset_ >= EditingStrategy::LastOffsetForEditing(*AnchorNode());
}

template <typename Strategy>
PositionTemplate<Strategy> PositionTemplate<Strategy>::BeforeNode(
    const Node& anchor_node) {
  return PositionTemplate(&anchor_node, PositionAnchorType::kBeforeAnchor);
}

template <typename Strategy>
PositionTemplate<Strategy> PositionTemplate<Strategy>::AfterNode(
    const Node& anchor_node) {
  return PositionTemplate(&anchor_node, PositionAnchorType::kAfterAnchor);
}

template <typename Strategy>
PositionTemplate<Strategy> PositionTemplate<Strategy>::InParentBeforeNode(
    const Node& node) {
  // FIXME: This should DCHECK(node.parentNode()). At least one caller currently
  // hits this DCHECK though, which indicates that the caller is trying to make
  // a position relative to a disconnected node (which is likely an error)
  return PositionTemplate(Strategy::Parent(node), Strategy::Index(node));
}

template <typename Strategy>
PositionTemplate<Strategy> PositionTemplate<Strategy>::InParentAfterNode(
    const Node& node) {
  DCHECK(Strategy::Parent(node));
  return PositionTemplate(Strategy::Parent(node), Strategy::Index(node) + 1);
}

template <typename Strategy>
uint32_t PositionTemplate<Strategy>::LastOffsetInNode(const Node& node) {
  if (node.IsCharacterDataNode()) {
    return static_cast<const CharacterData&>(node).Length();
  }

  return Strategy::CountChildren(node);
}

template <typename Strategy>
PositionTemplate<Strategy> PositionTemplate<Strategy>::FirstPositionInNode(
    const Node& anchor_node) {
  return PositionTemplate(anchor_node, 0);
}

template <typename Strategy>
PositionTemplate<Strategy> PositionTemplate<Strategy>::LastPositionInNode(
    const Node& anchor_node) {
  if (anchor_node.IsTextNode()) {
    return PositionTemplate(anchor_node, LastOffsetInNode(anchor_node));
  }
  return PositionTemplate(&anchor_node, PositionAnchorType::kAfterChildren);
}

template <typename Strategy>
PositionTemplate<Strategy>
PositionTemplate<Strategy>::FirstPositionInOrBeforeNode(const Node& node) {
  return EditingIgnoresContent(node) ? BeforeNode(node)
                                     : FirstPositionInNode(node);
}

template <typename Strategy>
PositionTemplate<Strategy>
PositionTemplate<Strategy>::LastPositionInOrAfterNode(const Node& node) {
  return EditingIgnoresContent(node) && Strategy::Parent(node)
             ? AfterNode(node)
             : LastPositionInNode(node);
}

template <typename Strategy>
bool PositionTemplate<Strategy>::operator==(
    const PositionTemplate& other) const {
  if (IsNull()) {
    return other.IsNull();
  }

  if (anchor_node_ != other.anchor_node_ ||
      anchor_type_ != other.anchor_type_) {
    return false;
  }

  if (!IsOffsetInAnchor()) {
    // Note: `offset_` only has meaning when
    // `PositionAnchorType::kOffsetInAnchor`.
    return true;
  }

  // FIXME: In <div><img></div> [div, 0] != [img, 0] even though most of the
  // editing code will treat them as identical.
  return offset_ == other.offset_;
}

PositionInFlatTree ToPositionInFlatTree(const Position& position) {
  if (position.IsNull()) {
    return PositionInFlatTree();
  }

  // A shadow root stands for its host.
  const Node& anchor = *position.AnchorNode();
  const Node& flat_anchor =
      anchor.IsShadowRoot() ? *anchor.OwnerShadowHost() : anchor;
  if (position.IsOffsetInAnchor()) {
    const uint32_t offset = position.ComputeOffsetInContainerNode();
    if (anchor.IsCharacterDataNode()) {
      return PositionInFlatTree(anchor, offset);
    }
    if (!offset) {
      return PositionInFlatTree::FirstPositionInNode(flat_anchor);
    }
    const Node* const child = NodeTraversal::ChildAt(anchor, offset);
    if (!child) {
      return PositionInFlatTree::LastPositionInNode(flat_anchor);
    }
    if (const Node* const parent = FlatTreeTraversal::Parent(*child)) {
      return PositionInFlatTree(parent, FlatTreeTraversal::Index(*child));
    }
    // When `position` isn't appeared in flat tree, we map it to after
    // children of shadow host.
    // e.g. "foo",0 in <progress>foo</progress>
    return PositionInFlatTree::LastPositionInNode(flat_anchor);
  }

  if (!anchor.IsShadowRoot() && !position.IsAfterChildren() &&
      !FlatTreeTraversal::Parent(anchor)) {
    // For Before/AfterAnchor, if `anchor` doesn't have parent in the flat
    // tree, there is no valid corresponding PositionInFlatTree.
    return PositionInFlatTree();
  }
  return PositionInFlatTree(&flat_anchor, position.AnchorType());
}

Position ToPositionInDomTree(const PositionInFlatTree& position) {
  if (position.IsNull()) {
    return Position();
  }

  const Node& anchor = *position.AnchorNode();
  switch (position.AnchorType()) {
    case PositionAnchorType::kAfterChildren:
      // FIXME: When the anchor is <img>, assertion fails in the constructor.
      return Position::LastPositionInNode(anchor);
    case PositionAnchorType::kAfterAnchor:
      return Position::AfterNode(anchor);
    case PositionAnchorType::kBeforeAnchor:
      return Position::BeforeNode(anchor);
    case PositionAnchorType::kOffsetInAnchor: {
      const uint32_t offset = position.OffsetInContainerNode();
      if (anchor.IsCharacterDataNode()) {
        return Position(anchor, offset);
      }
      if (!offset) {
        return Position::FirstPositionInNode(anchor);
      }
      if (const Node* const child =
              FlatTreeTraversal::ChildAt(anchor, offset)) {
        return Position::InParentBeforeNode(*child);
      }

      // The child is null when the position is at the end of the children.
      // <div>foo|</div>
      return Position::LastPositionInNode(anchor);
    }
  }
  NOTREACHED();
}

PositionInFlatTreeWithAffinity ToPositionInFlatTree(
    const PositionWithAffinity& position) {
  return PositionInFlatTreeWithAffinity(
      ToPositionInFlatTree(position.GetPosition()), position.Affinity());
}

PositionWithAffinity ToPositionInDomTree(
    const PositionInFlatTreeWithAffinity& position) {
  return PositionWithAffinity(ToPositionInDomTree(position.GetPosition()),
                              position.Affinity());
}

template class PositionTemplate<EditingStrategy>;
template class PositionTemplate<EditingInFlatTreeStrategy>;

}  // namespace mitto
