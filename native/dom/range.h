// (C) 1999 Lars Knoll (knoll@kde.org)
// (C) 2000 Gunnstein Lye (gunnstein@netcom.no)
// (C) 2000 Frederik Holljen (frederik.holljen@hig.no)
// (C) 2001 Peter Kelly (pmk@post.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2011 Motorola Mobility. All rights reserved.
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
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights
// reserved.
// Copyright (C) 2008, 2009, 2010, 2011 Google Inc. All rights reserved.
// Copyright (C) 2011 Igalia S.L.
// Copyright (C) 2011 Motorola Mobility. All rights reserved.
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
// The DOM's Range: a live range, whose boundary points the document moves as
// its trees change (attached_traversals.h), with Blink's checks, messages and
// order of steps, and createContextualFragment() of DOM Parsing. Its
// geometry, getClientRects() and getBoundingClientRect() of CSSOM View, is
// that of the boxes and text it holds (range_geometry.cc).
// The Range that a document's Selection keeps (frame_selection.h) takes the
// selection along as a script moves its boundary points, as Blink's
// RangeUpdateScope does.
//
// Upstream: third_party/blink/renderer/core/dom/range.cc
// Upstream: third_party/blink/renderer/core/editing/serializers/serialization.cc

#ifndef MITTO_DOM_RANGE_H_
#define MITTO_DOM_RANGE_H_

#include <stdint.h>

#include <string>

#include "mitto/bindings/trusted_string.h"
#include "mitto/dom/node.h"
#include "mitto/dom/node_range.h"
#include "ui/gfx/geometry/rect_f.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class CharacterData;
class DOMRect;
class DOMRectList;
class Document;
class DocumentFragment;
class Text;

class Range final : public NodeRange {
 public:
  // compareBoundaryPoints()'s ways.
  enum CompareHow : uint16_t {
    kStartToStart = 0,
    kStartToEnd = 1,
    kEndToEnd = 2,
    kEndToStart = 3,
  };

  // new Range(), in the current window's document.
  static Range* Create();
  // One collapsed at the start of `document`, as createRange() gives.
  static Range* Create(Document& document);
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);

  explicit Range(Document& document);
  ~Range() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  Node* CommonAncestorContainer() const;
  void SetStart(Node* node,
                uint32_t offset,
                bindings::ExceptionState& exception_state);
  void SetEnd(Node* node,
              uint32_t offset,
              bindings::ExceptionState& exception_state);
  void SetStartBefore(Node* node, bindings::ExceptionState& exception_state);
  void SetStartAfter(Node* node, bindings::ExceptionState& exception_state);
  void SetEndBefore(Node* node, bindings::ExceptionState& exception_state);
  void SetEndAfter(Node* node, bindings::ExceptionState& exception_state);
  void Collapse(bool to_start);
  void SelectNode(Node* node, bindings::ExceptionState& exception_state);
  void SelectNodeContents(Node* node,
                          bindings::ExceptionState& exception_state);
  int16_t CompareBoundaryPoints(
      uint16_t how,
      Range* source,
      bindings::ExceptionState& exception_state) const;
  void DeleteContents(bindings::ExceptionState& exception_state);
  DocumentFragment* ExtractContents(bindings::ExceptionState& exception_state);
  DocumentFragment* CloneContents(bindings::ExceptionState& exception_state);
  void InsertNode(Node* node, bindings::ExceptionState& exception_state);
  void SurroundContents(Node* new_parent,
                        bindings::ExceptionState& exception_state);
  Range* CloneRange() const;
  void Detach() {}
  bool IsPointInRange(Node* node,
                      uint32_t offset,
                      bindings::ExceptionState& exception_state) const;
  int16_t ComparePoint(Node* node,
                       uint32_t offset,
                       bindings::ExceptionState& exception_state) const;
  bool IntersectsNode(Node* node,
                      bindings::ExceptionState& exception_state) const;
  std::u16string ToString() const;
  DocumentFragment* CreateContextualFragment(
      const bindings::TrustedString& fragment,
      bindings::ExceptionState& exception_state);
  DOMRectList* GetClientRects() const;
  DOMRect* GetBoundingClientRect() const;

  // The bounds of the quads of the range, after the document's style and
  // layout are up to date, in the viewport's coordinates without the zoom.
  gfx::RectF BoundingRect() const;

  // To the ends of the "word", "sentence" or "document" that each end is in.
  // Does nothing for any other `unit`: "block", Blink's fourth, is not here
  // yet.
  void Expand(const std::u16string& unit,
              bindings::ExceptionState& exception_state);

  // What the document tells it, as the DOM standard's live range steps.
  void NodeWillBeRemoved(Node& node);
  // Blink's FixupRemovedNodeAcrossShadowBoundary() and
  // FixupRemovedChildrenAcrossShadowBoundary(), of the sequential focus
  // navigation starting point alone: a boundary in a shadow tree inside `node`,
  // or inside a child of `container` or of `container`'s own shadow tree, moves
  // to the place of `node`, or to the start of `container`.
  void FixUpRemovedNodeAcrossShadowBoundary(Node& node);
  void FixUpRemovedChildrenAcrossShadowBoundary(Node& container);
  void DidInsertNode(Node& node);
  void DidReplaceText(CharacterData& node,
                      uint32_t offset,
                      uint32_t count,
                      uint32_t added);
  void DidSplitText(Text& node, Text& new_node, uint32_t offset);
  void DidMergeText(Text& node, Text& next, uint32_t offset);
  // Moves the range to the document its boundary points are in now, if a
  // tree moved them to another.
  void UpdateOwnerDocumentIfNeeded();

  Document& OwnerDocument() const { return *owner_document_; }
  // Whether its start is connected, as Blink's IsConnected() asks, which its
  // end then is too.
  bool IsConnected() const;
  // The first node in the range, in tree order: its start's character data,
  // or the child at its start's offset, or else the node after its start's
  // children.
  Node* FirstNode() const;
  // Blink's CheckNodeWOffset(): throws for a boundary point that cannot be.
  static void CheckNodeWithOffset(Node* node,
                                  uint32_t offset,
                                  bindings::ExceptionState& exception_state);

 private:
  class UpdateScope;

  enum class Action {
    kDelete,
    kExtract,
    kClone,
  };

  // Which of its boundary points a script set in the change that goes on,
  // which the selection takes from it, as Blink's UpdateSelectionBehavior
  // says: the selection keeps its other end.
  enum class UpdateSelectionBehavior {
    kAll,
    kStartOnly,
    kEndOnly,
  };

  // Moves the range into `document`, collapsed at its start.
  void SetDocument(Document& document);
  // Blink's CheckNodeBA(): throws for a node that setStartBefore() and the
  // like cannot take.
  void CheckNodeBeforeOrAfter(Node* node,
                              bindings::ExceptionState& exception_state) const;
  // Collapses the range, and the selection with it, if its boundary points
  // are in different shadow-including roots or out of order, and the range
  // alone if they are in different trees of one.
  void CollapseIfNeeded(bool moved_document, bool collapse_to_start);
  // What ends the change of the boundary points, if the document's Selection
  // keeps this range: the selection of `old_document` goes if the range left
  // it or its tree, and the selection follows the range.
  void RemoveFromSelectionIfInDifferentRoot(Document& old_document);
  void UpdateSelectionIfAddedToSelection();
  // Whether `node` is in the document and tree of the range.
  bool HasSameRoot(const Node& node) const;
  void CheckExtractPrecondition(bindings::ExceptionState& exception_state);
  // The node after the last in the range, in tree order.
  Node* PastLastNode() const;

  DocumentFragment* ProcessContents(Action action,
                                    bindings::ExceptionState& exception_state);
  Node* ProcessContentsBetweenOffsets(
      Action action,
      DocumentFragment* fragment,
      Node* container,
      uint32_t start_offset,
      uint32_t end_offset,
      bindings::ExceptionState& exception_state);
  void ProcessNodes(Action action,
                    const NodeVector& nodes,
                    Node* old_container,
                    Node* new_container,
                    bindings::ExceptionState& exception_state);
  Node* ProcessAncestorsAndTheirSiblings(
      Action action,
      Node* container,
      bool forward,
      Node* cloned_container,
      Node* common_root,
      bindings::ExceptionState& exception_state);

  cppgc::Member<Document> owner_document_;
  UpdateSelectionBehavior update_selection_behavior_ =
      UpdateSelectionBehavior::kAll;
  // How many changes of the boundary points go on, one inside another.
  int update_scope_depth_ = 0;
};

}  // namespace mitto

#endif  // MITTO_DOM_RANGE_H_
