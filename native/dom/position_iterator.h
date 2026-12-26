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
//
// A walk over the positions of a tree: before and after each node, and between
// the characters of each text that shows.
//
// Blink has two of these, one of which FastPositionIterator, off in Chrome,
// turns on. This is the other, SlowPositionIteratorAlgorithm.
//
// Upstream: third_party/blink/renderer/core/editing/position_iterator.h
// Upstream: third_party/blink/renderer/core/editing/position_iterator.cc

#ifndef MITTO_DOM_POSITION_ITERATOR_H_
#define MITTO_DOM_POSITION_ITERATOR_H_

#include <stddef.h>
#include <stdint.h>

#include <vector>

#include "base/memory/raw_ptr_exclusion.h"
#include "mitto/dom/editing_forward.h"
#include "mitto/dom/position.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class Node;

// A Position iterator with nearly constant-time
// increment, decrement, and several predicates on the Position it is at.
// Conversion from Position is O(n) in the depth.
// Conversion to Position is O(1).
// PositionIteratorAlgorithm must be used without DOM tree change.
template <typename Strategy>
class PositionIteratorAlgorithm {
  CPPGC_STACK_ALLOCATED();

 public:
  explicit PositionIteratorAlgorithm(const PositionTemplate<Strategy>&);

  // Blink's older form of ComputePosition(), which the caret's moves still
  // take: in a leaf, it is an offset in it, where ComputePosition() gives a
  // place before or after it.
  PositionTemplate<Strategy> DeprecatedComputePosition() const;
  PositionTemplate<Strategy> ComputePosition() const;

  // Increment() takes O(1) other than incrementing to a element that has
  // new parent.
  // In the later case, it takes time of O(<number of childlen>) but the case
  // happens at most depth-of-the-tree times over whole tree traversal.
  void Increment();
  // Decrement() takes O(1) other than decrement into new node that has
  // childlen.
  // In the later case, it takes time of O(<number of childlen>).
  void Decrement();

  Node* GetNode() const { return anchor_node_; }

  uint32_t OffsetInTextNode() const;

  bool AtStart() const;
  bool AtEnd() const;
  bool AtStartOfNode() const;
  bool AtEndOfNode() const;

 private:
  static constexpr uint32_t kInvalidOffset = -1;

  RAW_PTR_EXCLUSION Node* anchor_node_ = nullptr;
  // If this is non-null, `Strategy::Parent(*node_after_position_in_anchor_)`
  // is `anchor_node_`.
  RAW_PTR_EXCLUSION Node* node_after_position_in_anchor_ = nullptr;
  // In `offsets_in_anchor_node_`, we push back the offset of each node
  // on the way from the root to `anchor_node_` in its parent, or
  // `kInvalidOffset` until it is needed. The one at `depth_to_anchor_node_` is
  // the offset of `node_after_position_in_anchor_`, if there is one.
  std::vector<uint32_t> offsets_in_anchor_node_;
  size_t depth_to_anchor_node_ = 0;
  // If `node_after_position_in_anchor_` is null, the position is the offset
  // of a leaf, or the end of the children.
  uint32_t offset_in_anchor_ = 0;
};

extern template class PositionIteratorAlgorithm<EditingStrategy>;
extern template class PositionIteratorAlgorithm<EditingInFlatTreeStrategy>;

using PositionIterator = PositionIteratorAlgorithm<EditingStrategy>;
using PositionIteratorInFlatTree =
    PositionIteratorAlgorithm<EditingInFlatTreeStrategy>;

}  // namespace mitto

#endif  // MITTO_DOM_POSITION_ITERATOR_H_
