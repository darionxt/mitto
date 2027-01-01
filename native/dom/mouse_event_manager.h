// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2001 Peter Kelly (pmk@post.com)
// Copyright (C) 2001 Tobias Anton (anton@stud.fbi.fh-darmstadt.de)
// Copyright (C) 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2003, 2005, 2006, 2008 Apple Inc. All rights reserved.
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
// The mouse events of a document, and the element that they know to be under
// the mouse.
//
// Upstream: third_party/blink/renderer/core/input/mouse_event_manager.h
// Upstream: third_party/blink/renderer/core/input/mouse_event_manager.cc
// Upstream: third_party/blink/renderer/core/events/mouse_event.cc

#ifndef MITTO_DOM_MOUSE_EVENT_MANAGER_H_
#define MITTO_DOM_MOUSE_EVENT_MANAGER_H_

#include <string_view>

#include "base/memory/stack_allocated.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/drag_operation.h"
#include "mitto/dom/pointer_event_factory.h"
#include "mitto/dom/web_input_event.h"
#include "mitto/dom/web_mouse_event.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/point_f.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class DataTransfer;
class Document;
class DragController;
class Element;
class HitTestResult;
class InputDeviceCapabilities;
class MouseEvent;
class Node;
class PseudoElement;
class Window;

// The element that a pointer was last over, or, once that is gone from the
// document, the nearest one that is left of those that held it, as Blink's
// managers keep it for BoundaryEventDispatchTracksNodeRemoval.
class ElementUnderPointer {
  CPPGC_DISALLOW_NEW();

 public:
  ElementUnderPointer();
  ElementUnderPointer(const ElementUnderPointer&) = delete;
  ElementUnderPointer& operator=(const ElementUnderPointer&) = delete;
  ~ElementUnderPointer();

  void Trace(cppgc::Visitor* visitor) const;

  Element* Get() const { return element_.Get(); }
  // Whether the element that the pointer was over is gone.
  bool IsOriginalRemoved() const { return is_original_removed_; }
  void Set(Element* element);

  // HandleRemoveSubtree() and HandlePseudoElementRemoval().
  void NodeWillBeRemoved(Node& node);
  void PseudoElementWillBeRemoved(PseudoElement& pseudo_element,
                                  Element& parent);

 private:
  cppgc::Member<Element> element_;
  bool is_original_removed_ = false;
};

class MouseEventManager final
    : public cppgc::GarbageCollected<MouseEventManager> {
 public:
  explicit MouseEventManager(Document& document);
  MouseEventManager(const MouseEventManager&) = delete;
  MouseEventManager& operator=(const MouseEventManager&) = delete;
  ~MouseEventManager();

  void Trace(cppgc::Visitor* visitor) const;

  struct Dispatched {
    STACK_ALLOCATED();

   public:
    // Null if none was.
    MouseEvent* event = nullptr;
    WebInputEventResult result = WebInputEventResult::kNotHandled;
  };

  // `type` at `target`, unless that is null, or, with `check_for_listener`, has
  // no listener for it itself. The event's movement counts from
  // `last_position` on the screen, or is 0 without one.
  Dispatched DispatchMouseEvent(Node* target,
                                std::u16string_view type,
                                const WebMouseEvent& mouse_event,
                                const gfx::PointF* last_position,
                                Node* related_target,
                                bool check_for_listener = false);
  // "click", or "auxclick" for another button than the left one, once the
  // button is up over `mouse_release_target`: at `captured_click_target`, if
  // the mouse was captured, or else at the innermost element around it that the
  // button went down on too. It first closes what a click there closes.
  WebInputEventResult DispatchMouseClickIfNeeded(
      Element* mouse_release_target,
      Element* captured_click_target,
      const WebMouseEvent& mouse_event,
      const PointerEventFactory::PointerTarget& pointer_down_target,
      const PointerEventFactory::PointerTarget& pointer_up_target);

  // What a press does behind its events, unless they were canceled: the element
  // under the mouse gets the focus, or the nearest one around it that a click
  // focuses. Without one, the document's focused element loses it.
  WebInputEventResult HandleMouseFocus(
      InputDeviceCapabilities* source_capabilities);
  // And what comes then, with the mouse over `result`: a caret, a word or a
  // paragraph is selected.
  WebInputEventResult HandleMousePressEvent(const WebMouseEvent& mouse_event,
                                            const HitTestResult& result);
  // A move with a button down, which selects text, or drags something.
  WebInputEventResult HandleMouseDraggedEvent(const WebMouseEvent& mouse_event,
                                              const HitTestResult& result);
  WebInputEventResult HandleMouseReleaseEvent(const WebMouseEvent& mouse_event,
                                              const HitTestResult& result);
  // `type` of a drag at `drag_target`, where `event` is.
  WebInputEventResult DispatchDragEvent(std::u16string_view type,
                                        Node& drag_target,
                                        Node* related_target,
                                        const WebMouseEvent& event,
                                        DataTransfer& data_transfer);
  // "drag", "dragstart" or "dragend", at what is dragged.
  WebInputEventResult DispatchDragSrcEvent(std::u16string_view type,
                                           const WebMouseEvent& event);
  // Whether something is dragged.
  bool HasDragSource() const;
  void DragSourceEndedAt(const WebMouseEvent& event, DragOperation operation);

  void HandleMousePressEventUpdateStates(const WebMouseEvent& mouse_event);
  void HandleMouseReleaseEventUpdateStates();

  // What a button last went down on, or the nearest node left around it, from
  // which the keys scroll while nothing has the focus. Null before any press.
  Node* MousePressNode() const { return mouse_press_node_.Get(); }
  void SetMousePressNode(Node* node) { mouse_press_node_ = node; }

  // Whether a button went down in the document and is not up yet.
  bool MousePressed() const { return mouse_pressed_; }
  void ReleaseMousePress() { mouse_pressed_ = false; }
  // The press of which the next release ends a click.
  void SetMouseDown(Element* element, int click_count);
  // No click comes of it.
  void InvalidateClick();
  void SetClickCount(int click_count) { click_count_ = click_count; }

  // Fires the events of the elements that the mouse leaves and enters.
  void SetElementUnderMouse(Element* target, const WebMouseEvent& mouse_event);
  Element* GetElementUnderMouse() const { return element_under_mouse_.Get(); }

  // Where the mouse is, for as long as it is over the document.
  void SetLastKnownMousePosition(const WebMouseEvent& mouse_event);
  bool IsMousePositionUnknown() const { return is_mouse_position_unknown_; }
  const gfx::PointF& LastKnownMousePosition() const {
    return last_known_mouse_position_;
  }

  // Of the topmost document of a process: a layout or a scroll in it or in a
  // frame of it may have brought something else under the mouse.
  void MarkHoverStateDirty();
  // Then gives the events of a move that did not take place, which fires none
  // but those of what the mouse leaves and enters.
  void RecomputeMouseHoverStateIfNeeded();

  void NodeWillBeRemoved(Node& node);
  void PseudoElementWillBeRemoved(PseudoElement& pseudo_element,
                                  Element& parent);

  // MouseEvent::SetCoordinatesFromWebPointerProperties(): the place of
  // `mouse_event` in the viewport of `window` and on the screen, in CSS pixels.
  static void SetCoordinates(const WebMouseEvent& mouse_event,
                             const Window* window,
                             bindings::MouseEventInit& init);

 private:
  // HandleDrag(): whether the move is a drag's, which it may begin, and does
  // not select anything.
  bool HandleDrag(const WebMouseEvent& mouse_event);
  bool TryStartDrag(const WebMouseEvent& mouse_event);
  bool DragThresholdExceeded(
      const gfx::Point& drag_location_in_root_frame) const;
  // Drops what the drag has taken along, for good.
  void ClearDragDataTransfer();
  void ResetDragSource();
  // The window's, or null in a document without one.
  DragController* GetDragController() const;

  const cppgc::Member<Document> document_;
  ElementUnderPointer element_under_mouse_;
  bool mouse_pressed_ = false;
  // Until something is known not to be draggable.
  bool mouse_down_may_start_drag_ = false;
  // Where the button went down: in the viewport of the document, and in that of
  // the topmost one of the process, once a listener has let it.
  gfx::Point mouse_down_pos_;
  gfx::Point drag_start_pos_in_root_frame_;
  // The press of the button, once a listener has let it.
  WebMouseEvent mouse_down_;
  int click_count_ = 0;
  // The element that the button went down on, until that goes out of the
  // document or the button is up.
  cppgc::Member<Element> mousedown_element_;
  cppgc::Member<Node> mouse_press_node_;
  // Until the first event, and once the mouse has left the document.
  bool is_mouse_position_unknown_ = true;
  bool hover_state_dirty_ = false;
  // PositionInWidget() and PositionInScreen() of the last event.
  gfx::PointF last_known_mouse_position_;
  gfx::PointF last_known_mouse_screen_position_;
};

}  // namespace mitto

#endif  // MITTO_DOM_MOUSE_EVENT_MANAGER_H_
