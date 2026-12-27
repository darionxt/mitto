// Copyright (C) 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2005, 2008 Apple Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/editing/commands/composite_edit_command.cc
// Upstream: third_party/blink/renderer/core/editing/commands/remove_node_preserving_children_command.cc
// Upstream: third_party/blink/renderer/core/editing/commands/split_text_node_containing_element_command.cc

#include "mitto/dom/composite_edit_command.h"

#include <stdint.h>

#include <string>
#include <string_view>

#include "base/check.h"
#include "base/check_op.h"
#include "base/notreached.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/compare_positions.h"
#include "mitto/dom/delete_selection_command.h"
#include "mitto/dom/document.h"
#include "mitto/dom/document_fragment.h"
#include "mitto/dom/edit_command.h"
#include "mitto/dom/editing_commands_utilities.h"
#include "mitto/dom/editing_strategy.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/editor.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_queue_scope.h"
#include "mitto/dom/frame_selection.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_element_factory.h"
#include "mitto/dom/input_event.h"
#include "mitto/dom/node.h"
#include "mitto/dom/node_traversal.h"
#include "mitto/dom/paragraph_copy.h"
#include "mitto/dom/position.h"
#include "mitto/dom/position_units.h"
#include "mitto/dom/relocatable_position.h"
#include "mitto/dom/replace_selection_command.h"
#include "mitto/dom/selection_for_undo_step.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/simple_edit_commands.h"
#include "mitto/dom/text.h"
#include "mitto/dom/text_iterator.h"
#include "mitto/dom/undo_step.h"
#include "mitto/dom/visible_position.h"
#include "mitto/dom/visible_selection.h"
#include "mitto/dom/visible_units.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_text.h"
#include "mitto/style/computed_style.h"

namespace mitto {

namespace {

Text* AsText(Node* node) {
  return node && node->IsTextNode() ? static_cast<Text*>(node) : nullptr;
}

NodeVector ChildrenOf(const Node& parent) {
  NodeVector children;
  for (Node* child = parent.FirstChild(); child; child = child->NextSibling()) {
    children.emplace_back(child);
  }
  return children;
}

bool IsWhitespaceForRebalance(const Text& text_node, char16_t character) {
  if (character == '\n') {
    const LayoutObject* const layout_object = text_node.GetLayoutObject();
    return !layout_object || !layout_object->Style().ShouldPreserveBreaks();
  }
  return IsWhitespace(character);
}

// Whether nothing of the text shows.
bool IsInsignificantText(const LayoutText& layout_text) {
  // Spaces that break a line are in none, but have a length in the text.
  return !layout_text.HasInlineFragments() &&
         !layout_text.HasNonCollapsedText();
}

bool IsEmptyListItem(const LayoutBlockFlow& block_flow) {
  return block_flow.Style().IsDisplayListItem() && !block_flow.FirstChild();
}

}  // namespace

CompositeEditCommand::CompositeEditCommand(Document& document)
    : EditCommand(document) {
  document.UpdateStyleAndLayout();
  starting_selection_ =
      SelectionForUndoStep(document.EnsureFrameSelection()
                               .ComputeVisibleSelectionInDomTree()
                               .AsSelection());
  ending_selection_ = starting_selection_;
}

CompositeEditCommand::~CompositeEditCommand() = default;

void CompositeEditCommand::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(parent_);
  visitor->Trace(commands_);
  visitor->Trace(starting_selection_);
  visitor->Trace(ending_selection_);
  visitor->Trace(undo_step_);
  EditCommand::Trace(visitor);
}

bool CompositeEditCommand::Apply() {
  EnsureUndoStep();

  // Changes to the document may have been made since the last editing operation
  // that require a layout. Low level operations, like RemoveNodeCommand, don't
  // require a layout because the high level operations that use them perform
  // one if one is necessary (like for the creation of visible positions).
  GetDocument().UpdateStyleAndLayout();

  EditingState editing_state;
  const EventQueueScope event_queue_scope;
  DoApply(editing_state);
  // A script that a removed frame ran may have taken the document's own.
  if (!GetDocument().GetFrame()) {
    return false;
  }
  if (!IsTypingCommand()) {
    AppliedEditing();
  }
  return !editing_state.IsAborted();
}

InputEvent::Kind CompositeEditCommand::GetInputType() const {
  return InputEvent::Kind::kNone;
}

DataTransfer* CompositeEditCommand::DataTransferForInputEvent() const {
  return nullptr;
}

bool CompositeEditCommand::IsTypingCommand() const {
  return false;
}

bool CompositeEditCommand::IsDragAndDropCommand() const {
  return false;
}

void CompositeEditCommand::SetStartingSelection(
    const SelectionForUndoStep& selection) {
  for (CompositeEditCommand* command = this;;
       command = command->parent_.Get()) {
    if (command->undo_step_) {
      command->undo_step_->SetStartingSelection(selection);
    }
    command->starting_selection_ = selection;
    const CompositeEditCommand* const parent = command->parent_.Get();
    if (!parent ||
        (!parent->commands_.empty() && parent->commands_[0] == command)) {
      return;
    }
  }
}

void CompositeEditCommand::SetEndingSelection(
    const SelectionForUndoStep& selection) {
  for (CompositeEditCommand* command = this; command;
       command = command->parent_.Get()) {
    if (command->undo_step_) {
      command->undo_step_->SetEndingSelection(selection);
    }
    command->ending_selection_ = selection;
  }
}

void CompositeEditCommand::AppliedEditing() {
  const EventQueueScope scope;

  UndoStep& undo_step = EnsureUndoStep();
  DispatchInputEventEditableContentChanged(
      undo_step.StartingSelection().RootEditableElement(),
      undo_step.EndingSelection().RootEditableElement(), GetInputType(),
      TextDataForInputEvent(), DataTransferForInputEvent());
  ChangeSelectionAfterCommand(GetDocument(), ending_selection_);

  Editor& editor = GetDocument().EnsureEditor();
  CompositeEditCommand* const last_edit_command = editor.LastEditCommand();
  if (last_edit_command == this) {
    // The user goes on typing.
    DCHECK(IsTypingCommand());
    return;
  }
  if (last_edit_command && last_edit_command->IsDragAndDropCommand() &&
      (GetInputType() == InputEvent::Kind::kDeleteByDrag ||
       GetInputType() == InputEvent::Kind::kInsertFromDrop)) {
    // Only register undo entry when combined with other commands.
    const bool is_registered = last_edit_command->undo_step_;
    UndoStep& step_of_drop = last_edit_command->EnsureUndoStep();
    if (!is_registered) {
      editor.RegisterUndoStep(step_of_drop);
    }
    step_of_drop.SetEndingSelection(undo_step.EndingSelection());
    editor.DidSetEndingSelection(step_of_drop);
    step_of_drop.Append(undo_step);
    return;
  }
  editor.SetLastEditCommand(this);
  editor.RegisterUndoStep(undo_step);
}

UndoStep& CompositeEditCommand::EnsureUndoStep() {
  CompositeEditCommand* command = this;
  while (command->parent_) {
    command = command->parent_.Get();
  }
  if (!command->undo_step_) {
    command->undo_step_ = bindings::MakeGarbageCollected<UndoStep>(
        GetDocument(), starting_selection_, ending_selection_);
  }
  return *command->undo_step_;
}

void CompositeEditCommand::ApplyCommandToComposite(
    SimpleEditCommand& command,
    EditingState& editing_state) {
  command.DoApply(editing_state);
  if (editing_state.IsAborted()) {
    return;
  }
  EnsureUndoStep().Append(command);
  commands_.push_back(&command);
}

void CompositeEditCommand::ApplyCommandToComposite(
    CompositeEditCommand& command,
    EditingState& editing_state) {
  DCHECK(!command.parent_);
  DCHECK(!command.undo_step_);
  command.parent_ = this;
  command.starting_selection_ = ending_selection_;
  command.ending_selection_ = ending_selection_;
  command.DoApply(editing_state);
  if (editing_state.IsAborted()) {
    command.parent_ = nullptr;
    return;
  }
  commands_.push_back(&command);
}

void CompositeEditCommand::ApplySimpleCommand(SimpleEditCommand& command) {
  EditingState editing_state;
  ApplyCommandToComposite(command, editing_state);
  DCHECK(!editing_state.IsAborted());
}

VisibleSelection CompositeEditCommand::EndingVisibleSelection() const {
  GetDocument().UpdateStyleAndLayout();
  return VisibleSelection(ending_selection_.AsSelection());
}

void CompositeEditCommand::AppendNode(Node& node,
                                      Node& parent,
                                      EditingState& editing_state) {
  // An object's fallback content may have no box yet.
  if ((!CanHaveChildrenForEditing(parent) &&
       !IsHTMLElementNamed(parent, u"object")) ||
      !CanEditChildrenOf(parent)) {
    editing_state.Abort();
    return;
  }
  ApplyCommandToComposite(
      *bindings::MakeGarbageCollected<AppendNodeCommand>(parent, node),
      editing_state);
}

void CompositeEditCommand::InsertNodeBefore(Node& insert_child,
                                            Node& ref_child,
                                            EditingState& editing_state) {
  const Node* const parent = ref_child.ParentNode();
  if (GetDocument().Body() == &ref_child || !parent) {
    editing_state.Abort();
    return;
  }
  GetDocument().UpdateStyleAndLayout();
  if (!CanEditChildrenOf(*parent)) {
    editing_state.Abort();
    return;
  }
  ApplyCommandToComposite(
      *bindings::MakeGarbageCollected<InsertNodeBeforeCommand>(insert_child,
                                                               ref_child),
      editing_state);
}

void CompositeEditCommand::InsertNodeAfter(Node& insert_child,
                                           Node& ref_child,
                                           EditingState& editing_state) {
  Node* const parent = ref_child.ParentNode();
  if (!parent || GetDocument().Body() == &ref_child) {
    editing_state.Abort();
    return;
  }
  DCHECK(!parent->IsShadowRoot());
  if (Node* const next = ref_child.NextSibling()) {
    InsertNodeBefore(insert_child, *next, editing_state);
  } else {
    AppendNode(insert_child, *parent, editing_state);
  }
}

void CompositeEditCommand::InsertNodeListAfter(
    const NodeVector& insert_children,
    Node& ref_child,
    EditingState& editing_state) {
  Node* const parent = ref_child.ParentNode();
  if (!parent || GetDocument().Body() == &ref_child || !IsEditable(*parent)) {
    editing_state.Abort();
    return;
  }
  DCHECK(!parent->IsShadowRoot());
  ApplyCommandToComposite(
      *bindings::MakeGarbageCollected<InsertNodeListBeforeCommand>(
          insert_children, *parent, ref_child.NextSibling()),
      editing_state);
}

void CompositeEditCommand::InsertNodeAt(Node& insert_child,
                                        const Position& editing_position,
                                        EditingState& editing_state) {
  GetDocument().UpdateStyleAndLayout();
  if (!IsEditablePosition(editing_position)) {
    editing_state.Abort();
    return;
  }
  // For editing positions like [table, 0], insert before the table,
  // likewise for replaced elements, brs, etc.
  const Position position = editing_position.ParentAnchoredEquivalent();
  Node& ref_child = *position.AnchorNode();
  const uint32_t offset = position.OffsetInContainerNode();

  if (CanHaveChildrenForEditing(ref_child)) {
    if (Node* const child = NodeTraversal::ChildAt(ref_child, offset)) {
      InsertNodeBefore(insert_child, *child, editing_state);
    } else {
      AppendNode(insert_child, ref_child, editing_state);
    }
    return;
  }
  if (CaretMinOffset(ref_child) >= offset) {
    InsertNodeBefore(insert_child, ref_child, editing_state);
    return;
  }
  Text* const text = AsText(&ref_child);
  if (text && EditingStrategy::CaretMaxOffset(ref_child) > offset) {
    SplitTextNode(*text, offset);
    // Synchronous events from the text node insertion may have removed it.
    if (ref_child.IsConnected()) {
      InsertNodeBefore(insert_child, ref_child, editing_state);
    }
    return;
  }
  InsertNodeAfter(insert_child, ref_child, editing_state);
}

void CompositeEditCommand::InsertNodeAtTabSpanPosition(
    Node& node,
    const Position& position,
    EditingState& editing_state) {
  InsertNodeAt(node, PositionOutsideTabSpan(position), editing_state);
}

void CompositeEditCommand::RemoveNode(Node* node, EditingState& editing_state) {
  const Node* const parent = node ? node->ParentNode() : nullptr;
  if (!parent || parent->IsShadowRoot()) {
    return;
  }
  if (!node->GetDocument().GetFrame()) {
    editing_state.Abort();
    return;
  }
  ApplyCommandToComposite(
      *bindings::MakeGarbageCollected<RemoveNodeCommand>(*node), editing_state);
}

void CompositeEditCommand::RemoveNodePreservingChildren(
    Node& node,
    EditingState& editing_state) {
  const Node* const parent = node.ParentNode();
  if (!node.GetDocument().GetFrame() || !parent || !IsEditable(*parent)) {
    editing_state.Abort();
    return;
  }
  // A command of its own in Blink, so what the command that asks for it does
  // when it removes a node does not run.
  const NodeVector children = ChildrenOf(node);
  for (const cppgc::Persistent<Node>& child : children) {
    CompositeEditCommand::RemoveNode(child.Get(), editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
    InsertNodeBefore(*child, node, editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
  }
  CompositeEditCommand::RemoveNode(&node, editing_state);
}

void CompositeEditCommand::RemoveNodeAndPruneAncestors(
    Node& node,
    EditingState& editing_state,
    const Node* exclude_node) {
  DCHECK_NE(&node, exclude_node);
  Node* const parent = node.ParentNode();
  RemoveNode(&node, editing_state);
  if (editing_state.IsAborted()) {
    return;
  }
  Prune(parent, editing_state, exclude_node);
}

void CompositeEditCommand::Prune(Node* node,
                                 EditingState& editing_state,
                                 const Node* exclude_node) {
  RemoveNode(HighestNodeToRemoveInPruning(node, exclude_node), editing_state);
}

void CompositeEditCommand::RemoveAllChildrenIfPossible(
    Node& container,
    EditingState& editing_state) {
  Node* child = container.FirstChild();
  while (child) {
    Node* const next = child->NextSibling();
    RemoveNode(child, editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
    if (next && next->ParentNode() != &container) {
      // A script moved it out.
      return;
    }
    child = next;
  }
}

void CompositeEditCommand::RemoveChildrenInRange(Node& node,
                                                 uint32_t from,
                                                 uint32_t to,
                                                 EditingState& editing_state) {
  NodeVector children;
  Node* child = NodeTraversal::ChildAt(node, from);
  for (uint32_t i = from; child && i < to; ++i) {
    children.emplace_back(child);
    child = child->NextSibling();
  }
  for (const cppgc::Persistent<Node>& to_remove : children) {
    RemoveNode(to_remove.Get(), editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
  }
}

bool CompositeEditCommand::IsRemovableBlock(const Node& node) {
  if (!IsHTMLElementNamed(node, u"div")) {
    return false;
  }
  const Node* const parent = node.ParentNode();
  if (parent && parent->FirstChild() != parent->LastChild()) {
    return false;
  }
  return !static_cast<const Element&>(node).HasAttributes();
}

void CompositeEditCommand::MoveRemainingSiblingsToNewParent(
    Node* node,
    const Node* past_last_node_to_move,
    Element& new_parent,
    EditingState& editing_state) {
  NodeVector nodes_to_move;
  for (; node && node != past_last_node_to_move; node = node->NextSibling()) {
    nodes_to_move.emplace_back(node);
  }
  for (const cppgc::Persistent<Node>& to_move : nodes_to_move) {
    RemoveNode(to_move.Get(), editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
    AppendNode(*to_move, new_parent, editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
  }
}

void CompositeEditCommand::MergeIdenticalElements(Element& first,
                                                  Element& second,
                                                  EditingState& editing_state) {
  DCHECK(!second.IsInclusiveAncestorOf(first));
  if (first.NextSibling() != &second) {
    RemoveNode(&second, editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
    InsertNodeAfter(second, first, editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
  }
  ApplyCommandToComposite(
      *bindings::MakeGarbageCollected<MergeIdenticalElementsCommand>(first,
                                                                     second),
      editing_state);
}

void CompositeEditCommand::SplitElement(Element& element, Node& at_child) {
  ApplySimpleCommand(
      *bindings::MakeGarbageCollected<SplitElementCommand>(element, at_child));
}

void CompositeEditCommand::WrapContentsInDummySpan(Element& element) {
  ApplySimpleCommand(
      *bindings::MakeGarbageCollected<WrapContentsInDummySpanCommand>(element));
}

void CompositeEditCommand::RemoveElementAttribute(Element& element,
                                                  const std::u16string& name) {
  ApplySimpleCommand(*bindings::MakeGarbageCollected<SetNodeAttributeCommand>(
      element, name, std::nullopt));
}

Node& CompositeEditCommand::SplitTreeToNode(Node& start, Node& end) {
  DCHECK_NE(&start, &end);
  if (!end.IsInclusiveAncestorOf(start)) {
    return end;
  }

  Node* node = &start;
  for (; node->ParentNode() != &end; node = node->ParentNode()) {
    Node* const parent = node->ParentNode();
    if (!parent || !parent->IsElementNode()) {
      break;
    }

    GetDocument().UpdateStyleAndLayout();
    // Do not split a node when doing so introduces an empty node.
    if (node->PreviousSibling() &&
        MostBackwardCaretPosition(Position::FirstPositionInNode(*parent)) !=
            MostBackwardCaretPosition(
                Position::BeforeNode(*node).ToOffsetInAnchor())) {
      SplitElement(static_cast<Element&>(*parent), *node);
    }
  }
  return *node;
}

void CompositeEditCommand::InsertTextIntoNode(Text& node,
                                              uint32_t offset,
                                              const std::u16string& text) {
  if (!text.empty()) {
    ReplaceTextInNode(node, offset, /*count=*/0, text);
  }
}

void CompositeEditCommand::DeleteTextFromNode(Text& node,
                                              uint32_t offset,
                                              uint32_t count) {
  ReplaceTextInNode(node, offset, count, std::u16string());
}

void CompositeEditCommand::ReplaceTextInNode(
    Text& node,
    uint32_t offset,
    uint32_t count,
    const std::u16string& replacement_text) {
  ApplySimpleCommand(*bindings::MakeGarbageCollected<ReplaceTextCommand>(
      node, offset, count, replacement_text));
}

Position CompositeEditCommand::ReplaceSelectedTextInNode(
    const std::u16string& text) {
  const Position start = ending_selection_.Start();
  const Position end = ending_selection_.End();
  Text* const text_node = AsText(start.ComputeContainerNode());
  if (!text_node || text_node != end.ComputeContainerNode() ||
      TabSpanElementOf(*text_node)) {
    return Position();
  }
  const uint32_t offset = start.OffsetInContainerNode();
  ReplaceTextInNode(*text_node, offset, end.OffsetInContainerNode() - offset,
                    text);
  return Position(text_node, offset + static_cast<uint32_t>(text.size()));
}

void CompositeEditCommand::SplitTextNode(Text& node, uint32_t offset) {
  ApplySimpleCommand(
      *bindings::MakeGarbageCollected<SplitTextNodeCommand>(node, offset));
}

void CompositeEditCommand::SplitTextNodeContainingElement(Text& text,
                                                          uint32_t offset) {
  SplitTextNode(text, offset);

  Element* parent = text.ParentElement();
  if (!parent || !parent->ParentElement() ||
      !IsEditable(*parent->ParentElement())) {
    return;
  }
  const LayoutObject* const layout_object = parent->GetLayoutObject();
  if (!layout_object || !layout_object->IsInline()) {
    WrapContentsInDummySpan(*parent);
    Node* const first_child = parent->FirstChild();
    if (!first_child || !first_child->IsElementNode()) {
      return;
    }
    parent = static_cast<Element*>(first_child);
  }
  SplitElement(*parent, text);
}

Position CompositeEditCommand::PositionOutsideTabSpan(
    const Position& position) {
  Node* const anchor_node = position.AnchorNode();
  Element* const tab_span =
      anchor_node ? TabSpanElementOf(*anchor_node) : nullptr;
  if (!tab_span) {
    return position;
  }

  switch (position.AnchorType()) {
    case PositionAnchorType::kAfterChildren:
      NOTREACHED();
    case PositionAnchorType::kOffsetInAnchor:
      break;
    case PositionAnchorType::kBeforeAnchor:
      return Position::InParentBeforeNode(*anchor_node);
    case PositionAnchorType::kAfterAnchor:
      return Position::InParentAfterNode(*anchor_node);
  }

  GetDocument().UpdateStyleAndLayout();
  const uint32_t offset = position.OffsetInContainerNode();
  if (offset <= CaretMinOffset(*anchor_node)) {
    return Position::InParentBeforeNode(*tab_span);
  }
  if (offset >= EditingStrategy::CaretMaxOffset(*anchor_node)) {
    return Position::InParentAfterNode(anchor_node->NextSibling() ? *anchor_node
                                                                  : *tab_span);
  }
  SplitTextNodeContainingElement(static_cast<Text&>(*anchor_node), offset);
  return Position::InParentBeforeNode(*tab_span);
}

bool CompositeEditCommand::CanRebalance(const Position& position) const {
  GetDocument().UpdateStyleAndLayout();

  const Text* const text_node = AsText(position.ComputeContainerNode());
  if (!position.IsOffsetInAnchor() || !text_node ||
      !IsRichlyEditable(*text_node) || text_node->Length() == 0) {
    return false;
  }
  const LayoutObject* const layout_object = text_node->GetLayoutObject();
  return !layout_object || !layout_object->Style().ShouldPreserveWhiteSpaces();
}

// Like Blink's, it doesn't go into the texts beside this one.
Position CompositeEditCommand::PositionAvoidingSpecialElementBoundary(
    const Position& original) {
  GetDocument().UpdateStyleAndLayout();
  const Element* const enclosing_anchor = EnclosingAnchorElement(original);
  // Don't avoid block level anchors, because that would insert content into the
  // wrong paragraph.
  if (!enclosing_anchor || IsEnclosingBlock(*enclosing_anchor)) {
    return original;
  }
  const PositionWithAffinity caret = CreateVisiblePosition(original);
  const bool is_first =
      caret.GetPosition() ==
      CreateVisiblePosition(Position::FirstPositionInNode(*enclosing_anchor))
          .GetPosition();
  const bool is_last =
      caret.GetPosition() ==
      CreateVisiblePosition(Position::LastPositionInNode(*enclosing_anchor))
          .GetPosition();
  if (!is_first && !is_last) {
    return original;
  }
  const Element* const enclosing_block = EnclosingBlock(
      Position::FirstPositionInOrBeforeNode(*original.AnchorNode()));
  if (enclosing_block &&
      NodeTraversal::IsDescendantOf(*enclosing_block, *enclosing_anchor)) {
    return original;
  }

  // Don't insert outside an anchor if doing so would skip over a line break.
  // It would probably be safe to move the line break so that we could still
  // avoid the anchor here.
  if (is_last && LineBreakExistsAtVisiblePosition(caret) &&
      NodeTraversal::IsDescendantOf(
          *MostForwardCaretPosition(caret.GetPosition()).AnchorNode(),
          *enclosing_anchor)) {
    return original;
  }

  // If visually just after the anchor, insert *inside* the anchor unless it's
  // the last VisiblePosition in the document, to match NSTextView.
  // If visually just before an anchor, insert *outside* the anchor unless it's
  // the first VisiblePosition in a paragraph, to match NSTextView.
  const Position result = is_first
                              ? Position::InParentBeforeNode(*enclosing_anchor)
                              : Position::InParentAfterNode(*enclosing_anchor);
  return RootEditableElementOf(result) ? result : original;
}

void CompositeEditCommand::RebalanceWhitespaceAt(const Position& position) {
  if (!CanRebalance(position)) {
    return;
  }

  // If the rebalance is for the single offset, and neither text[offset] nor
  // text[offset - 1] are some form of whitespace, do nothing.
  Text& text_node = static_cast<Text&>(*position.ComputeContainerNode());
  const std::u16string& text = text_node.Data();
  const uint32_t offset = position.OffsetInContainerNode();
  const bool is_at_whitespace =
      (offset < text.size() && IsWhitespace(text[offset])) ||
      (offset > 0 && IsWhitespace(text[offset - 1]));
  if (is_at_whitespace) {
    RebalanceWhitespaceOnTextSubstring(text_node, offset, offset);
  }
}

void CompositeEditCommand::RebalanceWhitespace() {
  const VisibleSelection selection = EndingVisibleSelection();
  if (selection.IsNone()) {
    return;
  }
  RebalanceWhitespaceAt(selection.Start());
  if (selection.IsRange()) {
    RebalanceWhitespaceAt(selection.End());
  }
}

void CompositeEditCommand::RebalanceWhitespaceOnTextSubstring(
    Text& text_node,
    uint32_t start_offset,
    uint32_t end_offset) {
  const std::u16string text = text_node.Data();
  DCHECK(!text.empty());

  // Set upstream and downstream to define the extent of the whitespace
  // surrounding text[offset].
  uint32_t upstream = start_offset;
  while (upstream > 0 &&
         IsWhitespaceForRebalance(text_node, text[upstream - 1])) {
    --upstream;
  }
  uint32_t downstream = end_offset;
  while (downstream < text.size() &&
         IsWhitespaceForRebalance(text_node, text[downstream])) {
    ++downstream;
  }
  const uint32_t length = downstream - upstream;
  if (!length) {
    return;
  }

  GetDocument().UpdateStyleAndLayout();
  const bool is_start_of_paragraph =
      IsStartOfParagraph(Position(text_node, upstream));
  const bool is_end_of_paragraph =
      IsEndOfParagraph(Position(text_node, downstream));

  // The texts beside this one may have white space too, which this doesn't get,
  // so a no-break space goes at an end of the data as well, but for the end
  // before a text that starts with none.
  const Text* const next_text_node = AsText(text_node.NextSibling());
  const bool next_sibling_is_text_node =
      next_text_node && next_text_node->Length() &&
      !IsWhitespace(next_text_node->Data()[0]);
  const bool should_emit_nbsp_before_end =
      (is_end_of_paragraph || downstream == text.size()) &&
      !next_sibling_is_text_node;
  const std::u16string_view whitespace =
      std::u16string_view(text).substr(upstream, length);
  const std::u16string rebalanced = StringWithRebalancedWhitespace(
      whitespace, is_start_of_paragraph || !upstream,
      should_emit_nbsp_before_end);
  if (whitespace != rebalanced) {
    ReplaceTextInNode(text_node, upstream, length, rebalanced);
  }
}

void CompositeEditCommand::DeleteInsignificantText(Text& text_node,
                                                   uint32_t start,
                                                   uint32_t end) {
  if (start >= end) {
    return;
  }

  GetDocument().UpdateStyleAndLayout();
  const auto* const layout_text =
      DynamicTo<LayoutText>(text_node.GetLayoutObject());
  if (!layout_text) {
    return;
  }
  if (IsInsignificantText(*layout_text)) {
    // Removing a Text node won't dispatch synchronous events.
    EditingState editing_state;
    RemoveNode(&text_node, editing_state);
    DCHECK(!editing_state.IsAborted());
    return;
  }
  if (start >= text_node.Length() || end > text_node.Length()) {
    return;
  }
  // Replace the text between start and end with collapsed version.
  ReplaceTextInNode(text_node, start, end - start,
                    OriginalText(EphemeralRange(Position(text_node, start),
                                                Position(text_node, end))));
}

void CompositeEditCommand::DeleteInsignificantText(const Position& start,
                                                   const Position& end) {
  if (start.IsNull() || end.IsNull() || ComparePositions(start, end) >= 0) {
    return;
  }

  NodeVector nodes;
  for (Node* node = start.AnchorNode(); node;
       node = NodeTraversal::Next(*node)) {
    if (node->IsTextNode()) {
      nodes.emplace_back(node);
    }
    if (node == end.AnchorNode()) {
      break;
    }
  }
  for (const cppgc::Persistent<Node>& node : nodes) {
    Text& text_node = static_cast<Text&>(*node);
    const uint32_t start_offset = &text_node == start.AnchorNode()
                                      ? start.ComputeOffsetInContainerNode()
                                      : 0;
    const uint32_t end_offset = &text_node == end.AnchorNode()
                                    ? end.ComputeOffsetInContainerNode()
                                    : text_node.Length();
    DeleteInsignificantText(text_node, start_offset, end_offset);
  }
}

void CompositeEditCommand::DeleteInsignificantTextDownstream(
    const Position& position) {
  DeleteInsignificantText(
      position,
      MostForwardCaretPosition(
          NextPositionOf(CreateVisiblePosition(position)).GetPosition()));
}

Element* CompositeEditCommand::AppendBlockPlaceholder(
    Element& container,
    EditingState& editing_state) {
  GetDocument().UpdateStyleAndLayout();
  Element* const placeholder = CreateHTMLElement(GetDocument(), u"br");
  AppendNode(*placeholder, container, editing_state);
  return editing_state.IsAborted() ? nullptr : placeholder;
}

Element* CompositeEditCommand::InsertBlockPlaceholder(
    const Position& position,
    EditingState& editing_state) {
  if (position.IsNull()) {
    return nullptr;
  }
  Element* const placeholder = CreateHTMLElement(GetDocument(), u"br");
  InsertNodeAt(*placeholder, position, editing_state);
  return editing_state.IsAborted() ? nullptr : placeholder;
}

Element* CompositeEditCommand::AddBlockPlaceholderIfNeeded(
    Element* container,
    EditingState& editing_state) {
  if (!container) {
    return nullptr;
  }
  GetDocument().UpdateStyleAndLayout();
  const auto* const block =
      DynamicTo<LayoutBlockFlow>(container->GetLayoutObject());
  if (!block) {
    return nullptr;
  }
  // append the placeholder to make sure it follows
  // any unrendered blocks
  if (block->StitchedSize().height == 0 || IsEmptyListItem(*block)) {
    return AppendBlockPlaceholder(*container, editing_state);
  }
  return nullptr;
}

void CompositeEditCommand::RemovePlaceholderAt(const Position& position) {
  DCHECK(LineBreakExistsAtPosition(position));

  // We are certain that the position is at a line break, but it may be a br or
  // a preserved newline.
  Node* const node = position.AnchorNode();
  if (Text* const text = AsText(node)) {
    DeleteTextFromNode(*text, position.OffsetInContainerNode(), 1);
    return;
  }
  // Removing a BR element won't dispatch synchronous events.
  EditingState editing_state;
  RemoveNode(node, editing_state);
  DCHECK(!editing_state.IsAborted());
}

void CompositeEditCommand::
    ReplaceCollapsibleWhitespaceWithNonBreakingSpaceIfNeeded(
        const PositionWithAffinity& position) {
  if (!IsCollapsibleWhitespace(CharacterAfter(position))) {
    return;
  }
  const Position forward = MostForwardCaretPosition(position.GetPosition());
  ReplaceTextInNode(static_cast<Text&>(*forward.AnchorNode()),
                    forward.OffsetInContainerNode(), 1, u"\u00A0");
}

Position CompositeEditCommand::PrepareWhitespaceAtPositionForSplit(
    const Position& position) {
  const Node* const node = position.AnchorNode();
  if (!node || !node->IsTextNode() || !IsRichlyEditable(*node) ||
      static_cast<const Text&>(*node).Data().empty()) {
    return position;
  }
  const LayoutObject* const layout_object = node->GetLayoutObject();
  if (layout_object && layout_object->Style().ShouldPreserveWhiteSpaces()) {
    return position;
  }

  // Delete collapsed whitespace so that inserting nbsps doesn't uncollapse it.
  const Position upstream = MostBackwardCaretPosition(position);
  const RelocatablePosition relocatable_upstream(upstream);
  DeleteInsignificantText(upstream, MostForwardCaretPosition(position));

  GetDocument().UpdateStyleAndLayout();
  const Position result =
      MostForwardCaretPosition(relocatable_upstream.GetPosition());
  ReplaceCollapsibleWhitespaceWithNonBreakingSpaceIfNeeded(
      PreviousPositionOf(CreateVisiblePosition(result).GetPosition()));

  GetDocument().UpdateStyleAndLayout();
  ReplaceCollapsibleWhitespaceWithNonBreakingSpaceIfNeeded(
      CreateVisiblePosition(result));
  return result;
}

bool CompositeEditCommand::DeleteSelection(
    EditingState& editing_state,
    const DeleteSelectionOptions& options) {
  if (!EndingSelection().IsRange()) {
    return true;
  }
  ApplyCommandToComposite(
      *bindings::MakeGarbageCollected<DeleteSelectionCommand>(GetDocument(),
                                                              options),
      editing_state);
  if (editing_state.IsAborted()) {
    return false;
  }
  if (!EndingSelection().IsValidFor(GetDocument())) {
    editing_state.Abort();
    return false;
  }
  return true;
}

void CompositeEditCommand::CleanupAfterDeletion(EditingState& editing_state,
                                                const Position& destination) {
  const Position caret_after_delete =
      EndingVisibleSelection().VisibleStart().GetPosition();
  if (caret_after_delete == destination ||
      !IsStartOfParagraph(caret_after_delete) ||
      !IsEndOfParagraph(caret_after_delete)) {
    return;
  }
  // Note: We want the rightmost candidate.
  const Position position = MostForwardCaretPosition(caret_after_delete);
  if (position.IsNull()) {
    return;
  }
  Node& node = *position.AnchorNode();
  const Node* const destination_node = destination.AnchorNode();
  if (destination_node == &node) {
    editing_state.Abort();
    return;
  }
  // Bail if we'd remove an ancestor of our destination.
  if (destination_node &&
      NodeTraversal::IsDescendantOf(*destination_node, node)) {
    return;
  }

  // Normally deletion will leave a br as a placeholder.
  if (IsHTMLElementNamed(node, u"br")) {
    RemoveNodeAndPruneAncestors(node, editing_state, destination_node);
    return;
  }
  // If the selection to move was empty and in an empty block that doesn't
  // require a placeholder to prop itself open (like a bordered div or an li),
  // remove it during the move (the list removal code expects this behavior).
  if (IsEnclosingBlock(node)) {
    // If caret position after deletion and destination position coincides,
    // node should not be removed.
    if (!RendersInDifferentPosition(position, destination)) {
      Prune(&node, editing_state, destination_node);
      return;
    }
    RemoveNodeAndPruneAncestors(node, editing_state, destination_node);
    return;
  }
  if (LineBreakExistsAtPosition(position)) {
    // There is a preserved '\n' at the caret.
    // We can safely assume this is a text node.
    Text& text = static_cast<Text&>(node);
    if (text.Data().size() == 1) {
      RemoveNodeAndPruneAncestors(node, editing_state, destination_node);
    } else {
      DeleteTextFromNode(text, position.ComputeOffsetInContainerNode(), 1);
    }
  }
}

// Blink's MoveParagraphs(), which here keeps neither the style of what moves
// nor a selection in it, as only commands that format or make lists ask.
void CompositeEditCommand::MoveParagraph(const Position& start_of_paragraph,
                                         const Position& end_of_paragraph,
                                         const Position& destination,
                                         EditingState& editing_state) {
  DCHECK(start_of_paragraph.IsNotNull());
  DCHECK(end_of_paragraph.IsNotNull());
  DCHECK(destination.IsNotNull());
  if (start_of_paragraph == destination) {
    return;
  }

  // Can't move the range to a destination inside itself.
  if (ComparePositions(destination, start_of_paragraph) >= 0 &&
      ComparePositions(destination, end_of_paragraph) <= 0) {
    editing_state.Abort();
    return;
  }

  const RelocatablePosition before_paragraph(
      PreviousPositionOf(start_of_paragraph,
                         EditingBoundaryCrossingRule::kCannotCross)
          .GetPosition());
  const RelocatablePosition after_paragraph(
      NextPositionOf(PositionWithAffinity(end_of_paragraph),
                     EditingBoundaryCrossingRule::kCannotCross)
          .GetPosition());

  // We upstream() the end and downstream() the start so that we don't include
  // collapsed whitespace in the move. When we paste a fragment, spaces after
  // the end and before the start are treated as though they were rendered.
  Position start = start_of_paragraph;
  Position end = end_of_paragraph;
  DocumentFragment* fragment = nullptr;
  if (start != end) {
    start = MostForwardCaretPosition(start_of_paragraph);
    end = MostBackwardCaretPosition(end_of_paragraph);
    if (ComparePositions(end, start) < 0) {
      end = start;
    }
    fragment = CopyParagraph(start.ParentAnchoredEquivalent(),
                             end.ParentAnchoredEquivalent());
  }

  SetEndingSelection(SelectionForUndoStep(SelectionInDomTree{start, end}));
  const auto is_destination_editable = [&] {
    return VisibleSelection(SelectionInDomTree::Collapsed(destination))
        .RootEditableElement();
  };
  if (!is_destination_editable() ||
      !EndingVisibleSelection().RootEditableElement()) {
    return;
  }
  if (!DeleteSelection(editing_state, {.sanitize_markup = true})) {
    return;
  }
  CleanupAfterDeletion(editing_state, destination);
  if (editing_state.IsAborted()) {
    return;
  }
  if (!destination.IsValidFor(GetDocument())) {
    editing_state.Abort();
    return;
  }
  GetDocument().UpdateStyleAndLayout();

  // Add a br if pruning an empty block level element caused a collapse. For
  // example:
  // foo^
  // <div>bar</div>
  // baz
  // Imagine moving 'bar' to ^. 'bar' will be deleted and its div pruned. That
  // would cause 'baz' to collapse onto the line with 'foobar' unless we insert
  // a br. Must recanonicalize these two positions after the pruning above.
  const Position before =
      CreateVisiblePosition(before_paragraph.GetPosition()).GetPosition();
  const Position after =
      CreateVisiblePosition(after_paragraph.GetPosition()).GetPosition();
  if (before.IsNotNull() &&
      ((!IsStartOfParagraph(before) && !IsEndOfParagraph(before)) ||
       before == after)) {
    // FIXME: Trim text between the two if they aren't equal.
    InsertNodeAt(*CreateHTMLElement(GetDocument(), u"br"), before,
                 editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
    GetDocument().UpdateStyleAndLayout();
  }

  const VisibleSelection destination_selection(
      SelectionInDomTree::Collapsed(destination));
  if (EndingSelection().IsNone() || destination_selection.IsNone()) {
    // `destination` became invisible.
    editing_state.Abort();
    return;
  }
  SetEndingSelection(SelectionForUndoStep(destination_selection.AsSelection()));
  if (!fragment) {
    // What the command below does with nothing to insert.
    if (destination_selection.RootEditableElement()) {
      PositionOutsideTabSpan(
          PrepareWhitespaceAtPositionForSplit(destination_selection.Start()));
    }
    return;
  }
  ApplyCommandToComposite(
      *bindings::MakeGarbageCollected<ReplaceSelectionCommand>(
          GetDocument(), *fragment,
          ReplaceSelectionCommand::Options{.moving_paragraph = true}),
      editing_state);
  if (!editing_state.IsAborted() &&
      !EndingSelection().IsValidFor(GetDocument())) {
    editing_state.Abort();
  }
}

bool CompositeEditCommand::BreakOutOfEmptyListItem(
    EditingState& editing_state) {
  Node* const empty_list_item = EnclosingEmptyListItem(
      EndingVisibleSelection().VisibleStart().GetPosition());
  // FIXME: Can't we do something better when the immediate parent wasn't a list
  // node?
  Node* const list_node =
      empty_list_item ? empty_list_item->ParentNode() : nullptr;
  if (!list_node || !IsHtmlListElement(*list_node) ||
      IsHTMLElementNamed(*list_node, u"dl") || !IsEditable(*list_node) ||
      list_node == RootEditableElementOf(*empty_list_item)) {
    return false;
  }
  Element& list = static_cast<Element&>(*list_node);

  Element* new_block = nullptr;
  if (Node* const block_enclosing_list = list.ParentNode()) {
    if (IsHTMLElementNamed(*block_enclosing_list, u"li")) {
      // The list is inside another list item.
      if (CreateVisiblePosition(Position::AfterNode(*block_enclosing_list))
              .GetPosition() ==
          CreateVisiblePosition(Position::AfterNode(list)).GetPosition()) {
        // If the list appears at the end of the outer list item, then move
        // the list outside of this list item, e.g.
        //   <ul><li>hello <ul><li><br></li></ul> </li></ul>
        // should become
        //   <ul><li>hello</li> <ul><li><br></li></ul> </ul>
        // after this section.
        //
        // If the list does NOT appear at the end, then we should consider it as
        // a regular paragraph, e.g.
        //   <ul><li> <ul><li><br></li></ul> hello</li></ul>
        // should become
        //   <ul><li> <div><br></div> hello</li></ul>
        // at the end
        SplitElement(static_cast<Element&>(*block_enclosing_list), list);
        if (Node* const split_item = list.ParentNode()) {
          RemoveNodePreservingChildren(*split_item, editing_state);
        }
        if (editing_state.IsAborted()) {
          return false;
        }
        new_block = CreateHTMLElement(GetDocument(), u"li");
      }
      // If the list does NOT appear at the end of the outer list item, then
      // behave as if in a regular paragraph.
    } else if (IsHTMLElementNamed(*block_enclosing_list, u"ol") ||
               IsHTMLElementNamed(*block_enclosing_list, u"ul")) {
      new_block = CreateHTMLElement(GetDocument(), u"li");
    }
  }
  if (!new_block) {
    new_block = CreateDefaultParagraphElement(GetDocument());
  }

  const auto sibling = [&](Node* (Node::*next)() const) {
    Node* node = (empty_list_item->*next)();
    while (node && empty_list_item->IsElementNode() && !node->IsElementNode()) {
      node = (node->*next)();
    }
    return node;
  };
  Node* const previous_list_node = sibling(&Node::PreviousSibling);
  Node* const next_list_node = sibling(&Node::NextSibling);
  if (next_list_node) {
    // If the item follows another list item or nested list, split the list
    // node.
    if (previous_list_node && (IsListItemTag(*previous_list_node) ||
                               IsHtmlListElement(*previous_list_node))) {
      SplitElement(list, *empty_list_item);
    }

    // If the item is followed by other list item or nested list, then insert
    // the new block before the list node. Because we have split the element,
    // the item is the first element in the list node.
    // i.e. insert the block before ul or ol whose first element is the item.
    InsertNodeBefore(*new_block, list, editing_state);
    if (editing_state.IsAborted()) {
      return false;
    }
    RemoveNode(empty_list_item, editing_state);
  } else {
    // When the item does not follow any list item or nested list, insert the
    // new block after the enclosing list node. Remove the enclosing node if
    // the item is the only child; otherwise just remove the item.
    //   <ul>                             <ul>
    //     <li>                             <li>
    //       abc                              abc
    //       <ul>                             <ul>
    //         <li>def</li>                     <li>def</li>
    //         <li>{}<br></li>    ->          </ul>
    //       </ul>                            <div>{}<br></div>
    //       ghi                              ghi
    //     </li>                            </li>
    //   </ul>                            </ul>
    InsertNodeAfter(*new_block, list, editing_state);
    if (editing_state.IsAborted()) {
      return false;
    }
    RemoveNode(previous_list_node ? empty_list_item : &list, editing_state);
  }
  if (editing_state.IsAborted()) {
    return false;
  }

  AppendBlockPlaceholder(*new_block, editing_state);
  if (editing_state.IsAborted()) {
    return false;
  }
  SetEndingSelection(SelectionForUndoStep(SelectionInDomTree::Collapsed(
      Position::FirstPositionInNode(*new_block))));
  return true;
}

bool CompositeEditCommand::BreakOutOfEmptyMailBlockquotedParagraph(
    EditingState& editing_state) {
  if (!EndingSelection().IsCaret()) {
    return false;
  }
  const Position caret = EndingVisibleSelection().VisibleStart().GetPosition();
  Node* const highest_blockquote =
      HighestEnclosingNodeOfType(caret, &IsMailHtmlBlockquoteElement);
  if (!highest_blockquote || !IsStartOfParagraph(caret) ||
      !IsEndOfParagraph(caret)) {
    return false;
  }

  // Only move forward if there's nothing before the caret, or if there's
  // unquoted content before it.
  if (EnclosingNodeOfType(
          PreviousPositionOf(caret, EditingBoundaryCrossingRule::kCannotCross)
              .GetPosition(),
          &IsMailHtmlBlockquoteElement)) {
    return false;
  }

  // We want to replace this quoted paragraph with an unquoted one, so insert a
  // br to hold the caret before the highest blockquote.
  Element& br = *CreateHTMLElement(GetDocument(), u"br");
  InsertNodeBefore(br, *highest_blockquote, editing_state);
  if (editing_state.IsAborted()) {
    return false;
  }

  GetDocument().UpdateStyleAndLayout();
  // If the br we inserted collapsed, for example:
  //   foo<br><blockquote>...</blockquote>
  // insert a second one.
  if (!IsStartOfParagraph(Position::BeforeNode(br))) {
    InsertNodeBefore(*CreateHTMLElement(GetDocument(), u"br"), br,
                     editing_state);
    if (editing_state.IsAborted()) {
      return false;
    }
    GetDocument().UpdateStyleAndLayout();
  }
  SetEndingSelection(SelectionForUndoStep(SelectionInDomTree::Collapsed(
      CreateVisiblePosition(Position::BeforeNode(br)).GetPosition())));

  // If this is an empty paragraph there must be a line break here.
  const Position caret_position = MostForwardCaretPosition(caret);
  if (!LineBreakExistsAtPosition(caret_position)) {
    return false;
  }
  // A line break is either a br or a preserved newline.
  Node& line_break = *caret_position.AnchorNode();
  if (IsHTMLElementNamed(line_break, u"br")) {
    RemoveNodeAndPruneAncestors(line_break, editing_state);
  } else if (line_break.IsTextNode()) {
    Node* const parent = line_break.ParentNode();
    // The preserved newline must be the first thing in the node, since
    // otherwise the previous paragraph would be quoted, and we verified that it
    // wasn't above.
    DCHECK_EQ(caret_position.ComputeOffsetInContainerNode(), 0u);
    DeleteTextFromNode(static_cast<Text&>(line_break), 0, 1);
    Prune(parent, editing_state);
  }
  return !editing_state.IsAborted();
}

}  // namespace mitto
