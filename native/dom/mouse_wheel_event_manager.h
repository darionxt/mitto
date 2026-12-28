// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#ifndef MITTO_DOM_MOUSE_WHEEL_EVENT_MANAGER_H_
#define MITTO_DOM_MOUSE_WHEEL_EVENT_MANAGER_H_

// What a document has of the mouse's wheel: its events, which go to one node
// from the first of a sequence to the last. Blink's MouseWheelEventManager
// belongs to a frame.
//
// Upstream: third_party/blink/renderer/core/input/mouse_wheel_event_manager.h
// Upstream: third_party/blink/renderer/core/input/mouse_wheel_event_manager.cc

#include "mitto/dom/web_input_event.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Document;
class Node;
struct WebMouseWheelEvent;

class MouseWheelEventManager final
    : public cppgc::GarbageCollected<MouseWheelEventManager> {
 public:
  explicit MouseWheelEventManager(Document& document);
  MouseWheelEventManager(const MouseWheelEventManager&) = delete;
  MouseWheelEventManager& operator=(const MouseWheelEventManager&) = delete;
  ~MouseWheelEventManager();

  void Trace(cppgc::Visitor* visitor) const;

  // "wheel", in this document or in a frame of it.
  WebInputEventResult HandleWheelEvent(const WebMouseWheelEvent& event);

  // `node` goes out of the document with all that is in it.
  void NodeWillBeRemoved(Node& node);

 private:
  Node* FindTargetNode(const WebMouseWheelEvent& event);
  // Without a target, the frames in this one and around it have none either.
  void UpdateWheelTarget(Node* wheel_target);

  const cppgc::Member<Document> document_;
  cppgc::Member<Node> wheel_target_;
};

}  // namespace mitto

#endif  // MITTO_DOM_MOUSE_WHEEL_EVENT_MANAGER_H_
