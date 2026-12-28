// Copyright (C) 2004, 2006, 2008 Apple Inc. All rights reserved.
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
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the commands of an edit share (composite_edit_command.h).
//
// Upstream: third_party/blink/renderer/core/editing/commands/editing_commands_utilities.h
// Upstream: third_party/blink/renderer/core/editing/commands/editing_commands_utilities.cc

#ifndef MITTO_DOM_EDITING_COMMANDS_UTILITIES_H_
#define MITTO_DOM_EDITING_COMMANDS_UTILITIES_H_

#include <stdint.h>

#include <optional>
#include <string>
#include <string_view>

#include "mitto/dom/input_event.h"
#include "mitto/dom/position.h"
#include "mitto/dom/selection_modifier.h"
#include "mitto/dom/visible_units.h"

namespace mitto {

class DataTransfer;
class Document;
class Element;
class Node;
class Range;
class SelectionForUndoStep;

// The outermost node from `node` up that shows nothing but what is in `node`,
// and that is neither the editing host, nor `exclude_node`, nor around one of
// them, or null.
Node* HighestNodeToRemoveInPruning(Node* node, const Node* exclude_node);

// Whether a line breaks at `position`: it is at a `<br>`, or before a line feed
// that shows.
bool LineBreakExistsAtPosition(const Position& position);

bool LineBreakExistsAtVisiblePosition(const PositionWithAffinity& position);

// Whether `node` is a table's cell by its box, or by its name if it has none,
// and whether its box is a part of a table that an edit empties and leaves.
bool IsTableCell(const Node& node);
bool IsTableStructureNode(const Node& node);
// The table right before or after `position`, or null.
Element* TableElementJustBefore(const Position& position);
Element* TableElementJustBefore(const PositionInFlatTree& position);
Element* TableElementJustAfter(const Position& position);

// The nearest node from the anchor of `position` up of which `is_of_type` is
// true, or null. By the rule, one that is editable and in the outermost editing
// host around an editable position, or any.
Node* EnclosingNodeOfType(const Position& position,
                          bool (*is_of_type)(const Node&),
                          EditingBoundaryCrossingRule rule =
                              EditingBoundaryCrossingRule::kCannotCross);

// The outermost one around `position` in its editing host, or null.
Node* HighestEnclosingNodeOfType(const Position& position,
                                 bool (*is_of_type)(const Node&));

// Whether `node` is a `<blockquote type="cite">`, as a mail quotes another, and
// how many are around `position`.
bool IsMailHtmlBlockquoteElement(const Node& node);
size_t NumEnclosingMailBlockquotes(const Position& position);

// Whether a caret at `position` is at an end of the block that it is in.
bool IsStartOfBlock(const PositionWithAffinity& position);
bool IsEndOfBlock(const PositionWithAffinity& position);

// Before the outermost link, table or float that a caret at `position` is at
// the start of, or after the one that it is at the end of, in one editing host,
// which `special_element` becomes, or else `position` itself.
Position PositionBeforeContainingSpecialElement(const Position& position,
                                                Element*& special_element);
Position PositionAfterContainingSpecialElement(const Position& position,
                                               Element*& special_element);

// The nearest HTML element from the anchor of `position` up of that name, up to
// the end of the editing host, or null.
Element* EnclosingHTMLElementWithTag(const Position& position,
                                     std::u16string_view local_name);

// Whether `node` is one of HTML's lists, and one of their items.
bool IsHtmlListElement(const Node& node);
bool IsListItemTag(const Node& node);
// The nearest item from `node` up, or child of a list, which looks like one, in
// the editing host and the table's cell, or null.
Node* EnclosingListChild(Node* node);
// The one that `position`, where a caret stands, has for itself, or null.
Node* EnclosingEmptyListItem(const Position& position);

// Whether two lists of one kind can become one: an edit may change both, in
// one editing host, and nothing shows between them.
bool CanMergeLists(const Element& first_list, const Element& second_list);

// The character after a caret at `position`, or 0.
char16_t CharacterAfter(const PositionWithAffinity& position);
// Whether it is a space or a line feed.
bool IsCollapsibleWhitespace(char16_t character);

// The place of the space or line feed right before `position`, which is
// editable, in its block, if its style lets it collapse, or `position` if one
// is right after it, or null.
Position LeadingCollapsibleWhitespacePosition(const Position& position,
                                              TextAffinity affinity);
Position TrailingWhitespacePosition(const Position& position);

// The line break that content before it at `position` leaves without a line of
// its own, as the one that holds an empty block open, or null.
Position ComputePlaceholderToCollapseAt(const Position& position);

// Where `position` goes as `node`, its anchor, is about to be removed and its
// children to take its place.
Position ComputePositionForNodeRemovalPreservingChildren(
    const Position& position,
    const Node& node);

// Whether the character at `position`, an offset in a text, shows.
bool IsRenderedCharacter(const Position& position);
// Whether carets at the two are drawn at different places.
bool RendersInDifferentPosition(const Position& position1,
                                const Position& position2);

// The element of a new paragraph, which execCommand() may have made a `<p>`.
Element* CreateDefaultParagraphElement(Document& document);

enum class DeleteDirection : uint8_t {
  kForward,
  kBackward,
};
// The inputType of what a user deletes from a caret.
InputEvent::Kind DeletionInputTypeFromTextGranularity(
    DeleteDirection direction,
    TextGranularity granularity);

// Of `document`, between the points of two positions that are not null.
Range* CreateRange(Document& document,
                   const Position& start,
                   const Position& end);

// The selection, for the target ranges of a beforeinput event at `target`, or
// null where only plain text goes or for none.
Range* RangeFromCurrentSelection(const Node& target);

// Fires the beforeinput event of a paste, a cut or a drop at `target`, and
// gives whether the edit goes on. Where only plain text goes, it has the text
// of `data_transfer`, and else that itself. Null has neither.
bool DispatchBeforeInputDataTransfer(Element& target,
                                     InputEvent::Kind kind,
                                     DataTransfer* data_transfer);

bool IsInPasswordField(const Position& position);

// Fires the beforeinput event of an edit at `target`, which tells of
// `target_range` unless it is null. Returns whether nothing canceled it.
bool DispatchBeforeInput(Node& target,
                         InputEvent::Kind kind,
                         const std::optional<std::u16string>& data,
                         Range* target_range);

// Tells the editing hosts that the selection was in before and after an edit
// that their content has changed, which the value of a text control follows,
// and fires its input event at them, or once if they are the same. Null for
// none. The event of a host that is not a text control has `data_transfer`, if
// that is not null, and no data.
void DispatchInputEventEditableContentChanged(
    Element* start_root,
    Element* end_root,
    InputEvent::Kind kind,
    const std::optional<std::u16string>& data,
    DataTransfer* data_transfer = nullptr);

// Makes `selection` the document's, whose element gets the focus, if the
// document still has both of its ends and a frame shows it.
void ChangeSelectionAfterCommand(Document& document,
                                 const SelectionForUndoStep& selection);

}  // namespace mitto

#endif  // MITTO_DOM_EDITING_COMMANDS_UTILITIES_H_
