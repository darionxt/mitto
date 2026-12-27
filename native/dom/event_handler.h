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
// What a document's frame does with the mouse: the hit test, the frames inside
// it, and the events.
//
// Upstream: third_party/blink/renderer/core/input/event_handler.h
// Upstream: third_party/blink/renderer/core/input/event_handler.cc

#ifndef MITTO_DOM_EVENT_HANDLER_H_
#define MITTO_DOM_EVENT_HANDLER_H_

#include <stdint.h>

#include <vector>

#include "base/memory/weak_ptr.h"
#include "mitto/dom/input_event_prediction.h"
#include "mitto/dom/web_input_event.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Document;
class Element;
class Frame;
class MouseEventManager;
class Node;
class PointerEventManager;
class PseudoElement;
struct WebMouseEvent;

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

  // A task that soon looks which elements the mouse is over, and tells them
  // without an event, unless a move comes first.
  void ScheduleHoverStateUpdate();
  void MarkHoverStateDirty();
  void RecomputeMouseHoverStateIfNeeded();

  // `node` goes out of the document with all that is in it.
  void NodeWillBeRemoved(Node& node);
  // `pseudo_element` goes from `parent`, the element that it is of, which its
  // box tree no longer tells.
  void HandlePseudoElementRemoval(PseudoElement& pseudo_element,
                                  Element& parent);

 private:
  void HoverTimerFired();

  const cppgc::Member<Document> document_;
  const cppgc::Member<MouseEventManager> mouse_event_manager_;
  const cppgc::Member<PointerEventManager> pointer_event_manager_;
  base::WeakPtr<Frame> last_mouse_move_event_subframe_;
  InputEventPrediction event_prediction_;
  // Blink's hover_timer_: the task that waits, or 0, and the last one posted.
  uint64_t hover_task_ = 0;
  uint64_t last_hover_task_ = 0;
};

}  // namespace mitto

#endif  // MITTO_DOM_EVENT_HANDLER_H_
