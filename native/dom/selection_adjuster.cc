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

#include "mitto/dom/selection_adjuster.h"

#include "base/check.h"
#include "mitto/dom/compare_positions.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/selection_in_dom_tree.h"
#include "mitto/dom/tree_scope.h"
#include "mitto/dom/visible_units.h"

namespace mitto {

namespace {

// `range` as a selection that runs the way that `selection` does.
SelectionInDomTree ComputeAdjustedSelection(const SelectionInDomTree& selection,
                                            const EphemeralRange& range) {
  const Position& start = range.StartPosition();
  const Position& end = range.EndPosition();
  const bool is_anchor_first = selection.IsAnchorFirst();
  if (ComparePositions(start, end) == 0) {
    return SelectionInDomTree::Collapsed(is_anchor_first ? start : end);
  }
  return is_anchor_first ? SelectionInDomTree{start, end}
                         : SelectionInDomTree{end, start};
}

// The end of a range in the tree scope of its start's container, and the start
// in that of its end's. Null where the scope is empty.
Position AdjustPositionForEnd(const Position& current_position,
                              const Node& start_container_node) {
  const Node& tree_scope = TreeScopeOf(start_container_node);
  if (const Node* const ancestor = AncestorInTreeScope(
          tree_scope, current_position.ComputeContainerNode())) {
    return ancestor->IsInclusiveAncestorOf(start_container_node)
               ? Position::AfterNode(*ancestor)
               : Position::BeforeNode(*ancestor);
  }

  if (const Node* const last_child = tree_scope.LastChild()) {
    return Position::AfterNode(*last_child);
  }

  return Position();
}

Position AdjustPositionForStart(const Position& current_position,
                                const Node& end_container_node) {
  const Node& tree_scope = TreeScopeOf(end_container_node);
  if (const Node* const ancestor = AncestorInTreeScope(
          tree_scope, current_position.ComputeContainerNode())) {
    return ancestor->IsInclusiveAncestorOf(end_container_node)
               ? Position::BeforeNode(*ancestor)
               : Position::AfterNode(*ancestor);
  }

  if (const Node* const first_child = tree_scope.FirstChild()) {
    return Position::BeforeNode(*first_child);
  }

  return Position();
}

// Returns the highest ancestor of `start` along the parent chain, so that
// all node in between them including the ancestor have the same
// IsEditable() bit with `start`. Note that it only consider the <body>
// subtree.
const Node& RootBoundaryElementOf(const Node& start) {
  if (IsHTMLElementNamed(start, u"body")) {
    return start;
  }

  const bool is_editable = IsEditable(start);
  const Node* result = &start;
  for (const Node* ancestor = start.ParentNode(); ancestor;
       ancestor = ancestor->ParentNode()) {
    if (IsEditable(*ancestor) != is_editable) {
      break;
    }
    result = ancestor;
    if (IsHTMLElementNamed(*result, u"body")) {
      break;
    }
  }

  return *result;
}

// The focus of `selection`, moved out of what it may not be in.
Position AdjustFocus(const SelectionInDomTree& selection) {
  const Node* const anchor_node = selection.anchor.ComputeContainerNode();
  const Node* const focus_node = selection.focus.ComputeContainerNode();

  // In the same node, no need to adjust.
  if (anchor_node == focus_node) {
    return selection.focus;
  }

  const Node& anchor_rbe = RootBoundaryElementOf(*anchor_node);
  const Node& focus_rbe = RootBoundaryElementOf(*focus_node);

  // In the same RBE, no need to adjust.
  if (&anchor_rbe == &focus_rbe) {
    return selection.focus;
  }

  // `focus_rbe` is not in `anchor_rbe` subtree, in this case, the result
  // should be the first/last position in the `anchor_rbe` subtree.
  if (!anchor_rbe.IsInclusiveAncestorOf(focus_rbe)) {
    return selection.IsAnchorFirst()
               ? Position::LastPositionInNode(anchor_rbe)
               : Position::FirstPositionInNode(anchor_rbe);
  }

  // `focus_rbe` is in `anchor_rbe` subtree. We want to find the last boundary
  // the selection crossed from focus. Which is the highest ancestor node of
  // focus in `anchor_rbe` subtree that RBE(ancestor) != `anchor_rbe`.
  const Node* boundary = &focus_rbe;
  const Node* previous_ancestor = &focus_rbe;
  bool previous_editable = IsEditable(focus_rbe);
  for (const Node* ancestor = focus_rbe.ParentNode(); ancestor;
       ancestor = ancestor->ParentNode()) {
    const bool is_editable = IsEditable(*ancestor);
    if (is_editable != previous_editable) {
      boundary = previous_ancestor;
    }

    if (ancestor == &anchor_rbe || IsHTMLElementNamed(*ancestor, u"body")) {
      break;
    }
    previous_editable = is_editable;
    previous_ancestor = ancestor;
  }

  return selection.IsAnchorFirst() ? Position::BeforeNode(*boundary)
                                   : Position::AfterNode(*boundary);
}

}  // namespace

SelectionInDomTree AdjustSelectionToAvoidCrossingShadowBoundaries(
    const SelectionInDomTree& selection) {
  if (!selection.IsRange()) {
    return selection;
  }

  const EphemeralRange range = selection.ComputeRange();
  const Position& start = range.StartPosition();
  const Position& end = range.EndPosition();
  // TODO(hajimehoshi): Checking the tree scope is wrong when a node is
  // distributed, but we leave it as it is for backward compatibility.
  if (&TreeScopeOf(*start.AnchorNode()) == &TreeScopeOf(*end.AnchorNode())) {
    return ComputeAdjustedSelection(selection, range);
  }

  if (selection.IsAnchorFirst()) {
    const Position adjusted_end =
        AdjustPositionForEnd(end, *start.ComputeContainerNode());
    return ComputeAdjustedSelection(
        selection,
        EphemeralRange(start, adjusted_end.IsNull() ? start : adjusted_end));
  }
  const Position adjusted_start =
      AdjustPositionForStart(start, *end.ComputeContainerNode());
  return ComputeAdjustedSelection(
      selection,
      EphemeralRange(adjusted_start.IsNull() ? end : adjusted_start, end));
}

SelectionInDomTree AdjustSelectionToAvoidCrossingEditingBoundaries(
    const SelectionInDomTree& selection) {
  DCHECK(!selection.IsNone());
  return {selection.anchor, AdjustFocus(selection)};
}

SelectionInDomTree AdjustSelectionType(const SelectionInDomTree& selection) {
  if (selection.IsNone()) {
    return selection;
  }
  const EphemeralRange range = selection.ComputeRange();
  const Position& start = range.StartPosition();
  const Position& end = range.EndPosition();
  Position backward_end_position = MostBackwardCaretPosition(end);
  if (range.IsCollapsed() ||
      // TODO(editing-dev): Consider this canonicalization is really needed.
      MostBackwardCaretPosition(start) == backward_end_position) {
    return SelectionInDomTree::Collapsed(start);
  }
  // "Constrain" the selection to be the smallest equivalent range of
  // nodes. This is a somewhat arbitrary choice, but experience shows that
  // it is useful to make to make the selection "canonical" (if only for
  // purposes of comparing selections). This is an ideal point of the code
  // to do this operation, since all selection changes that result in a
  // RANGE come through here before anyone uses it.
  // TODO(editing-dev): Consider this canonicalization is really needed.
  Position forward_start_position = MostForwardCaretPosition(start);
  // When the start and end of `range` have different editability, and the
  // return value of `CanonicalPositionOf` is null, `VisiblePosition` of
  // `selection` will be a caret. For example, `EndPosition().AnchorNode()` is
  // non-editable and its previous sibling node which is the
  // `StartPosition().AnchorNode()` is editable. In this case, we shouldn't
  // forward/backward the start/end position of `range`.
  // See http://crbug.com/1371268 for more details.
  if (IsEditablePosition(backward_end_position) &&
      CanonicalPositionOf(forward_start_position).IsNull()) {
    forward_start_position = start;
  }
  if (IsEditablePosition(forward_start_position) &&
      CanonicalPositionOf(backward_end_position).IsNull()) {
    backward_end_position = end;
  }
  // After the canonicalization above, the start and end positions may become
  // inverted when the selection crosses editing boundaries in shadow DOM with
  // slotted content. Fall back to the original range positions in this case.
  if (ComparePositions(forward_start_position, backward_end_position) > 0) {
    forward_start_position = start;
    backward_end_position = end;
  }
  const EphemeralRange minimal_range(forward_start_position,
                                     backward_end_position);
  if (minimal_range.IsCollapsed() || selection.IsAnchorFirst()) {
    return {minimal_range.StartPosition(), minimal_range.EndPosition()};
  }
  return {minimal_range.EndPosition(), minimal_range.StartPosition()};
}

}  // namespace mitto
