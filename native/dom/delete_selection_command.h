// Copyright 2015 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2005, 2006, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2005 Apple Computer, Inc.  All rights reserved.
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
// The edit that deletes a range, and joins what it leaves of the first and the
// last paragraph. It does not keep the style of what it deletes for what is
// typed next.
//
// Upstream: third_party/blink/renderer/core/editing/commands/delete_selection_command.h
// Upstream: third_party/blink/renderer/core/editing/commands/delete_selection_command.cc
// Upstream: third_party/blink/renderer/core/editing/commands/delete_selection_options.h

#ifndef MITTO_DOM_DELETE_SELECTION_COMMAND_H_
#define MITTO_DOM_DELETE_SELECTION_COMMAND_H_

#include <stdint.h>

#include "mitto/dom/composite_edit_command.h"
#include "mitto/dom/edit_command.h"
#include "mitto/dom/input_event.h"
#include "mitto/dom/position.h"
#include "mitto/dom/selection_for_undo_step.h"
#include "mitto/dom/stored_position.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Document;
class Element;
class Node;
class Text;

struct DeleteSelectionOptions {
  // A link, a table or a float that is selected as a whole goes too.
  bool expand_for_special_elements = false;
  // What is left of the last paragraph goes to the end of the first one.
  bool merge_blocks_after_delete = false;
  // Divs without attributes around the caret go where nothing is left.
  bool sanitize_markup = false;
};

class DeleteSelectionCommand final : public CompositeEditCommand {
 public:
  // Of the selection as the command starts. It moves to
  // `reference_move_position` unless that is null, and then leaves no empty
  // paragraph behind.
  DeleteSelectionCommand(Document& document,
                         const DeleteSelectionOptions& options,
                         InputEvent::Kind input_type = InputEvent::Kind::kNone,
                         const Position& reference_move_position = Position());
  // Of `selection_to_delete`, which is in `document`.
  DeleteSelectionCommand(Document& document,
                         const SelectionForUndoStep& selection_to_delete,
                         const DeleteSelectionOptions& options);
  ~DeleteSelectionCommand() override;

  void Trace(cppgc::Visitor* visitor) const override;

 private:
  // CompositeEditCommand:
  void DoApply(EditingState& editing_state) override;
  InputEvent::Kind GetInputType() const override;
  // Both keep the positions below where they were.
  void RemoveNode(Node* node, EditingState& editing_state) override;
  void DeleteTextFromNode(Text& node, uint32_t offset, uint32_t count) override;

  // Sets where the deletion starts and ends: the ends of the selection, or
  // around the element that they are the ends of.
  void InitializeStartEnd(Position& start, Position& end) const;
  void InitializePositionData(EditingState& editing_state);
  // Whether the selection was one `<br>` on a line by itself, and removes it.
  bool HandleSpecialCaseBRDelete(EditingState& editing_state);
  void HandleGeneralDelete(EditingState& editing_state);
  // Whether the block that `node` is had a line for itself, so that what is
  // left of it needs a `<br>` to have one.
  bool NeedsPlaceholderAfterRemovalOf(const Node& node) const;
  // Whether `node` may only be emptied, and empties it.
  bool EmptyIfNotRemovable(Node& node, EditingState& editing_state);
  // Gives an empty cell of a table a line.
  void InsertPlaceholderInCollapsedCell(Node& node,
                                        EditingState& editing_state);
  void RemoveCompletelySelectedNodes(Node* start_node,
                                     EditingState& editing_state);
  void MakeStylingElementsDirectChildrenOfEditableRootToPreventStyleLoss(
      EditingState& editing_state);
  // Replaces a collapsed space at `position` by a no-break space.
  void FixupWhitespace(const Position& position);
  void MergeParagraphs(EditingState& editing_state);
  void RemovePreviouslySelectedEmptyTableRows(EditingState& editing_state);
  // Removes div elements with no attributes that have only one child or no
  // children at all.
  void RemoveRedundantBlocks(EditingState& editing_state);
  // Leaves a caret at the ending position.
  void SelectEndingPosition();
  // Lets go of what is below, which keeps nodes alive that were deleted.
  void ClearTransientState();

  const DeleteSelectionOptions options_;
  const bool has_selection_to_delete_;
  const InputEvent::Kind input_type_;
  bool merge_blocks_after_delete_;
  bool need_placeholder_ = false;
  bool prune_start_block_if_necessary_ = false;
  bool starts_at_empty_line_ = false;

  SelectionForUndoStep selection_to_delete_;
  StoredPosition upstream_start_;
  StoredPosition downstream_start_;
  StoredPosition upstream_end_;
  StoredPosition downstream_end_;
  StoredPosition ending_position_;
  StoredPosition leading_whitespace_;
  StoredPosition trailing_whitespace_;
  cppgc::Member<Node> start_block_;
  cppgc::Member<Node> end_block_;
  cppgc::Member<const Element> start_root_;
  cppgc::Member<const Element> end_root_;
  cppgc::Member<Node> start_table_row_;
  cppgc::Member<Node> end_table_row_;
  const StoredPosition reference_move_position_;
};

}  // namespace mitto

#endif  // MITTO_DOM_DELETE_SELECTION_COMMAND_H_
