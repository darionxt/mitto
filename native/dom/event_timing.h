// Copyright 2026 The mitto Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.
//
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

// Measures the dispatch of one event for Event Timing, from where this is made
// to where it goes, with all that the event's listeners and its default action
// do. Blink's UIEventTiming. Its NavigationEventTiming measures the events of a
// navigation that the user started, whose entries no page sees without a
// runtime feature that the stable set lacks.
//
// Upstream: third_party/blink/renderer/core/timing/event_timing.cc
// Upstream: third_party/blink/renderer/core/timing/event_timing.h

#ifndef MITTO_DOM_EVENT_TIMING_H_
#define MITTO_DOM_EVENT_TIMING_H_

#include "base/memory/stack_allocated.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

class Event;
class EventTimingQueue;
class Frame;
class PerformanceEventTiming;

class EventTiming final {
  STACK_ALLOCATED();

 public:
  // Measures `event` for the window of `frame`, if there is one, unless Event
  // Timing leaves out such an event, or it is measured already.
  EventTiming(Frame* frame, const Event& event);
  EventTiming(const EventTiming&) = delete;
  EventTiming& operator=(const EventTiming&) = delete;
  ~EventTiming();

 private:
  cppgc::Persistent<EventTimingQueue> queue_;
  cppgc::Persistent<const Event> event_;
  cppgc::Persistent<PerformanceEventTiming> entry_;
};

}  // namespace mitto

#endif  // MITTO_DOM_EVENT_TIMING_H_
