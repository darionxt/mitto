// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights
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
// Upstream: third_party/blink/renderer/core/editing/position_units.cc
// Upstream: third_party/blink/renderer/core/editing/visible_units.cc

#include "mitto/dom/position_units.h"

#include "base/notreached.h"
#include "mitto/dom/document.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/flat_tree.h"
#include "mitto/dom/node.h"
#include "mitto/dom/node_traversal.h"
#include "mitto/dom/position.h"
#include "mitto/dom/visible_position.h"
#include "mitto/dom/visible_units.h"

namespace mitto {

namespace {

const Element* DocumentElementOf(const PositionInFlatTree& position) {
  return position.IsNotNull() ? position.GetDocument()->DocumentElement()
                              : nullptr;
}

PositionInFlatTree SkipToEndOfEditingBoundary(
    const PositionInFlatTree& position,
    const PositionInFlatTree& anchor) {
  if (position.IsNull()) {
    return position;
  }

  const Node* const highest_root = HighestEditableRoot(anchor);
  const Node* const highest_root_of_position = HighestEditableRoot(position);
  if (highest_root_of_position == highest_root) {
    return position;
  }

  if (!highest_root) {
    return PositionInFlatTree::AfterNode(*highest_root_of_position)
        .ParentAnchoredEquivalent();
  }
  return FirstEditablePositionAfterPositionInRoot(position, *highest_root);
}

PositionInFlatTree SkipToStartOfEditingBoundary(
    const PositionInFlatTree& position,
    const PositionInFlatTree& anchor) {
  if (position.IsNull()) {
    return position;
  }

  const Node* const highest_root = HighestEditableRoot(anchor);
  const Node* const highest_root_of_position = HighestEditableRoot(position);
  if (highest_root_of_position == highest_root) {
    return position;
  }

  if (!highest_root) {
    return PreviousVisuallyDistinctCandidate(
        PositionInFlatTree::BeforeNode(*highest_root_of_position)
            .ParentAnchoredEquivalent());
  }
  return LastEditablePositionBeforePositionInRoot(position, *highest_root);
}

}  // namespace

PositionInFlatTreeWithAffinity NextPositionOf(
    const PositionInFlatTreeWithAffinity& position,
    EditingBoundaryCrossingRule rule) {
  const PositionInFlatTreeWithAffinity next = CreateVisiblePosition(
      NextVisuallyDistinctCandidate(position.GetPosition(), rule),
      position.Affinity());
  switch (rule) {
    case EditingBoundaryCrossingRule::kCanCross:
      return next;
    case EditingBoundaryCrossingRule::kCannotCross:
      return CreateVisiblePosition(
          AdjustForwardPositionToAvoidCrossingEditingBoundaries(
              next.GetPosition(), position.GetPosition()));
    case EditingBoundaryCrossingRule::kCanSkipOver:
      return CreateVisiblePosition(SkipToEndOfEditingBoundary(
          next.GetPosition(), position.GetPosition()));
  }
  NOTREACHED();
}

PositionWithAffinity NextPositionOf(const PositionWithAffinity& position) {
  return CreateVisiblePosition(
      NextVisuallyDistinctCandidate(position.GetPosition(),
                                    EditingBoundaryCrossingRule::kCanCross),
      position.Affinity());
}

PositionInFlatTreeWithAffinity PreviousPositionOf(
    const PositionInFlatTree& position,
    EditingBoundaryCrossingRule rule) {
  const PositionInFlatTree previous_position =
      PreviousVisuallyDistinctCandidate(position, rule);
  // return null visible position if there is no previous visible position
  if (previous_position.AtStartOfTree()) {
    return PositionInFlatTreeWithAffinity();
  }

  // we should always be able to make the affinity downstream, because going
  // previous from an upstream position can never yield another upstream
  // position (unless line wrap length is 0!).
  const PositionInFlatTreeWithAffinity previous =
      CreateVisiblePosition(previous_position);
  if (previous.GetPosition() == position) {
    return PositionInFlatTreeWithAffinity();
  }
  switch (rule) {
    case EditingBoundaryCrossingRule::kCanCross:
      return previous;
    case EditingBoundaryCrossingRule::kCannotCross:
      return CreateVisiblePosition(
          AdjustBackwardPositionToAvoidCrossingEditingBoundaries(
              previous.GetPosition(), position));
    case EditingBoundaryCrossingRule::kCanSkipOver:
      return CreateVisiblePosition(
          SkipToStartOfEditingBoundary(previous.GetPosition(), position));
  }
  NOTREACHED();
}

PositionInFlatTree AdjustForwardPositionToAvoidCrossingEditingBoundaries(
    const PositionInFlatTree& position,
    const PositionInFlatTree& anchor) {
  if (position.IsNull()) {
    return position;
  }

  const Node* const highest_root = HighestEditableRoot(anchor);

  if (highest_root &&
      !NodeTraversal::IsDescendantOf(*position.AnchorNode(), *highest_root)) {
    // Return last position in node if `position` is not somewhere inside the
    // editable region containing this position
    const Node& last_editable = *anchor.ComputeContainerNode();
    if (last_editable.IsTextNode()) {
      const auto last_position =
          PositionInFlatTree::LastPositionInNode(last_editable);
      if (anchor != last_position) {
        return last_position;
      }
    }
    return PositionInFlatTree();
  }

  // Return `position` itself if the two are from the very same editable region,
  // or both are non-editable
  // TODO(yosin) In the non-editable case, just because the new position is
  // non-editable doesn't mean movement to it is allowed.
  if (HighestEditableRoot(position) == highest_root) {
    return position;
  }

  // Returns the last position in the highest non-editable ancestor of `anchor`.
  if (!highest_root) {
    const Node* last_non_editable = anchor.ComputeContainerNode();
    for (const Node* ancestor = FlatTreeTraversal::Parent(*last_non_editable);
         ancestor; ancestor = FlatTreeTraversal::Parent(*ancestor)) {
      if (IsEditable(*ancestor)) {
        return PositionInFlatTree::LastPositionInNode(*last_non_editable);
      }
      last_non_editable = ancestor;
    }
    return PositionInFlatTree();
  }

  // Return the next position after `position` that is in the same editable
  // region as this position
  return FirstEditablePositionAfterPositionInRoot(position, *highest_root);
}

PositionInFlatTree AdjustBackwardPositionToAvoidCrossingEditingBoundaries(
    const PositionInFlatTree& position,
    const PositionInFlatTree& anchor) {
  if (position.IsNull()) {
    return position;
  }

  const Node* const highest_root = HighestEditableRoot(anchor);

  // Return first position in the anchor's text node if `position` is not
  // somewhere inside the editable region containing this position.
  if (highest_root &&
      !highest_root->IsInclusiveAncestorOf(*position.AnchorNode())) {
    const Node& first_editable = *anchor.ComputeContainerNode();
    if (first_editable.IsTextNode()) {
      const auto first_position =
          PositionInFlatTree::FirstPositionInNode(first_editable);
      if (anchor != first_position) {
        return first_position;
      }
    }
    return PositionInFlatTree();
  }

  // Return `position` itself if the two are from the very same editable region,
  // or both are non-editable
  // TODO(yosin) In the non-editable case, just because the new position is
  // non-editable doesn't mean movement to it is allowed.
  if (HighestEditableRoot(position) == highest_root) {
    return position;
  }

  // Return empty position if this position is non-editable, but `position` is
  // editable.
  // TODO(yosin) Move to the previous non-editable region.
  if (!highest_root) {
    return PositionInFlatTree();
  }

  // Return the last position before `position` that is in the same editable
  // region as this position
  return LastEditablePositionBeforePositionInRoot(position, *highest_root);
}

PositionInFlatTree StartOfDocument(const PositionInFlatTree& position) {
  const Element* const element = DocumentElementOf(position);
  return element ? PositionInFlatTree::FirstPositionInNode(*element)
                 : PositionInFlatTree();
}

PositionInFlatTree EndOfDocument(const PositionInFlatTree& position) {
  const Element* const element = DocumentElementOf(position);
  return element ? PositionInFlatTree::LastPositionInNode(*element)
                 : PositionInFlatTree();
}

PositionInFlatTree StartOfEditableContent(const PositionInFlatTree& position) {
  const Node* const highest_root = HighestEditableRoot(position);
  return highest_root ? PositionInFlatTree::FirstPositionInNode(*highest_root)
                      : PositionInFlatTree();
}

PositionInFlatTree EndOfEditableContent(const PositionInFlatTree& position) {
  const Node* const highest_root = HighestEditableRoot(position);
  return highest_root ? PositionInFlatTree::LastPositionInNode(*highest_root)
                      : PositionInFlatTree();
}

}  // namespace mitto
