// Copyright 2015 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2005 Apple Computer, Inc.  All rights reserved.
// Copyright (C) 2005, 2006, 2008 Apple Inc. All rights reserved.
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

#include "mitto/dom/delete_selection_command.h"

#include <stdint.h>

#include <algorithm>
#include <string>

#include "base/check.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/compare_positions.h"
#include "mitto/dom/document.h"
#include "mitto/dom/edit_command.h"
#include "mitto/dom/editing_commands_utilities.h"
#include "mitto/dom/editing_strategy.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/frame_selection.h"
#include "mitto/dom/html_br_element.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_element_factory.h"
#include "mitto/dom/input_event.h"
#include "mitto/dom/list_item_ordinal.h"
#include "mitto/dom/local_caret_rect.h"
#include "mitto/dom/node.h"
#include "mitto/dom/node_traversal.h"
#include "mitto/dom/position.h"
#include "mitto/dom/position_units.h"
#include "mitto/dom/relocatable_position.h"
#include "mitto/dom/selection_for_undo_step.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/stored_position.h"
#include "mitto/dom/text.h"
#include "mitto/dom/text_control_element.h"
#include "mitto/dom/visible_position.h"
#include "mitto/dom/visible_selection.h"
#include "mitto/dom/visible_units.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/style/computed_style.h"
#include "ui/gfx/geometry/rect.h"

namespace mitto {

namespace {

Position FirstVisiblePositionInNode(const Node& node) {
  return CreateVisiblePosition(Position::FirstPositionInNode(node))
      .GetPosition();
}

Position LastVisiblePositionInNode(const Node& node) {
  return CreateVisiblePosition(Position::LastPositionInNode(node))
      .GetPosition();
}

// The last node in `node`, or `node` itself.
const Node& LastWithinOrSelf(const Node& node) {
  const Node* last = &node;
  while (last->LastChild()) {
    last = last->LastChild();
  }
  return *last;
}

bool IsTableRow(const Node& node) {
  return IsHTMLElementNamed(node, u"tr");
}

bool IsTableRowEmpty(const Node& row) {
  if (!IsTableRow(row)) {
    return false;
  }
  row.GetDocument().UpdateStyleAndLayout();
  for (const Node* child = row.FirstChild(); child;
       child = child->NextSibling()) {
    if (IsTableCell(*child) && FirstVisiblePositionInNode(*child) !=
                                   LastVisiblePositionInNode(*child)) {
      return false;
    }
  }
  return true;
}

Position FirstEditablePositionInNode(const Node& node) {
  const Node* next = &node;
  while (next && !IsEditable(*next)) {
    next = NodeTraversal::Next(*next, &node);
  }
  return next ? Position::FirstPositionInOrBeforeNode(*next) : Position();
}

Position PositionAfterTextRemoval(const Position& position,
                                  const Text& node,
                                  uint32_t offset,
                                  uint32_t count) {
  if (!position.IsOffsetInAnchor() ||
      position.ComputeContainerNode() != &node ||
      position.OffsetInContainerNode() <= offset) {
    return position;
  }
  return Position::CreateWithoutValidation(
      node, std::max(position.OffsetInContainerNode(), offset + count) - count);
}

}  // namespace

DeleteSelectionCommand::DeleteSelectionCommand(
    Document& document,
    const DeleteSelectionOptions& options,
    InputEvent::Kind input_type,
    const Position& reference_move_position)
    : CompositeEditCommand(document),
      options_(options),
      has_selection_to_delete_(false),
      input_type_(input_type),
      merge_blocks_after_delete_(options.merge_blocks_after_delete),
      reference_move_position_(reference_move_position) {}

DeleteSelectionCommand::DeleteSelectionCommand(
    Document& document,
    const SelectionForUndoStep& selection_to_delete,
    const DeleteSelectionOptions& options)
    : CompositeEditCommand(document),
      options_(options),
      has_selection_to_delete_(true),
      input_type_(InputEvent::Kind::kNone),
      merge_blocks_after_delete_(options.merge_blocks_after_delete),
      selection_to_delete_(selection_to_delete) {}

DeleteSelectionCommand::~DeleteSelectionCommand() = default;

void DeleteSelectionCommand::Trace(cppgc::Visitor* visitor) const {
  CompositeEditCommand::Trace(visitor);
  visitor->Trace(selection_to_delete_);
  visitor->Trace(reference_move_position_);
  visitor->Trace(upstream_start_);
  visitor->Trace(downstream_start_);
  visitor->Trace(upstream_end_);
  visitor->Trace(downstream_end_);
  visitor->Trace(ending_position_);
  visitor->Trace(leading_whitespace_);
  visitor->Trace(trailing_whitespace_);
  visitor->Trace(start_block_);
  visitor->Trace(end_block_);
  visitor->Trace(start_root_);
  visitor->Trace(end_root_);
  visitor->Trace(start_table_row_);
  visitor->Trace(end_table_row_);
}

void DeleteSelectionCommand::InitializeStartEnd(Position& start,
                                                Position& end) const {
  start = selection_to_delete_.Start();
  end = selection_to_delete_.End();

  // For HRs, we'll get a position at (HR,1) when hitting delete from the
  // beginning of the previous line, or (HR,0) when forward deleting, but in
  // these cases, we want to delete it, so manually expand the selection
  if (IsHTMLElementNamed(*start.AnchorNode(), u"hr")) {
    start = Position::BeforeNode(*start.AnchorNode());
  } else if (IsHTMLElementNamed(*end.AnchorNode(), u"hr")) {
    end = Position::AfterNode(*end.AnchorNode());
  }

  // FIXME: This is only used so that moveParagraphs can avoid the bugs in
  // special element expansion.
  if (!options_.expand_for_special_elements) {
    return;
  }

  while (true) {
    Element* start_special_container = nullptr;
    Element* end_special_container = nullptr;
    const Position special_start =
        PositionBeforeContainingSpecialElement(start, start_special_container);
    const Position special_end =
        PositionAfterContainingSpecialElement(end, end_special_container);

    if (!start_special_container && !end_special_container) {
      return;
    }
    if (CreateVisiblePosition(start).GetPosition() !=
            CreateVisiblePosition(selection_to_delete_.Start()).GetPosition() ||
        CreateVisiblePosition(end).GetPosition() !=
            CreateVisiblePosition(selection_to_delete_.End()).GetPosition()) {
      return;
    }

    // If we're going to expand to include the special container at one end, it
    // must be fully selected.
    if (start_special_container && !end_special_container &&
        ComparePositions(Position::InParentAfterNode(*start_special_container),
                         end) > -1) {
      return;
    }
    if (end_special_container && !start_special_container &&
        ComparePositions(
            start, Position::InParentBeforeNode(*end_special_container)) > -1) {
      return;
    }

    if (start_special_container && end_special_container &&
        NodeTraversal::IsDescendantOf(*start_special_container,
                                      *end_special_container)) {
      // Don't adjust the end yet, it is the end of a special element that
      // contains the start special element (which may or may not be fully
      // selected).
      start = special_start;
    } else if (start_special_container && end_special_container &&
               NodeTraversal::IsDescendantOf(*end_special_container,
                                             *start_special_container)) {
      // Don't adjust the start yet, it is the start of a special element that
      // contains the end special element (which may or may not be fully
      // selected).
      end = special_end;
    } else {
      start = special_start;
      end = special_end;
    }
  }
}

void DeleteSelectionCommand::InitializePositionData(
    EditingState& editing_state) {
  Position start;
  Position end;
  InitializeStartEnd(start, end);
  DCHECK(start.IsNotNull());
  DCHECK(end.IsNotNull());
  if (!IsEditablePosition(start)) {
    editing_state.Abort();
    return;
  }
  if (!IsEditablePosition(end) && !end.IsAfterAnchor() &&
      !Position::LastPositionInNode(*end.AnchorNode()).IsEquivalent(end)) {
    end = LastEditablePositionBeforePositionInRoot(end,
                                                   *HighestEditableRoot(start));
  }

  const Position upstream_start = MostBackwardCaretPosition(start);
  const Position downstream_start = MostForwardCaretPosition(start);
  const Position upstream_end = MostBackwardCaretPosition(end);
  const Position downstream_end = MostForwardCaretPosition(end);
  upstream_start_ = StoredPosition(upstream_start);
  downstream_start_ = StoredPosition(downstream_start);
  upstream_end_ = StoredPosition(upstream_end);
  downstream_end_ = StoredPosition(downstream_end);

  start_root_ = RootEditableElementOf(start);
  end_root_ = RootEditableElementOf(end);

  start_table_row_ = EnclosingNodeOfType(start, &IsTableRow);
  end_table_row_ = EnclosingNodeOfType(end, &IsTableRow);

  // Don't move content out of a table cell.
  // If the cell is non-editable, EnclosingNodeOfType() won't return it by
  // default, so tell that function that we don't care if it returns
  // non-editable nodes.
  const Node* const start_cell = EnclosingNodeOfType(
      upstream_start, &IsTableCell, EditingBoundaryCrossingRule::kCanCross);
  const Node* const end_cell = EnclosingNodeOfType(
      downstream_end, &IsTableCell, EditingBoundaryCrossingRule::kCanCross);
  // FIXME: This isn't right.  A borderless table with two rows and a single
  // column would appear as two paragraphs.
  if (end_cell && end_cell != start_cell) {
    merge_blocks_after_delete_ = false;
  }

  // Usually the start and the end of the selection to delete are pulled
  // together as a result of the deletion. Sometimes they aren't (like when no
  // merge is requested), so we must choose one position to hold the caret
  // and receive the placeholder after deletion.
  ending_position_ =
      merge_blocks_after_delete_ && !IsEndOfParagraph(downstream_end)
          ? downstream_end_
          : downstream_start_;

  // We don't want to merge into a block if it will mean changing the quote
  // level of content after deleting selections that contain a whole number
  // paragraphs plus a line break, since it is unclear to most users that such a
  // selection actually ends at the start of the next paragraph. This matches
  // TextEdit behavior for indented paragraphs.
  // Only apply this rule if the ending selection is a range selection.  If it
  // is a caret, then other operations have created the selection we're deleting
  // (like the process of creating a selection to delete during a backspace),
  // and the user isn't in the situation described above.
  if (NumEnclosingMailBlockquotes(start) != NumEnclosingMailBlockquotes(end) &&
      IsStartOfParagraph(downstream_end) && IsStartOfParagraph(start) &&
      EndingSelection().IsRange()) {
    merge_blocks_after_delete_ = false;
    prune_start_block_if_necessary_ = true;
  }

  // Handle leading and trailing whitespace. Smart delete, which takes some of
  // it too, is off on Windows.
  leading_whitespace_ = StoredPosition(LeadingCollapsibleWhitespacePosition(
      upstream_start, selection_to_delete_.Affinity()));
  trailing_whitespace_ =
      StoredPosition(IsEditablePosition(downstream_end)
                         ? TrailingWhitespacePosition(downstream_end)
                         : Position());

  // We must call ParentAnchoredEquivalent() on the positions since some
  // editing positions that appear inside their nodes aren't really inside them.
  // [hr, 0] is one example.
  // FIXME: Passing kCanCross to EnclosingNodeOfType() tells it that it's OK to
  // return a non-editable node.  This was done to match existing behavior, but
  // it seems wrong.
  start_block_ = EnclosingNodeOfType(
      downstream_start.ParentAnchoredEquivalent(), &IsEnclosingBlock,
      EditingBoundaryCrossingRule::kCanCross);
  end_block_ = EnclosingNodeOfType(upstream_end.ParentAnchoredEquivalent(),
                                   &IsEnclosingBlock,
                                   EditingBoundaryCrossingRule::kCanCross);
}

bool DeleteSelectionCommand::HandleSpecialCaseBRDelete(
    EditingState& editing_state) {
  Node* const node_after_upstream_start =
      upstream_start_.ToPosition().ComputeNodeAfterPosition();
  Node* const node_after_downstream_start =
      downstream_start_.ToPosition().ComputeNodeAfterPosition();
  if (!node_after_upstream_start || !node_after_downstream_start) {
    return false;
  }

  // Check for special-case where the selection contains only a BR on a line by
  // itself after another BR.
  const bool starts_at_br =
      IsHTMLElementNamed(*node_after_upstream_start, u"br") &&
      IsHTMLElementNamed(*node_after_downstream_start, u"br");
  // Upstream end will appear before BR due to canonicalization
  if (starts_at_br &&
      node_after_downstream_start ==
          upstream_end_.ToPosition().ComputeNodeAfterPosition()) {
    RemoveNode(node_after_downstream_start, editing_state);
    return true;
  }

  // FIXME: This code doesn't belong in here.
  // We detect the case where the start is an empty line consisting of BR not
  // wrapped in a block element.
  if (starts_at_br) {
    GetDocument().UpdateStyleAndLayout();
    if (!IsStartOfBlock(CreateVisiblePosition(
            Position::BeforeNode(*node_after_upstream_start))) ||
        !IsEndOfBlock(CreateVisiblePosition(
            Position::AfterNode(*node_after_upstream_start)))) {
      starts_at_empty_line_ = true;
      ending_position_ = downstream_end_;
    }
  }
  return false;
}

bool DeleteSelectionCommand::NeedsPlaceholderAfterRemovalOf(
    const Node& node) const {
  if (&node == start_block_) {
    const PositionWithAffinity previous =
        PreviousPositionOf(FirstVisiblePositionInNode(node));
    if (previous.IsNotNull() && !IsEndOfBlock(previous)) {
      return true;
    }
  }
  if (&node == end_block_) {
    const PositionWithAffinity next = NextPositionOf(
        CreateVisiblePosition(Position::LastPositionInNode(node)));
    if (next.IsNotNull() && !IsStartOfBlock(next)) {
      return true;
    }
  }
  return false;
}

bool DeleteSelectionCommand::EmptyIfNotRemovable(Node& node,
                                                 EditingState& editing_state) {
  const auto is_in = [&](const Element* root) {
    return root && NodeTraversal::IsDescendantOf(node, *root);
  };
  // If a node is not in both the start and end editable roots, remove it only
  // if its inside an editable region.
  if (start_root_ == end_root_ ||
      (is_in(start_root_.Get()) && is_in(end_root_.Get())) ||
      IsEditable(*node.ParentNode())) {
    return false;
  }
  // Search this non-editable region for editable regions to empty.
  // Don't remove editable regions that are inside non-editable ones, just
  // clear them. Don't remove non-editable atomic nodes.
  RemoveAllChildrenIfPossible(node, editing_state);
  return true;
}

void DeleteSelectionCommand::InsertPlaceholderInCollapsedCell(
    Node& node,
    EditingState& editing_state) {
  // Make sure empty cell has some height, if a placeholder can be inserted.
  GetDocument().UpdateStyleAndLayout();
  const LayoutObject* const layout_object = node.GetLayoutObject();
  if (!layout_object || !layout_object->IsTableCell() ||
      PhysicalContentBoxRect(static_cast<const LayoutBox&>(*layout_object))
              .Height() != LayoutUnit()) {
    return;
  }
  const Position first_editable_position = FirstEditablePositionInNode(node);
  if (first_editable_position.IsNotNull()) {
    InsertBlockPlaceholder(first_editable_position, editing_state);
  }
}

void DeleteSelectionCommand::RemoveNode(Node* node,
                                        EditingState& editing_state) {
  if (!node || !node->ParentNode() ||
      EmptyIfNotRemovable(*node, editing_state)) {
    return;
  }

  if (IsTableStructureNode(*node) ||
      (node->IsElementNode() &&
       IsRootEditableElement(static_cast<const Element&>(*node)))) {
    // Do not remove an element of table structure; remove its contents.
    // Likewise for the root editable element.
    RemoveAllChildrenIfPossible(*node, editing_state);
    if (!editing_state.IsAborted()) {
      InsertPlaceholderInCollapsedCell(*node, editing_state);
    }
    return;
  }

  GetDocument().UpdateStyleAndLayout();
  if (NeedsPlaceholderAfterRemovalOf(*node)) {
    need_placeholder_ = true;
  }

  // FIXME: Update the endpoints of the range being deleted.
  for (StoredPosition* const position :
       {&ending_position_, &leading_whitespace_, &trailing_whitespace_}) {
    *position = StoredPosition(
        ComputePositionForNodeRemoval(position->ToPosition(), *node));
  }
  CompositeEditCommand::RemoveNode(node, editing_state);
}

void DeleteSelectionCommand::RemoveCompletelySelectedNodes(
    Node* start_node,
    EditingState& editing_state) {
  GetDocument().UpdateStyleAndLayout();

  // Collecting nodes that can be removed from `start_node`.
  NodeVector nodes_to_be_removed;
  const Position downstream_end = downstream_end_.ToPosition();
  const Node& end_node = *downstream_end.AnchorNode();
  for (Node* node = start_node; node && node != &end_node;) {
    if (ComparePositions(Position::FirstPositionInOrBeforeNode(*node),
                         downstream_end) >= 0) {
      break;
    }
    if (!NodeTraversal::IsDescendantOf(end_node, *node)) {
      nodes_to_be_removed.emplace_back(node);
      node = NodeTraversal::NextSkippingChildren(*node);
      continue;
    }
    const Node& last_node = LastWithinOrSelf(*node);
    if (&end_node == &last_node &&
        downstream_end.ComputeEditingOffset() >=
            EditingStrategy::CaretMaxOffset(last_node)) {
      nodes_to_be_removed.emplace_back(node);
      break;
    }
    node = NodeTraversal::Next(*node);
  }
  if (nodes_to_be_removed.empty()) {
    return;
  }

  // Update leading, trailing whitespace position.
  leading_whitespace_ = StoredPosition(ComputePositionForNodeRemoval(
      leading_whitespace_.ToPosition(), *nodes_to_be_removed.front()));
  trailing_whitespace_ = StoredPosition(ComputePositionForNodeRemoval(
      trailing_whitespace_.ToPosition(), *nodes_to_be_removed.back()));

  // Check if place holder is needed before actually removing nodes because
  // this requires the layout to be up to date.
  need_placeholder_ =
      need_placeholder_ ||
      std::ranges::any_of(nodes_to_be_removed,
                          [&](const cppgc::Persistent<Node>& node) {
                            return NeedsPlaceholderAfterRemovalOf(*node);
                          });

  // Actually remove the nodes in `nodes_to_be_removed`.
  for (const cppgc::Persistent<Node>& node_to_be_removed :
       nodes_to_be_removed) {
    Node& node = *node_to_be_removed;
    if (!node.ParentNode()) {
      // A script took it out.
      continue;
    }
    const Position end = downstream_end_.ToPosition();
    if (!NodeTraversal::IsDescendantOf(*end.AnchorNode(), node)) {
      downstream_end_ =
          StoredPosition(ComputePositionForNodeRemoval(end, node));
    }

    if (EmptyIfNotRemovable(node, editing_state)) {
      if (editing_state.IsAborted()) {
        return;
      }
      continue;
    }

    const bool is_root_editable =
        node.IsElementNode() &&
        IsRootEditableElement(static_cast<const Element&>(node));
    if (is_root_editable) {
      // Before removing children of a root editable element, delete text
      // content from any descendant text nodes to ensure selectionchange
      // event fires. This handles nested contenteditable elements and
      // deeply nested text nodes.
      NodeVector text_nodes_to_clear;
      for (Node* descendant = node.FirstChild(); descendant;
           descendant = NodeTraversal::Next(*descendant, &node)) {
        if (descendant->IsTextNode() &&
            !static_cast<const Text*>(descendant)->Data().empty()) {
          text_nodes_to_clear.emplace_back(descendant);
        }
      }
      for (const cppgc::Persistent<Node>& text_node : text_nodes_to_clear) {
        Text& text = static_cast<Text&>(*text_node);
        DeleteTextFromNode(text, 0, static_cast<uint32_t>(text.Data().size()));
      }
    }
    if (is_root_editable || IsTableStructureNode(node)) {
      // Do not remove an element of table structure; remove its contents.
      // Likewise for the root editable element.
      RemoveAllChildrenIfPossible(node, editing_state);
      if (editing_state.IsAborted()) {
        return;
      }
      InsertPlaceholderInCollapsedCell(node, editing_state);
      if (editing_state.IsAborted()) {
        return;
      }
      continue;
    }

    ending_position_ = StoredPosition(
        ComputePositionForNodeRemoval(ending_position_.ToPosition(), node));
    CompositeEditCommand::RemoveNode(&node, editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
  }
}

void DeleteSelectionCommand::DeleteTextFromNode(Text& node,
                                                uint32_t offset,
                                                uint32_t count) {
  // FIXME: Update the endpoints of the range being deleted.
  for (StoredPosition* const position :
       {&ending_position_, &leading_whitespace_, &trailing_whitespace_,
        &downstream_end_}) {
    *position = StoredPosition(
        PositionAfterTextRemoval(position->ToPosition(), node, offset, count));
  }
  CompositeEditCommand::DeleteTextFromNode(node, offset, count);
}

void DeleteSelectionCommand::
    MakeStylingElementsDirectChildrenOfEditableRootToPreventStyleLoss(
        EditingState& editing_state) {
  const EphemeralRange range =
      VisibleSelection(selection_to_delete_.AsSelection())
          .ToNormalizedEphemeralRange();
  if (range.IsNull()) {
    return;
  }
  Node* const past_last = range.EndPosition().NodeAsRangePastLastNode();
  for (Node* node = range.StartPosition().NodeAsRangeFirstNode();
       node && node != past_last;) {
    if (!IsHTMLElementNamed(*node, u"style") &&
        !IsHTMLElementNamed(*node, u"link")) {
      node = NodeTraversal::Next(*node);
      continue;
    }
    Node* const next = NodeTraversal::NextSkippingChildren(*node);
    if (Element* const root =
            const_cast<Element*>(RootEditableElementOf(*node))) {
      RemoveNode(node, editing_state);
      if (editing_state.IsAborted()) {
        return;
      }
      AppendNode(*node, *root, editing_state);
      if (editing_state.IsAborted()) {
        return;
      }
    }
    node = next;
  }
}

void DeleteSelectionCommand::HandleGeneralDelete(EditingState& editing_state) {
  const Position upstream_start = upstream_start_.ToPosition();
  if (upstream_start.IsNull()) {
    return;
  }
  uint32_t start_offset = upstream_start.ComputeEditingOffset();
  Node* start_node = upstream_start.AnchorNode();

  MakeStylingElementsDirectChildrenOfEditableRootToPreventStyleLoss(
      editing_state);
  if (editing_state.IsAborted()) {
    return;
  }

  // Never remove the start block unless it's a table, in which case we won't
  // merge content in.
  if (start_node == start_block_ && !start_offset &&
      CanHaveChildrenForEditing(*start_node) &&
      !IsHTMLElementNamed(*start_node, u"table")) {
    start_node = NodeTraversal::Next(*start_node);
    if (!start_node) {
      return;
    }
  }

  GetDocument().UpdateStyleAndLayout();
  const uint32_t caret_max_offset =
      EditingStrategy::CaretMaxOffset(*start_node);
  if (start_offset >= caret_max_offset && start_node->IsTextNode()) {
    Text& text = static_cast<Text&>(*start_node);
    if (text.Data().size() > caret_max_offset) {
      DeleteTextFromNode(
          text, caret_max_offset,
          static_cast<uint32_t>(text.Data().size()) - caret_max_offset);
    }
  }

  if (start_offset >= EditingStrategy::LastOffsetForEditing(*start_node)) {
    start_node = NodeTraversal::NextSkippingChildren(*start_node);
    start_offset = 0;
  }

  // Done adjusting the start.  See if we're all done.
  if (!start_node) {
    return;
  }

  if (start_node == downstream_end_.ToPosition().AnchorNode()) {
    const Position downstream_end = downstream_end_.ToPosition();
    if (downstream_end.ComputeEditingOffset() > start_offset) {
      if (start_node->IsTextNode()) {
        // in a text node that needs to be trimmed
        DeleteTextFromNode(
            static_cast<Text&>(*start_node), start_offset,
            downstream_end.ComputeOffsetInContainerNode() - start_offset);
      } else {
        const RelocatablePosition relocatable_downstream_end(downstream_end);
        RemoveChildrenInRange(*start_node, start_offset,
                              downstream_end.ComputeEditingOffset(),
                              editing_state);
        if (editing_state.IsAborted()) {
          return;
        }
        ending_position_ = upstream_start_;
        downstream_end_ =
            StoredPosition(relocatable_downstream_end.GetPosition());
      }
      // We should update layout to associate `start_node` to layout object.
      GetDocument().UpdateStyleAndLayout();
    }

    // The selection to delete is all in one node.
    if (!start_node->GetLayoutObject() ||
        (!start_offset &&
         downstream_end_.ToPosition().AtLastEditingPositionForNode())) {
      RemoveNode(start_node, editing_state);
    }
    return;
  }

  // The selection to delete spans more than one node.
  Node& end_node_before = *downstream_end_.ToPosition().AnchorNode();
  const bool start_node_was_descendant_of_end_node =
      NodeTraversal::IsDescendantOf(*upstream_start.AnchorNode(),
                                    end_node_before);
  const bool end_node_is_selected_from_first_position =
      ComparePositions(upstream_start,
                       Position::FirstPositionInNode(end_node_before)) <= 0;

  Node* node = start_node;
  if (start_offset > 0) {
    if (start_node->IsTextNode()) {
      // in a text node that needs to be trimmed
      Text& text = static_cast<Text&>(*start_node);
      DeleteTextFromNode(
          text, start_offset,
          static_cast<uint32_t>(text.Data().size()) - start_offset);
      node = NodeTraversal::Next(*node);
    } else {
      node = NodeTraversal::ChildAt(*start_node, start_offset);
    }
  } else if (start_node == upstream_end_.ToPosition().AnchorNode() &&
             start_node->IsTextNode()) {
    DeleteTextFromNode(
        static_cast<Text&>(*start_node), 0,
        upstream_end_.ToPosition().ComputeOffsetInContainerNode());
  }

  // Delete all nodes that are completely selected
  RemoveCompletelySelectedNodes(node, editing_state);
  if (editing_state.IsAborted()) {
    return;
  }
  GetDocument().UpdateStyleAndLayout();

  const Position downstream_end = downstream_end_.ToPosition();
  Node& end_node = *downstream_end.AnchorNode();
  if (&end_node == start_node ||
      NodeTraversal::IsDescendantOf(*upstream_start.AnchorNode(), end_node) ||
      !downstream_end.IsConnected() ||
      downstream_end.ComputeEditingOffset() < CaretMinOffset(end_node)) {
    return;
  }

  const auto is_node_fully_selected = [&] {
    if (!downstream_end.AtLastEditingPositionForNode()) {
      return false;
    }
    if (!CanHaveChildrenForEditing(end_node)) {
      return true;
    }
    // If the selection includes the first position of the node, the node may be
    // considered fully selected.
    if (!end_node_is_selected_from_first_position) {
      return false;
    }
    // The node is a child of the start's, see
    // https://issues.chromium.org/issues/331074432, or the selection that no
    // caret's place corrected goes on past it, which deletes a node that is
    // invisible, such as `<span></span>`, see
    // https://issues.chromium.org/issues/415911524.
    if (NodeTraversal::IsDescendantOf(end_node, *upstream_start.AnchorNode())) {
      return true;
    }
    const Position focus =
        GetDocument().EnsureFrameSelection().GetSelectionInDomTree().focus;
    return focus.IsNotNull() && ComparePositions(downstream_end, focus) <= 0;
  };
  if (is_node_fully_selected()) {
    // The node itself is fully selected, not just its contents.  Delete it.
    RemoveNode(&end_node, editing_state);
    return;
  }
  if (end_node.IsTextNode()) {
    // in a text node that needs to be trimmed
    if (downstream_end.ComputeEditingOffset() > 0) {
      DeleteTextFromNode(static_cast<Text&>(end_node), 0,
                         downstream_end.ComputeEditingOffset());
    }
    return;
  }
  // Remove children of the end's node that come after the start. Don't try to
  // remove children if the start was inside that node and has been removed from
  // the document, because then we don't know how many children to remove.
  // FIXME: Make upstream_start_ a position we update as we remove
  // content, then we can always know which children to remove.
  if (start_node_was_descendant_of_end_node && !upstream_start.IsConnected()) {
    return;
  }
  // The start is not in the node, by the check above, so its first child is the
  // first one to remove.
  RemoveChildrenInRange(end_node, 0, downstream_end.ComputeEditingOffset(),
                        editing_state);
  if (editing_state.IsAborted()) {
    return;
  }
  downstream_end_ = StoredPosition(Position::EditingPositionOf(&end_node, 0));
}

void DeleteSelectionCommand::FixupWhitespace(const Position& position) {
  if (position.IsNull() || !position.AnchorNode()->IsTextNode()) {
    return;
  }
  GetDocument().UpdateStyleAndLayout();
  if (IsRenderedCharacter(position)) {
    return;
  }
  Text& text = static_cast<Text&>(*position.AnchorNode());
  DCHECK(!text.GetLayoutObject() ||
         text.GetLayoutObject()->Style().ShouldCollapseWhiteSpaces());
  ReplaceTextInNode(text, position.ComputeOffsetInContainerNode(), 1,
                    u"\u00A0");
}

// If a selection starts in one block and ends in another, we have to merge to
// bring content before the start together with content after the end.
void DeleteSelectionCommand::MergeParagraphs(EditingState& editing_state) {
  if (!merge_blocks_after_delete_) {
    if (prune_start_block_if_necessary_) {
      // We aren't going to merge into the start block, so remove it if it's
      // empty.
      Prune(start_block_.Get(), editing_state);
      if (editing_state.IsAborted()) {
        return;
      }
      // Removing the start block during a deletion is usually an indication
      // that we need a placeholder, but not in this case.
      need_placeholder_ = false;
    }
    return;
  }

  // It shouldn't have been asked to both try and merge content into the start
  // block and prune it.
  DCHECK(!prune_start_block_if_necessary_);

  const Position upstream_start = upstream_start_.ToPosition();
  const Position downstream_end = downstream_end_.ToPosition();
  // FIXME: Deletion should adjust selection endpoints as it removes nodes so
  // that we never get into this state (4099839).
  if (!downstream_end.IsConnected() || !upstream_start.IsConnected()) {
    return;
  }
  // FIXME: The deletion algorithm shouldn't let this happen.
  if (ComparePositions(upstream_start, downstream_end) > 0) {
    return;
  }
  // There's nothing to merge. The positions can be the same even though they
  // are not identical.
  if (upstream_start == downstream_end ||
      upstream_start.ParentAnchoredEquivalent() ==
          downstream_end.ParentAnchoredEquivalent()) {
    return;
  }

  GetDocument().UpdateStyleAndLayout();
  Position merge_origin = CreateVisiblePosition(downstream_end).GetPosition();
  Position merge_destination =
      CreateVisiblePosition(upstream_start).GetPosition();

  // The end's block has been emptied out by deletion.  There is no content
  // inside of it to move, so just remove it.
  Element* const end_block = const_cast<Element*>(EnclosingBlock(
      Position::FirstPositionInOrBeforeNode(*downstream_end.AnchorNode())));
  if (!end_block || merge_origin.IsNull() ||
      !end_block->Contains(merge_origin.AnchorNode())) {
    RemoveNode(end_block, editing_state);
    return;
  }

  const RelocatablePosition relocatable_start(merge_origin);

  // We need to merge into the start's block, but it's been emptied out and
  // collapsed by deletion.
  const auto is_destination_collapsed = [&] {
    if (merge_destination.IsNull()) {
      return true;
    }
    const Node& destination_node = *merge_destination.AnchorNode();
    const Node& start_container = *upstream_start.ComputeContainerNode();
    const Element* const start_block =
        EnclosingBlock(Position::FirstPositionInOrBeforeNode(start_container));
    return (!start_block ||
            !NodeTraversal::IsDescendantOf(destination_node, *start_block)) &&
           (!destination_node.FirstChild() || !start_container.FirstChild());
  };
  if (is_destination_collapsed() ||
      (starts_at_empty_line_ && merge_destination != merge_origin)) {
    InsertNodeAt(*CreateHTMLElement(GetDocument(), u"br"), upstream_start,
                 editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
    GetDocument().UpdateStyleAndLayout();
    merge_destination = CreateVisiblePosition(upstream_start).GetPosition();
    merge_origin =
        CreateVisiblePosition(relocatable_start.GetPosition()).GetPosition();
  }
  if (merge_destination == merge_origin || merge_origin.IsNull() ||
      merge_destination.IsNull()) {
    return;
  }

  // In the flat tree a paragraph that may go past what is not editable ends at
  // the host of a shadow tree.
  const PositionInFlatTree flat_origin = ToPositionInFlatTree(merge_origin);
  const Position start_of_paragraph_to_move =
      CreateVisiblePosition(ToPositionInDomTree(StartOfParagraph(flat_origin)))
          .GetPosition();
  const Position end_of_paragraph_to_move =
      CreateVisiblePosition(
          ToPositionInDomTree(EndOfParagraph(
              flat_origin, EditingBoundaryCrossingRule::kCanSkipOver)))
          .GetPosition();
  if (merge_destination == end_of_paragraph_to_move) {
    return;
  }

  // If the merge destination and source to be moved are both list items of
  // different lists, merge them into single list.
  const Node* const first_list_item =
      EnclosingNodeOfType(upstream_start, &list_item_ordinal::IsListItem);
  const Node* const second_list_item =
      EnclosingNodeOfType(downstream_end, &list_item_ordinal::IsListItem);
  Element* const first_list =
      first_list_item ? first_list_item->ParentElement() : nullptr;
  Element* const second_list =
      second_list_item ? second_list_item->ParentElement() : nullptr;
  if (first_list && second_list && first_list != second_list &&
      CanMergeLists(*first_list, *second_list)) {
    MergeIdenticalElements(*first_list, *second_list, editing_state);
    if (!editing_state.IsAborted()) {
      ending_position_ = StoredPosition(merge_destination);
    }
    return;
  }

  // The rule for merging into an empty block is: only do so if its farther to
  // the right.
  // FIXME: Consider RTL.
  const auto caret_left = [](const Position& position) {
    return AbsoluteCaretBoundsOf(
               ToPositionInFlatTree(PositionWithAffinity(position)))
        .x();
  };
  if (!starts_at_empty_line_ && IsStartOfParagraph(merge_destination) &&
      caret_left(merge_origin) > caret_left(merge_destination)) {
    Node& destination_node =
        *MostForwardCaretPosition(merge_destination).AnchorNode();
    if (IsHTMLElementNamed(destination_node, u"br")) {
      RemoveNodeAndPruneAncestors(destination_node, editing_state);
      if (!editing_state.IsAborted()) {
        ending_position_ = StoredPosition(relocatable_start.GetPosition());
      }
      return;
    }
  }

  // Block images, tables and horizontal rules cannot be made inline with
  // content at the destination.  If there is any, don't merge, just move
  // the caret to just before the selection we deleted. See
  // https://bugs.webkit.org/show_bug.cgi?id=25439
  if (IsRenderedAsNonInlineTableImageOrHR(*merge_origin.AnchorNode()) &&
      !IsStartOfParagraph(merge_destination)) {
    ending_position_ = upstream_start_;
    return;
  }

  // MoveParagraph() will insert placeholders if it removes blocks that would
  // require their use, don't let block removals that it does cause the
  // insertion of *another* placeholder.
  const bool need_placeholder = need_placeholder_;
  MoveParagraph(start_of_paragraph_to_move, end_of_paragraph_to_move,
                merge_destination, editing_state);
  if (editing_state.IsAborted()) {
    return;
  }
  need_placeholder_ = need_placeholder;
  // The ending position was likely clobbered by the move, so recompute it
  // (MoveParagraph() moves the caret).
  ending_position_ = StoredPosition(EndingVisibleSelection().Start());
}

void DeleteSelectionCommand::RemovePreviouslySelectedEmptyTableRows(
    EditingState& editing_state) {
  Node* const start_row = start_table_row_.Get();
  Node* const end_row = end_table_row_.Get();
  if (start_row == end_row) {
    return;
  }
  // Each removal below is CompositeEditCommand's, and not that of this
  // command, because that won't remove rows, it only empties them in
  // preparation for this function.
  if (end_row && end_row->IsConnected()) {
    for (Node* row = end_row->PreviousSibling(); row && row != start_row;) {
      Node* const previous_row = row->PreviousSibling();
      if (IsTableRowEmpty(*row)) {
        CompositeEditCommand::RemoveNode(row, editing_state);
        if (editing_state.IsAborted()) {
          return;
        }
      }
      row = previous_row;
    }
  }

  // Remove empty rows after the start row.
  if (start_row && start_row->IsConnected()) {
    for (Node* row = start_row->NextSibling(); row && row != end_row;) {
      Node* const next_row = row->NextSibling();
      if (IsTableRowEmpty(*row)) {
        CompositeEditCommand::RemoveNode(row, editing_state);
        if (editing_state.IsAborted()) {
          return;
        }
      }
      row = next_row;
    }
  }

  if (end_row && end_row->IsConnected() && IsTableRowEmpty(*end_row)) {
    // Don't remove the end row if it's where we're putting the ending
    // selection.
    const Position ending_position = ending_position_.ToPosition();
    if (ending_position.IsNull() ||
        !NodeTraversal::IsDescendantOf(*ending_position.AnchorNode(),
                                       *end_row)) {
      // FIXME: We probably shouldn't remove the end row unless it's fully
      // selected, even if it is empty. We'll need to start adjusting the
      // selection endpoints during deletion to know whether or not the end row
      // was fully selected here.
      CompositeEditCommand::RemoveNode(end_row, editing_state);
    }
  }
}

void DeleteSelectionCommand::RemoveRedundantBlocks(
    EditingState& editing_state) {
  Node* node = ending_position_.ToPosition().ComputeContainerNode();
  if (!node) {
    return;
  }
  const Element* const root_element = RootEditableElementOf(*node);
  while (node != root_element) {
    if (!node) {
      editing_state.Abort();
      return;
    }
    if (!IsRemovableBlock(*node)) {
      node = node->ParentNode();
      continue;
    }
    const Position ending_position = ending_position_.ToPosition();
    if (node == ending_position.AnchorNode()) {
      ending_position_ =
          StoredPosition(ComputePositionForNodeRemovalPreservingChildren(
              ending_position, *node));
    }
    CompositeEditCommand::RemoveNodePreservingChildren(*node, editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
    node = ending_position_.ToPosition().AnchorNode();
  }
}

void DeleteSelectionCommand::SelectEndingPosition() {
  GetDocument().UpdateStyleAndLayout();
  SetEndingSelection(SelectionForUndoStep(
      VisibleSelection(
          SelectionInDomTree::Collapsed(ending_position_.ToPosition(),
                                        selection_to_delete_.Affinity()))
          .AsSelection()));
}

void DeleteSelectionCommand::DoApply(EditingState& editing_state) {
  // If selection has not been set to a custom selection when the command was
  // created, use the current ending selection.
  if (!has_selection_to_delete_) {
    selection_to_delete_ =
        SelectionForUndoStep(EndingSelection().AsSelection());
  }
  if (!selection_to_delete_.IsValidFor(GetDocument()) ||
      !selection_to_delete_.IsRange() ||
      !IsEditablePosition(selection_to_delete_.Anchor())) {
    return;
  }

  const RelocatablePosition relocatable_reference_position(
      reference_move_position_.ToPosition());

  GetDocument().UpdateStyleAndLayout();

  // Check to determine if the root will stay open without a placeholder.
  // This is done by checking if the downstream end is within a root editable
  // element that has an inline layout object, or if the downstream end's
  // container node is within a shadow host that is a text control.
  const Node& downstream_container =
      *MostForwardCaretPosition(selection_to_delete_.End())
           .ComputeContainerNode();
  const Element* const downstream_root =
      RootEditableElementOf(downstream_container);
  const Element* const shadow_host = downstream_container.OwnerShadowHost();
  const bool root_will_stay_open_without_placeholder =
      &downstream_container == downstream_root ||
      (downstream_root && downstream_root->GetLayoutObject() &&
       downstream_root->GetLayoutObject()->IsInline()) ||
      (shadow_host && IsTextControl(*shadow_host));

  const PositionWithAffinity visible_start =
      CreateVisiblePosition(selection_to_delete_.Start());
  const PositionWithAffinity visible_end = CreateVisiblePosition(
      selection_to_delete_.End(), TextAffinity::kUpstream);
  const bool line_break_at_end_of_selection_to_delete =
      LineBreakExistsAtVisiblePosition(visible_end);

  need_placeholder_ =
      !root_will_stay_open_without_placeholder &&
      IsStartOfParagraph(visible_start.GetPosition(),
                         EditingBoundaryCrossingRule::kCanCross) &&
      IsEndOfParagraph(visible_end.GetPosition(),
                       EditingBoundaryCrossingRule::kCanCross) &&
      !line_break_at_end_of_selection_to_delete;
  if (need_placeholder_) {
    // Don't need a placeholder when deleting a selection that starts just
    // before a table and ends inside it (we do need placeholders to hold
    // open empty cells, but that's handled elsewhere).
    const Element* const table =
        TableElementJustAfter(visible_start.GetPosition());
    if (table && NodeTraversal::IsDescendantOf(
                     *selection_to_delete_.End().AnchorNode(), *table)) {
      need_placeholder_ = false;
    }
  }

  // set up our state
  InitializePositionData(editing_state);
  if (editing_state.IsAborted()) {
    return;
  }

  const bool line_break_before_start =
      LineBreakExistsAtVisiblePosition(PreviousPositionOf(
          CreateVisiblePosition(upstream_start_.ToPosition()).GetPosition()));

  // Delete any text that may hinder our ability to fixup whitespace after the
  // delete
  DeleteInsignificantTextDownstream(trailing_whitespace_.ToPosition());

  // deleting just a BR is handled specially, at least because we do not
  // want to replace it with a placeholder BR!
  const bool br_result = HandleSpecialCaseBRDelete(editing_state);
  if (editing_state.IsAborted()) {
    return;
  }
  if (br_result) {
    SelectEndingPosition();
    ClearTransientState();
    RebalanceWhitespace();
    return;
  }

  GetDocument().UpdateStyleAndLayout();
  HandleGeneralDelete(editing_state);
  if (editing_state.IsAborted()) {
    return;
  }

  FixupWhitespace(leading_whitespace_.ToPosition());
  FixupWhitespace(trailing_whitespace_.ToPosition());

  MergeParagraphs(editing_state);
  if (editing_state.IsAborted()) {
    return;
  }

  RemovePreviouslySelectedEmptyTableRows(editing_state);
  if (editing_state.IsAborted()) {
    return;
  }

  if (!need_placeholder_ && root_will_stay_open_without_placeholder) {
    GetDocument().UpdateStyleAndLayout();
    const PositionWithAffinity visual_ending =
        CreateVisiblePosition(ending_position_.ToPosition());
    const bool has_placeholder =
        LineBreakExistsAtVisiblePosition(visual_ending) &&
        NextPositionOf(visual_ending, EditingBoundaryCrossingRule::kCannotCross)
            .IsNull();
    need_placeholder_ = has_placeholder && line_break_before_start &&
                        !line_break_at_end_of_selection_to_delete;
  }

  if (need_placeholder_) {
    const TextControlElement* const text_control =
        EnclosingTextControl(ending_position_.ToPosition());
    Element* const placeholder =
        text_control ? text_control->CreatePlaceholderBreakElement()
                     : CreateHTMLElement(GetDocument(), u"br");
    if (options_.sanitize_markup) {
      RemoveRedundantBlocks(editing_state);
      if (editing_state.IsAborted()) {
        return;
      }
    }
    // HandleGeneralDelete() causes synchronous DOM events, so that the ending
    // position can be out of the document.
    const Position ending_position = ending_position_.ToPosition();
    if (ending_position.IsNotNull() &&
        ending_position.IsValidFor(GetDocument())) {
      InsertNodeAt(*placeholder, ending_position, editing_state);
      if (editing_state.IsAborted()) {
        return;
      }
    }
  }

  RebalanceWhitespaceAt(ending_position_.ToPosition());
  SelectEndingPosition();

  // This deletion command is part of a move operation, we need to cleanup after
  // deletion.
  if (Position destination = relocatable_reference_position.GetPosition();
      destination.IsNotNull()) {
    // If the node for the destination has been removed as a result of the
    // deletion, set the destination to the ending point after the deletion.
    if (!destination.IsConnected()) {
      destination = EndingVisibleSelection().Start();
    }
    // Move selection shouldn't left empty <li> block.
    CleanupAfterDeletion(editing_state,
                         CreateVisiblePosition(destination).GetPosition());
    if (editing_state.IsAborted()) {
      return;
    }
  }
  ClearTransientState();
}

void DeleteSelectionCommand::ClearTransientState() {
  selection_to_delete_ = SelectionForUndoStep();
  upstream_start_ = StoredPosition();
  downstream_start_ = StoredPosition();
  upstream_end_ = StoredPosition();
  downstream_end_ = StoredPosition();
  ending_position_ = StoredPosition();
  leading_whitespace_ = StoredPosition();
  trailing_whitespace_ = StoredPosition();
  start_block_ = nullptr;
  end_block_ = nullptr;
  start_root_ = nullptr;
  end_root_ = nullptr;
  start_table_row_ = nullptr;
  end_table_row_ = nullptr;
}

// A deletion by typing has no kind of its own: that of the typing counts.
InputEvent::Kind DeleteSelectionCommand::GetInputType() const {
  return input_type_;
}

}  // namespace mitto
