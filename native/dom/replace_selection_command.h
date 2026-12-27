// Copyright (C) 2005, 2006, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2009, 2010, 2011 Google Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights
// reserved.
// Copyright (C) 2008, 2009, 2010, 2011 Google Inc. All rights reserved.
// Copyright (C) 2011 Igalia S.L.
// Copyright (C) 2011 Motorola Mobility. All rights reserved.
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
// The edit that puts nodes in the place of the selection, as a paste and
// execCommand("insertHTML") do. It leaves out what Blink's does with style: it
// neither gives what it inserts the style around it nor takes away what repeats
// that.
//
// Upstream: third_party/blink/renderer/core/editing/commands/replace_selection_command.h
// Upstream: third_party/blink/renderer/core/editing/commands/replace_selection_command.cc
// Upstream: third_party/blink/renderer/core/editing/serializers/serialization.cc
// Upstream: third_party/blink/renderer/core/editing/editing_utilities.cc
// Upstream: third_party/blink/renderer/core/editing/visible_units.cc

#ifndef MITTO_DOM_REPLACE_SELECTION_COMMAND_H_
#define MITTO_DOM_REPLACE_SELECTION_COMMAND_H_

#include <optional>
#include <string>

#include "mitto/dom/composite_edit_command.h"
#include "mitto/dom/input_event.h"
#include "mitto/dom/position.h"
#include "mitto/dom/stored_position.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class DataTransfer;
class Document;
class DocumentFragment;
class EditingState;
class Element;
class Node;
class ReplacementFragment;

class ReplaceSelectionCommand final : public CompositeEditCommand {
 public:
  struct Options {
    // What goes in looks like the text around it, so that no element that
    // styles that text is split for it.
    bool match_style = false;
    // No block of it goes into the block that the selection is in.
    bool prevent_nesting = false;
    // It is a paragraph that an edit moves: it is selected afterwards, and does
    // not join the paragraphs beside it.
    bool moving_paragraph = false;
    // What goes in is selected afterwards.
    bool select_replacement = false;
    // A space parts what goes in from a word beside it, but in the text of a
    // password.
    bool smart_replace = false;
  };

  // Takes the nodes of `fragment`. `data_transfer` is what its input event has
  // in an editing host, or null.
  ReplaceSelectionCommand(Document& document,
                          DocumentFragment& fragment,
                          const Options& options,
                          InputEvent::Kind input_type = InputEvent::Kind::kNone,
                          DataTransfer* data_transfer = nullptr);
  ~ReplaceSelectionCommand() override;

  void Trace(cppgc::Visitor* visitor) const override;

 private:
  // The first and the last node that went in, and the last one of the top
  // level, as the edit goes on changing them.
  class InsertedNodes {
    CPPGC_STACK_ALLOCATED();

   public:
    void RespondToNodeInsertion(Node& node);
    void WillRemoveNode(Node& node);

    Node* FirstNodeInserted() const { return first_node_inserted_; }
    Node* LastLeafInserted() const;
    Node* PastLastLeaf() const;
    Node* RefNode() const { return ref_node_; }
    void SetRefNode(Node* node) { ref_node_ = node; }

   private:
    Node* first_node_inserted_ = nullptr;
    Node* last_node_inserted_ = nullptr;
    Node* ref_node_ = nullptr;
  };

  // CompositeEditCommand:
  void DoApply(EditingState& editing_state) override;
  InputEvent::Kind GetInputType() const override;
  std::optional<std::u16string> TextDataForInputEvent() const override;
  DataTransfer* DataTransferForInputEvent() const override;

  // Puts one text into the text that holds the selection, and gives whether it
  // did.
  bool PerformTrivialReplace(const ReplacementFragment& fragment,
                             EditingState& editing_state);
  // Deletes `selection`, and parts the paragraph that it leaves where what goes
  // in needs its own.
  void InsertParagraphSeparatorIfNeeds(const VisibleSelection& selection,
                                       const ReplacementFragment& fragment,
                                       EditingState& editing_state);
  void InsertParagraphSeparator(EditingState& editing_state,
                                bool use_default_paragraph_element = false);
  // Puts the items of `list_element`, or itself for an item, beside or into the
  // item `insertion_block`, and gives the last one.
  Node* InsertAsListItems(Element& list_element,
                          Element& insertion_block,
                          const Position& insert_position,
                          InsertedNodes& inserted_nodes,
                          EditingState& editing_state);
  void RemoveUnrenderedTextNodesAtEnds(InsertedNodes& inserted_nodes);
  // Whether `end_br` no longer holds a line open now that something is before
  // it, where the caret before it was at `original_position` until then.
  bool ShouldRemoveEndBR(const Element& end_br,
                         const Position& original_position) const;
  // Moves each block out of the paragraph or heading that it went into, which
  // HTML's parser would not let it be in.
  void MakeInsertedContentRoundTrippableWithHTMLTreeBuilder(
      const InsertedNodes& inserted_nodes,
      EditingState& editing_state);
  void MoveElementOutOfAncestor(Element& element,
                                Element& ancestor,
                                EditingState& editing_state);
  // A copy of the editing host in it does not begin another one.
  void RemoveNestedEditability(const InsertedNodes& inserted_nodes);
  // Whether the first and the last paragraph that went in join the ones before
  // and after them.
  bool ShouldMergeStart(bool selection_start_was_start_of_paragraph,
                        bool fragment_has_interchange_newline_at_start,
                        bool selection_start_was_inside_mail_blockquote) const;
  bool ShouldMergeEnd(bool selection_end_was_end_of_paragraph) const;
  // Moves the first paragraph that went in to the end of the one before it.
  // `should_merge_end` is whether the last one joins the one after it too.
  void MergeStart(const InsertedNodes& inserted_nodes,
                  bool should_merge_end,
                  EditingState& editing_state);
  // Joins the last paragraph that went in with the one after it, in the block
  // of the one that was there before.
  void MergeEnd(EditingState& editing_state);
  // What follows for a line feed at the end: the place after it, or null.
  Position InsertNewlineAtEnd(const InsertedNodes& inserted_nodes,
                              const Element& current_root,
                              bool selection_end_was_end_of_paragraph,
                              EditingState& editing_state);

  bool ShouldPerformSmartReplace() const;
  void AddSpacesForSmartReplace(EditingState& editing_state);

  Position PositionAtStartOfInsertedContent() const;
  Position PositionAtEndOfInsertedContent() const;

  // Leaves the caret at `last_position_to_select`, or for null after what went
  // in, whose texts it joins with those beside it.
  void CompleteHtmlReplacement(const Position& last_position_to_select,
                               EditingState& editing_state);
  void MergeTextNodesAroundPosition(Position& position,
                                    Position& position_only_to_be_updated,
                                    EditingState& editing_state);
  bool ShouldNormalizeNbspInInsertedContent() const;
  // Makes each no-break space that a paste put between two characters that show
  // a space.
  void NormalizeNbspInInsertedContent();

  const cppgc::Member<DocumentFragment> document_fragment_;
  const cppgc::Member<DataTransfer> data_transfer_;
  const InputEvent::Kind input_type_;
  const bool match_style_;
  bool prevent_nesting_;
  const bool moving_paragraph_;
  const bool select_replacement_;
  const bool smart_replace_;
  // The text of the input event.
  std::optional<std::u16string> input_event_data_;
  StoredPosition start_of_inserted_content_;
  StoredPosition end_of_inserted_content_;
  StoredPosition start_of_inserted_range_;
  StoredPosition end_of_inserted_range_;
};

}  // namespace mitto

#endif  // MITTO_DOM_REPLACE_SELECTION_COMMAND_H_
