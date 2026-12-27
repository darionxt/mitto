// Copyright 2026 The mitto Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.
//
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2012 Intel Inc. All rights reserved.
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

// The part of Blink's WindowPerformance that measures the user's events: each
// that is dispatched gets a PerformanceEventTiming, which waits here until it
// is known when the display showed the frame after it, then goes to the
// window's Performance.
//
// The events before one frame are one group, whose entries go out together and
// in their order. A pointerdown holds its group, and those behind it, back
// until the pointer is up, as only that says whether it is an interaction.
//
// Two of Blink's fallbacks have no counterpart: a Page opens no modal dialog,
// and only Chrome on macOS ends a pointerup or a click of the pointerdown's own
// time where its listeners end.
//
// Upstream: third_party/blink/renderer/core/timing/window_performance.cc
// Upstream: third_party/blink/renderer/core/timing/window_performance.h

#ifndef MITTO_DOM_EVENT_TIMING_QUEUE_H_
#define MITTO_DOM_EVENT_TIMING_QUEUE_H_

#include <stdint.h>

#include "base/time/time.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/responsiveness_metrics.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Event;
class EventCounts;
class Performance;
class PerformanceEventTiming;
class Window;

class EventTimingQueue final
    : public cppgc::GarbageCollected<EventTimingQueue> {
 public:
  // The one of `performance`, which is `window`'s.
  EventTimingQueue(Window& window, Performance& performance);
  EventTimingQueue(const EventTimingQueue&) = delete;
  EventTimingQueue& operator=(const EventTimingQueue&) = delete;
  ~EventTimingQueue();

  void Trace(cppgc::Visitor* visitor) const;

  // What performance.eventCounts and performance.interactionCount give.
  mitto::EventCounts* EventCounts() const { return event_counts_.Get(); }
  uint64_t InteractionCount() const { return metrics_.GetInteractionCount(); }

  // EventTimingProcessingStart() and EventTimingProcessingEnd(): `event` is
  // about to be dispatched, and has been, with its default action.
  PerformanceEventTiming* ProcessingStart(const Event& event);
  void ProcessingEnd(PerformanceEventTiming& entry, const Event& event);
  // GetCurrentEventTimingEvent(): the event that is being measured, unless
  // another one was while it was.
  const Event* CurrentEvent() const { return current_event_.Get(); }

  // A frame has painted the window's document: the events from now on wait for
  // the next.
  void OnPaintFinished() { ++current_frame_index_; }

  // FlushEventTimingsOnPageHidden(): the page is hidden as of `time`, so no
  // frame ends what waits.
  void FlushOnPageHidden(base::TimeTicks time);

 private:
  // The display showed the first frame after the events of `frame_index`, or
  // that frame had nothing to show, at `presentation_time`.
  void OnPresentationPromiseResolved(uint64_t frame_index,
                                     base::TimeTicks presentation_time);
  // TryFlushEventTimingQueue(): each group that is complete goes out, up to the
  // first that is not.
  void TryFlush();
  void Flush(PerformanceEventTiming& entry);

  const cppgc::Member<Window> window_;
  const cppgc::Member<Performance> performance_;
  const cppgc::Member<mitto::EventCounts> event_counts_;
  ResponsivenessMetrics metrics_;
  // Those that have yet to go out, in the order their dispatch began, and those
  // whose event is being dispatched, the outermost first.
  HeapVector<PerformanceEventTiming> entries_;
  HeapVector<PerformanceEventTiming> active_entries_;
  cppgc::WeakMember<const Event> current_event_;
  // Counts the frames of the window's document, and the groups with them.
  uint64_t current_frame_index_ = 1;
  uint64_t last_presentation_requested_for_frame_index_ = 0;
  base::TimeTicks last_hidden_timestamp_;
};

}  // namespace mitto

#endif  // MITTO_DOM_EVENT_TIMING_QUEUE_H_
