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
//
// Upstream: third_party/blink/renderer/core/timing/window_performance.cc

#include "mitto/dom/event_timing_queue.h"

#include <stddef.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include "base/check.h"
#include "base/functional/bind.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/event.h"
#include "mitto/dom/event_counts.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_widget.h"
#include "mitto/dom/keyboard_event.h"
#include "mitto/dom/performance.h"
#include "mitto/dom/performance_event_timing.h"
#include "mitto/dom/pointer_event.h"
#include "mitto/dom/window.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {
namespace {

// To which a duration is rounded, in milliseconds.
constexpr int kDurationGranularity = 8;

}  // namespace

EventTimingQueue::EventTimingQueue(Window& window, Performance& performance)
    : window_(&window),
      performance_(&performance),
      event_counts_(mitto::EventCounts::Create()) {}

EventTimingQueue::~EventTimingQueue() = default;

void EventTimingQueue::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(window_);
  visitor->Trace(performance_);
  visitor->Trace(event_counts_);
  visitor->Trace(metrics_);
  visitor->Trace(entries_);
  visitor->Trace(active_entries_);
  visitor->Trace(current_event_);
}

PerformanceEventTiming* EventTimingQueue::ProcessingStart(const Event& event) {
  event_counts_->Add(event.Type());

  PerformanceEventTiming::ReportingInfo reporting_info;
  reporting_info.frame_index = current_frame_index_;
  reporting_info.processing_start_time = base::TimeTicks::Now();
  reporting_info.creation_time = event.PlatformTimeStamp();
  if (event.IsPointerEvent()) {
    const PointerEvent& pointer_event = static_cast<const PointerEvent&>(event);
    reporting_info.creation_time = pointer_event.OldestPlatformTimeStamp();
    reporting_info.pointer_id = pointer_event.PointerId();
  } else if (event.IsKeyboardEvent()) {
    reporting_info.key_code =
        static_cast<const KeyboardEvent&>(event).KeyCode();
  }

  PerformanceEventTiming* const entry = PerformanceEventTiming::Create(
      event.Type(), reporting_info, event.Cancelable(), *performance_);
  active_entries_.push_back(entry);
  entries_.push_back(entry);
  current_event_ = &event;
  metrics_.TryAssignInteractionId(*entry, *active_entries_[0]);
  return entry;
}

void EventTimingQueue::ProcessingEnd(PerformanceEventTiming& entry,
                                     const Event& event) {
  current_event_ = nullptr;
  const base::TimeTicks processing_end = base::TimeTicks::Now();
  CHECK(!active_entries_.empty());
  active_entries_.pop_back();
  entry.Info().processing_end_time = processing_end;

  // If the window or its frame went as the event was dispatched, no frame will
  // show what it did.
  Frame* const frame = window_->GetFrame();
  if (!frame) {
    entry.UpdateFallbackTime(processing_end);
    return;
  }
  // Null for one that nothing listened to, which then was not dispatched.
  if (EventTarget* const target = event.Target()) {
    entry.SetTarget(target);
  }
  // A context menu could be opened now, which would hold back the frame.
  if (event.Type() == u"contextmenu") {
    for (PerformanceEventTiming* const pending : entries_.ToVector()) {
      if (pending->Info().frame_index == current_frame_index_ &&
          !pending->HasKnownEndTime()) {
        pending->UpdateFallbackTime(processing_end);
      }
    }
  }
  // One promise for each group.
  if (last_presentation_requested_for_frame_index_ < current_frame_index_) {
    frame->GetFrameWidget().NotifyPresentationTime(base::BindOnce(
        [](const cppgc::WeakPersistent<EventTimingQueue>& queue,
           uint64_t frame_index, base::TimeTicks presentation_time) {
          if (queue) {
            queue->OnPresentationPromiseResolved(frame_index,
                                                 presentation_time);
          }
        },
        cppgc::WeakPersistent<EventTimingQueue>(this), current_frame_index_));
    last_presentation_requested_for_frame_index_ = current_frame_index_;
  }
}

void EventTimingQueue::OnPresentationPromiseResolved(
    uint64_t frame_index,
    base::TimeTicks presentation_time) {
  // If the resolved frame index is the current frame index, then the document
  // has not painted since, and the events needed no next paint.
  if (frame_index == current_frame_index_) {
    for (PerformanceEventTiming* const entry : entries_.ToVector()) {
      if (entry->Info().frame_index == frame_index) {
        entry->UpdateFallbackTime(presentation_time);
      }
    }
    ++current_frame_index_;
    TryFlush();
    return;
  }
  for (PerformanceEventTiming* const entry : entries_.ToVector()) {
    PerformanceEventTiming::ReportingInfo& info = entry->Info();
    if (info.frame_index != frame_index ||
        !entry->NeedsNextPaintMeasurement()) {
      continue;
    }
    info.presentation_time = presentation_time;
    // The page was hidden meanwhile, though it may be visible again.
    if (last_hidden_timestamp_ > info.creation_time &&
        last_hidden_timestamp_ < presentation_time) {
      entry->UpdateFallbackTime(info.processing_end_time);
    }
  }
  TryFlush();
}

void EventTimingQueue::FlushOnPageHidden(base::TimeTicks time) {
  last_hidden_timestamp_ = time;
  metrics_.FlushAllEvents();
  for (PerformanceEventTiming* const entry : entries_.ToVector()) {
    const base::TimeTicks processing_end = entry->Info().processing_end_time;
    if (!entry->HasKnownEndTime() && !processing_end.is_null()) {
      entry->UpdateFallbackTime(processing_end);
    }
  }
  TryFlush();
}

void EventTimingQueue::TryFlush() {
  if (!window_->GetFrame()) {
    entries_.clear();
    return;
  }
  while (!entries_.empty()) {
    const uint64_t frame_index = entries_[0]->Info().frame_index;
    CPPGC_PLUGIN_IGNORE("|entries_| holds them.")
    std::vector<PerformanceEventTiming*> group;
    for (size_t i = 0;
         i < entries_.size() && entries_[i]->Info().frame_index == frame_index;
         ++i) {
      group.push_back(entries_[i]);
    }
    if (!std::ranges::all_of(group, [](const PerformanceEventTiming* entry) {
          return entry->IsReadyForReporting();
        })) {
      return;
    }
    for (PerformanceEventTiming* const entry : group) {
      Flush(*entry);
    }
    entries_.EraseIf([frame_index](const PerformanceEventTiming* entry) {
      return entry->Info().frame_index == frame_index;
    });
  }
}

void EventTimingQueue::Flush(PerformanceEventTiming& entry) {
  if (!event_counts_->IsSupportedEventType(entry.Name())) {
    return;
  }
  const base::TimeDelta duration =
      entry.GetEndTime() - entry.Info().creation_time;
  entry.SetDuration(
      std::round(duration.InMillisecondsF() / kDurationGranularity) *
      kDurationGranularity);
  performance_->AddEventTiming(entry);
}

}  // namespace mitto
