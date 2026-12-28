// Copyright (C) 2005, 2006, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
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
// An edit, or a part of one that is made of others: what typing, deleting and
// the other edits derive from, with the changes of the tree that they are made
// of.
//
// Blink's class also has what edits of styles, lists and quotes need, which no
// key makes in a Page. It keeps the selection twice, where the DOM has it and
// where a caret shows; only the second is used while EditingUseDomPositionApi
// is off, as in Chrome.
//
// Upstream: third_party/blink/renderer/core/editing/commands/composite_edit_command.h
// Upstream: third_party/blink/renderer/core/editing/commands/composite_edit_command.cc
// Upstream: third_party/blink/renderer/core/editing/commands/edit_command.h

#ifndef MITTO_DOM_COMPOSITE_EDIT_COMMAND_H_
#define MITTO_DOM_COMPOSITE_EDIT_COMMAND_H_

#include <stdint.h>

#include <string>

#include "mitto/dom/edit_command.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/input_event.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/selection_for_undo_step.h"
#include "mitto/dom/visible_selection.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class DataTransfer;
class Document;
class Element;
class Text;
class UndoStep;
struct DeleteSelectionOptions;

class CompositeEditCommand : public EditCommand {
 public:
  ~CompositeEditCommand() override;

  void Trace(cppgc::Visitor* visitor) const override;

  // Makes the edit, tells its editing hosts by an input event, selects what it
  // leaves selected and registers it to be undone. False if it was aborted. A
  // window's frame shows the document.
  bool Apply();

  // The inputType of that event.
  virtual InputEvent::Kind GetInputType() const;
  // What that event has in an editing host in the place of its data, or null.
  virtual DataTransfer* DataTransferForInputEvent() const;
  // One that goes on for as long as its user types, and says itself when it
  // applied something.
  virtual bool IsTypingCommand() const;
  // Whether it only holds the edits of a drop together, to be undone as one.
  virtual bool IsDragAndDropCommand() const;

  // Where the visible selection was as the edit began, and where it is now.
  const SelectionForUndoStep& StartingSelection() const {
    return starting_selection_;
  }
  const SelectionForUndoStep& EndingSelection() const {
    return ending_selection_;
  }
  // They are those of the edits that this one is a part of too. The first one
  // goes no further up than from a command that is the first part of its edit,
  // which it becomes only once it has run.
  void SetStartingSelection(const SelectionForUndoStep& selection);
  void SetEndingSelection(const SelectionForUndoStep& selection);

 protected:
  // With the visible selection of `document`, which a window's frame shows.
  explicit CompositeEditCommand(Document& document);

  // What follows a change: the event, the selection and the step to undo.
  void AppliedEditing();
  // The step of the edit that this is, or is a part of.
  UndoStep& EnsureUndoStep();
  // Applies a part of this edit.
  void ApplyCommandToComposite(SimpleEditCommand& command,
                               EditingState& editing_state);
  void ApplyCommandToComposite(CompositeEditCommand& command,
                               EditingState& editing_state);
  VisibleSelection EndingVisibleSelection() const;

  // Parts of edits. Each does nothing where it can't change what is there, and
  // those that take a state abort the edit for what can't be so in a document
  // that only edits change.

  void AppendNode(Node& node, Node& parent, EditingState& editing_state);
  void InsertNodeBefore(Node& insert_child,
                        Node& ref_child,
                        EditingState& editing_state);
  void InsertNodeAfter(Node& insert_child,
                       Node& ref_child,
                       EditingState& editing_state);
  // All of `insert_children`, which have no parents, in their order.
  void InsertNodeListAfter(const NodeVector& insert_children,
                           Node& ref_child,
                           EditingState& editing_state);
  // Splits the text that `editing_position` is in, or puts it beside a node
  // whose content editing ignores.
  void InsertNodeAt(Node& insert_child,
                    const Position& editing_position,
                    EditingState& editing_state);
  void InsertNodeAtTabSpanPosition(Node& node,
                                   const Position& position,
                                   EditingState& editing_state);

  virtual void RemoveNode(Node* node, EditingState& editing_state);
  void RemoveNodePreservingChildren(Node& node, EditingState& editing_state);
  // With what around it would show nothing without it, up to `exclude_node`.
  void RemoveNodeAndPruneAncestors(Node& node,
                                   EditingState& editing_state,
                                   const Node* exclude_node = nullptr);
  void Prune(Node* node,
             EditingState& editing_state,
             const Node* exclude_node = nullptr);
  void RemoveAllChildrenIfPossible(Node& container,
                                   EditingState& editing_state);
  void RemoveChildrenInRange(Node& node,
                             uint32_t from,
                             uint32_t to,
                             EditingState& editing_state);
  // Whether `node` is a div without attributes that is its parent's only child.
  static bool IsRemovableBlock(const Node& node);
  // `node` and its next siblings go to the end of `new_parent`, up to
  // `past_last_node_to_move` if that is not null.
  void MoveRemainingSiblingsToNewParent(Node* node,
                                        const Node* past_last_node_to_move,
                                        Element& new_parent,
                                        EditingState& editing_state);

  void MergeIdenticalElements(Element& first,
                              Element& second,
                              EditingState& editing_state);
  void SplitElement(Element& element, Node& at_child);
  void WrapContentsInDummySpan(Element& element);
  // One without a namespace.
  void RemoveElementAttribute(Element& element, const std::u16string& name);
  // Splits what is around `start` up to `end`, but where that would leave
  // nothing that shows before it, and gives the last one that it split.
  Node& SplitTreeToNode(Node& start, Node& end);

  void InsertTextIntoNode(Text& node,
                          uint32_t offset,
                          const std::u16string& text);
  virtual void DeleteTextFromNode(Text& node, uint32_t offset, uint32_t count);
  void ReplaceTextInNode(Text& node,
                         uint32_t offset,
                         uint32_t count,
                         const std::u16string& replacement_text);
  // The place after `text`, or null, and nothing done, if the selection is not
  // in one text.
  Position ReplaceSelectedTextInNode(const std::u16string& text);
  void SplitTextNode(Text& node, uint32_t offset);
  // Splits the element that `text` is in too, or for a block, what is in it.
  void SplitTextNodeContainingElement(Text& text, uint32_t offset);
  // `position`, or the place beside the tab's span (editing_utilities.h) that
  // it is in, which it splits for one in the middle.
  Position PositionOutsideTabSpan(const Position& position);
  // `original`, or the place beside the link that it is at an end of, but in
  // the link where a line break or a block of it would be left out. Blink
  // splits a link for the blocks in it, which this does not.
  Position PositionAvoidingSpecialElementBoundary(const Position& original);

  // Makes the white space around `position`, or around the ends of the
  // selection, show as it did, by no-break spaces.
  void RebalanceWhitespaceAt(const Position& position);
  void RebalanceWhitespace();
  // From `start_offset` to `end_offset`, and on both sides as far as it goes.
  void RebalanceWhitespaceOnTextSubstring(Text& text_node,
                                          uint32_t start_offset,
                                          uint32_t end_offset);
  // Whether `position` is in a text whose white space collapses and that may
  // have no-break spaces.
  bool CanRebalance(const Position& position) const;

  // Deletes the white space that does not show: of a text, between two
  // positions, or from one to the next where a caret may stand.
  void DeleteInsignificantText(Text& text_node, uint32_t start, uint32_t end);
  void DeleteInsignificantText(const Position& start, const Position& end);
  void DeleteInsignificantTextDownstream(const Position& position);

  // A `<br>` that gives an empty block a line, or null if the edit is aborted
  // or, for the last, if the block has a height without one.
  Element* AppendBlockPlaceholder(Element& container,
                                  EditingState& editing_state);
  Element* InsertBlockPlaceholder(const Position& position,
                                  EditingState& editing_state);
  Element* AddBlockPlaceholderIfNeeded(Element* container,
                                       EditingState& editing_state);
  // `position` is at the line break of one.
  void RemovePlaceholderAt(const Position& position);

  // Makes the white space at both sides of `position` show, where something is
  // about to part it, and gives where that place is then.
  Position PrepareWhitespaceAtPositionForSplit(const Position& position);

  // Deletes what the edit leaves selected, and gives whether the edit may go
  // on.
  bool DeleteSelection(EditingState& editing_state,
                       const DeleteSelectionOptions& options);
  // Removes the empty paragraph that the edit left the caret in, but nothing
  // around `destination`, which may be null.
  void CleanupAfterDeletion(EditingState& editing_state,
                            const Position& destination);
  // Moves the paragraph from `start_of_paragraph` to `end_of_paragraph` to
  // `destination`, selects it there and removes the block that this empties.
  // All three are places where a caret may stand.
  void MoveParagraph(const Position& start_of_paragraph,
                     const Position& end_of_paragraph,
                     const Position& destination,
                     EditingState& editing_state);

  // Puts a paragraph after its list in the place of an empty item that the
  // caret is in, or splits the list for it. False if it is in none.
  bool BreakOutOfEmptyListItem(EditingState& editing_state);
  // Puts a line before the quote of a mail in the place of its first one, if
  // the caret is there and it is empty. False if it is not.
  bool BreakOutOfEmptyMailBlockquotedParagraph(EditingState& editing_state);

  const HeapVector<EditCommand>& Commands() const { return commands_; }

 private:
  // Applies a command that never aborts the edit.
  void ApplySimpleCommand(SimpleEditCommand& command);
  void ReplaceCollapsibleWhitespaceWithNonBreakingSpaceIfNeeded(
      const PositionWithAffinity& position);

  // The edit that this is a part of, or null.
  cppgc::Member<CompositeEditCommand> parent_;
  HeapVector<EditCommand> commands_;
  SelectionForUndoStep starting_selection_;
  SelectionForUndoStep ending_selection_;
  // Null for a part of another edit.
  cppgc::Member<UndoStep> undo_step_;
};

}  // namespace mitto

#endif  // MITTO_DOM_COMPOSITE_EDIT_COMMAND_H_
