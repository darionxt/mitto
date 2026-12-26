// Copyright (C) 2007, 2008 Apple Inc. All rights reserved.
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

#include "mitto/dom/position_iterator.h"

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/dom/editing_strategy.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/node.h"

namespace mitto {

namespace {

// TODO(editing-dev): We should replace usages of `HasChildren()` in
// `PositionIterator` to `ShouldTraverseChildren()`.
template <typename Strategy>
bool ShouldTraverseChildren(const Node& node) {
  return Strategy::HasChildren(node) && !IsUserSelectContain(node);
}

template <typename Strategy>
uint32_t LastOffsetForPositionIterator(const Node& node) {
  return IsUserSelectContain(node) ? 1 : Strategy::LastOffsetForEditing(node);
}

// TODO(editing-dev): We should replace usages of `Parent()` in
// `PositionIterator` to `SelectableParentOf()`.
template <typename Strategy>
Node* SelectableParentOf(const Node& node) {
  Node* const parent = Strategy::Parent(node);
  return parent && !IsUserSelectContain(*parent) ? parent : nullptr;
}

}  // namespace

template <typename Strategy>
PositionIteratorAlgorithm<Strategy>::PositionIteratorAlgorithm(
    const PositionTemplate<Strategy>& position) {
  if (position.IsNull()) {
    return;
  }
  anchor_node_ = position.AnchorNode();
  const uint32_t offset_in_anchor = position.ComputeEditingOffset();

  node_after_position_in_anchor_ =
      Strategy::ChildAt(*anchor_node_, offset_in_anchor);
  offset_in_anchor_ = node_after_position_in_anchor_ ? 0 : offset_in_anchor;

  for (const Node* node = SelectableParentOf<Strategy>(*anchor_node_); node;
       node = SelectableParentOf<Strategy>(*node)) {
    // Each of `offsets_in_anchor_node_` should be an index of node in
    // parent, but delay to calculate the index until it is needed for
    // performance.
    offsets_in_anchor_node_.push_back(kInvalidOffset);
    ++depth_to_anchor_node_;
  }
  if (node_after_position_in_anchor_) {
    offsets_in_anchor_node_.push_back(offset_in_anchor);
  }
}

template <typename Strategy>
PositionTemplate<Strategy>
PositionIteratorAlgorithm<Strategy>::DeprecatedComputePosition() const {
  if (node_after_position_in_anchor_) {
    DCHECK(anchor_node_);
    DCHECK_EQ(Strategy::Parent(*node_after_position_in_anchor_), anchor_node_);
    DCHECK_NE(offsets_in_anchor_node_[depth_to_anchor_node_], kInvalidOffset);
    // FIXME: This check is inadaquete because any ancestor could be ignored by
    // editing
    if (EditingIgnoresContent(*anchor_node_)) {
      return PositionTemplate<Strategy>::BeforeNode(*anchor_node_);
    }
    return PositionTemplate<Strategy>(
        anchor_node_, offsets_in_anchor_node_[depth_to_anchor_node_]);
  }
  if (!anchor_node_) {
    return PositionTemplate<Strategy>();
  }
  if (Strategy::HasChildren(*anchor_node_)) {
    return PositionTemplate<Strategy>::LastPositionInOrAfterNode(*anchor_node_);
  }
  return PositionTemplate<Strategy>::EditingPositionOf(anchor_node_,
                                                       offset_in_anchor_);
}

template <typename Strategy>
PositionTemplate<Strategy>
PositionIteratorAlgorithm<Strategy>::ComputePosition() const {
  // Assume that we have the following DOM tree:
  // A
  // |-B
  // | |-E
  // | +-F
  // |
  // |-C
  // +-D
  //   |-G
  //   +-H
  if (node_after_position_in_anchor_) {
    // For example, position is before E, F.
    DCHECK(anchor_node_);
    DCHECK_EQ(Strategy::Parent(*node_after_position_in_anchor_), anchor_node_);
    DCHECK_NE(offsets_in_anchor_node_[depth_to_anchor_node_], kInvalidOffset);
    return PositionTemplate<Strategy>(
        anchor_node_, offsets_in_anchor_node_[depth_to_anchor_node_]);
  }
  if (!anchor_node_) {
    return PositionTemplate<Strategy>();
  }
  if (ShouldTraverseChildren<Strategy>(*anchor_node_)) {
    // For example, position is the end of B.
    return PositionTemplate<Strategy>::LastPositionInOrAfterNode(*anchor_node_);
  }
  if (anchor_node_->IsTextNode()) {
    return PositionTemplate<Strategy>(anchor_node_, offset_in_anchor_);
  }
  // For example, position is after or before G.
  return offset_in_anchor_
             ? PositionTemplate<Strategy>::AfterNode(*anchor_node_)
             : PositionTemplate<Strategy>::BeforeNode(*anchor_node_);
}

template <typename Strategy>
void PositionIteratorAlgorithm<Strategy>::Increment() {
  if (!anchor_node_) {
    return;
  }

  // Assume that we have the following DOM tree:
  // A
  // |-B
  // | |-E
  // | +-F
  // |
  // |-C
  // +-D
  //   |-G
  //   +-H
  // Let `anchor` as `anchor_node_` and
  // `child` as `node_after_position_in_anchor_`.
  if (node_after_position_in_anchor_) {
    // Case #1: Move to position before the first child of
    // `node_after_position_in_anchor_`.
    // This is a point just before `child`.
    // Let `anchor` is A and `child` is B,
    // then next `anchor` is B and `child` is E.
    anchor_node_ = node_after_position_in_anchor_;
    node_after_position_in_anchor_ =
        ShouldTraverseChildren<Strategy>(*anchor_node_)
            ? Strategy::FirstChild(*anchor_node_)
            : nullptr;
    offset_in_anchor_ = 0;
    // Increment depth intializing with 0.
    ++depth_to_anchor_node_;
    if (depth_to_anchor_node_ == offsets_in_anchor_node_.size()) {
      offsets_in_anchor_node_.push_back(0);
    } else {
      offsets_in_anchor_node_[depth_to_anchor_node_] = 0;
    }
    return;
  }

  if (anchor_node_->GetLayoutObject() &&
      !ShouldTraverseChildren<Strategy>(*anchor_node_) &&
      offset_in_anchor_ <
          LastOffsetForPositionIterator<Strategy>(*anchor_node_)) {
    // Case #2. This is the next of Case #1 or #2 itself.
    // Position is (`anchor`, `offset_in_anchor_`).
    // In this case `anchor` is a leaf(E,F,C,G or H) and
    // `offset_in_anchor_` is not on the end of `anchor`.
    // Then just increment `offset_in_anchor_`.
    offset_in_anchor_ =
        NextGraphemeBoundaryOf(*anchor_node_, offset_in_anchor_);
    return;
  }

  // Case #3. This is the next of Case #2 or #3.
  // Position is the end of `anchor`.
  // 3-a. If `anchor` has next sibling (let E),
  //      next `anchor` is B and `child` is F (next is Case #1.)
  // 3-b. If `anchor` doesn't have next sibling (let F),
  //      next `anchor` is B and `child` is null. (next is Case #3.)
  node_after_position_in_anchor_ = anchor_node_;
  anchor_node_ = SelectableParentOf<Strategy>(*node_after_position_in_anchor_);
  if (!anchor_node_) {
    return;
  }
  DCHECK_GT(depth_to_anchor_node_, 0u);
  --depth_to_anchor_node_;
  // Increment offset of `child` or initialize if it have never been
  // used.
  uint32_t& offset = offsets_in_anchor_node_[depth_to_anchor_node_];
  offset = offset == kInvalidOffset
               ? Strategy::Index(*node_after_position_in_anchor_) + 1
               : offset + 1;
  node_after_position_in_anchor_ =
      Strategy::NextSibling(*node_after_position_in_anchor_);
  offset_in_anchor_ = offset;
}

template <typename Strategy>
void PositionIteratorAlgorithm<Strategy>::Decrement() {
  if (!anchor_node_) {
    return;
  }

  // Assume that we have the following DOM tree:
  // A
  // |-B
  // | |-E
  // | +-F
  // |
  // |-C
  // +-D
  //   |-G
  //   +-H
  // Let `anchor` as `anchor_node_` and
  // `child` as `node_after_position_in_anchor_`.
  // Decrement() is complex but logically reverse of Increment(), of course:)
  if (node_after_position_in_anchor_) {
    anchor_node_ = Strategy::PreviousSibling(*node_after_position_in_anchor_);
    if (anchor_node_) {
      // Case #1-a. This is a revese of Increment()::Case#3-a.
      // `child` has a previous sibling.
      // Let `anchor` is B and `child` is F,
      // next `anchor` is E and `child` is null.
      node_after_position_in_anchor_ = nullptr;
      offset_in_anchor_ =
          ShouldTraverseChildren<Strategy>(*anchor_node_)
              ? 0
              : LastOffsetForPositionIterator<Strategy>(*anchor_node_);
      // Decrement offset of `child`, which has one.
      DCHECK_NE(offsets_in_anchor_node_[depth_to_anchor_node_], kInvalidOffset);
      --offsets_in_anchor_node_[depth_to_anchor_node_];
      // Increment depth intializing with last offset.
      ++depth_to_anchor_node_;
      if (depth_to_anchor_node_ >= offsets_in_anchor_node_.size()) {
        offsets_in_anchor_node_.push_back(offset_in_anchor_);
      } else {
        offsets_in_anchor_node_[depth_to_anchor_node_] = offset_in_anchor_;
      }
      return;
    }

    // Case #1-b. This is a revese of Increment()::Case#1.
    // `child` doesn't have a previous sibling.
    // Let `anchor` is B and `child` is E,
    // next `anchor` is A and `child` is B.
    node_after_position_in_anchor_ =
        Strategy::Parent(*node_after_position_in_anchor_);
    anchor_node_ =
        SelectableParentOf<Strategy>(*node_after_position_in_anchor_);
    if (!anchor_node_) {
      return;
    }
    offset_in_anchor_ = 0;
    // Decrement depth and intialize if needs.
    DCHECK_GT(depth_to_anchor_node_, 0u);
    --depth_to_anchor_node_;
    uint32_t& offset = offsets_in_anchor_node_[depth_to_anchor_node_];
    if (offset == kInvalidOffset) {
      offset = Strategy::Index(*node_after_position_in_anchor_);
    }
    return;
  }

  if (ShouldTraverseChildren<Strategy>(*anchor_node_)) {
    // Case #2. This is a reverse of Increment()::Case#3-b.
    // Let `anchor` is B, next `anchor` is F.
    anchor_node_ = Strategy::LastChild(*anchor_node_);
    offset_in_anchor_ =
        ShouldTraverseChildren<Strategy>(*anchor_node_)
            ? 0
            : LastOffsetForPositionIterator<Strategy>(*anchor_node_);
    // Decrement depth initializing with -1 because
    // `node_after_position_in_anchor_` is null so still unneeded.
    if (depth_to_anchor_node_ >= offsets_in_anchor_node_.size()) {
      offsets_in_anchor_node_.push_back(kInvalidOffset);
    } else {
      offsets_in_anchor_node_[depth_to_anchor_node_] = kInvalidOffset;
    }
    ++depth_to_anchor_node_;
    return;
  }

  if (offset_in_anchor_ && anchor_node_->GetLayoutObject()) {
    // Case #3-a. This is a reverse of Increment()::Case#2.
    // In this case `anchor` is a leaf(E,F,C,G or H) and
    // `offset_in_anchor_` is not on the beginning of `anchor`.
    // Then just decrement `offset_in_anchor_`.
    offset_in_anchor_ =
        PreviousGraphemeBoundaryOf(*anchor_node_, offset_in_anchor_);
    return;
  }

  // Case #3-b. This is a reverse of Increment()::Case#1.
  // In this case `anchor` is a leaf(E,F,C,G or H) and
  // `offset_in_anchor_` is on the beginning of `anchor`.
  // Let `anchor` is E,
  // next `anchor` is B and `child` is E.
  node_after_position_in_anchor_ = anchor_node_;
  anchor_node_ = SelectableParentOf<Strategy>(*anchor_node_);
  if (!anchor_node_) {
    return;
  }
  DCHECK_GT(depth_to_anchor_node_, 0u);
  --depth_to_anchor_node_;
  uint32_t& offset = offsets_in_anchor_node_[depth_to_anchor_node_];
  if (offset != kInvalidOffset) {
    return;
  }
  offset = Strategy::Index(*node_after_position_in_anchor_);
  offset_in_anchor_ = offset;
}

template <typename Strategy>
uint32_t PositionIteratorAlgorithm<Strategy>::OffsetInTextNode() const {
  DCHECK(anchor_node_->IsTextNode());
  return offset_in_anchor_;
}

template <typename Strategy>
bool PositionIteratorAlgorithm<Strategy>::AtStart() const {
  if (!anchor_node_) {
    return true;
  }
  if (Strategy::Parent(*anchor_node_)) {
    return false;
  }
  return (!Strategy::HasChildren(*anchor_node_) && !offset_in_anchor_) ||
         (node_after_position_in_anchor_ &&
          !Strategy::PreviousSibling(*node_after_position_in_anchor_));
}

template <typename Strategy>
bool PositionIteratorAlgorithm<Strategy>::AtEnd() const {
  if (!anchor_node_) {
    return true;
  }
  if (node_after_position_in_anchor_) {
    return false;
  }
  return !Strategy::Parent(*anchor_node_) &&
         (Strategy::HasChildren(*anchor_node_) ||
          offset_in_anchor_ >= Strategy::LastOffsetForEditing(*anchor_node_));
}

template <typename Strategy>
bool PositionIteratorAlgorithm<Strategy>::AtStartOfNode() const {
  if (!anchor_node_) {
    return true;
  }
  if (!node_after_position_in_anchor_) {
    return !ShouldTraverseChildren<Strategy>(*anchor_node_) &&
           !offset_in_anchor_;
  }
  return !Strategy::PreviousSibling(*node_after_position_in_anchor_);
}

template <typename Strategy>
bool PositionIteratorAlgorithm<Strategy>::AtEndOfNode() const {
  if (!anchor_node_) {
    return true;
  }
  if (node_after_position_in_anchor_) {
    return false;
  }
  return Strategy::HasChildren(*anchor_node_) ||
         offset_in_anchor_ >= Strategy::LastOffsetForEditing(*anchor_node_);
}

template class PositionIteratorAlgorithm<EditingStrategy>;
template class PositionIteratorAlgorithm<EditingInFlatTreeStrategy>;

}  // namespace mitto
