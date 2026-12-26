// Copyright (C) 2004, 2006, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2009 Apple Inc. All rights reserved.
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
//
// Editing's positions, Blink's PositionTemplate: a point in a tree that is
// anchored in a node, before or after a node, or after a node's children, and
// PositionWithAffinityTemplate, which says on which line a position at a line
// break is. Both live on the stack. The tree is the strategy's: the DOM's for
// Position, and the flat tree for PositionInFlatTree.
//
// Upstream: third_party/blink/renderer/core/editing/position.h
// Upstream: third_party/blink/renderer/core/editing/position.cc
// Upstream: third_party/blink/renderer/core/editing/position_with_affinity.h
// Upstream: third_party/blink/renderer/core/editing/position_with_affinity.cc
// Upstream: third_party/blink/renderer/core/editing/text_affinity.h

#ifndef MITTO_DOM_POSITION_H_
#define MITTO_DOM_POSITION_H_

#include <stdint.h>

#include "base/check.h"
#include "base/memory/raw_ptr_exclusion.h"
#include "mitto/dom/editing_forward.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class Document;
class Node;

enum class PositionAnchorType : uint8_t {
  kOffsetInAnchor,
  kBeforeAnchor,
  kAfterAnchor,
  kAfterChildren,
};

enum class TextAffinity : uint8_t {
  kUpstream,
  kDownstream,

  // PositionWithAffinity's default affinity is downstream, as callers that
  // want no line of their own take a position that way.
  kDefault = kDownstream,
};

template <typename Strategy>
class PositionTemplate {
  CPPGC_STACK_ALLOCATED();

 public:
  PositionTemplate() = default;
  // Before or after `anchor_node`, or after its children.
  PositionTemplate(const Node* anchor_node, PositionAnchorType anchor_type);
  // At `offset` in `anchor_node`: a code unit's offset in character data,
  // and a child's index in any other node.
  PositionTemplate(const Node* anchor_node, uint32_t offset);
  PositionTemplate(const Node& anchor_node, uint32_t offset);

  // At `offset` in `anchor_node`, as LastOffsetForEditing() counts, or before
  // or after a node whose content editing ignores.
  static PositionTemplate EditingPositionOf(const Node* anchor_node,
                                            uint32_t offset);

  // At an offset that may be past what `container` has.
  static PositionTemplate CreateWithoutValidation(const Node& container,
                                                  uint32_t offset);
  // Of `anchor_type`, which is no offset. `anchor_node` may have left its
  // parent since the place was one.
  static PositionTemplate CreateWithoutValidation(
      const Node& anchor_node,
      PositionAnchorType anchor_type);

  explicit operator bool() const { return IsNotNull(); }

  PositionAnchorType AnchorType() const { return anchor_type_; }
  bool IsAfterAnchor() const {
    return anchor_type_ == PositionAnchorType::kAfterAnchor;
  }
  bool IsAfterChildren() const {
    return anchor_type_ == PositionAnchorType::kAfterChildren;
  }
  bool IsBeforeAnchor() const {
    return anchor_type_ == PositionAnchorType::kBeforeAnchor;
  }
  // Whether it is before the first child of its container, or at the start of
  // its anchor.
  bool IsBeforeChildren() const;
  bool IsOffsetInAnchor() const {
    return anchor_type_ == PositionAnchorType::kOffsetInAnchor;
  }

  // The node and offset of the boundary point that the position is, which a
  // position before or after a node with no parent has no node of.
  Node* ComputeContainerNode() const;
  uint32_t ComputeOffsetInContainerNode() const;

  // The same position, anchored in its container, as a range's boundary
  // point is, but before or after a node whose content editing ignores, or a
  // table, which Blink's legacy positions anchor in the parent.
  PositionTemplate ParentAnchoredEquivalent() const;

  // The same position, anchored in its container.
  PositionTemplate ToOffsetInAnchor() const;

  // The offset of the position in its anchor, by which the last of
  // LastOffsetForEditing() is after the anchor as well as after its children.
  uint32_t ComputeEditingOffset() const;

  // The first node of a range that starts at the position, and the node past
  // the last of one that ends at it, in the order of the tree.
  Node* NodeAsRangeFirstNode() const;
  Node* NodeAsRangePastLastNode() const;
  // The last node of a range that ends at the position.
  Node* NodeAsRangeLastNode() const;

  // The nodes that it is right after and right before, or null.
  Node* ComputeNodeBeforePosition() const;
  Node* ComputeNodeAfterPosition() const;

  // The offset of a position known to be anchored in its node.
  uint32_t OffsetInContainerNode() const {
    DCHECK(IsOffsetInAnchor());
    return offset_;
  }

  Node* AnchorNode() const { return anchor_node_; }
  Document* GetDocument() const;
  bool IsNull() const { return !anchor_node_; }
  bool IsNotNull() const { return anchor_node_; }
  // Whether the anchor is in its document, in the tree of the strategy.
  bool IsConnected() const;
  // Whether it is null, or a place in `document` that the anchor still has.
  bool IsValidFor(const Document& document) const;

  // Whether both are the same point.
  bool IsEquivalent(const PositionTemplate& other) const;

  // Whether nothing of the tree comes before it, or it is null.
  bool AtStartOfTree() const;

  bool AtFirstEditingPositionForNode() const;
  bool AtLastEditingPositionForNode() const;

  static PositionTemplate BeforeNode(const Node& anchor_node);
  static PositionTemplate AfterNode(const Node& anchor_node);
  static PositionTemplate InParentBeforeNode(const Node& node);
  static PositionTemplate InParentAfterNode(const Node& node);
  // The length of character data, or the number of a node's children.
  static uint32_t LastOffsetInNode(const Node& node);
  static PositionTemplate FirstPositionInNode(const Node& anchor_node);
  static PositionTemplate LastPositionInNode(const Node& anchor_node);
  static PositionTemplate FirstPositionInOrBeforeNode(const Node& node);
  static PositionTemplate LastPositionInOrAfterNode(const Node& node);

  // The same anchor, and not the same point: `<div><img></div>` has one at 0
  // in the div and another before the img.
  bool operator==(const PositionTemplate& other) const;

 private:
  bool IsAfterAnchorOrAfterChildren() const {
    return IsAfterAnchor() || IsAfterChildren();
  }

  RAW_PTR_EXCLUSION Node* anchor_node_ = nullptr;
  // Only an offset in the anchor has one.
  uint32_t offset_ = 0;
  PositionAnchorType anchor_type_ = PositionAnchorType::kOffsetInAnchor;
};

template <typename Strategy>
class PositionWithAffinityTemplate {
  CPPGC_STACK_ALLOCATED();

 public:
  PositionWithAffinityTemplate() = default;
  PositionWithAffinityTemplate(const PositionTemplate<Strategy>& position,
                               TextAffinity affinity)
      : position_(position), affinity_(affinity) {}
  explicit PositionWithAffinityTemplate(
      const PositionTemplate<Strategy>& position)
      : PositionWithAffinityTemplate(position, TextAffinity::kDefault) {}

  explicit operator bool() const { return IsNotNull(); }

  TextAffinity Affinity() const { return affinity_; }
  const PositionTemplate<Strategy>& GetPosition() const { return position_; }

  // Whether both are null, or both their positions and affinities are the
  // same.
  bool operator==(const PositionWithAffinityTemplate& other) const {
    if (IsNull()) {
      return other.IsNull();
    }
    return affinity_ == other.affinity_ && position_ == other.position_;
  }

  bool IsNotNull() const { return position_.IsNotNull(); }
  bool IsNull() const { return position_.IsNull(); }
  bool IsConnected() const { return position_.IsConnected(); }
  Node* AnchorNode() const { return position_.AnchorNode(); }
  Document* GetDocument() const { return position_.GetDocument(); }

 private:
  PositionTemplate<Strategy> position_;
  TextAffinity affinity_ = TextAffinity::kDefault;
};

extern template class PositionTemplate<EditingStrategy>;
extern template class PositionTemplate<EditingInFlatTreeStrategy>;

// The same place in the other tree. One before or after a node that is not in
// the flat tree is null there, and one in a node whose children are not there
// is after its children.
PositionInFlatTree ToPositionInFlatTree(const Position& position);
Position ToPositionInDomTree(const PositionInFlatTree& position);
PositionInFlatTreeWithAffinity ToPositionInFlatTree(
    const PositionWithAffinity& position);
PositionWithAffinity ToPositionInDomTree(
    const PositionInFlatTreeWithAffinity& position);

}  // namespace mitto

#endif  // MITTO_DOM_POSITION_H_
