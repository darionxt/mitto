// Copyright (C) 2004, 2008, 2009, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007 Apple Inc. All rights reserved.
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
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011, 2012 Apple Inc.
// All rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Copyright (C) 2011 Google Inc. All Rights Reserved.
// Copyright (C) 2012 Apple Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/frame_selection.h"

#include <algorithm>
#include <optional>

#include "base/notreached.h"
#include "mitto/dom/character_data.h"
#include "mitto/dom/document.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/focus_controller.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/node.h"
#include "mitto/dom/node_traversal.h"
#include "mitto/dom/range.h"
#include "mitto/dom/text.h"
#include "mitto/dom/text_control_element.h"
#include "mitto/dom/visible_position.h"
#include "mitto/dom/visible_units.h"
#include "mitto/dom/window.h"

namespace mitto {

namespace {

// A position in the replaced data of `node` goes to its start, and one past it
// moves by the change of length.
Position UpdatePositionAfterAdoptingTextReplacement(const Position& position,
                                                    const CharacterData& node,
                                                    uint32_t offset,
                                                    uint32_t old_length,
                                                    uint32_t new_length) {
  if (position.AnchorNode() != &node) {
    return position;
  }

  // See:
  // http://www.w3.org/TR/DOM-Level-2-Traversal-Range/ranges.html#Level-2-Range-Mutation
  uint32_t position_offset = 0;
  if (position.IsAfterAnchor()) {
    position_offset = old_length;
  } else if (position.IsOffsetInAnchor()) {
    position_offset = position.OffsetInContainerNode();
  }
  // Replacing text can be viewed as a deletion followed by insertion.
  if (position_offset >= offset && position_offset <= offset + old_length) {
    position_offset = offset;
  }

  // Adjust the offset if the position is after the end of the deleted contents
  // (position_offset > offset + old_length) to avoid having a stale offset.
  if (position_offset > offset + old_length) {
    position_offset = position_offset - old_length + new_length;
  }

  return Position(node, std::min(position_offset, node.Length()));
}

// A position in `removed` goes to the same data in `merged`, and the one before
// `removed`, the node at `removed_index`, to the end of `merged`'s old data.
Position UpdatePositionAfterAdoptingTextNodesMerged(const Position& position,
                                                    const Text& merged,
                                                    const Text& removed,
                                                    uint32_t removed_index,
                                                    uint32_t old_length) {
  const Node* const anchor_node = position.AnchorNode();
  switch (position.AnchorType()) {
    case PositionAnchorType::kAfterChildren:
      return position;
    case PositionAnchorType::kBeforeAnchor:
      if (anchor_node == &removed) {
        return Position(merged, merged.Length());
      }
      return position;
    case PositionAnchorType::kAfterAnchor:
      if (anchor_node == &removed) {
        return Position(merged, merged.Length());
      }
      if (anchor_node == &merged) {
        return Position(merged, old_length);
      }
      return position;
    case PositionAnchorType::kOffsetInAnchor: {
      const uint32_t offset = position.OffsetInContainerNode();
      if (anchor_node == &removed) {
        return Position(merged, old_length + offset);
      }
      if (anchor_node == removed.ParentNode() && offset == removed_index) {
        return Position(merged, old_length);
      }
      return position;
    }
  }
  NOTREACHED();
}

// A position past the data that `old_node` keeps goes to its next sibling,
// which holds the rest.
Position UpdatePositionAfterAdoptingTextNodeSplit(const Position& position,
                                                  const Text& old_node) {
  if (position.AnchorNode() != &old_node || !position.IsOffsetInAnchor()) {
    return position;
  }
  // See:
  // http://www.w3.org/TR/DOM-Level-2-Traversal-Range/ranges.html#Level-2-Range-Mutation
  const uint32_t position_offset = position.OffsetInContainerNode();
  const uint32_t old_length = old_node.Length();
  if (position_offset <= old_length) {
    return position;
  }
  return Position(old_node.NextSibling(), position_offset - old_length);
}

}  // namespace

FrameSelection::End::End(const Position& position)
    : anchor_node_(position.AnchorNode()),
      offset_(position.IsOffsetInAnchor() ? position.OffsetInContainerNode()
                                          : 0),
      anchor_type_(position.AnchorType()) {}

Position FrameSelection::End::ToPosition() const {
  if (!anchor_node_) {
    return Position();
  }
  if (anchor_type_ != PositionAnchorType::kOffsetInAnchor) {
    return Position(anchor_node_.Get(), anchor_type_);
  }
  return Position::CreateWithoutValidation(*anchor_node_, offset_);
}

void FrameSelection::End::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(anchor_node_);
}

FrameSelection::FrameSelection(Document& document) : document_(&document) {}

FrameSelection::~FrameSelection() = default;

void FrameSelection::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(document_);
  visitor->Trace(anchor_);
  visitor->Trace(focus_);
  visitor->Trace(cached_range_);
}

bool FrameSelection::IsAvailable() const {
  const Window* const window = document_->DefaultView();
  return window && window->Document() == document_ && window->GetFrame() &&
         window->HasContext();
}

SelectionInDomTree FrameSelection::GetSelectionInDomTree() const {
  return {anchor_.ToPosition(), focus_.ToPosition(), affinity_};
}

VisibleSelection FrameSelection::ComputeVisibleSelectionInDomTree() const {
  return VisibleSelection(GetSelectionInDomTree());
}

bool FrameSelection::SetSelectionDeprecated(
    const SelectionInDomTree& selection) {
  // A selection is directional already, and the handles that Blink tells of
  // apart from it are never shown in a Page.
  if (GetSelectionInDomTree() == selection) {
    return false;
  }
  // SelectionEditor::SetSelectionAndEndTyping().
  ClearDocumentCachedRange();
  SetPositions(selection.anchor, selection.focus);
  affinity_ = selection.affinity;
  return true;
}

void FrameSelection::DidSetSelectionDeprecated(
    const SelectionInDomTree& selection,
    SelectionFocus focus,
    SetSelectionBy set_selection_by) {
  // Modify() sets it again where it is to stay.
  line_direction_point_.reset();

  if (!selection.IsNone() && focus == SelectionFocus::kSet) {
    SetFocusedNodeIfNeeded();
    // The focus events' listeners may have taken the frame away, or its
    // document.
    if (!IsAvailable()) {
      return;
    }
  }
  // NotifyTextControlOfSelectionChange().
  if (TextControlElement* const text_control =
          EnclosingTextControl(GetSelectionInDomTree().anchor)) {
    text_control->SelectionChanged(set_selection_by == SetSelectionBy::kUser);
  }
  ScheduleSelectionchangeEvent();
}

void FrameSelection::SetSelection(const SelectionInDomTree& selection,
                                  SelectionFocus focus,
                                  SetSelectionBy set_selection_by) {
  if (SetSelectionDeprecated(selection)) {
    DidSetSelectionDeprecated(selection, focus, set_selection_by);
  }
}

void FrameSelection::Modify(SelectionModifyAlteration alter,
                            SelectionModifyDirection direction,
                            TextGranularity granularity) {
  const std::optional<ModifiedSelection> modified =
      ModifySelection(GetSelectionInDomTree(), alter, direction, granularity,
                      line_direction_point_);
  if (!modified) {
    return;
  }
  SetSelection(modified->selection, SelectionFocus::kSet);
  // This stays, in Blink too, where a listener to a focus event has put the
  // selection into another column.
  if (modified->line_direction_point) {
    line_direction_point_ = modified->line_direction_point;
  }
}

void FrameSelection::SelectSubString(const Element& element,
                                     uint32_t offset,
                                     uint32_t length) {
  // NextPositionOf() of the rule by which a position may cross the bounds of
  // what is editable.
  const auto next_position = [](const PositionInFlatTreeWithAffinity& from) {
    return CreateVisiblePosition(
        NextVisuallyDistinctCandidate(from.GetPosition(),
                                      EditingBoundaryCrossingRule::kCanCross),
        from.Affinity());
  };

  // Find selection start
  PositionInFlatTreeWithAffinity start =
      CreateVisiblePosition(PositionInFlatTree::FirstPositionInNode(element));
  for (uint32_t i = 0; i < offset && start.IsNotNull(); ++i) {
    start = next_position(start);
  }
  if (start.IsNull()) {
    return;
  }

  // Find selection end
  PositionInFlatTreeWithAffinity end = start;
  for (uint32_t i = 0; i < length && end.IsNotNull(); ++i) {
    end = next_position(end);
  }
  if (end.IsNull()) {
    return;
  }

  SetSelection({ToPositionInDomTree(start.GetPosition()),
                ToPositionInDomTree(end.GetPosition()), start.Affinity()},
               SelectionFocus::kSet);
}

void FrameSelection::Clear() {
  SetSelection(SelectionInDomTree(), SelectionFocus::kSet);
}

void FrameSelection::ContextDestroyed() {
  ClearDocumentCachedRange();
  SetPositions(Position(), Position());
  affinity_ = TextAffinity::kDefault;
}

void FrameSelection::NodeWillBeRemoved(Node& node) {
  const SelectionInDomTree selection = GetSelectionInDomTree();
  if (selection.IsNone()) {
    return;
  }
  SetPositions(ComputePositionForNodeRemoval(selection.anchor, node),
               ComputePositionForNodeRemoval(selection.focus, node));
}

void FrameSelection::DidUpdateCharacterData(CharacterData& node,
                                            uint32_t offset,
                                            uint32_t old_length,
                                            uint32_t new_length) {
  const SelectionInDomTree selection = GetSelectionInDomTree();
  if (selection.IsNone() || !node.IsConnected()) {
    return;
  }
  DidFinishTextChange(
      UpdatePositionAfterAdoptingTextReplacement(selection.anchor, node, offset,
                                                 old_length, new_length),
      UpdatePositionAfterAdoptingTextReplacement(selection.focus, node, offset,
                                                 old_length, new_length));
}

void FrameSelection::DidMergeTextNodes(Text& merged,
                                       Text& removed,
                                       uint32_t old_length) {
  const SelectionInDomTree selection = GetSelectionInDomTree();
  if (selection.IsNone()) {
    return;
  }
  const uint32_t removed_index = NodeTraversal::Index(removed);
  DidFinishTextChange(
      UpdatePositionAfterAdoptingTextNodesMerged(
          selection.anchor, merged, removed, removed_index, old_length),
      UpdatePositionAfterAdoptingTextNodesMerged(
          selection.focus, merged, removed, removed_index, old_length));
}

void FrameSelection::DidSplitTextNode(Text& old_node) {
  const SelectionInDomTree selection = GetSelectionInDomTree();
  if (selection.IsNone() || !old_node.IsConnected()) {
    return;
  }
  DidFinishTextChange(
      UpdatePositionAfterAdoptingTextNodeSplit(selection.anchor, old_node),
      UpdatePositionAfterAdoptingTextNodeSplit(selection.focus, old_node));
}

void FrameSelection::SetFocusedNodeIfNeeded() {
  GetDocument().UpdateStyleAndLayout();
  Frame* const frame = GetDocument().GetFrame();
  FocusController& focus_controller = frame->GetFocusController();
  if (!focus_controller.FrameIsFocused(*frame)) {
    return;
  }
  // Null for no selection too.
  Element* target = const_cast<Element*>(
      ComputeVisibleSelectionInDomTree().RootEditableElement());
  if (!target) {
    return;
  }

  // Walk up the DOM tree to search for a node to focus. Blink passes over an
  // element that shows a frame, and none of those has a caret inside it.
  for (; target; target = target->FlatTreeParentElement()) {
    if (target->IsFocusable()) {
      focus_controller.SetFocusedElement(target, frame);
      return;
    }
  }
  GetDocument().ClearFocusedElement();
}

void FrameSelection::SetPositions(const Position& anchor,
                                  const Position& focus) {
  anchor_ = End(anchor);
  focus_ = End(focus);
}

void FrameSelection::DidFinishTextChange(const Position& anchor,
                                         const Position& focus) {
  if (anchor == anchor_.ToPosition() && focus == focus_.ToPosition()) {
    return;
  }
  SetPositions(anchor, focus);
  ScheduleSelectionchangeEvent();
}

void FrameSelection::ScheduleSelectionchangeEvent() {
  TextControlElement* const text_control =
      EnclosingTextControl(GetSelectionInDomTree().anchor);
  if (text_control && !text_control->IsInShadowTree()) {
    text_control->ScheduleSelectionchangeEvent();
  } else {
    GetDocument().ScheduleSelectionchangeEvent();
  }
}

}  // namespace mitto
