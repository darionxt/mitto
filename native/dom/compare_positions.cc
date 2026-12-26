// Copyright (C) 2004, 2005, 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2006, 2008 Apple Inc. All rights reserved.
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

#include "mitto/dom/compare_positions.h"

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/dom/editing_strategy.h"
#include "mitto/dom/flat_tree.h"
#include "mitto/dom/node.h"
#include "mitto/dom/node_traversal.h"
#include "mitto/dom/position.h"
#include "mitto/dom/tree_scope.h"

namespace mitto {

namespace {

// Returns the child node in `parent` if `parent` is one of ancestors of
// `node`, otherwise null.
// See https://dom.spec.whatwg.org/#boundary-points
template <typename Traversal>
const Node* FindChildInAncestors(const Node& node, const Node& parent) {
  DCHECK_NE(&node, &parent);
  const Node* candidate = &node;
  for (const Node* ancestor = Traversal::Parent(node); ancestor;
       ancestor = Traversal::Parent(*ancestor)) {
    if (ancestor == &parent) {
      return candidate;
    }
    candidate = ancestor;
  }
  return nullptr;
}

template <typename Traversal>
int16_t ComparePoints(const Node& container_a,
                      uint32_t offset_a,
                      const Node& container_b,
                      uint32_t offset_b,
                      bool* disconnected) {
  if (disconnected) {
    *disconnected = false;
  }

  // see DOM2 traversal & range section 2.5

  // Case 1: both points have the same container
  if (&container_a == &container_b) {
    if (offset_a == offset_b) {
      return 0;
    }
    return offset_a < offset_b ? -1 : 1;
  }

  // Case 2: node C (container B or an ancestor) is a child node of A. A point
  // right before C comes before what is in C.
  if (const Node* const child =
          FindChildInAncestors<Traversal>(container_b, container_a)) {
    return offset_a <= Traversal::Index(*child) ? -1 : 1;
  }

  // Case 3: node C (container A or an ancestor) is a child node of B.
  if (const Node* const child =
          FindChildInAncestors<Traversal>(container_a, container_b)) {
    return offset_b <= Traversal::Index(*child) ? 1 : -1;
  }

  // case 4: containers A & B are siblings, or children of siblings
  const Node* const common_ancestor =
      Traversal::CommonAncestor(container_a, container_b);
  if (!common_ancestor) {
    if (disconnected) {
      *disconnected = true;
    }
    return 0;
  }
  const Node* const child_a =
      FindChildInAncestors<Traversal>(container_a, *common_ancestor);
  const Node* const child_b =
      FindChildInAncestors<Traversal>(container_b, *common_ancestor);
  return Traversal::Index(*child_a) < Traversal::Index(*child_b) ? -1 : 1;
}

uint32_t OffsetInContainerNodeOf(const Position& position) {
  return position.IsOffsetInAnchor() ? position.OffsetInContainerNode()
                                     : position.ComputeOffsetInContainerNode();
}

}  // namespace

int16_t ComparePositionsInDomTree(const Node& container_a,
                                  uint32_t offset_a,
                                  const Node& container_b,
                                  uint32_t offset_b,
                                  bool* disconnected) {
  return ComparePoints<NodeTraversal>(container_a, offset_a, container_b,
                                      offset_b, disconnected);
}

int16_t ComparePositions(const Position& position_a,
                         const Position& position_b) {
  DCHECK(position_a.IsNotNull());
  DCHECK(position_b.IsNotNull());

  Node* const container_a = position_a.ComputeContainerNode();
  Node* const container_b = position_b.ComputeContainerNode();
  // One before or after a node that has lost its parent has no container.
  if (!container_a || !container_b) {
    return 0;
  }
  const Node* const common_scope = CommonAncestorTreeScope(
      TreeScopeOf(*container_a), TreeScopeOf(*container_b));
  if (!common_scope) {
    return 0;
  }

  Node* const node_a = AncestorInTreeScope(*common_scope, container_a);
  DCHECK(node_a);
  const bool has_descendant_a = node_a != container_a;
  Node* const node_b = AncestorInTreeScope(*common_scope, container_b);
  DCHECK(node_b);
  const bool has_descendant_b = node_b != container_b;

  int16_t bias = 0;
  if (node_a == node_b) {
    if (has_descendant_a) {
      bias = 1;
    } else if (has_descendant_b) {
      bias = -1;
    }
  }

  const int16_t result = ComparePositionsInDomTree(
      *node_a, has_descendant_a ? 0 : OffsetInContainerNodeOf(position_a),
      *node_b, has_descendant_b ? 0 : OffsetInContainerNodeOf(position_b),
      /*disconnected=*/nullptr);
  return result ? result : bias;
}

int16_t ComparePositions(const PositionInFlatTree& position_a,
                         const PositionInFlatTree& position_b) {
  DCHECK(position_a.IsNotNull());
  DCHECK(position_b.IsNotNull());

  const Node* const container_a = position_a.ComputeContainerNode();
  const Node* const container_b = position_b.ComputeContainerNode();
  if (!container_a || !container_b) {
    return 0;
  }
  return ComparePoints<FlatTreeTraversal>(
      *container_a, position_a.ComputeOffsetInContainerNode(), *container_b,
      position_b.ComputeOffsetInContainerNode(), /*disconnected=*/nullptr);
}

}  // namespace mitto
