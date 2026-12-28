// Copyright 2005 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2005, 2006, 2007, 2008 Apple Inc.  All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007 Apple Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/editing/commands/typing_command.cc
// Upstream: third_party/blink/renderer/core/editing/editing_utilities.cc

#include "mitto/dom/typing_command.h"

#include <optional>
#include <string>
#include <string_view>

#include "base/check.h"
#include "base/notreached.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/break_blockquote_command.h"
#include "mitto/dom/delete_selection_command.h"
#include "mitto/dom/document.h"
#include "mitto/dom/edit_command.h"
#include "mitto/dom/editing_commands_utilities.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/editor.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_queue_scope.h"
#include "mitto/dom/frame_selection.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/input_event.h"
#include "mitto/dom/insert_line_break_command.h"
#include "mitto/dom/insert_paragraph_separator_command.h"
#include "mitto/dom/insert_text_command.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/position_units.h"
#include "mitto/dom/selection_for_undo_step.h"
#include "mitto/dom/selection_modifier.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/tree_scope.h"
#include "mitto/dom/visible_position.h"
#include "mitto/dom/visible_selection.h"
#include "mitto/dom/visible_units.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/scroll_anchor.h"

namespace mitto {

namespace {

// Example: <div><img style="display:block">|<br></p>
// See "editing/deleting/delete_after_block_image.html"
Position AfterBlockIfBeforeAnonymousPlaceholder(const Position& position) {
  if (!position.IsBeforeAnchor()) {
    return Position();
  }
  const LayoutObject* const layout_object =
      position.AnchorNode()->GetLayoutObject();
  if (!layout_object || !layout_object->IsBR() ||
      layout_object->NextSibling() || layout_object->PreviousSibling()) {
    return Position();
  }
  const LayoutObject* const parent = layout_object->Parent();
  if (!parent || !parent->IsAnonymous()) {
    return Position();
  }
  const LayoutObject* const previous = parent->PreviousSibling();
  if (!previous || !previous->NonPseudoNode()) {
    return Position();
  }
  return Position::AfterNode(*previous->NonPseudoNode());
}

// If there are multiple Unicode code points to be deleted, adjust the
// range to match platform conventions.
SelectionForUndoStep AdjustSelectionForBackwardDelete(
    const SelectionInDomTree& selection) {
  const Position& anchor = selection.anchor;
  if (selection.IsCaret()) {
    // TODO(yosin): We should make |DeleteSelectionCommand| to work with
    // anonymous placeholder.
    const Position after_block = AfterBlockIfBeforeAnonymousPlaceholder(anchor);
    // We remove a anonymous placeholder <br> in <div> like <div><br></div>:
    //   <div><img style="display:block"><br></div>
    //   |selection_to_delete| is Before:<br>
    // as
    //   <div><img style="display:block"><div><br></div></div>.
    //   |selection_to_delete| is <div>@0, After:<img>
    // See "editing/deleting/delete_after_block_image.html"
    return after_block.IsNotNull()
               ? SelectionForUndoStep::Backward(anchor, after_block)
               : SelectionForUndoStep(selection);
  }

  const SelectionInDomTree adjusted =
      NarrowSelectionToBackwardDeletionUnit(selection);
  return adjusted == selection
             ? SelectionForUndoStep(selection)
             : SelectionForUndoStep::Backward(adjusted.anchor, adjusted.focus);
}

// Normalize CRLF and standalone CR to LF for consistent newline handling.
// See https://infra.spec.whatwg.org/#normalize-newlines
std::u16string NormalizeTextForInsertion(std::u16string_view text) {
  std::u16string result;
  result.reserve(text.size());
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] != u'\r') {
      result += text[i];
    } else if (i + 1 == text.size() || text[i + 1] != u'\n') {
      result += u'\n';
    }
  }
  return result;
}

// What the editing host that `selection` is in lets a command insert of `text`.
// None that filters runs a script, so that the selection stays valid.
std::u16string FilterBeforeTextInserted(const std::u16string& text,
                                        const SelectionForUndoStep& selection) {
  Element* const root = selection.RootEditableElement();
  return root ? root->FilterBeforeTextInserted(text) : text;
}

bool CanAppendNewLineFeedToSelection(const SelectionForUndoStep& selection) {
  return selection.RootEditableElement() &&
         !FilterBeforeTextInserted(u"\n", selection).empty();
}

// Whether both ends of `selection` are in the editing host that its anchor is
// in, or in the anchor's tree if it is in none.
bool IsWithinScopeOfAnchor(const SelectionInDomTree& selection) {
  if (selection.IsNone()) {
    return false;
  }
  const Node* const root = RootEditableElementOf(selection.anchor);
  const Node& scope =
      root ? *root : TreeScopeOf(*selection.anchor.ComputeContainerNode());
  return scope.IsInclusiveAncestorOf(
             *selection.ComputeStartPosition().ComputeContainerNode()) &&
         scope.IsInclusiveAncestorOf(
             *selection.ComputeEndPosition().ComputeContainerNode());
}

// The visible selection from `selection` as far as `granularity` goes.
VisibleSelection ExtendSelection(const SelectionInDomTree& selection,
                                 SelectionModifyDirection direction,
                                 TextGranularity granularity) {
  const std::optional<ModifiedSelection> modified = ModifySelection(
      selection, SelectionModifyAlteration::kExtend, direction, granularity);
  return VisibleSelection(modified ? modified->selection : selection);
}

}  // namespace

TypingCommand::TypingCommand(Document& document,
                             Type type,
                             TextGranularity granularity)
    : CompositeEditCommand(document), type_(type), granularity_(granularity) {}

TypingCommand::TypingCommand(Document& document,
                             const std::u16string& text_to_insert)
    : CompositeEditCommand(document),
      type_(Type::kInsertText),
      granularity_(TextGranularity::kCharacter),
      text_to_insert_(NormalizeTextForInsertion(text_to_insert)) {}

TypingCommand::~TypingCommand() = default;

std::optional<std::u16string> TypingCommand::TextDataForInputEvent() const {
  return Commands().empty() ? text_to_insert_
                            : Commands().back()->TextDataForInputEvent();
}

// static
void TypingCommand::DeleteSelection(Document& document) {
  if (!document.EnsureFrameSelection()
           .ComputeVisibleSelectionInDomTree()
           .IsRange()) {
    return;
  }
  if (TypingCommand* const last_command =
          LastTypingCommandIfStillOpen(document)) {
    last_command->UpdateSelectionIfDifferentFromCurrentSelection();
    last_command->input_type_ = InputEvent::Kind::kNone;
    EditingState editing_state;
    last_command->DeleteSelection(editing_state);
    return;
  }
  bindings::MakeGarbageCollected<TypingCommand>(document,
                                                Type::kDeleteSelection)
      ->Apply();
}

// static
void TypingCommand::DeleteKeyPressed(Document& document,
                                     TextGranularity granularity) {
  // We need to group continuous delete commands alone in a single typing
  // command.
  if (TypingCommand* const last_command =
          LastTypingCommandIfStillOpen(document);
      last_command && granularity == TextGranularity::kCharacter &&
      last_command->type_ == Type::kDeleteKey) {
    last_command->UpdateSelectionIfDifferentFromCurrentSelection();
    last_command->input_type_ = InputEvent::Kind::kNone;
    EditingState editing_state;
    last_command->DeleteKeyPressed(granularity, editing_state);
    return;
  }
  bindings::MakeGarbageCollected<TypingCommand>(document, Type::kDeleteKey,
                                                granularity)
      ->Apply();
}

// static
void TypingCommand::ForwardDeleteKeyPressed(Document& document,
                                            EditingState& editing_state,
                                            TextGranularity granularity) {
  // FIXME: Forward delete in TextEdit appears to open and close a new typing
  // command.
  if (TypingCommand* const last_command =
          LastTypingCommandIfStillOpen(document);
      last_command && granularity == TextGranularity::kCharacter) {
    last_command->UpdateSelectionIfDifferentFromCurrentSelection();
    last_command->input_type_ = InputEvent::Kind::kNone;
    last_command->ForwardDeleteKeyPressed(granularity, editing_state);
    return;
  }
  bindings::MakeGarbageCollected<TypingCommand>(
      document, Type::kForwardDeleteKey, granularity)
      ->Apply();
}

// static
void TypingCommand::InsertText(Document& document,
                               const std::u16string& unfiltered_text,
                               const SelectionInDomTree& selection,
                               EditingState& editing_state) {
  const SelectionForUndoStep selection_for_undo_step(selection);
  const std::u16string text =
      FilterBeforeTextInserted(unfiltered_text, selection_for_undo_step);
  // Do nothing if no need to delete and insert.
  if (selection.IsCaret() && text.empty()) {
    return;
  }
  document.UpdateStyleAndLayout();
  if (!IsWithinScopeOfAnchor(selection)) {
    return;
  }

  // Set the starting and ending selection appropriately if we are using a
  // selection that is different from the current selection.  In the future, we
  // should change EditCommand to deal with custom selections in a general way
  // that can be used by all of the commands.
  if (TypingCommand* const last_command =
          LastTypingCommandIfStillOpen(document)) {
    if (last_command->EndingSelection().AsSelection() != selection) {
      last_command->SetStartingSelection(selection_for_undo_step);
      last_command->SetEndingSelection(selection_for_undo_step);
    }
    last_command->input_type_ = InputEvent::Kind::kInsertText;
    const EventQueueScope event_queue_scope;
    last_command->InsertText(NormalizeTextForInsertion(text), editing_state);
    return;
  }

  auto* const command =
      bindings::MakeGarbageCollected<TypingCommand>(document, text);
  command->input_type_ = InputEvent::Kind::kInsertText;
  FrameSelection& frame_selection = document.EnsureFrameSelection();
  const bool change_selection =
      frame_selection.GetSelectionInDomTree() != selection;
  if (change_selection) {
    command->SetStartingSelection(selection_for_undo_step);
    command->SetEndingSelection(selection_for_undo_step);
  }
  if (!command->Apply()) {
    editing_state.Abort();
    return;
  }
  if (change_selection) {
    command->SetEndingSelection(
        SelectionForUndoStep(frame_selection.GetSelectionInDomTree()));
  }
}

// static
bool TypingCommand::Insert(Document& document,
                           Type type,
                           void (TypingCommand::*insert)(EditingState&)) {
  if (TypingCommand* const last_command =
          LastTypingCommandIfStillOpen(document)) {
    last_command->input_type_ = InputEvent::Kind::kNone;
    EditingState editing_state;
    const EventQueueScope event_queue_scope;
    (last_command->*insert)(editing_state);
    return !editing_state.IsAborted();
  }
  return bindings::MakeGarbageCollected<TypingCommand>(document, type)->Apply();
}

// static
bool TypingCommand::InsertLineBreak(Document& document) {
  return Insert(document, Type::kInsertLineBreak,
                &TypingCommand::InsertLineBreak);
}

// static
bool TypingCommand::InsertParagraphSeparator(Document& document) {
  return Insert(document, Type::kInsertParagraphSeparator,
                &TypingCommand::InsertParagraphSeparator);
}

// static
bool TypingCommand::InsertParagraphSeparatorInQuotedContent(
    Document& document) {
  return Insert(document, Type::kInsertParagraphSeparatorInQuotedContent,
                &TypingCommand::InsertParagraphSeparatorInQuotedContent);
}

// static
void TypingCommand::CloseTyping(Document& document) {
  if (TypingCommand* const last_command =
          LastTypingCommandIfStillOpen(document)) {
    last_command->is_open_ = false;
  }
}

// static
void TypingCommand::CloseTypingIfNeeded(Document& document) {
  if (!document.IsRunningExecCommand()) {
    CloseTyping(document);
  }
}

// static
TypingCommand* TypingCommand::LastTypingCommandIfStillOpen(Document& document) {
  Editor* const editor = document.ExistingEditor();
  CompositeEditCommand* const last_command =
      editor ? editor->LastEditCommand() : nullptr;
  if (!last_command || !last_command->IsTypingCommand()) {
    return nullptr;
  }
  auto* const typing_command = static_cast<TypingCommand*>(last_command);
  return typing_command->is_open_ ? typing_command : nullptr;
}

void TypingCommand::UpdateSelectionIfDifferentFromCurrentSelection() {
  const SelectionInDomTree current_selection =
      GetDocument().EnsureFrameSelection().GetSelectionInDomTree();
  if (current_selection == EndingSelection().AsSelection()) {
    return;
  }
  SetStartingSelection(SelectionForUndoStep(current_selection));
  SetEndingSelection(SelectionForUndoStep(current_selection));
}

void TypingCommand::DoApply(EditingState& editing_state) {
  if (EndingSelection().IsNone() ||
      !EndingSelection().IsValidFor(GetDocument())) {
    return;
  }
  // The scroller that the user types in stays where it is.
  const Node* const anchor_node =
      EndingSelection().Anchor().ComputeContainerNode();
  const LayoutObject* const anchor_box =
      anchor_node ? anchor_node->GetLayoutObject() : nullptr;
  const LayoutBox* const scroll_container =
      anchor_box ? anchor_box->ContainingScrollContainer() : nullptr;
  const SuppressScrollAnchorScope suppress_scope(
      scroll_container ? scroll_container->GetScrollableArea() : nullptr);

  switch (type_) {
    case Type::kDeleteSelection:
      DeleteSelection(editing_state);
      return;
    case Type::kDeleteKey:
      DeleteKeyPressed(granularity_, editing_state);
      return;
    case Type::kForwardDeleteKey:
      ForwardDeleteKeyPressed(granularity_, editing_state);
      return;
    case Type::kInsertText:
      InsertText(text_to_insert_, editing_state);
      return;
    case Type::kInsertLineBreak:
      InsertLineBreak(editing_state);
      return;
    case Type::kInsertParagraphSeparator:
      InsertParagraphSeparator(editing_state);
      return;
    case Type::kInsertParagraphSeparatorInQuotedContent:
      InsertParagraphSeparatorInQuotedContent(editing_state);
      return;
  }
  NOTREACHED();
}

InputEvent::Kind TypingCommand::GetInputType() const {
  if (input_type_ != InputEvent::Kind::kNone) {
    return input_type_;
  }
  switch (type_) {
    // TODO(editing-dev): |DeleteSelection| is used by IME but we don't have
    // direction info.
    case Type::kDeleteSelection:
      return InputEvent::Kind::kDeleteContentBackward;
    case Type::kDeleteKey:
      return DeletionInputTypeFromTextGranularity(DeleteDirection::kBackward,
                                                  granularity_);
    case Type::kForwardDeleteKey:
      return DeletionInputTypeFromTextGranularity(DeleteDirection::kForward,
                                                  granularity_);
    case Type::kInsertText:
      return InputEvent::Kind::kInsertText;
    case Type::kInsertLineBreak:
      return InputEvent::Kind::kInsertLineBreak;
    case Type::kInsertParagraphSeparator:
    case Type::kInsertParagraphSeparatorInQuotedContent:
      return InputEvent::Kind::kInsertParagraph;
  }
  NOTREACHED();
}

bool TypingCommand::IsTypingCommand() const {
  return true;
}

void TypingCommand::TypingAddedToOpenCommand(Type type) {
  if (!GetDocument().GetFrame()) {
    return;
  }
  type_ = type;
  AppliedEditing();
}

void TypingCommand::InsertText(const std::u16string& text,
                               EditingState& editing_state) {
  text_to_insert_ = text;
  // `text` may be the member.
  const std::u16string lines = text;
  if (lines.empty()) {
    InsertTextRunWithoutNewlines(lines, editing_state);
    return;
  }
  size_t offset = 0;
  for (size_t newline = lines.find(u'\n'); newline != std::u16string::npos;
       newline = lines.find(u'\n', offset)) {
    if (newline > offset) {
      InsertTextRunWithoutNewlines(lines.substr(offset, newline - offset),
                                   editing_state);
      if (editing_state.IsAborted()) {
        return;
      }
    }
    InsertParagraphSeparator(editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
    offset = newline + 1;
  }
  if (offset < lines.size()) {
    InsertTextRunWithoutNewlines(lines.substr(offset), editing_state);
  }
}

void TypingCommand::InsertTextRunWithoutNewlines(const std::u16string& text,
                                                 EditingState& editing_state) {
  auto* const command =
      bindings::MakeGarbageCollected<InsertTextCommand>(GetDocument(), text);
  command->SetStartingSelection(EndingSelection());
  command->SetEndingSelection(EndingSelection());
  ApplyCommandToComposite(*command, editing_state);
  if (!editing_state.IsAborted()) {
    TypingAddedToOpenCommand(Type::kInsertText);
  }
}

void TypingCommand::InsertLineBreak(EditingState& editing_state) {
  if (!CanAppendNewLineFeedToSelection(EndingSelection())) {
    return;
  }
  ApplyCommandToComposite(
      *bindings::MakeGarbageCollected<InsertLineBreakCommand>(GetDocument()),
      editing_state);
  if (!editing_state.IsAborted()) {
    TypingAddedToOpenCommand(Type::kInsertLineBreak);
  }
}

void TypingCommand::InsertParagraphSeparator(EditingState& editing_state) {
  if (!CanAppendNewLineFeedToSelection(EndingSelection())) {
    return;
  }
  ApplyCommandToComposite(
      *bindings::MakeGarbageCollected<InsertParagraphSeparatorCommand>(
          GetDocument()),
      editing_state);
  if (!editing_state.IsAborted()) {
    TypingAddedToOpenCommand(Type::kInsertParagraphSeparator);
  }
}

void TypingCommand::InsertParagraphSeparatorInQuotedContent(
    EditingState& editing_state) {
  // If the selection starts inside a table, just insert the paragraph separator
  // normally Breaking the blockquote would also break apart the table, which is
  // unecessary when inserting a newline
  if (EnclosingNodeOfType(EndingSelection().Start(), &IsTableStructureNode)) {
    InsertParagraphSeparator(editing_state);
    return;
  }
  ApplyCommandToComposite(
      *bindings::MakeGarbageCollected<BreakBlockquoteCommand>(GetDocument()),
      editing_state);
  if (!editing_state.IsAborted()) {
    TypingAddedToOpenCommand(Type::kInsertParagraphSeparatorInQuotedContent);
  }
}

bool TypingCommand::MakeEditableRootEmpty(EditingState& editing_state) {
  Element* const root =
      const_cast<Element*>(RootEditableElementOf(EndingSelection().Anchor()));
  if (!root || !root->FirstChild()) {
    return false;
  }
  if (root->FirstChild() == root->LastChild() &&
      IsHTMLElementNamed(*root->FirstChild(), u"br") &&
      root->GetLayoutObject() && root->GetLayoutObject()->IsLayoutBlockFlow()) {
    // If there is a single child and it could be a placeholder, leave it
    // alone.
    return false;
  }

  // The selection is updated prior to the removal of the element
  // that makes the node empty. (see crbug.com/40876506)
  const auto new_selection =
      SelectionInDomTree::Collapsed(Position::FirstPositionInNode(*root));
  GetDocument().EnsureFrameSelection().SetSelectionByEdit(new_selection);
  SetEndingSelection(SelectionForUndoStep(new_selection));

  RemoveAllChildrenIfPossible(*root, editing_state);
  if (editing_state.IsAborted() || root->FirstChild()) {
    return false;
  }
  AddBlockPlaceholderIfNeeded(root, editing_state);
  return !editing_state.IsAborted();
}

void TypingCommand::DeleteKeyPressed(TextGranularity granularity,
                                     EditingState& editing_state) {
  if (!GetDocument().GetFrame()) {
    return;
  }
  if (EndingSelection().IsRange()) {
    DeleteSelectionByKey(EndingSelection(), Type::kDeleteKey, editing_state);
    return;
  }
  DCHECK(EndingSelection().IsCaret());

  // After breaking out of an empty mail blockquote, we still want continue
  // with the deletion so actual content will get deleted, and not just the
  // quote style.
  const bool break_out_result =
      BreakOutOfEmptyMailBlockquotedParagraph(editing_state);
  if (editing_state.IsAborted()) {
    return;
  }
  if (break_out_result) {
    TypingAddedToOpenCommand(Type::kDeleteKey);
  }

  GetDocument().UpdateStyleAndLayout();
  const VisibleSelection extended_selection =
      ExtendSelection(EndingSelection().AsSelection(),
                      SelectionModifyDirection::kBackward, granularity);

  const Position visible_start =
      EndingVisibleSelection().VisibleStart().GetPosition();
  const Position previous_position =
      PreviousPositionOf(visible_start,
                         EditingBoundaryCrossingRule::kCannotCross)
          .GetPosition();
  const Node* const enclosing_table_cell =
      EnclosingNodeOfType(visible_start, &IsTableCell);
  if (previous_position.IsNull() ||
      enclosing_table_cell !=
          EnclosingNodeOfType(previous_position, &IsTableCell)) {
    // When the caret is at the start of the editable area, or cell, in an
    // empty list item, break out of the list item.
    const bool break_out_of_empty_list_item_result =
        BreakOutOfEmptyListItem(editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
    if (break_out_of_empty_list_item_result) {
      TypingAddedToOpenCommand(Type::kDeleteKey);
      return;
    }
  }
  if (previous_position.IsNull()) {
    // When there are no visible positions in the editing root, delete its
    // entire contents.
    if (NextPositionOf(PositionWithAffinity(visible_start),
                       EditingBoundaryCrossingRule::kCannotCross)
            .IsNull() &&
        MakeEditableRootEmpty(editing_state)) {
      TypingAddedToOpenCommand(Type::kDeleteKey);
      return;
    }
    if (editing_state.IsAborted()) {
      return;
    }
  }

  // If we have a caret selection at the beginning of a cell, we have
  // nothing to do.
  if (enclosing_table_cell &&
      visible_start == CreateVisiblePosition(
                           Position::FirstPositionInNode(*enclosing_table_cell))
                           .GetPosition()) {
    return;
  }

  // If the caret is just after a table, select the table and don't delete
  // anything.
  if (const Element* const table = TableElementJustBefore(visible_start)) {
    SetEndingSelection(
        SelectionForUndoStep(SelectionInDomTree::FromBaseAndExtent(
            Position::BeforeNode(*table), EndingSelection().Start())));
    TypingAddedToOpenCommand(Type::kDeleteKey);
    return;
  }

  DeleteSelectionByKey(
      granularity == TextGranularity::kCharacter
          ? AdjustSelectionForBackwardDelete(extended_selection.AsSelection())
          : SelectionForUndoStep(extended_selection.AsSelection()),
      Type::kDeleteKey, editing_state);
}

void TypingCommand::ForwardDeleteKeyPressed(TextGranularity granularity,
                                            EditingState& editing_state) {
  if (!GetDocument().GetFrame()) {
    return;
  }
  if (EndingSelection().IsRange()) {
    DeleteSelectionByKey(EndingSelection(), Type::kForwardDeleteKey,
                         editing_state);
    return;
  }
  DCHECK(EndingSelection().IsCaret());

  GetDocument().UpdateStyleAndLayout();
  // Handle delete at beginning-of-block case.
  // Do nothing in the case that the caret is at the start of a
  // root editable element or at the start of a document.
  VisibleSelection selection_to_delete =
      ExtendSelection(EndingSelection().AsSelection(),
                      SelectionModifyDirection::kForward, granularity);

  Position downstream_end = MostForwardCaretPosition(EndingSelection().End());
  const PositionWithAffinity visible_end =
      EndingVisibleSelection().VisibleEnd();
  if (const Node* const enclosing_table_cell =
          EnclosingNodeOfType(visible_end.GetPosition(), &IsTableCell);
      enclosing_table_cell &&
      visible_end.GetPosition() ==
          CreateVisiblePosition(
              Position::LastPositionInNode(*enclosing_table_cell))
              .GetPosition()) {
    return;
  }
  if (IsEndOfParagraph(visible_end.GetPosition())) {
    downstream_end = MostForwardCaretPosition(
        NextPositionOf(visible_end, EditingBoundaryCrossingRule::kCannotCross)
            .GetPosition());
  }
  // When deleting tables: Select the table first, then perform the deletion
  if (Node* const container = downstream_end.ComputeContainerNode();
      IsDisplayInsideTable(container) &&
      downstream_end.ComputeOffsetInContainerNode() <=
          CaretMinOffset(*container)) {
    SetEndingSelection(
        SelectionForUndoStep(SelectionInDomTree::FromBaseAndExtent(
            EndingSelection().End(), Position::AfterNode(*container))));
    TypingAddedToOpenCommand(Type::kForwardDeleteKey);
    return;
  }

  // deleting to end of paragraph when at end of paragraph needs to merge
  // the next paragraph (if any)
  if (granularity == TextGranularity::kParagraphBoundary &&
      selection_to_delete.IsCaret() &&
      IsEndOfParagraph(selection_to_delete.VisibleEnd().GetPosition())) {
    selection_to_delete = ExtendSelection(selection_to_delete.AsSelection(),
                                          SelectionModifyDirection::kForward,
                                          TextGranularity::kCharacter);
  }
  DeleteSelectionByKey(SelectionForUndoStep(selection_to_delete.AsSelection()),
                       Type::kForwardDeleteKey, editing_state);
}

void TypingCommand::DeleteSelectionByKey(const SelectionForUndoStep& selection,
                                         Type type,
                                         EditingState& editing_state) {
  DCHECK(!selection.IsNone());
  if (!selection.IsRange()) {
    return;
  }
  ApplyCommandToComposite(
      *bindings::MakeGarbageCollected<DeleteSelectionCommand>(
          GetDocument(), selection,
          DeleteSelectionOptions{
              // Although the 'selection' to delete is indeed a Range, it may
              // have been built from a Caret selection; in that case we don't
              // want to expand so that the table structure is deleted as well.
              .expand_for_special_elements = EndingSelection().IsRange(),
              .merge_blocks_after_delete = true,
              .sanitize_markup = true,
          }),
      editing_state);
  if (!editing_state.IsAborted()) {
    TypingAddedToOpenCommand(type);
  }
}

void TypingCommand::DeleteSelection(EditingState& editing_state) {
  if (CompositeEditCommand::DeleteSelection(
          editing_state, {.expand_for_special_elements = true,
                          .merge_blocks_after_delete = true,
                          .sanitize_markup = true})) {
    TypingAddedToOpenCommand(Type::kDeleteSelection);
  }
}

}  // namespace mitto
