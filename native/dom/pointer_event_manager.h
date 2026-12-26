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

#include <string_view>
#include <vector>

#include "mitto/dom/mouse_event_manager.h"
#include "mitto/dom/pointer_event_factory.h"
#include "mitto/dom/web_input_event.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Document;
class Element;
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
  // document for null. A fake move fires what the mouse leaves and enters
  // alone.
  WebInputEventResult SendMousePointerEvent(
      Element* target,
      const WebMouseEvent& mouse_event,
      const std::vector<WebMouseEvent>& coalesced_events,
      const std::vector<WebMouseEvent>& predicted_events);

  // HandlePointerEvent() of a pointerrawupdate, which looks for its own target,
  // also in the frames of the document that are in its process.
  WebInputEventResult HandleRawUpdate(
      const WebMouseEvent& mouse_event,
      const std::vector<WebMouseEvent>& coalesced_events);

  // What the mouse leaves and enters as it goes into the frame that
  // `entered_element` holds.
  void SendMouseAndPointerBoundaryEvents(Element* entered_element,
                                         const WebMouseEvent& mouse_event);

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
  // ProcessCaptureAndPositionOfPointerEvent().
  void SetElementUnderPointer(const PointerEvent& pointer_event,
                              Element* target,
                              const WebMouseEvent& mouse_event);

  const cppgc::Member<Document> document_;
  const cppgc::Member<MouseEventManager> mouse_event_manager_;
  PointerEventFactory pointer_event_factory_;
  ElementUnderPointer element_under_pointer_;
};

}  // namespace mitto

#endif  // MITTO_DOM_POINTER_EVENT_MANAGER_H_
