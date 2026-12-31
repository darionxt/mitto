// Copyright (C) 2007, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2012 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1.  Redistributions of source code must retain the above copyright
//     notice, this list of conditions and the following disclaimer.
// 2.  Redistributions in binary form must reproduce the above copyright
//     notice, this list of conditions and the following disclaimer in the
//     documentation and/or other materials provided with the distribution.
// 3.  Neither the name of Apple Computer, Inc. ("Apple") nor the names of
//     its contributors may be used to endorse or promote products derived
//     from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL APPLE OR ITS CONTRIBUTORS BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
// ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// The Selection that getSelection() gives a document's scripts, as Blink's
// DomSelection: a view of its frame's selection (frame_selection.h) from a
// tree scope, which reads it as a Range, and sets it from boundary points
// and Ranges with Blink's checks and errors. The document's Selection gives
// again the Range that set the selection, or that it gave, while nothing
// else changes the selection.
//
// Without such a Range, it reads the selection as the page shows it
// (visible_selection.h), as Blink does, and toString() gives the text that a
// user sees selected (text_iterator.h).
//
// Upstream: third_party/blink/renderer/core/editing/dom_selection.cc

#ifndef MITTO_DOM_SELECTION_H_
#define MITTO_DOM_SELECTION_H_

#include <stdint.h>

#include <string>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/editing_forward.h"
#include "mitto/dom/heap_value_vector.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace bindings {
class ExceptionState;
struct GetComposedRangesOptions;
}  // namespace bindings

class Document;
class FrameSelection;
class Node;
class Range;
class StaticRange;
class Window;

class Selection final : public bindings::ScriptWrappable {
 public:
  // The Selection of the tree scope whose root is `root`, a document or a
  // shadow root, which makes one once while its document's window's frame
  // shows it. It keeps that window weakly, as Blink's keeps its execution
  // context, so a shadow root's Selection that goes with its host to another
  // document still reads and sets the first window's selection, while it
  // lasts.
  static Selection* Create(Node& root);

  explicit Selection(Node& root);
  ~Selection() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  Node* AnchorNode() const;
  uint32_t AnchorOffset() const;
  Node* FocusNode() const;
  uint32_t FocusOffset() const;
  bool IsCollapsed() const;
  uint32_t RangeCount() const;
  std::u16string Type() const;
  Range* GetRangeAt(uint32_t index,
                    bindings::ExceptionState& exception_state) const;
  void AddRange(Range* range);
  void RemoveRange(Range* range, bindings::ExceptionState& exception_state);
  void RemoveAllRanges();
  void Empty();
  void Collapse(Node* node,
                uint32_t offset,
                bindings::ExceptionState& exception_state);
  void CollapseToStart(bindings::ExceptionState& exception_state);
  void CollapseToEnd(bindings::ExceptionState& exception_state);
  void Extend(Node* node,
              uint32_t offset,
              bindings::ExceptionState& exception_state);
  void SetBaseAndExtent(Node* base_node,
                        uint32_t base_offset,
                        Node* extent_node,
                        uint32_t extent_offset,
                        bindings::ExceptionState& exception_state);
  void SelectAllChildren(Node* node, bindings::ExceptionState& exception_state);
  void DeleteFromDocument();
  bool ContainsNode(Node* node, bool allow_partial_containment) const;
  std::u16string ToString() const;
  std::u16string Direction() const;
  // The selection's range with each end moved out of every shadow tree that
  // holds none of the options' shadow roots, as Blink's getComposedRanges()
  // gives it: one StaticRange, or none for no range.
  HeapValueVector<cppgc::Member<StaticRange>> GetComposedRanges(
      const bindings::GetComposedRangesOptions& options) const;
  Node* BaseNode() const { return AnchorNode(); }
  uint32_t BaseOffset() const { return AnchorOffset(); }
  Node* ExtentNode() const { return FocusNode(); }
  uint32_t ExtentOffset() const { return FocusOffset(); }
  // Does nothing for a word that it does not know, or for a unit of lines or
  // paragraphs, which selection_modifier.h leaves out.
  void Modify(const std::u16string& alter,
              const std::u16string& direction,
              const std::u16string& granularity) const;

 private:
  // The selection of the window's frame while the window has a context and
  // its document is shown in the frame, as Blink's IsAvailable() asks, or
  // null. Blink's frame always has one, which a Page makes when first needed.
  FrameSelection* AvailableSelection() const;
  // The window's document, as Blink's DomWindow()->document(), while
  // AvailableSelection() gives a selection.
  Document& GetDocument() const;
  // The visible selection of the frame, whose document's layout it brings up
  // to date first, while AvailableSelection() gives a selection.
  VisibleSelection GetVisibleSelection() const;
  // Whether this is the document's own Selection, which keeps the Range that
  // it gives, where a shadow root's does not.
  bool IsSelectionOfDocument() const;
  Range* DocumentCachedRange() const;
  void CacheRangeIfSelectionOfDocument(Range* range) const;
  void ClearCachedRangeIfSelectionOfDocument() const;
  // Blink's PrimaryRangeOrNull(): getRangeAt(0), or null for no range.
  Range* PrimaryRangeOrNull() const;
  // getRangeAt(0) of a Selection that has a range.
  Range* PrimaryRange() const;
  bool IsAnchorFirstInSelection() const;
  // The frame's selection takes `selection`, and the document's Selection
  // keeps `new_cached_range` as the one it gives.
  void UpdateFrameSelection(const SelectionInDomTree& selection,
                            Range* new_cached_range) const;
  // Whether `node` may hold a boundary point of the selection: it is null,
  // or a connected node of the document.
  bool IsValidForPosition(Node* node) const;
  // The range of the visible selection, in this tree scope, or null for none
  // or for a selection whose anchor or focus is in no tree of the scope.
  EphemeralRange CreateRangeFromSelectionEditor() const;
  // The node and offset in this tree scope of a point of the selection, as
  // Blink's ShadowAdjustedNode() and ShadowAdjustedOffset() find them: the
  // point, or the place in this scope of the host whose shadow tree holds
  // it, or none.
  Node* ShadowAdjustedNode(const Position& position) const;
  uint32_t ShadowAdjustedOffset(const Position& position) const;

  // The document or the shadow root.
  cppgc::Member<Node> root_;
  cppgc::WeakMember<Window> window_;
};

}  // namespace mitto

#endif  // MITTO_DOM_SELECTION_H_
