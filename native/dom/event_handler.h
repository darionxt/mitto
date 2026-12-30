// Copyright (C) 2006, 2007, 2009, 2010, 2011 Apple Inc. All rights reserved.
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
// Copyright (C) 2014 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// What a document's frame does with the mouse: the hit test, the frames inside
// it, and the events.
//
// Upstream: third_party/blink/renderer/core/input/event_handler.h
// Upstream: third_party/blink/renderer/core/input/event_handler.cc
// Upstream: third_party/blink/renderer/core/frame/web_frame_widget_impl.h
// Upstream: third_party/blink/renderer/core/frame/web_frame_widget_impl.cc

#ifndef MITTO_DOM_EVENT_HANDLER_H_
#define MITTO_DOM_EVENT_HANDLER_H_

#include <stdint.h>

#include <string_view>
#include <vector>

#include "base/memory/stack_allocated.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "mitto/dom/drag_operation.h"
#include "mitto/dom/input_event_prediction.h"
#include "mitto/dom/web_input_event.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class DataTransfer;
class Document;
class Element;
class Frame;
class MouseEventManager;
class MouseWheelEventManager;
class Node;
class PointerEventManager;
class PseudoElement;
class SelectionController;
struct WebMouseEvent;
struct WebMouseWheelEvent;

// Blink's EventHandler belongs to a frame, and forgets everything as another
// document comes there.
class EventHandler final : public cppgc::GarbageCollected<EventHandler> {
 public:
  explicit EventHandler(Document& document);
  EventHandler(const EventHandler&) = delete;
  EventHandler& operator=(const EventHandler&) = delete;
  ~EventHandler();

  void Trace(cppgc::Visitor* visitor) const;

  // HandleMouseMoveEvent() and HandleMouseLeaveEvent(), by the event's type.
  // `coalesced_events` are the moves that `mouse_event` stands for, itself
  // among them, and `predicted_events` those that probably come next.
  WebInputEventResult HandleMouseMoveOrLeaveEvent(
      const WebMouseEvent& mouse_event,
      const std::vector<WebMouseEvent>& coalesced_events,
      const std::vector<WebMouseEvent>& predicted_events);

  // HandleMousePressEvent() and HandleMouseReleaseEvent(): a button goes down
  // or comes up, in this document or in a frame of it.
  WebInputEventResult HandleMousePressEvent(const WebMouseEvent& mouse_event);
  WebInputEventResult HandleMouseReleaseEvent(const WebMouseEvent& mouse_event);
  // MouseEventManager::MousePressNode().
  Node* MousePressNode() const;

  // The wheel turned, over this document or over a frame of it.
  WebInputEventResult HandleWheelEvent(const WebMouseWheelEvent& event);

  // "contextmenu", where the mouse is, or at `override_target_element` if that
  // is not null.
  WebInputEventResult SendContextMenuEvent(
      const WebMouseEvent& mouse_event,
      Element* override_target_element = nullptr);
  // The same for the key that asks for the menu: at the selection, or else at
  // the element that has the focus.
  WebInputEventResult ShowNonLocatedContextMenu();

  // The mouse is where `event` is with a drag, in this document, whose window
  // is a topmost one of its process, or in a frame of it: the events of what it
  // leaves, enters or is over. Handled if a listener takes the drag.
  WebInputEventResult UpdateDragAndDrop(const WebMouseEvent& event,
                                        DataTransfer& data_transfer);
  // It has left the page, or drops the drag there.
  void CancelDragAndDrop(const WebMouseEvent& event,
                         DataTransfer& data_transfer);
  WebInputEventResult PerformDragAndDrop(const WebMouseEvent& event,
                                         DataTransfer& data_transfer);
  // The drag that began in this document or in a frame of it is over.
  void DragSourceEndedAt(const WebMouseEvent& event, DragOperation operation);
  // A drag that has begun takes the mouse from the page.
  void HandlePointerInterruption(base::TimeTicks time_stamp);

  // What Element's methods of these names ask, of the frame's pointers.
  bool IsPointerEventActive(int32_t pointer_id) const;
  void SetPointerCapture(int32_t pointer_id, Element& target);
  void ReleasePointerCapture(int32_t pointer_id, const Element& target);
  bool HasPointerCapture(int32_t pointer_id, const Element& target) const;

  // An event as it comes to the topmost document of a process, whose queue of
  // events predicts the moves in Blink (MainThreadEventQueue).
  WebInputEventResult HandleQueuedMouseEvent(
      const WebMouseEvent& mouse_event,
      const std::vector<WebMouseEvent>& coalesced_events);
  // InputEventPrediction::ResetPredictor(): the next moves are predicted
  // without those before them.
  void ResetPrediction() { event_prediction_.Reset(); }
  // HandlePointerEvent() of the pointerrawupdate that stands for
  // `coalesced_events`, the last of which is `mouse_event`.
  WebInputEventResult HandlePointerRawUpdate(
      const WebMouseEvent& mouse_event,
      const std::vector<WebMouseEvent>& coalesced_events);

  // Of the topmost document of a process: whether an <object> or an <embed> has
  // the mouse, and WebFrameWidgetImpl::MouseCaptureLost(), which ends that.
  bool HasEmbeddedObjectWithMouse() const {
    return !!embedded_object_with_mouse_;
  }
  void MouseCaptureLost() { embedded_object_with_mouse_ = nullptr; }

  // A task that soon looks which elements the mouse is over, and tells them
  // without an event, unless a move comes first.
  void ScheduleHoverStateUpdate();
  void MarkHoverStateDirty();
  void RecomputeMouseHoverStateIfNeeded();

  SelectionController& GetSelectionController() const {
    return *selection_controller_;
  }

  // `node` goes out of the document with all that is in it.
  void NodeWillBeRemoved(Node& node);
  // `pseudo_element` goes from `parent`, the element that it is of, which its
  // box tree no longer tells.
  void HandlePseudoElementRemoval(PseudoElement& pseudo_element,
                                  Element& parent);

  MouseWheelEventManager& GetMouseWheelEventManager() const {
    return *mouse_wheel_event_manager_;
  }

 private:
  // What an event of the mouse is for, and the frame there that gets the event
  // instead, if it is in the process, or null.
  struct MouseEventTarget {
    STACK_ALLOCATED();

   public:
    // The element, a pseudo-element among them, or null for nothing.
    Element* ElementOrNull() const {
      return result.InnerPossiblyPseudoElement();
    }

    HitTestResult result;
    Frame* subframe = nullptr;
  };

  void HoverTimerFired();

  // GetMouseEventTarget(): what is at the place of the event, or has captured
  // the mouse, which has then the hover, and :active as `request_type` says.
  MouseEventTarget GetMouseEventTarget(
      HitTestRequest::HitTestRequestType request_type,
      const WebMouseEvent& mouse_event);
  // The same without an element that has captured the mouse.
  MouseEventTarget HitTestForMouseEvent(
      HitTestRequest::HitTestRequestType request_type,
      const WebMouseEvent& mouse_event);
  Element* EffectiveMouseEventTargetElement(Element* target_element) const;
  // `frame`, if it is in the process of this document, or null.
  Frame* LocalSubframeOf(Frame* frame) const;
  // LocalFrameFromTargetNode(): the handler of the document in the frame that
  // `target` holds, if that is so, or null.
  EventHandler* SubframeHandlerOf(Element* target) const;
  void ClearDragState();

  // Whether the topmost frame of the process gets the events of the mouse while
  // a button is down, wherever that goes.
  void CaptureMouseEventsToWidget(bool capture);
  void ReleaseMouseCaptureFromLocalRoot();
  void ReleaseMouseCaptureFromCurrentFrame();

  // WebFrameWidgetImpl::HandleMouseDown(): the <object> or the <embed> under
  // `mouse_event`, in this document or in a frame of it, that shows neither an
  // image nor a document of this process, or null.
  Element* EmbeddedObjectAt(const WebMouseEvent& mouse_event);
  // WebFrameWidgetImpl::HandleCapturedMouseEvent(): the event is for
  // embedded_object_with_mouse_, which it is no longer once a button is up.
  WebInputEventResult HandleCapturedMouseEvent(
      const WebMouseEvent& mouse_event,
      const std::vector<WebMouseEvent>& coalesced_events,
      const std::vector<WebMouseEvent>& predicted_events);
  // The event `type` for `target`, whatever is under the mouse.
  WebInputEventResult HandleTargetedMouseEvent(
      Element& target,
      const WebMouseEvent& mouse_event,
      std::u16string_view type,
      const std::vector<WebMouseEvent>& coalesced_events,
      const std::vector<WebMouseEvent>& predicted_events);

  const cppgc::Member<Document> document_;
  const cppgc::Member<MouseEventManager> mouse_event_manager_;
  const cppgc::Member<PointerEventManager> pointer_event_manager_;
  const cppgc::Member<SelectionController> selection_controller_;
  const cppgc::Member<MouseWheelEventManager> mouse_wheel_event_manager_;
  base::WeakPtr<Frame> last_mouse_move_event_subframe_;
  // The element of the frame that a button went down in, which gets the mouse
  // until that is up.
  cppgc::Member<Element> capturing_subframe_element_;
  // Of the topmost document of a process, WebFrameWidgetImpl's
  // mouse_capture_element_: what EmbeddedObjectAt() found as the left button
  // went down, until a button is up.
  cppgc::Member<Element> embedded_object_with_mouse_;
  // What the mouse was last over with a drag.
  cppgc::Member<Element> drag_target_;
  bool should_only_fire_drag_over_event_ = false;
  // Of the topmost document of a process.
  bool is_widget_capturing_mouse_events_ = false;
  InputEventPrediction event_prediction_;
  // Blink's hover_timer_: the task that waits, or 0, and the last one posted.
  uint64_t hover_task_ = 0;
  uint64_t last_hover_task_ = 0;
};

}  // namespace mitto

#endif  // MITTO_DOM_EVENT_HANDLER_H_
