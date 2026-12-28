// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The pointer events of a document that the mouse gives, each before the mouse
// event that it stands beside.
//
// Upstream: third_party/blink/renderer/core/input/pointer_event_manager.h
// Upstream: third_party/blink/renderer/core/input/pointer_event_manager.cc

#ifndef MITTO_DOM_POINTER_EVENT_MANAGER_H_
#define MITTO_DOM_POINTER_EVENT_MANAGER_H_

#include <stdint.h>

#include <string_view>
#include <vector>

#include "base/time/time.h"
#include "mitto/dom/mouse_event_manager.h"
#include "mitto/dom/pointer_event_factory.h"
#include "mitto/dom/web_input_event.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Document;
class Element;
class MouseEvent;
class Node;
class PointerEvent;
class PseudoElement;
struct WebMouseEvent;

class PointerEventManager final
    : public cppgc::GarbageCollected<PointerEventManager> {
 public:
  PointerEventManager(Document& document, MouseEventManager& manager);
  PointerEventManager(const PointerEventManager&) = delete;
  PointerEventManager& operator=(const PointerEventManager&) = delete;
  ~PointerEventManager();

  void Trace(cppgc::Visitor* visitor) const;

  // The events of a move of the mouse to `target`, or of its leaving the
  // document for null, or of a button that goes down or comes up there, the
  // click among them. A fake move fires what the mouse leaves and enters alone.
  WebInputEventResult SendMousePointerEvent(
      Element* target,
      const WebMouseEvent& mouse_event,
      const std::vector<WebMouseEvent>& coalesced_events,
      const std::vector<WebMouseEvent>& predicted_events,
      bool skip_click_dispatch = false);

  // The mouse event `mouse_event_type` for `target`, wherever the mouse is,
  // behind the pointer event that goes with it, and no click.
  WebInputEventResult DirectDispatchMousePointerEvent(
      Element& target,
      const WebMouseEvent& mouse_event,
      std::u16string_view mouse_event_type,
      const std::vector<WebMouseEvent>& coalesced_events,
      const std::vector<WebMouseEvent>& predicted_events);

  // HandlePointerEvent() of a pointerrawupdate, which looks for its own target,
  // also in the frames of the document that are in its process.
  WebInputEventResult HandleRawUpdate(
      const WebMouseEvent& mouse_event,
      const std::vector<WebMouseEvent>& coalesced_events);

  // The mouse gives no more events, as a drag that has begun has it: the
  // element that it is over, or that has captured it, hears so and loses it.
  void HandlePointerInterruption(base::TimeTicks time_stamp);

  // What the mouse leaves and enters as it goes into the frame that
  // `entered_element` holds.
  void SendMouseAndPointerBoundaryEvents(Element* entered_element,
                                         const WebMouseEvent& mouse_event);

  // The pointer of `pointer_id`, 1 for the mouse, which a document has from its
  // start, sends its events to `target` from the next on, if a button is down.
  // False if it does not.
  bool IsActive(int32_t pointer_id) const;
  bool SetPointerCapture(int32_t pointer_id, Element& target);
  // And no longer, if it did.
  bool ReleasePointerCapture(int32_t pointer_id, const Element& target);
  bool HasPointerCapture(int32_t pointer_id, const Element& target) const;
  void ReleaseMousePointerCapture() { pending_capture_target_ = nullptr; }
  // The element that gets the mouse's next event by SetPointerCapture(), or
  // null.
  Element* GetMouseCaptureTarget() const {
    return pending_capture_target_.Get();
  }

  // RemoveLastMousePosition(), once the mouse has left the document.
  void RemoveLastMousePosition() {
    pointer_event_factory_.RemoveLastPosition();
  }

  // `event` at `target`, unless that is null, or, with `check_for_listener`,
  // has no listener for it itself.
  WebInputEventResult DispatchPointerEvent(Node* target,
                                           PointerEvent& event,
                                           bool check_for_listener = false);

  void NodeWillBeRemoved(Node& node);
  void PseudoElementWillBeRemoved(PseudoElement& pseudo_element,
                                  Element& parent);

 private:
  // Whether the mouse was last over an element of the document itself.
  bool IsPointerIdActiveOnFrame(int32_t pointer_id) const;
  // Tells the element that has the mouse no longer, and the one that has it
  // from now on.
  void ProcessPendingPointerCapture(const PointerEvent& pointer_event);
  // The element that gets the event, once the events before it are out: the one
  // that has the mouse, or else `hit_test_target`.
  Element* ProcessCaptureAndPositionOfPointerEvent(
      const PointerEvent& pointer_event,
      Element* hit_test_target,
      const WebMouseEvent& mouse_event);
  void SetElementUnderPointer(const PointerEvent& pointer_event,
                              Element* target);

  const cppgc::Member<Document> document_;
  const cppgc::Member<MouseEventManager> mouse_event_manager_;
  PointerEventFactory pointer_event_factory_;
  ElementUnderPointer element_under_pointer_;
  // The element that has the mouse, and the one that gets its next event.
  cppgc::Member<Element> capture_target_;
  cppgc::Member<Element> pending_capture_target_;
  // Whether a listener canceled the "pointerdown", after which no events of the
  // mouse come until the button is up, but those of what it leaves and enters.
  bool prevent_mouse_event_ = false;
  PointerEventFactory::PointerTarget pointer_down_target_;
  PointerEventFactory::PointerTarget pointer_up_target_;
};

}  // namespace mitto

#endif  // MITTO_DOM_POINTER_EVENT_MANAGER_H_
