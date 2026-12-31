// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2006, 2007, 2009, 2010, 2011 Apple Inc. All rights reserved.
// Copyright (C) 2015 Google Inc. All rights reserved.
// Copyright (C) 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All rights
// reserved.
// Copyright (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2012 Digia Plc. and/or its subsidiary(-ies)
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
// What the mouse selects: a caret at a click, a word at a double click, a
// paragraph at a third one, more with Shift, and what a drag goes over, by the
// rules of Windows.
//
// Blink's SelectionController also has the finger's selection with its handles,
// the marks of the spell checker and the word that a context menu selects on
// macOS, of which a Page on a Windows Machine has none.
//
// Upstream: third_party/blink/renderer/core/editing/selection_controller.h
// Upstream: third_party/blink/renderer/core/editing/selection_controller.cc

#ifndef MITTO_DOM_SELECTION_CONTROLLER_H_
#define MITTO_DOM_SELECTION_CONTROLLER_H_

#include <stdint.h>

#include "mitto/dom/editing_forward.h"
#include "mitto/dom/position.h"
#include "mitto/dom/selection_modifier.h"
#include "mitto/dom/web_input_event.h"
#include "ui/gfx/geometry/point.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Document;
class FrameSelection;
class HitTestResult;
class Node;
struct WebMouseEvent;

class SelectionController final
    : public cppgc::GarbageCollected<SelectionController> {
 public:
  explicit SelectionController(Document& document);
  SelectionController(const SelectionController&) = delete;
  SelectionController& operator=(const SelectionController&) = delete;
  ~SelectionController();

  void Trace(cppgc::Visitor* visitor) const;

  // The three take what the mouse is over, `result`, with the layout up to
  // date, and points of the viewport. The first and the last return whether
  // they leave nothing else to do.
  bool HandleMousePressEvent(const WebMouseEvent& mouse_event,
                             const HitTestResult& result,
                             const gfx::Point& point);
  // `mouse_down_pos` is where the button went down.
  WebInputEventResult HandleMouseDraggedEvent(const HitTestResult& result,
                                              const gfx::Point& mouse_down_pos);
  // `has_moved` is whether the button went down somewhere else.
  bool HandleMouseReleaseEvent(const WebMouseEvent& mouse_event,
                               const HitTestResult& result,
                               bool has_moved);
  // A press in a frame that the selection holds, in this document, drops it.
  void PassMousePressEventToSubframe(const HitTestResult& result,
                                     const gfx::Point& point);

  // The listeners of "mousedown" have run: what they select does not stay
  // unless they stop what comes after.
  void InitializeSelectionState() {
    selection_state_ = SelectionState::kHaveNotStartedSelection;
  }
  void SetMouseDownMayStartSelect(bool may_start_select) {
    mouse_down_may_start_select_ = may_start_select;
  }
  bool MouseDownMayStartSelect() const { return mouse_down_may_start_select_; }
  // Whether the last press was a single click on the selection, which it left.
  bool MouseDownWasSingleClickInSelection() const {
    return mouse_down_was_single_click_in_selection_;
  }
  bool HasExtendedSelection() const {
    return selection_state_ == SelectionState::kExtendedSelection;
  }
  // The selection of the document changed, or a script has set it anew.
  void NotifySelectionChanged();

 private:
  enum class SelectionState : uint8_t {
    kHaveNotStartedSelection,
    kPlacedCaret,
    kExtendedSelection,
  };
  enum class EndPointsAdjustment : uint8_t { kNone, kAtBidiBoundary };

  FrameSelection& Selection() const;

  void HandleSingleClick(const WebMouseEvent& mouse_event,
                         const HitTestResult& result,
                         const gfx::Point& point);
  bool HandleDoubleClick(const WebMouseEvent& mouse_event,
                         const HitTestResult& result);
  bool HandleTripleClick(const WebMouseEvent& mouse_event,
                         const HitTestResult& result);
  void SelectClosestWord(const HitTestResult& result);

  // UpdateSelectionForMouseDownDispatchingSelectStart(): selects `selection`
  // unless `target_node` can't be selected or a listener of "selectstart"
  // there cancels it. Returns whether it did.
  bool UpdateSelectionForMouseDown(Node* target_node,
                                   const SelectionInFlatTree& selection,
                                   TextGranularity granularity);
  WebInputEventResult UpdateSelectionForMouseDrag(const HitTestResult& result);
  // SetNonDirectionalSelectionIfNeeded().
  void SetSelectionIfNeeded(const SelectionInFlatTree& new_selection,
                            TextGranularity granularity,
                            EndPointsAdjustment adjustment);

  // Where the anchor was before a drag moved it to the other side of a run of
  // text, or null.
  PositionInFlatTree OriginalAnchor() const;
  void SetOriginalAnchor(const PositionInFlatTree& position);

  const cppgc::Member<Document> document_;
  cppgc::Member<Node> original_anchor_node_;
  uint32_t original_anchor_offset_ = 0;
  PositionAnchorType original_anchor_type_ =
      PositionAnchorType::kOffsetInAnchor;
  bool mouse_down_may_start_select_ = false;
  bool mouse_down_was_single_click_in_selection_ = false;
  SelectionState selection_state_ = SelectionState::kHaveNotStartedSelection;
};

// Whether a press with Alt selects the text of the link that it is on, which it
// then neither drags nor follows.
bool IsSelectionOverLink(const WebMouseEvent& mouse_event,
                         const HitTestResult& result);
// Whether a press with Shift extends the selection to where it is.
bool IsExtendingSelection(const WebMouseEvent& mouse_event,
                          const HitTestResult& result);

}  // namespace mitto

#endif  // MITTO_DOM_SELECTION_CONTROLLER_H_
