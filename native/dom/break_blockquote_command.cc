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

#include "mitto/dom/break_blockquote_command.h"

#include <optional>
#include <string>
#include <vector>

#include "base/check.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/dom/delete_selection_command.h"
#include "mitto/dom/document.h"
#include "mitto/dom/edit_command.h"
#include "mitto/dom/editing_commands_utilities.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_element_factory.h"
#include "mitto/dom/layout_tree_builder_traversal.h"
#include "mitto/dom/list_item_ordinal.h"
#include "mitto/dom/node.h"
#include "mitto/dom/node_traversal.h"
#include "mitto/dom/position.h"
#include "mitto/dom/position_units.h"
#include "mitto/dom/selection_for_undo_step.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/text.h"
#include "mitto/dom/visible_position.h"
#include "mitto/dom/visible_selection.h"
#include "mitto/dom/visible_units.h"

namespace mitto {

namespace {

// Numbers the list items in `element` as BoxTree does for their markers, and
// gives the number of `item` once it comes to it.
std::optional<int> NumberListItemsUpTo(
    const Node& item,
    const Element& element,
    list_item_ordinal::Numbering& numbering) {
  if (list_item_ordinal::IsListItem(element)) {
    const int number = numbering.Number(element);
    if (&element == &item) {
      return number;
    }
  }
  for (const Node* const child :
       layout_tree_builder_traversal::Children(element)) {
    if (!child->IsElementNode()) {
      continue;
    }
    if (const std::optional<int> number = NumberListItemsUpTo(
            item, static_cast<const Element&>(*child), numbering)) {
      return number;
    }
  }
  return std::nullopt;
}

// The number of the list item that `node` is, or nothing if it is none.
std::optional<int> GetListItemNumber(const Node* node) {
  // Because of elements with "display:list-item" has list item number, we use
  // layout object instead of checking |HTMLLIElement|.
  if (!node || !list_item_ordinal::IsListItem(*node)) {
    return std::nullopt;
  }
  list_item_ordinal::Numbering numbering;
  return NumberListItemsUpTo(*node, *node->GetDocument().DocumentElement(),
                             numbering);
}

bool IsFirstVisiblePositionInNode(const Position& visible_position,
                                  const Node* node) {
  if (visible_position.IsNull() || !node ||
      !NodeTraversal::IsDescendantOf(*visible_position.ComputeContainerNode(),
                                     *node)) {
    return false;
  }
  const Position previous = PreviousPositionOf(visible_position).GetPosition();
  return previous.IsNull() ||
         !NodeTraversal::IsDescendantOf(*previous.AnchorNode(), *node);
}

bool IsLastVisiblePositionInNode(const PositionWithAffinity& visible_position,
                                 const Node& node) {
  if (visible_position.IsNull() ||
      !NodeTraversal::IsDescendantOf(
          *visible_position.GetPosition().ComputeContainerNode(), node)) {
    return false;
  }
  const Position next = NextPositionOf(visible_position).GetPosition();
  return next.IsNull() ||
         !NodeTraversal::IsDescendantOf(*next.AnchorNode(), node);
}

Element* TopBlockquoteOf(const Position& start) {
  // This is a position equivalent to the caret.  We use |downstream()| so that
  // |position| will be in the first node that we need to move (there are a few
  // exceptions to this, see |doApply|).
  return static_cast<Element*>(HighestEnclosingNodeOfType(
      MostForwardCaretPosition(start), &IsMailHtmlBlockquoteElement));
}

}  // namespace

BreakBlockquoteCommand::BreakBlockquoteCommand(Document& document)
    : CompositeEditCommand(document) {}

BreakBlockquoteCommand::~BreakBlockquoteCommand() = default;

void BreakBlockquoteCommand::DoApply(EditingState& editing_state) {
  if (EndingSelection().IsNone() ||
      !TopBlockquoteOf(EndingVisibleSelection().Start())) {
    return;
  }

  // Delete the current selection.
  if (!DeleteSelection(editing_state, {.expand_for_special_elements = true,
                                       .sanitize_markup = true})) {
    return;
  }

  // This is a scenario that should never happen, but we want to
  // make sure we don't dereference a null pointer below.
  const VisibleSelection selection = EndingVisibleSelection();
  if (selection.IsNone()) {
    return;
  }
  const PositionWithAffinity visible_position = selection.VisibleStart();

  // pos is a position equivalent to the caret.  We use downstream() so that pos
  // will be in the first node that we need to move (there are a few exceptions
  // to this, see below).
  Position position = MostForwardCaretPosition(selection.Start());

  // Find the top-most blockquote from the start.
  Element* const top_blockquote = TopBlockquoteOf(selection.Start());
  if (!top_blockquote || !top_blockquote->ParentNode()) {
    return;
  }

  Element& break_element = *CreateHTMLElement(GetDocument(), u"br");
  const auto set_caret = [&](const Position& caret) {
    SetEndingSelection(
        SelectionForUndoStep(SelectionInDomTree::Collapsed(caret)));
  };

  // If the position is at the beginning of the top quoted content, we don't
  // need to break the quote. Instead, insert the break before the blockquote,
  // unless the position is as the end of the the quoted content.
  const bool is_last =
      IsLastVisiblePositionInNode(visible_position, *top_blockquote);
  if (!is_last && IsFirstVisiblePositionInNode(visible_position.GetPosition(),
                                               top_blockquote)) {
    InsertNodeBefore(break_element, *top_blockquote, editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
    set_caret(Position::BeforeNode(break_element));
    RebalanceWhitespace();
    return;
  }

  // Insert a break after the top blockquote.
  InsertNodeAfter(break_element, *top_blockquote, editing_state);
  if (editing_state.IsAborted()) {
    return;
  }
  GetDocument().UpdateStyleAndLayout();

  // If we're inserting the break at the end of the quoted content, we don't
  // need to break the quote.
  if (is_last) {
    set_caret(Position::BeforeNode(break_element));
    RebalanceWhitespace();
    return;
  }

  // Don't move a line break just after the caret.  Doing so would create an
  // extra, empty paragraph in the new blockquote.
  if (LineBreakExistsAtVisiblePosition(visible_position)) {
    position = NextPositionOf(position, PositionMoveType::kGraphemeCluster);
  }

  // Adjust the position so we don't split at the beginning of a quote.
  while (IsFirstVisiblePositionInNode(
      CreateVisiblePosition(position).GetPosition(),
      EnclosingNodeOfType(position, &IsMailHtmlBlockquoteElement))) {
    position = PreviousPositionOf(position, PositionMoveType::kGraphemeCluster);
  }

  // startNode is the first node that we need to move to the new blockquote.
  Node* start_node = position.AnchorNode();
  DCHECK(start_node);

  // Split at pos if in the middle of a text node.
  if (start_node->IsTextNode()) {
    Text& text_node = static_cast<Text&>(*start_node);
    const uint32_t offset = position.ComputeOffsetInContainerNode();
    if (offset >= text_node.Length()) {
      start_node = NodeTraversal::Next(*start_node);
    } else if (offset > 0) {
      SplitTextNode(text_node, offset);
    }
  } else if (position.ComputeEditingOffset() > 0) {
    Node* const child_at_offset =
        NodeTraversal::ChildAt(*start_node, position.ComputeEditingOffset());
    start_node =
        child_at_offset ? child_at_offset : NodeTraversal::Next(*start_node);
  }
  DCHECK(start_node);

  // If there's nothing inside topBlockquote to move, we're finished.
  if (!NodeTraversal::IsDescendantOf(*start_node, *top_blockquote)) {
    set_caret(Position::FirstPositionInOrBeforeNode(*start_node));
    return;
  }

  // Build up list of ancestors in between the start node and the top
  // blockquote.
  std::vector<cppgc::Persistent<Element>> ancestors;
  for (Node* node = start_node->ParentNode(); node && node != top_blockquote;
       node = node->ParentNode()) {
    ancestors.emplace_back(static_cast<Element*>(node));
  }

  // Insert a clone of the top blockquote after the break.
  Element& cloned_blockquote = top_blockquote->CloneWithoutChildren();
  InsertNodeAfter(cloned_blockquote, break_element, editing_state);
  if (editing_state.IsAborted()) {
    return;
  }

  // Clone startNode's ancestors into the cloned blockquote.
  // On exiting this loop, clonedAncestor is the lowest ancestor
  // that was cloned (i.e. the clone of either ancestors.last()
  // or clonedBlockquote if ancestors is empty).
  Element* cloned_ancestor = &cloned_blockquote;
  for (size_t i = ancestors.size(); i != 0; --i) {
    Element& cloned_child = ancestors[i - 1]->CloneWithoutChildren();
    // Preserve list item numbering in cloned lists.
    if (cloned_child.HasHTMLTagName(u"ol")) {
      const Node* list_child_node =
          i > 1 ? static_cast<const Node*>(ancestors[i - 2].Get()) : start_node;
      // The first child of the cloned list might not be a list item element,
      // find the first one so that we know where to start numbering.
      while (list_child_node && !IsHTMLElementNamed(*list_child_node, u"li")) {
        list_child_node = list_child_node->NextSibling();
      }
      if (const std::optional<int> number =
              GetListItemNumber(list_child_node)) {
        cloned_child.SetAttributeWithoutValidation(
            u"start", base::NumberToString16(*number));
      }
    }

    AppendNode(cloned_child, *cloned_ancestor, editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
    cloned_ancestor = &cloned_child;
  }

  MoveRemainingSiblingsToNewParent(start_node, nullptr, *cloned_ancestor,
                                   editing_state);
  if (editing_state.IsAborted()) {
    return;
  }

  if (!ancestors.empty()) {
    // Split the tree up the ancestor chain until the topBlockquote
    // Throughout this loop, clonedParent is the clone of ancestor's parent.
    // This is so we can clone ancestor's siblings and place the clones
    // into the clone corresponding to the ancestor's parent.
    Node* cloned_parent = cloned_ancestor->ParentNode();
    for (Node* ancestor = ancestors.front().Get();
         ancestor && ancestor != top_blockquote && cloned_parent;
         ancestor = ancestor->ParentNode(),
               cloned_parent = cloned_parent->ParentNode()) {
      MoveRemainingSiblingsToNewParent(ancestor->NextSibling(), nullptr,
                                       static_cast<Element&>(*cloned_parent),
                                       editing_state);
      if (editing_state.IsAborted()) {
        return;
      }
    }

    // If the startNode's original parent is now empty, remove it
    if (!ancestors.front()->HasChildren()) {
      RemoveNode(ancestors.front().Get(), editing_state);
      if (editing_state.IsAborted()) {
        return;
      }
    }
  }

  // Make sure the cloned block quote renders.
  AddBlockPlaceholderIfNeeded(&cloned_blockquote, editing_state);
  if (editing_state.IsAborted()) {
    return;
  }

  // Put the selection right before the break.
  set_caret(Position::BeforeNode(break_element));
  RebalanceWhitespace();
}

}  // namespace mitto
