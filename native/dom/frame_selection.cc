// Copyright (C) 2004, 2008, 2009, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2006, 2007, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2009 Igalia S.L.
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
// Copyright 2018 The Chromium Authors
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
#include <string>
#include <utility>

#include "base/notreached.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/animation_frame_controller.h"
#include "mitto/dom/character_data.h"
#include "mitto/dom/compare_positions.h"
#include "mitto/dom/display_lock_document_state.h"
#include "mitto/dom/document.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event.h"
#include "mitto/dom/event_handler.h"
#include "mitto/dom/flat_tree.h"
#include "mitto/dom/focus_controller.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_widget.h"
#include "mitto/dom/html_select_element.h"
#include "mitto/dom/local_caret_rect.h"
#include "mitto/dom/navigation_scroll.h"
#include "mitto/dom/node.h"
#include "mitto/dom/node_traversal.h"
#include "mitto/dom/range.h"
#include "mitto/dom/selection_controller.h"
#include "mitto/dom/text.h"
#include "mitto/dom/text_control_element.h"
#include "mitto/dom/typing_command.h"
#include "mitto/dom/visible_position.h"
#include "mitto/dom/visible_units.h"
#include "mitto/dom/window.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/hit_test_location.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/paint_layer.h"
#include "mitto/layout/scroll_into_view_util.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/rect.h"

namespace mitto {

namespace {

// FrameSelection::ComputeRectToScroll(). A range's rect holds the carets at
// both its ends, where Blink's holds all that is painted as selected, which is
// wider over several lines.
gfx::Rect ComputeRectToScroll(const VisibleSelection& selection,
                              RevealExtentOption option) {
  if (selection.IsCaret()) {
    return AbsoluteCaretBoundsOf(
        ToPositionInFlatTree(selection.VisibleStart()));
  }
  if (option == RevealExtentOption::kRevealExtent) {
    return AbsoluteCaretBoundsOf(
        ToPositionInFlatTree(selection.VisibleFocus()));
  }
  gfx::Rect rect =
      AbsoluteCaretBoundsOf(ToPositionInFlatTree(selection.VisibleStart()));
  rect.Union(
      AbsoluteCaretBoundsOf(ToPositionInFlatTree(selection.VisibleEnd())));
  return rect;
}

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

namespace {

// Whether no listener canceled the selectstart event at `target`, which is
// null for no event.
bool DispatchSelectStart(Node* target) {
  if (!target) {
    return true;
  }
  // Event::CreateCancelableBubble().
  bindings::EventInit init;
  init.bubbles = true;
  init.cancelable = true;
  Event* const event = Event::Create(u"selectstart", init);
  event->SetTrusted(true);
  return target->DispatchEvent(event);
}

// Node::ContainsIncludingHostElements(). A text control holds no template.
bool ContainsIncludingHostElements(const Element& element, const Node& node) {
  for (const Node* current = &node; current;
       current = current->ParentOrShadowHostNode()) {
    if (current == &element) {
      return true;
    }
  }
  return false;
}

// The child of a shadow root that holds `position`, or null.
Node* NonBoundaryShadowTreeRootNode(const Position& position) {
  Node* root = position.AnchorNode();
  while (root && !root->IsShadowRoot()) {
    Node* const parent = root->ParentOrShadowHostNode();
    if (parent && parent->IsShadowRoot()) {
      return root;
    }
    root = parent;
  }
  return root;
}

}  // namespace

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

VisibleSelectionInFlatTree FrameSelection::ComputeVisibleSelectionInFlatTree()
    const {
  return VisibleSelectionInFlatTree(
      ToSelectionInFlatTree(GetSelectionInDomTree()));
}

bool FrameSelection::Contains(const gfx::Point& point) const {
  const LayoutView* const view = GetDocument().GetLayoutView();
  // Treat a collapsed selection like no selection. Blink also takes one for
  // none in the flat tree that is none in the DOM tree.
  const VisibleSelectionInFlatTree visible_selection =
      ComputeVisibleSelectionInFlatTree();
  if (!view || !visible_selection.IsRange() ||
      ComputeVisibleSelectionInDomTree().IsNone()) {
    return false;
  }

  const HitTestLocation location{PhysicalOffset(point)};
  HitTestResult result(
      HitTestRequest(HitTestRequest::kReadOnly | HitTestRequest::kActive),
      location);
  HitTestView(*view, location, result);
  const PositionInFlatTree position =
      ToPositionInFlatTree(result.GetPosition()).GetPosition();
  const PositionInFlatTree start =
      visible_selection.VisibleStart().GetPosition();
  const PositionInFlatTree end = visible_selection.VisibleEnd().GetPosition();
  return position.IsNotNull() && start.IsNotNull() && end.IsNotNull() &&
         ComparePositions(start, position) <= 0 &&
         ComparePositions(position, end) <= 0;
}

bool FrameSelection::SelectionHasFocus() const {
  GetDocument().UpdateStyleAndLayout();
  const VisibleSelectionInFlatTree selection =
      ComputeVisibleSelectionInFlatTree();
  if (selection.IsNone()) {
    return false;
  }
  const Node* current = selection.Start().ComputeContainerNode();
  if (!current) {
    return false;
  }

  // No focused element means document root has focus.
  const Element* const focused_element = GetDocument().FocusedElement()
                                             ? GetDocument().FocusedElement()
                                             : GetDocument().DocumentElement();
  if (!focused_element) {
    return false;
  }
  // If focus is on the delegated target of a shadow host with delegatesFocus,
  // selection could be on focus even if focused element does not contain
  // current selection start.
  if (IsTextControl(*focused_element) &&
      ContainsIncludingHostElements(*focused_element, *current)) {
    return true;
  }

  // Selection has focus if it contains the focused element.
  const PositionInFlatTree focused_position =
      PositionInFlatTree::FirstPositionInNode(*focused_element);
  if (ComparePositions(selection.Start(), focused_position) <= 0 &&
      ComparePositions(selection.End(), focused_position) >= 0) {
    return true;
  }

  const bool is_editable = IsEditable(*current);
  const Node* tree_scope = &current->TreeRoot();
  do {
    // If the selection is within an editable sub tree and that sub tree
    // doesn't have focus, the selection doesn't have focus either. An element
    // can be not editable because -webkit-user-modify is inherited on the DOM
    // tree instead of the flat tree, so editability counts only in the same
    // tree scope.
    if (is_editable && !IsEditable(*current) &&
        tree_scope == &current->TreeRoot()) {
      return false;
    }
    // Selection has focus if its sub tree has focus.
    if (current == focused_element) {
      return true;
    }
    // If current is a shadow host with delegatesFocus, then it cannot be the
    // focused element and we should compare with its focusable area instead.
    if (current->IsElementNode()) {
      const Element& element = static_cast<const Element&>(*current);
      if (element.IsShadowHostWithDelegatesFocus() &&
          element.GetFocusableArea() == focused_element) {
        return true;
      }
    }
    // If we are stepping out of a shadow tree, the tree scope should be
    // updated to the tree we step into.
    const Node* const parent_node = current->ParentNode();
    const bool stepping_out_of_shadow_tree =
        tree_scope == &current->TreeRoot() && parent_node &&
        parent_node->IsShadowRoot();
    current = FlatTreeTraversal::Parent(*current);
    if (stepping_out_of_shadow_tree && current) {
      tree_scope = &current->TreeRoot();
    }
  } while (current);
  return false;
}

bool FrameSelection::IsHidden() const {
  if (SelectionHasFocus()) {
    return false;
  }
  const Node* const start =
      ComputeVisibleSelectionInDomTree().Start().ComputeContainerNode();
  if (!start) {
    return true;
  }
  // The selection doesn't have focus, so hide everything but range selections.
  if (!GetSelectionInDomTree().IsRange()) {
    return true;
  }
  // An unfocused range in a text control, which then has no focus either.
  const Element* const host = start->OwnerShadowHost();
  return host && IsTextControl(*host);
}

bool FrameSelection::SetSelectionDeprecated(const SelectionInDomTree& selection,
                                            TextGranularity granularity) {
  TypingCommand::CloseTyping(GetDocument());
  return ChangeSelection(selection, granularity);
}

bool FrameSelection::ChangeSelection(const SelectionInDomTree& selection,
                                     TextGranularity granularity) {
  granularity_ = granularity;
  // A selection is directional already, and the handles that Blink tells of
  // apart from it are never shown in a Page.
  const SelectionInDomTree old_selection = GetSelectionInDomTree();
  if (old_selection == selection) {
    return false;
  }
  ClearDocumentCachedRange();
  SetPositions(selection.anchor, selection.focus);
  affinity_ = selection.affinity;
  if (DisplayLockDocumentState* const locks =
          GetDocument().GetDisplayLockDocumentState()) {
    locks->SelectionChanged(old_selection, selection);
  }
  return true;
}

void FrameSelection::DidSetSelectionDeprecated(
    const SelectionInDomTree& selection,
    SelectionFocus focus,
    SetSelectionBy set_selection_by,
    CursorAlignOnScroll align) {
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
  NotifyTextControlOfSelectionChange(set_selection_by);
  if (set_selection_by == SetSelectionBy::kUser) {
    // Blink's kTop along both axes, or the edge, where macOS has the center.
    RevealSelection(
        align == CursorAlignOnScroll::kAlways
            ? ScrollAlignment::Always(ScrollAlignment::Behavior::kStart)
            : ScrollAlignment::ToEdgeIfNeeded(),
        RevealExtentOption::kRevealExtent);
  }
  UpdateAppearance();
  NotifyEventHandlerForSelectionChange();
  ScheduleSelectionchangeEvent();
}

void FrameSelection::NotifyTextControlOfSelectionChange(
    SetSelectionBy set_selection_by) {
  if (TextControlElement* const text_control =
          EnclosingTextControl(GetSelectionInDomTree().anchor)) {
    text_control->SelectionChanged(set_selection_by == SetSelectionBy::kUser);
  }
}

void FrameSelection::UpdateAppearance() {
  // LayoutSelection::Commit() and FrameCaret::UpdateStyleAndLayoutIfNeeded(): a
  // range paints its highlight, and a caret itself where its text can be
  // edited.
  const SelectionInDomTree selection = GetSelectionInDomTree();
  const bool is_painted =
      !selection.IsNone() &&
      (selection.IsRange() || IsEditablePosition(selection.anchor) ||
       EnclosingTextControl(selection.anchor));
  const bool was_painted = std::exchange(is_painted_, is_painted);
  const Window* const window = document_->DefaultView();
  if (!window || !window->GetFrame()) {
    return;
  }
  if (AnimationFrameController* const frames = window->GetAnimationFrames();
      frames && (is_painted || was_painted)) {
    frames->SetNeedsCommit();
  }
  window->GetFrame()->GetFrameWidget().ScheduleVisualUpdate();
}

void FrameSelection::SetSelection(const SelectionInDomTree& selection,
                                  SelectionFocus focus,
                                  SetSelectionBy set_selection_by,
                                  TextGranularity granularity,
                                  CursorAlignOnScroll align) {
  if (SetSelectionDeprecated(selection, granularity)) {
    DidSetSelectionDeprecated(selection, focus, set_selection_by, align);
  }
}

void FrameSelection::SetSelectionByEdit(const SelectionInDomTree& selection) {
  if (ChangeSelection(selection, TextGranularity::kCharacter)) {
    DidSetSelectionDeprecated(selection, SelectionFocus::kSet);
  }
}

// If a selection range is programmatically set (e.g. via setSelectionRange)
// to the same range, we notify the selection controller so that subsequent
// mouse releases do not collapse it. However, if this occurs during a mouse
// release event (mouseup, click, pointerup), the user is clicking on an
// already-selected range, so the selection should still collapse as expected.
void FrameSelection::MaybeNotifyEventHandlerForSelectionChange() {
  const Window* const window = GetDocument().DefaultView();
  if (const Event* const event = window ? window->CurrentEvent() : nullptr) {
    const std::u16string type = event->Type();
    if (type == u"mouseup" || type == u"click" || type == u"pointerup" ||
        type == u"touchend") {
      return;
    }
  }
  NotifyEventHandlerForSelectionChange();
}

void FrameSelection::NotifyEventHandlerForSelectionChange() {
  if (const EventHandler* const event_handler =
          GetDocument().ExistingEventHandler()) {
    event_handler->GetSelectionController().NotifySelectionChanged();
  }
}

bool FrameSelection::Modify(SelectionModifyAlteration alter,
                            SelectionModifyDirection direction,
                            TextGranularity granularity,
                            SetSelectionBy set_selection_by) {
  const bool is_by_user = set_selection_by == SetSelectionBy::kUser;
  const std::optional<ModifiedSelection> modified =
      ModifySelection(GetSelectionInDomTree(), alter, direction, granularity,
                      line_direction_point_);
  if (!modified) {
    // Even if selection isn't changed, we prevent to default action, e.g.
    // scroll window when caret is at end of content editable.
    return is_by_user;
  }
  SelectionInDomTree selection = modified->selection;
  if (is_by_user && selection.IsRange() &&
      ComputeVisibleSelectionInDomTree().IsCaret()) {
    if (!DispatchSelectStart(ComputeVisibleSelectionInDomTree()
                                 .Focus()
                                 .ComputeContainerNode()) ||
        !IsAvailable()) {
      return false;
    }
    // Blink makes the selection visible again here, after the listeners. One
    // that they took a node of away has no place left.
    if (!selection.anchor.IsValidFor(GetDocument()) ||
        !selection.focus.IsValidFor(GetDocument())) {
      return true;
    }
    GetDocument().UpdateStyleAndLayout();
    selection = VisibleSelection(selection).AsSelection();
  }
  SetSelection(selection, SelectionFocus::kSet, set_selection_by);
  // This stays, in Blink too, where a listener to a focus event has put the
  // selection into another column.
  if (modified->line_direction_point) {
    line_direction_point_ = modified->line_direction_point;
  }
  return true;
}

bool FrameSelection::ModifyByPage(SelectionModifyAlteration alter,
                                  int32_t vertical_distance,
                                  SelectionModifyDirection direction) {
  const std::optional<SelectionInDomTree> modified = ModifySelectionByPage(
      GetSelectionInDomTree(), alter, vertical_distance, direction);
  if (!modified) {
    return false;
  }
  SetSelection(*modified, SelectionFocus::kSet, SetSelectionBy::kUser,
               TextGranularity::kCharacter,
               alter == SelectionModifyAlteration::kMove
                   ? CursorAlignOnScroll::kAlways
                   : CursorAlignOnScroll::kIfNeeded);
  return true;
}

void FrameSelection::RevealSelection() {
  RevealSelection(ScrollAlignment::CenterIfNeeded());
}

void FrameSelection::RevealSelection(const ScrollAlignment& alignment,
                                     RevealExtentOption option) {
  if (!IsAvailable()) {
    return;
  }
  GetDocument().UpdateStyleAndLayout();
  const VisibleSelection selection = ComputeVisibleSelectionInDomTree();
  if (selection.IsNone()) {
    return;
  }
  GetDocument().EnsureNavigationScroll().DidRevealSelection();
  // Only what the start is in scrolls, which Blink has as a known bug.
  const LayoutObject* const layout_object =
      selection.Start().AnchorNode()->GetLayoutObject();
  if (!layout_object) {
    return;
  }
  const PhysicalRect rect(ComputeRectToScroll(selection, option));
  if (rect == PhysicalRect()) {
    return;
  }
  scroll_into_view_util::ScrollRectToVisible(
      *layout_object, rect, {.align_x = alignment, .align_y = alignment});
}

void FrameSelection::SelectAll(SetSelectionBy set_selection_by) {
  if (Element* const focused_element = GetDocument().FocusedElement();
      focused_element && IsHTMLElementNamed(*focused_element, u"select")) {
    auto& select = static_cast<HTMLSelectElement&>(*focused_element);
    if (select.CanSelectAll()) {
      select.SelectAll();
      return;
    }
  }

  Node* root = nullptr;
  Node* select_start_target = nullptr;
  if (set_selection_by == SetSelectionBy::kUser && IsHidden()) {
    // Hidden selection appears as no selection to user, in which case user-
    // triggered SelectAll should act as if there is no selection.
    root = GetDocument().DocumentElement();
    select_start_target = GetDocument().Body();
  } else {
    const Position start = ComputeVisibleSelectionInDomTree().Start();
    Node* const shadow_root = NonBoundaryShadowTreeRootNode(start);
    if (IsEditablePosition(start)) {
      root = const_cast<Node*>(HighestEditableRoot(start));
      select_start_target = shadow_root ? shadow_root->OwnerShadowHost() : root;
    } else if (shadow_root) {
      root = shadow_root;
      select_start_target = root->OwnerShadowHost();
    } else {
      root = GetDocument().DocumentElement();
      select_start_target = GetDocument().Body();
    }
  }
  if (!root || EditingIgnoresContent(*root)) {
    return;
  }

  if (select_start_target) {
    // The listeners may take the frame, the document or `root` away.
    if (!DispatchSelectStart(select_start_target) || !IsAvailable() ||
        !root->IsConnected() || &root->GetDocument() != &GetDocument()) {
      return;
    }
  }
  SetSelection(SelectionInDomTree{Position::FirstPositionInNode(*root),
                                  Position::LastPositionInNode(*root)},
               SelectionFocus::kSet);
  // A text control fires select even if all of it was selected already, and a
  // script's command counts as a user's here.
  if (IsAvailable()) {
    NotifyTextControlOfSelectionChange(SetSelectionBy::kUser);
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
  if (const SelectionInDomTree selection = GetSelectionInDomTree();
      !selection.IsNone()) {
    SetPositions(ComputePositionForNodeRemoval(selection.anchor, node),
                 ComputePositionForNodeRemoval(selection.focus, node));
  }
  // There can't be a selection inside a fragment, so if a fragment's node is
  // being removed, the selection in the document that created the fragment
  // needs no adjustment.
  if (node.IsConnected() && GetDocument().IsCurrentDocumentOfItsWindow()) {
    TypingCommand::CloseTypingIfNeeded(GetDocument());
  }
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
  anchor_ = StoredPosition(anchor);
  focus_ = StoredPosition(focus);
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
