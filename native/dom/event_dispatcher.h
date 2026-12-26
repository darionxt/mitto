// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2011 Google Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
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
// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Dispatches an event at a node through the tree, as the DOM Standard's
// dispatch and Blink's EventDispatcher do: the capturing listeners of the
// window and of each node from the root down, the target's, then the bubbling
// listeners back up to the window, and for a click, the activation behaviour
// of its activation target and the default event handlers.
//
// Upstream: third_party/blink/renderer/core/dom/events/event_dispatcher.h
// Upstream: third_party/blink/renderer/core/dom/events/event_dispatcher.cc
// Upstream: third_party/blink/renderer/core/events/simulated_event_util.cc

#ifndef MITTO_DOM_EVENT_DISPATCHER_H_
#define MITTO_DOM_EVENT_DISPATCHER_H_

#include "mitto/dom/event.h"
#include "mitto/dom/event_target.h"
#include "mitto/dom/node.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Event;
class Node;

// What a node's legacy-pre-activation behaviour hands to the rest of its
// activation behaviour, as Blink's EventDispatchHandlingState does, such as
// the state that a checkbox had before a click toggled it.
class EventDispatchHandlingState
    : public cppgc::GarbageCollected<EventDispatchHandlingState> {
 public:
  virtual ~EventDispatchHandlingState() = default;
  virtual void Trace(cppgc::Visitor* visitor) const {}
};

// Lives on the stack for one dispatch.
class EventDispatcher final {
 public:
  // Dispatches `event` at `node`.
  static DispatchEventResult DispatchEvent(Node& node, Event& event);
  // Dispatches the click that the HTML Standard's click() fires at `node`:
  // a PointerEvent that bubbles and that its listeners can cancel, which no
  // person started, and nothing at a disabled form control or a node already
  // in the middle of one. For a non-null `underlying_event`, it is the click
  // that the user agent fires for that event, as a label does at its control,
  // as Blink's SimulatedClickCreationScope::kFromUserAgent makes it: it takes
  // that event's modifier keys, buttons, place, pointer, time stamp and trust.
  static void DispatchSimulatedClick(Node& node,
                                     const Event* underlying_event = nullptr);
  // The click that the user agent fires for no event, as for an access key,
  // which is a trusted one.
  static void DispatchSimulatedClickFromUserAgent(Node& node);

  EventDispatcher(const EventDispatcher&) = delete;
  EventDispatcher& operator=(const EventDispatcher&) = delete;
  ~EventDispatcher();

  // For Event::DispatchEvent(): the node, and the dispatch along the path as
  // the event's class shaped it.
  Node& GetNode() const { return *node_; }
  DispatchEventResult Dispatch();

 private:
  enum class Continuation { kContinue, kDone };

  static void DispatchSimulatedClickInternal(Node& node,
                                             const Event* underlying_event,
                                             bool is_from_user_agent);

  EventDispatcher(Node& node, Event& event);

  Continuation DispatchEventLegacyPreActivationBehavior(
      Node* activation_target,
      EventDispatchHandlingState*& pre_dispatch_state);
  Continuation DispatchEventAtCapturing();
  void DispatchEventAtBubbling();
  void DispatchEventPostProcess(Node* activation_target,
                                EventDispatchHandlingState* pre_dispatch_state);

  // Held while scripts run, which the collector runs beside.
  const cppgc::Persistent<Node> node_;
  const cppgc::Persistent<Event> event_;
};

}  // namespace mitto

#endif  // MITTO_DOM_EVENT_DISPATCHER_H_
