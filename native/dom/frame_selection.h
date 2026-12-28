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
//
// The selection of a document that a frame shows, as Blink's FrameSelection
// keeps it with its SelectionEditor: an anchor and a focus, the Range that
// the document's Selection gave last, which it keeps as Blink keeps its
// cached range, and what the DOM's changes do to them. Selection, a page's
// view of it, reads and sets it (selection.h).
//
// The selection is what a script or an editing command set, and the visible
// selection (visible_selection.h) is what it looks like, which is worked out
// from the layout on each read; Blink keeps it until something changes. A
// selection is always directional, as Chrome's on Windows is
// (EditingBehavior::ShouldConsiderSelectionAsDirectional()).
//
// What Blink does beside the selection as it changes is not all done: it
// selects a frame's element in its parent's document, if that is editable,
// once the frame's whole content is selected.
//
// Upstream: third_party/blink/renderer/core/editing/commands/move_commands.cc
// Upstream: third_party/blink/renderer/core/editing/frame_selection.cc
// Upstream: third_party/blink/renderer/core/editing/selection_editor.cc

#ifndef MITTO_DOM_FRAME_SELECTION_H_
#define MITTO_DOM_FRAME_SELECTION_H_

#include <stdint.h>

#include <optional>

#include "mitto/dom/position.h"
#include "mitto/dom/selection_modifier.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/stored_position.h"
#include "mitto/dom/visible_selection.h"
#include "mitto/geometry/layout_unit.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace gfx {
class Point;
}

namespace mitto {

class CharacterData;
class Document;
class Element;
class Node;
class Range;
class Text;
struct ScrollAlignment;

// Whether an editable element that the selection is in then gets the focus.
enum class SelectionFocus : uint8_t {
  kSet,
  kDoNotSet,
};

// Who changes the selection. A control tells the page of a user's selection of
// its text with a `select` event.
enum class SetSelectionBy : uint8_t {
  kSystem,
  kUser,
};

// Where a user's change of the selection scrolls the caret: just into view, or
// to the top whether it shows or not, as Page Up and Page Down do.
enum class CursorAlignOnScroll : uint8_t {
  kIfNeeded,
  kAlways,
};

// What of a range RevealSelection() shows: its focus, or else all of it.
enum class RevealExtentOption : uint8_t {
  kRevealExtent,
  kDoNotRevealExtent,
};

class FrameSelection final : public cppgc::GarbageCollected<FrameSelection> {
 public:
  explicit FrameSelection(Document& document);
  ~FrameSelection();

  void Trace(cppgc::Visitor* visitor) const;

  // Whether its document is still its window's, shown in a frame, with the
  // window's context, as Blink's DomSelection::IsAvailable() asks.
  bool IsAvailable() const;
  Document& GetDocument() const { return *document_; }

  SelectionInDomTree GetSelectionInDomTree() const;
  // The visible selection, for which the caller has brought the document's
  // layout up to date (Document::UpdateStyleAndLayout()).
  VisibleSelection ComputeVisibleSelectionInDomTree() const;
  VisibleSelectionInFlatTree ComputeVisibleSelectionInFlatTree() const;
  // Whether the selection is a range that shows at `point` of the viewport. The
  // document's layout is up to date.
  bool Contains(const gfx::Point& point) const;
  // By which unit the mouse made the selection, and Shift extends it.
  TextGranularity Granularity() const { return granularity_; }
  // Whether the element with the focus, or without one the document, holds the
  // selection, so that keys act on it.
  bool SelectionHasFocus() const;
  // Whether the user does not see it: one that has no focus, unless it is a
  // range outside a text control. The document's layout is up to date.
  bool IsHidden() const;
  // Always, on Windows.
  bool IsDirectional() const { return true; }

  // SetSelectionDeprecated(): whether the selection changed to `selection`,
  // which then drops the cached range. DidSetSelectionDeprecated(): what
  // follows a change to `selection`: the focus, which fires events, what the
  // text control that it is in keeps of it, and a selectionchange event in a
  // task, at that control or at the document.
  bool SetSelectionDeprecated(
      const SelectionInDomTree& selection,
      TextGranularity granularity = TextGranularity::kCharacter);
  void DidSetSelectionDeprecated(
      const SelectionInDomTree& selection,
      SelectionFocus focus,
      SetSelectionBy set_selection_by = SetSelectionBy::kSystem,
      CursorAlignOnScroll align = CursorAlignOnScroll::kIfNeeded);
  // Tells the text control that the selection is in, if it is in one.
  void NotifyTextControlOfSelectionChange(SetSelectionBy set_selection_by);
  // Both, as Blink's SetSelection() runs them.
  void SetSelection(const SelectionInDomTree& selection,
                    SelectionFocus focus,
                    SetSelectionBy set_selection_by = SetSelectionBy::kSystem,
                    TextGranularity granularity = TextGranularity::kCharacter,
                    CursorAlignOnScroll align = CursorAlignOnScroll::kIfNeeded);
  // The same for an edit, which gives the focus and lets the user go on typing
  // in it. Each other change of the selection ends that.
  void SetSelectionByEdit(const SelectionInDomTree& selection);
  // A script has given a text control the selection that it has already. The
  // mouse then leaves it, too, unless the script did it as a button came up.
  void MaybeNotifyEventHandlerForSelectionChange();
  // Moves or extends the selection as Selection.modify() and the user do, if
  // it has a place to go to. The document's layout is up to date. Returns, for
  // a script, whether it had one, and for the user, whether no listener kept a
  // caret from becoming a range by canceling its selectstart event: a key is
  // handled even where a caret can't go farther.
  bool Modify(SelectionModifyAlteration alter,
              SelectionModifyDirection direction,
              TextGranularity granularity,
              SetSelectionBy set_selection_by);
  // MoveCommands::ModifySelectionWithPageGranularity(): the same up,
  // `kBackward`, or down by a page of `vertical_distance` pixels, for the user.
  // Returns whether it had a place to go to.
  bool ModifyByPage(SelectionModifyAlteration alter,
                    int32_t vertical_distance,
                    SelectionModifyDirection direction);
  // Selects all of the editing host or of the shadow tree that the selection is
  // in, or the document, or the options of a list box that has the focus. The
  // document's layout is up to date.
  void SelectAll(SetSelectionBy set_selection_by);
  // Scrolls all that the selection is in so that it shows, to the center if
  // nothing of it does, or as `alignment` has it.
  void RevealSelection();
  void RevealSelection(
      const ScrollAlignment& alignment,
      RevealExtentOption option = RevealExtentOption::kDoNotRevealExtent);
  // From `offset` characters after the start of `element` to `length` more, as
  // a caret goes over them. The document's layout is up to date.
  void SelectSubString(const Element& element,
                       uint32_t offset,
                       uint32_t length);
  // No selection.
  void Clear();
  // SelectionEditor::ContextDestroyed(): its window's context has gone, and
  // so have the selection and the cached range.
  void ContextDestroyed();

  // The Range that the document's Selection gave or took last, which it
  // gives again while the selection has not changed otherwise.
  Range* DocumentCachedRange() const { return cached_range_.Get(); }
  void CacheRangeOfDocument(Range* range) { cached_range_ = range; }
  void ClearDocumentCachedRange() { cached_range_ = nullptr; }

  // What the document tells it of the DOM's changes, as SelectionEditor
  // follows them. An insertion moves neither end, as Blink's DidInsertNode()
  // runs only behind UpdateSelectionOnNodeInsertion, which no Chrome turns
  // on. `node`, which has a parent, is about to be removed.
  void NodeWillBeRemoved(Node& node);
  // `old_length` code units of `node`'s data from `offset` were replaced
  // with `new_length` code units, by a script.
  void DidUpdateCharacterData(CharacterData& node,
                              uint32_t offset,
                              uint32_t old_length,
                              uint32_t new_length);
  // `removed`, the Text node after `merged`, is about to go, and `merged`,
  // whose data was `old_length` long, now ends with its data.
  void DidMergeTextNodes(Text& merged, Text& removed, uint32_t old_length);
  // `old_node` was split, and its next sibling holds the rest of its data.
  void DidSplitTextNode(Text& old_node);

 private:
  // SelectionEditor::SetSelectionAndEndTyping(), which does not do the latter,
  // and the unit that comes with the selection.
  bool ChangeSelection(const SelectionInDomTree& selection,
                       TextGranularity granularity);
  void NotifyEventHandlerForSelectionChange();
  // The element that a user edits by the selection has the focus, or if it
  // can't have it, the nearest one around it that can.
  void SetFocusedNodeIfNeeded();
  // The caret and the highlight need painting anew.
  void UpdateAppearance();
  // The event goes to the text control that the selection is in, unless that is
  // in a shadow tree itself, else to the document.
  void ScheduleSelectionchangeEvent();
  // The positions alone: the affinity stays, as in Blink's SelectionEditor.
  void SetPositions(const Position& anchor, const Position& focus);
  // SelectionEditor::DidFinishTextChange(): the selection takes the new
  // positions, and a selectionchange event follows if they moved.
  void DidFinishTextChange(const Position& anchor, const Position& focus);

  cppgc::Member<Document> document_;
  StoredPosition anchor_;
  StoredPosition focus_;
  TextAffinity affinity_ = TextAffinity::kDefault;
  TextGranularity granularity_ = TextGranularity::kCharacter;
  // The column that changes by line or paragraph have kept to since the
  // selection was set otherwise.
  std::optional<LayoutUnit> line_direction_point_;
  cppgc::Member<Range> cached_range_;
  // Whether UpdateAppearance() last found anything to paint.
  bool is_painted_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_FRAME_SELECTION_H_
