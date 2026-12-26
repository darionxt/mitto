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

#include "mitto/dom/insert_text_command.h"

#include <algorithm>
#include <string>

#include "base/check.h"
#include "base/strings/string_util.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/delete_selection_command.h"
#include "mitto/dom/document.h"
#include "mitto/dom/edit_command.h"
#include "mitto/dom/editing_commands_utilities.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/relocatable_position.h"
#include "mitto/dom/selection_for_undo_step.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/text.h"
#include "mitto/dom/visible_position.h"
#include "mitto/dom/visible_selection.h"
#include "mitto/dom/visible_units.h"

namespace mitto {

InsertTextCommand::InsertTextCommand(Document& document,
                                     const std::u16string& text)
    : CompositeEditCommand(document), text_(text) {}

InsertTextCommand::~InsertTextCommand() = default;

std::optional<std::u16string> InsertTextCommand::TextDataForInputEvent() const {
  return text_;
}

Position InsertTextCommand::PositionInsideTextNode(
    const Position& position,
    EditingState& editing_state) {
  const bool is_in_tab_span = TabSpanElementOf(*position.AnchorNode());
  if (!is_in_tab_span && position.ComputeContainerNode()->IsTextNode()) {
    return position;
  }
  // It may be necessary to insert a text node to receive characters.
  Text* const text_node = Text::Create(GetDocument(), std::u16string());
  if (is_in_tab_span) {
    InsertNodeAtTabSpanPosition(*text_node, position, editing_state);
  } else {
    InsertNodeAt(*text_node, position, editing_state);
  }
  return editing_state.IsAborted() ? Position()
                                   : Position::FirstPositionInNode(*text_node);
}

bool InsertTextCommand::PerformTrivialReplace() {
  // We may need to manipulate neighboring whitespace if we're deleting text.
  if (text_.empty() || text_.find_first_of(u"\t \n") != std::u16string::npos) {
    return false;
  }

  // Also if the text is surrounded by a hyperlink and all the contents of the
  // link are selected, then we shouldn't be retaining the link with just one
  // character because the user wouldn't be able to edit the link if it has only
  // one character.
  const VisibleSelection selection = EndingVisibleSelection();
  if (const Element* const enclosing_anchor =
          EnclosingAnchorElement(selection.Start());
      enclosing_anchor && text_.size() <= 1 &&
      CreateVisiblePosition(Position::FirstPositionInNode(*enclosing_anchor))
              .GetPosition() == selection.Start() &&
      CreateVisiblePosition(Position::LastPositionInNode(*enclosing_anchor))
              .GetPosition() == selection.End()) {
    return false;
  }

  const auto* const start =
      bindings::MakeGarbageCollected<RelocatablePosition>(selection.Start());
  const Position end_position = ReplaceSelectedTextInNode(text_);
  if (end_position.IsNull()) {
    return false;
  }
  SetEndingSelection(SelectionForUndoStep(
      SelectionInDomTree{start->GetPosition(), end_position}));
  SetEndingSelection(SelectionForUndoStep(
      SelectionInDomTree::Collapsed(EndingVisibleSelection().End())));
  return true;
}

void InsertTextCommand::DoApply(EditingState& editing_state) {
  DCHECK(!text_.contains(u'\n'));

  // TODO(editing-dev): We shouldn't construct an InsertTextCommand with none or
  // invalid selection.
  if (EndingVisibleSelection().IsNone() ||
      !EndingSelection().IsValidFor(GetDocument())) {
    return;
  }

  // Delete the current selection.
  if (EndingSelection().IsRange()) {
    if (PerformTrivialReplace() ||
        !DeleteSelection(editing_state, {.merge_blocks_after_delete = true})) {
      return;
    }
    // deleteSelection eventually makes a new endingSelection out of a Position.
    // If that Position doesn't have a layoutObject (e.g. it is on a <frameset>
    // in the DOM), the VisibleSelection cannot be canonicalized to anything
    // other than NoSelection. The rest of this function requires a real
    // endingSelection, so bail out.
    if (EndingSelection().IsNone()) {
      return;
    }
  }

  Position start_position = EndingVisibleSelection().Start();
  if (start_position.IsNull()) {
    editing_state.Abort();
    return;
  }
  const Position placeholder = ComputePlaceholderToCollapseAt(start_position);

  // Insert the character at the leftmost candidate.
  start_position = MostBackwardCaretPosition(start_position);

  // It is possible for the node that contains startPosition to contain only
  // unrendered whitespace, and so deleteInsignificantText could remove it.
  // Save the position before the node in case that happens.
  DCHECK(start_position.ComputeContainerNode());
  const Position position_before_start_node =
      Position::InParentBeforeNode(*start_position.ComputeContainerNode());
  DeleteInsignificantText(start_position,
                          MostForwardCaretPosition(start_position));

  GetDocument().UpdateStyleAndLayout();
  if (!start_position.IsConnected()) {
    start_position = position_before_start_node;
  }
  if (!IsVisuallyEquivalentCandidate(start_position)) {
    start_position = MostForwardCaretPosition(start_position);
  }
  start_position = PositionAvoidingSpecialElementBoundary(start_position);

  Position end_position;
  if (text_ == u"\t" && IsRichlyEditablePosition(start_position)) {
    end_position = InsertTab(start_position, editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
    start_position =
        PreviousPositionOf(end_position, PositionMoveType::kGraphemeCluster);
    if (placeholder.IsNotNull()) {
      RemovePlaceholderAt(placeholder);
    }
  } else {
    // Make sure the document is set up to receive text_
    start_position = PositionInsideTextNode(start_position, editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
    DCHECK(start_position.IsOffsetInAnchor());
    DCHECK(start_position.ComputeContainerNode()->IsTextNode());
    if (placeholder.IsNotNull()) {
      RemovePlaceholderAt(placeholder);
    }
    Text& text_node = static_cast<Text&>(*start_position.AnchorNode());
    const uint32_t offset = start_position.OffsetInContainerNode();
    InsertTextIntoNode(text_node, offset, text_);
    end_position =
        Position(text_node, offset + static_cast<uint32_t>(text_.size()));

    // The insertion may require adjusting adjacent whitespace, if it is
    // present.
    RebalanceWhitespaceAt(end_position);
    // Rebalancing on both sides isn't necessary if we've inserted only spaces.
    if (!std::ranges::all_of(text_, base::IsAsciiWhitespace<char16_t>)) {
      RebalanceWhitespaceAt(start_position);
    }
  }

  // We could have inserted a part of composed character sequence, so we are
  // basically treating ending selection as a range to avoid validation.
  // <http://bugs.webkit.org/show_bug.cgi?id=15781>
  SetEndingSelection(
      SelectionForUndoStep(SelectionInDomTree{start_position, end_position}));
  const VisibleSelection selection = EndingVisibleSelection();
  SetEndingSelection(SelectionForUndoStep(SelectionInDomTree::Collapsed(
      selection.End(),
      text_ == u" " && !IsRichlyEditablePosition(start_position)
          ? TextAffinity::kUpstream
          : selection.AsSelection().affinity)));
}

Position InsertTextCommand::InsertTab(const Position& position,
                                      EditingState& editing_state) {
  GetDocument().UpdateStyleAndLayout();
  const Position insert_position =
      CreateVisiblePosition(position).GetPosition();
  if (insert_position.IsNull()) {
    return position;
  }

  Node* const node = insert_position.ComputeContainerNode();
  Text* const text_node =
      node->IsTextNode() ? static_cast<Text*>(node) : nullptr;
  const uint32_t offset =
      text_node ? insert_position.OffsetInContainerNode() : 0;

  // keep tabs coalesced in tab span
  if (text_node && TabSpanElementOf(*text_node)) {
    InsertTextIntoNode(*text_node, offset, u"\t");
    return Position(text_node, offset + 1);
  }

  // create new tab span
  Element& span_element = *CreateTabSpanElement(GetDocument());
  if (!text_node) {
    InsertNodeAt(span_element, insert_position, editing_state);
  } else if (offset >= text_node->Length()) {
    InsertNodeAfter(span_element, *text_node, editing_state);
  } else {
    // split node to make room for the span
    // NOTE: splitTextNode uses textNode for the second node in the split, so we
    // need to insert the span before it.
    if (offset > 0) {
      SplitTextNode(*text_node, offset);
    }
    InsertNodeBefore(span_element, *text_node, editing_state);
  }
  // return the position following the new tab
  return editing_state.IsAborted() ? Position()
                                   : Position::LastPositionInNode(span_element);
}

}  // namespace mitto
