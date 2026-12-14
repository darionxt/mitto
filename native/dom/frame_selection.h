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
//
// The selection of a document that a frame shows, as Blink's FrameSelection
// keeps it with its SelectionEditor: an anchor and a focus, the Range that
// the document's Selection gave last, which it keeps as Blink keeps its
// cached range, and what the DOM's changes do to them. Selection, a page's
// view of it, reads and sets it (selection.h).
//
// A position here is always a node and an offset in it, Blink's Position of
// the anchor type kOffsetInAnchor: that is all that scripts and the DOM's
// changes make, where the other anchor types come from layout, which a Page
// does not have, and from editing commands. Blink computes a
// VisibleSelection of it with layout, which canonicalizes each position to
// one that is rendered; a Page reads the selection as it is, a Known Gap
// (roadmap, M9). A selection is always directional, as Chrome's on Windows
// is (EditingBehavior::ShouldConsiderSelectionAsDirectional()).
//
// What Blink does beside the selection as it changes needs focus or layout
// and is not done: it focuses an editable element that the selection is in,
// selects a frame's element in its parent's document once the frame's whole
// content is selected, and scrolls the selection into view.
//
// Upstream: third_party/blink/renderer/core/editing/frame_selection.cc
// Upstream: third_party/blink/renderer/core/editing/selection_editor.cc
// Upstream: third_party/blink/renderer/core/editing/selection_template.cc
// Upstream: third_party/blink/renderer/core/editing/compare_positions.cc
// Upstream: third_party/blink/renderer/core/editing/editing_utilities.cc
// Upstream: third_party/blink/renderer/core/editing/selection_adjuster.cc
// Upstream: third_party/blink/renderer/core/dom/node_traversal.cc
// Upstream: third_party/blink/renderer/core/dom/tree_scope.cc

#ifndef MITTO_DOM_FRAME_SELECTION_H_
#define MITTO_DOM_FRAME_SELECTION_H_

#include <stdint.h>

#include "base/memory/raw_ptr_exclusion.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class CharacterData;
class Document;
class Node;
class Range;
class Text;

// A boundary point of the selection: a node and an offset in it, or none. It
// lives on the stack, or in FrameSelection's traced members.
struct SelectionPosition {
  bool IsNull() const { return !node; }
  bool IsConnected() const;
  friend bool operator==(const SelectionPosition&,
                         const SelectionPosition&) = default;

  RAW_PTR_EXCLUSION Node* node = nullptr;
  uint32_t offset = 0;
};

// Blink's ComparePositions() of two positions that are not null: -1 if `a` is
// before `b`, 0 if they are the same point, 1 if after, through the hosts of
// shadow trees to the tree scope that holds both. Positions of no common
// tree scope compare as the same.
int16_t ComparePositions(const SelectionPosition& a,
                         const SelectionPosition& b);
// Blink's ComparePositionsInDomTree(): the same in one tree, where positions
// of different trees compare as the same and set `disconnected`.
int16_t ComparePositionsInDomTree(const SelectionPosition& a,
                                  const SelectionPosition& b,
                                  bool& disconnected);
// TreeScope::AncestorInThisScope() of the tree scope whose root is `scope`, a
// document or a shadow root: `node`, or the host in that scope of the shadow
// tree that holds it, or null.
Node* AncestorInTreeScope(const Node& scope, Node* node);

// Blink's SelectionInDomTree: an anchor and a focus, both null for none.
struct SelectionInDomTree {
  // A selection collapsed at `position`.
  static SelectionInDomTree Collapsed(const SelectionPosition& position);
  // SelectionTemplate::Builder::SetBaseAndExtentDeprecated(): from `anchor` to
  // `focus`, collapsed at the one that is not null, or none.
  static SelectionInDomTree FromBaseAndExtent(const SelectionPosition& anchor,
                                              const SelectionPosition& focus);

  bool IsNone() const { return anchor.IsNull(); }
  bool IsCaret() const { return !anchor.IsNull() && anchor == focus; }
  // Whether the anchor comes first, or both are the same point. Blink caches
  // this until a change of the DOM's children, which every move of one
  // position past the other takes, resets it, so working it out on each call
  // gives the same.
  bool IsAnchorFirst() const;
  const SelectionPosition& ComputeStartPosition() const {
    return IsAnchorFirst() ? anchor : focus;
  }
  const SelectionPosition& ComputeEndPosition() const {
    return IsAnchorFirst() ? focus : anchor;
  }
  friend bool operator==(const SelectionInDomTree&,
                         const SelectionInDomTree&) = default;

  SelectionPosition anchor;
  SelectionPosition focus;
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
  // Blink's ComputeVisibleSelectionInDomTree(), without what needs layout:
  // the selection's own positions, which Blink canonicalizes first, then
  // SelectionAdjuster's step that keeps a range in one tree scope, the
  // anchor's (ShadowBoundaryAdjuster).
  SelectionInDomTree ComputeVisibleSelectionInDomTree() const;
  // Always, on Windows.
  bool IsDirectional() const { return true; }

  // SetSelectionDeprecated(): whether the selection changed to `selection`,
  // which then drops the cached range. DidSetSelectionDeprecated(): what
  // follows a change, a selectionchange event at the document in a task.
  bool SetSelectionDeprecated(const SelectionInDomTree& selection);
  void DidSetSelectionDeprecated();
  // Both, as Blink's SetSelection() runs them.
  void SetSelection(const SelectionInDomTree& selection);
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
  void SetPositions(const SelectionPosition& anchor,
                    const SelectionPosition& focus);
  // SelectionEditor::DidFinishTextChange(): the selection takes the new
  // positions, and a selectionchange event follows if they moved.
  void DidFinishTextChange(const SelectionPosition& anchor,
                           const SelectionPosition& focus);

  cppgc::Member<Document> document_;
  cppgc::Member<Node> anchor_node_;
  uint32_t anchor_offset_ = 0;
  cppgc::Member<Node> focus_node_;
  uint32_t focus_offset_ = 0;
  cppgc::Member<Range> cached_range_;
};

}  // namespace mitto

#endif  // MITTO_DOM_FRAME_SELECTION_H_
