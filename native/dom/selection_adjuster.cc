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
#include "mitto/dom/editing_strategy.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/flat_tree.h"
#include "mitto/dom/html_slot_element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/tree_scope.h"
#include "mitto/dom/visible_units.h"

namespace mitto {

namespace {

// `range` as a selection that runs the way that `selection` does.
template <typename Strategy>
SelectionTemplate<Strategy> ComputeAdjustedSelection(
    const SelectionTemplate<Strategy>& selection,
    const EphemeralRangeTemplate<Strategy>& range) {
  const PositionTemplate<Strategy>& start = range.StartPosition();
  const PositionTemplate<Strategy>& end = range.EndPosition();
  const bool is_anchor_first = selection.IsAnchorFirst();
  if (ComparePositions(start, end) == 0) {
    return SelectionTemplate<Strategy>::Collapsed(is_anchor_first ? start
                                                                  : end);
  }
  return is_anchor_first ? SelectionTemplate<Strategy>{start, end}
                         : SelectionTemplate<Strategy>{end, start};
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

// Whether the ends of `range` are in two tree scopes.
// TODO(hajimehoshi): Checking the tree scope is wrong when a node is
// distributed, but we leave it as it is for backward compatibility.
bool IsCrossingShadowBoundaries(const EphemeralRange& range) {
  return &TreeScopeOf(*range.StartPosition().AnchorNode()) !=
         &TreeScopeOf(*range.EndPosition().AnchorNode());
}

Position AdjustStartToAvoidCrossingShadowBoundaries(
    const EphemeralRange& range) {
  return IsCrossingShadowBoundaries(range)
             ? AdjustPositionForStart(
                   range.StartPosition(),
                   *range.EndPosition().ComputeContainerNode())
             : range.StartPosition();
}

Position AdjustEndToAvoidCrossingShadowBoundaries(const EphemeralRange& range) {
  return IsCrossingShadowBoundaries(range)
             ? AdjustPositionForEnd(
                   range.EndPosition(),
                   *range.StartPosition().ComputeContainerNode())
             : range.EndPosition();
}

// In the flat tree a selection crosses shadow boundaries freely, but for those
// of the elements that keep a selection to themselves (IsUserSelectContain()).

bool IsEnclosedBy(const PositionInFlatTree& position, const Node& node) {
  const Node& anchor_node = *position.AnchorNode();
  if (&anchor_node == &node) {
    return !position.IsAfterAnchor() && !position.IsBeforeAnchor();
  }
  return FlatTreeTraversal::IsDescendantOf(anchor_node, node);
}

// The shadow host around `position` that keeps a selection to itself, or null.
// `node` is the first or last node of the range that `position` ends.
const Node* EnclosingContainingHost(const PositionInFlatTree& position,
                                    const Node* node) {
  while (node && !(node->IsElementNode() &&
                   static_cast<const Element*>(node)->GetShadowRoot())) {
    node = FlatTreeTraversal::Parent(*node);
  }
  return node && IsEnclosedBy(position, *node) && IsUserSelectContain(*node)
             ? node
             : nullptr;
}

const Node* HostOfStart(const EphemeralRangeInFlatTree& range) {
  const PositionInFlatTree& start = range.StartPosition();
  return EnclosingContainingHost(start, start.NodeAsRangeFirstNode());
}

const Node* HostOfEnd(const EphemeralRangeInFlatTree& range) {
  const PositionInFlatTree& end = range.EndPosition();
  return EnclosingContainingHost(end, end.NodeAsRangeLastNode());
}

PositionInFlatTree AdjustStartToAvoidCrossingShadowBoundaries(
    const EphemeralRangeInFlatTree& range) {
  const PositionInFlatTree& start = range.StartPosition();
  const Node* const start_host = HostOfStart(range);
  const Node* const end_host = HostOfEnd(range);
  if (start_host == end_host) {
    return start;
  }
  const Node& host = end_host ? *end_host : *start_host;
  if (IsEnclosedBy(start, host)) {
    return start.IsBeforeChildren() ? PositionInFlatTree::BeforeNode(host)
                                    : PositionInFlatTree::AfterNode(host);
  }
  // We use the first child's before instead of before all children for backward
  // compatibility. The positions are same but the anchors would be different,
  // and selection painting uses anchor nodes.
  const Node* const first_child = FlatTreeTraversal::FirstChild(host);
  return first_child ? PositionInFlatTree::BeforeNode(*first_child)
                     : PositionInFlatTree();
}

PositionInFlatTree AdjustEndToAvoidCrossingShadowBoundaries(
    const EphemeralRangeInFlatTree& range) {
  const PositionInFlatTree& end = range.EndPosition();
  const Node* const start_host = HostOfStart(range);
  const Node* const end_host = HostOfEnd(range);
  if (start_host == end_host) {
    return end;
  }
  const Node& host = start_host ? *start_host : *end_host;
  if (IsEnclosedBy(end, host)) {
    return end.IsAfterChildren() ? PositionInFlatTree::AfterNode(host)
                                 : PositionInFlatTree::BeforeNode(host);
  }
  const Node* const last_child = FlatTreeTraversal::LastChild(host);
  return last_child ? PositionInFlatTree::AfterNode(*last_child)
                    : PositionInFlatTree();
}

template <typename Strategy>
SelectionTemplate<Strategy> AdjustSelectionToShadowBoundaries(
    const SelectionTemplate<Strategy>& selection) {
  if (!selection.IsRange()) {
    return selection;
  }

  const EphemeralRangeTemplate<Strategy> range = selection.ComputeRange();
  const PositionTemplate<Strategy>& start = range.StartPosition();
  const PositionTemplate<Strategy>& end = range.EndPosition();
  if (selection.IsAnchorFirst()) {
    const PositionTemplate<Strategy> adjusted_end =
        AdjustEndToAvoidCrossingShadowBoundaries(range);
    return ComputeAdjustedSelection(
        selection, EphemeralRangeTemplate<Strategy>(
                       start, adjusted_end.IsNull() ? start : adjusted_end));
  }
  const PositionTemplate<Strategy> adjusted_start =
      AdjustStartToAvoidCrossingShadowBoundaries(range);
  return ComputeAdjustedSelection(
      selection, EphemeralRangeTemplate<Strategy>(
                     adjusted_start.IsNull() ? end : adjusted_start, end));
}

// Whether a selection crosses an editing boundary where it goes from `node`, a
// child of `ancestor`, to `ancestor`.
template <typename Strategy>
bool IsEditingBoundary(const Node& ancestor,
                       const Node& node,
                       bool is_node_editable);

template <>
bool IsEditingBoundary<EditingStrategy>(const Node& ancestor,
                                        const Node& node,
                                        bool is_node_editable) {
  return IsEditable(ancestor) != is_node_editable;
}

template <>
bool IsEditingBoundary<EditingInFlatTreeStrategy>(const Node& ancestor,
                                                  const Node& node,
                                                  bool is_node_editable) {
  const bool is_child_in_dom_tree = node.ParentNode() == &ancestor;
  // SelectionEditingBoundarySlottedContent: a slot only carries the nodes that
  // it takes, which are not its children in the DOM's tree. Entering the slot
  // from one of them doesn't change the editing host.
  if (!is_child_in_dom_tree && IsHTMLElementNamed(ancestor, u"slot")) {
    return false;
  }
  // We want to treat a shadow host as not editable if `node` is in its shadow
  // tree. But the nodes that a slot takes belong to the host's editing host, so
  // leaving the slot up into the host is not a boundary.
  if (!is_child_in_dom_tree && is_node_editable &&
      !(IsHTMLElementNamed(node, u"slot") &&
        !static_cast<const HTMLSlotElement&>(node).AssignedNodes().empty())) {
    return true;
  }
  return IsEditable(ancestor) != is_node_editable;
}

// Returns the highest ancestor of `start` along the parent chain, so that
// all node in between them including the ancestor have the same
// IsEditable() bit with `start`. Note that it only consider the <body>
// subtree.
template <typename Strategy>
const Node& RootBoundaryElementOf(const Node& start) {
  if (IsHTMLElementNamed(start, u"body")) {
    return start;
  }

  const bool is_editable = IsEditable(start);
  const Node* result = &start;
  for (const Node* ancestor = Strategy::Parent(start); ancestor;
       ancestor = Strategy::Parent(*ancestor)) {
    if (IsEditingBoundary<Strategy>(*ancestor, *result, is_editable)) {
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
template <typename Strategy>
PositionTemplate<Strategy> AdjustFocus(
    const SelectionTemplate<Strategy>& selection) {
  const Node* const anchor_node = selection.anchor.ComputeContainerNode();
  const Node* const focus_node = selection.focus.ComputeContainerNode();

  // In the same node, no need to adjust.
  if (anchor_node == focus_node) {
    return selection.focus;
  }

  const Node& anchor_rbe = RootBoundaryElementOf<Strategy>(*anchor_node);
  const Node& focus_rbe = RootBoundaryElementOf<Strategy>(*focus_node);

  // In the same RBE, no need to adjust.
  if (&anchor_rbe == &focus_rbe) {
    return selection.focus;
  }

  // `focus_rbe` is not in `anchor_rbe` subtree, in this case, the result
  // should be the first/last position in the `anchor_rbe` subtree.
  if (!Strategy::IsDescendantOf(focus_rbe, anchor_rbe)) {
    return selection.IsAnchorFirst()
               ? PositionTemplate<Strategy>::LastPositionInNode(anchor_rbe)
               : PositionTemplate<Strategy>::FirstPositionInNode(anchor_rbe);
  }

  // `focus_rbe` is in `anchor_rbe` subtree. We want to find the last boundary
  // the selection crossed from focus. Which is the highest ancestor node of
  // focus in `anchor_rbe` subtree that RBE(ancestor) != `anchor_rbe`.
  const Node* boundary = &focus_rbe;
  const Node* previous_ancestor = &focus_rbe;
  bool previous_editable = IsEditable(focus_rbe);
  for (const Node* ancestor = Strategy::Parent(focus_rbe); ancestor;
       ancestor = Strategy::Parent(*ancestor)) {
    if (IsEditingBoundary<Strategy>(*ancestor, *previous_ancestor,
                                    previous_editable)) {
      boundary = previous_ancestor;
    }

    if (ancestor == &anchor_rbe || IsHTMLElementNamed(*ancestor, u"body")) {
      break;
    }
    previous_editable = IsEditable(*ancestor);
    previous_ancestor = ancestor;
  }

  return selection.IsAnchorFirst()
             ? PositionTemplate<Strategy>::BeforeNode(*boundary)
             : PositionTemplate<Strategy>::AfterNode(*boundary);
}

template <typename Strategy>
SelectionTemplate<Strategy> AdjustType(
    const SelectionTemplate<Strategy>& selection) {
  if (selection.IsNone()) {
    return selection;
  }
  const EphemeralRangeTemplate<Strategy> range = selection.ComputeRange();
  const PositionTemplate<Strategy>& start = range.StartPosition();
  const PositionTemplate<Strategy>& end = range.EndPosition();
  PositionTemplate<Strategy> backward_end_position =
      MostBackwardCaretPosition(end);
  if (range.IsCollapsed() ||
      // TODO(editing-dev): Consider this canonicalization is really needed.
      MostBackwardCaretPosition(start) == backward_end_position) {
    return SelectionTemplate<Strategy>::Collapsed(start, selection.affinity);
  }
  // "Constrain" the selection to be the smallest equivalent range of
  // nodes. This is a somewhat arbitrary choice, but experience shows that
  // it is useful to make to make the selection "canonical" (if only for
  // purposes of comparing selections). This is an ideal point of the code
  // to do this operation, since all selection changes that result in a
  // RANGE come through here before anyone uses it.
  // TODO(editing-dev): Consider this canonicalization is really needed.
  PositionTemplate<Strategy> forward_start_position =
      MostForwardCaretPosition(start);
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
  const EphemeralRangeTemplate<Strategy> minimal_range(forward_start_position,
                                                       backward_end_position);
  if (minimal_range.IsCollapsed() || selection.IsAnchorFirst()) {
    return {minimal_range.StartPosition(), minimal_range.EndPosition()};
  }
  return {minimal_range.EndPosition(), minimal_range.StartPosition()};
}

}  // namespace

SelectionInDomTree AdjustSelectionToAvoidCrossingShadowBoundaries(
    const SelectionInDomTree& selection) {
  return AdjustSelectionToShadowBoundaries(selection);
}

SelectionInFlatTree AdjustSelectionToAvoidCrossingShadowBoundaries(
    const SelectionInFlatTree& selection) {
  return AdjustSelectionToShadowBoundaries(selection);
}

SelectionInDomTree AdjustSelectionToAvoidCrossingEditingBoundaries(
    const SelectionInDomTree& selection) {
  DCHECK(!selection.IsNone());
  return {selection.anchor, AdjustFocus(selection)};
}

SelectionInFlatTree AdjustSelectionToAvoidCrossingEditingBoundaries(
    const SelectionInFlatTree& selection) {
  DCHECK(!selection.IsNone());
  return {selection.anchor, AdjustFocus(selection)};
}

SelectionInDomTree AdjustSelectionType(const SelectionInDomTree& selection) {
  return AdjustType(selection);
}

SelectionInFlatTree AdjustSelectionType(const SelectionInFlatTree& selection) {
  return AdjustType(selection);
}

}  // namespace mitto
