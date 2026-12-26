// Copyright (C) 2010 Google Inc. All rights reserved.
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
// The events of an edit, which its listeners hear of once the edit is done:
// what Blink's ScopedEventQueue holds back while an EventQueueScope is on the
// stack.
//
// Upstream: third_party/blink/renderer/core/dom/events/scoped_event_queue.h
// Upstream: third_party/blink/renderer/core/dom/events/scoped_event_queue.cc

#ifndef MITTO_DOM_EVENT_QUEUE_SCOPE_H_
#define MITTO_DOM_EVENT_QUEUE_SCOPE_H_

#include <vector>

#include "base/memory/stack_allocated.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

class Event;
class Node;

// The outermost one dispatches, as it ends, what DispatchScopedEvent() was
// given while it lasted, in that order. Only the thread of the DOM has any.
class EventQueueScope {
  STACK_ALLOCATED();

 public:
  EventQueueScope();
  EventQueueScope(const EventQueueScope&) = delete;
  EventQueueScope& operator=(const EventQueueScope&) = delete;
  ~EventQueueScope();

 private:
  friend void DispatchScopedEvent(Node& node, Event& event);

  struct QueuedEvent {
    cppgc::Persistent<Node> target;
    cppgc::Persistent<Event> event;
  };

  std::vector<QueuedEvent> queued_events_;
};

// Fires `event`, as the user agent's, at `node`: at the end of the outermost
// scope, or at once without one.
void DispatchScopedEvent(Node& node, Event& event);

}  // namespace mitto

#endif  // MITTO_DOM_EVENT_QUEUE_SCOPE_H_
