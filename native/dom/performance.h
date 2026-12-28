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
// Copyright (C) 2012 Intel Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The High Resolution Time standard's Performance, a window's `performance`,
// with now() and timeOrigin, coarsened as Chrome coarsens them, Blink's
// memory, and the Performance Timeline as Blink keeps it for a window: the
// navigation's entry, an entry for each of the Page's requests, User Timing's
// marks and measures, Event Timing's entries of the user's input, those of
// paints, which PaintTiming adds, and the legacy timing and navigation. Entries
// of layout shifts and long tasks never come. Its PerformanceObservers get each
// new entry of the types they observe, from a task of the performance timeline
// task source, as Blink's do.
//
// Upstream: third_party/blink/renderer/core/timing/performance.h
// Upstream: third_party/blink/renderer/core/timing/performance.cc
// Upstream: third_party/blink/renderer/core/timing/window_performance.cc
// Upstream: third_party/blink/renderer/core/timing/performance_user_timing.cc
// Upstream: third_party/blink/renderer/core/timing/performance_timeline_entry_id_generator.cc

#ifndef MITTO_DOM_PERFORMANCE_H_
#define MITTO_DOM_PERFORMANCE_H_

#include <stdint.h>

#include <optional>
#include <string>
#include <vector>

#include "base/time/time.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/dom/document_load_timing.h"
#include "mitto/dom/event_target.h"
#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-persistent-handle.h"

namespace mitto {

class EventCounts;
class EventTimingQueue;
class LargestContentfulPaint;
class LayoutShift;
class MemoryInfo;
class Node;
class PerformanceElementTiming;
class PerformanceEntry;
class PerformanceEventTiming;
class PerformanceMark;
class PerformanceMeasure;
class PerformanceNavigation;
class PerformanceNavigationTiming;
class PerformanceObserver;
class PerformancePaintTiming;
class PerformanceTiming;
class Window;

class Performance final : public EventTarget {
 public:
  // `window`'s, which counts from `time_origin`: the start of the navigation
  // that loaded the window's document, or when the window was made. `timing` is
  // the window's, which its document's loading fills.
  // Its times are coarsened as those of a cross-origin isolated context are
  // if `cross_origin_isolated_capability`.
  static Performance* Create(Window& window,
                             base::TimeTicks time_origin,
                             DocumentLoadTiming* timing,
                             bool cross_origin_isolated_capability);
  // A worker's, as WorkerPerformance, which counts from when the worker
  // started: no navigation, no timing, and no entry of the page's visibility.
  static Performance* CreateForWorker(base::TimeTicks time_origin,
                                      bool cross_origin_isolated_capability);

  Performance(Window* window,
              base::TimeTicks time_origin,
              DocumentLoadTiming* timing,
              bool cross_origin_isolated_capability);
  ~Performance() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  double Now() const;
  double TimeOrigin() const;
  std::vector<PerformanceEntry*> GetEntries();
  std::vector<PerformanceEntry*> GetEntriesByType(
      const std::u16string& entry_type);
  std::vector<PerformanceEntry*> GetEntriesByName(
      const std::u16string& name,
      const std::optional<std::u16string>& entry_type);
  void ClearResourceTimings();
  void SetResourceTimingBufferSize(uint32_t max_size);
  PerformanceTiming* Timing();
  PerformanceNavigation* Navigation();
  PerformanceMark* Mark(const std::u16string& mark_name,
                        const bindings::PerformanceMarkOptions& mark_options,
                        bindings::ExceptionState& exception_state);
  void ClearMarks(const std::optional<std::u16string>& mark_name);
  PerformanceMeasure* Measure(
      const std::u16string& measure_name,
      const bindings::DOMStringOrPerformanceMeasureOptions&
          start_or_measure_options,
      const std::optional<std::u16string>& end_mark,
      bindings::ExceptionState& exception_state);
  void ClearMeasures(const std::optional<std::u16string>& measure_name);
  // WindowPerformance::memory(): a new MemoryInfo for each call, precise while
  // the process is locked to a site.
  MemoryInfo* Memory() const;
  // A window's alone, as the interface has them.
  mitto::EventCounts* EventCounts() const;
  uint64_t InteractionCount() const;
  v8::Local<v8::Object> ToJSONForBinding();

  // What the Page uses.
  //
  // The window's navigation ID, which Blink draws from 100 to 10000 for each
  // window and counts up by 7 for each soft navigation, of which a Page has
  // none.
  uint64_t NavigationId() const { return navigation_id_; }
  // Adds the entry of a request of the window's, as Blink's
  // AddResourceTiming() does once the request has ended.
  void AddResourceTiming(ResourceTimingInfo info,
                         const std::u16string& initiator_type);

  // Blink's Performance::ClampTimeResolution(): `time` in milliseconds,
  // coarsened as every time that a page reads is, with the process's one
  // secret, so that two readings of one moment agree: to 5 microseconds for
  // a context that is cross-origin isolated, and 100 for any other.
  static double ClampTimeResolution(base::TimeDelta time,
                                    bool cross_origin_isolated_capability);

  // WindowPerformance::PageVisibilityChanged(): the page went visible or hidden
  // now.
  void PageVisibilityChanged(bool visible);

  // What measures the events of the window, or null for a worker's.
  EventTimingQueue* EventTimings() const { return event_timings_.Get(); }
  // TryReportAsFirstInputTiming() and ReportEventTimingToPerformanceTimeline():
  // an event has its entry of the type `event`, and is the first input if it is
  // the first that is an interaction.
  void AddEventTiming(PerformanceEventTiming& entry);
  // The window's document has painted something for the first time, or its
  // first text or image.
  void AddPaintTiming(PerformancePaintTiming& entry);
  // It has painted a text or an image larger than any before.
  void AddLargestContentfulPaint(LargestContentfulPaint& entry);
  void AddLayoutShift(LayoutShift& entry);
  // It has painted a text or an image of an element with the attribute
  // `elementtiming`.
  void AddElementTiming(PerformanceElementTiming& entry);
  // Whether an entry may give `node` to a script now.
  static bool CanExposeNode(const Node& node);

  // Blink's MonotonicTimeToDOMHighResTimeStamp(): `time` in milliseconds since
  // `time_origin`, each coarsened before the difference, and 0 for a time
  // before it.
  static double MonotonicTimeToDOMHighResTimeStamp(
      base::TimeTicks time_origin,
      base::TimeTicks time,
      bool cross_origin_isolated_capability);
  // The same from its own time origin.
  double ToHighResTimeStamp(base::TimeTicks time) const;

  // What its PerformanceObservers call, as Blink's do.
  //
  // Each new entry of the types that `observer` observes goes to it, in the
  // order the observers registered.
  void RegisterPerformanceObserver(PerformanceObserver& observer);
  void UnregisterPerformanceObserver(PerformanceObserver& observer);
  // The types that the registered observers observe changed.
  void UpdatePerformanceObserverFilterOptions();
  // Whether one of the registered observers observes entries of `kind`.
  bool HasObserverFor(uint32_t kind) const;
  // `observer` has entries for its callback, which the next delivery hands
  // it; the first that waits posts that delivery.
  void ActivateObserver(PerformanceObserver& observer);
  // getBufferedEntriesByType(): the timeline's entries of `kind`, without
  // the warning of getEntriesByType().
  std::vector<PerformanceEntry*> GetBufferedEntriesByType(uint32_t kind);

  // What the window's document calls once its load event has been dispatched,
  // as Blink's LocalDOMWindow does: the navigation's entry goes to the
  // observers of its type.
  void NotifyNavigationTimingToObservers();

 private:
  using EntryList = std::vector<PerformanceEntry*>;
  // A time or the name of a mark, as User Timing takes the ends of a measure.
  struct MarkOrTime {
    std::optional<std::u16string> mark;
    double time = 0;
  };

  // GetEntriesForCurrentFrame() and GetEntriesByTypeForCurrentFrame(), of
  // the entries named `name` if it has a value.
  EntryList EntriesOfFrame(const std::optional<std::u16string>& name);
  EntryList EntriesOfType(const std::u16string& entry_type,
                          const std::optional<std::u16string>& name);
  // getEntriesByTypeInternal(): those of a kind, which warns of nothing.
  EntryList EntriesOfKind(uint32_t kind,
                          const std::optional<std::u16string>& name);
  PerformanceNavigationTiming* NavigationTiming();
  // UserTiming::Measure(), with the ends that MeasureInternal() worked out.
  PerformanceMeasure* MeasureWithDetail(
      const std::u16string& measure_name,
      const std::optional<MarkOrTime>& start,
      std::optional<double> duration,
      const std::optional<MarkOrTime>& end,
      std::optional<v8::Local<v8::Value>> detail,
      bindings::ExceptionState& exception_state);
  // UserTiming::GetTimeOrFindMarkTime().
  double GetTimeOrFindMarkTime(const std::u16string& measure_name,
                               const MarkOrTime& mark_or_time,
                               bindings::ExceptionState& exception_state);
  bool CanAddResourceTimingEntry() const;
  // The HTML Standard's steps that fire resourcetimingbufferfull, from a
  // task of their own, while entries wait in the secondary buffer.
  void FireResourceTimingBufferFull();
  // That task, which waits while the back/forward cache keeps the window.
  static void RunResourceTimingBufferFull(
      v8::Isolate* isolate,
      v8::Global<v8::Context> context_handle,
      cppgc::Persistent<Performance> performance);
  // The document may have to look at more frames for them.
  void DidChangeObservers();
  // Hands `entry` to each registered observer of its type.
  void NotifyObserversOfEntry(PerformanceEntry& entry);
  // DeliverObservationsTimerFired(): each observer that waits, in the order
  // they began to wait.
  void DeliverObservations();
  uint64_t GetDroppedEntriesForTypes(uint32_t types) const;

  const base::TimeTicks time_origin_;
  const bool cross_origin_isolated_capability_;
  // The Unix time at the zero of base::TimeTicks, from which timeOrigin is
  // given as a Unix time.
  const base::Time unix_at_zero_monotonic_;
  const cppgc::Member<DocumentLoadTiming> document_timing_;
  const uint64_t navigation_id_;
  cppgc::Member<PerformanceTiming> timing_;
  cppgc::Member<PerformanceNavigation> navigation_;
  cppgc::Member<PerformanceNavigationTiming> navigation_timing_;
  const cppgc::Member<EventTimingQueue> event_timings_;
  cppgc::Member<PerformanceEventTiming> first_input_timing_;
  // The events that took long enough for getBufferedEntriesByType().
  HeapVector<PerformanceEntry> event_timing_buffer_;
  HeapVector<PerformanceEntry> paint_timing_buffer_;
  HeapVector<PerformanceEntry> largest_contentful_paint_buffer_;
  HeapVector<PerformanceEntry> element_timing_buffer_;
  HeapVector<PerformanceEntry> layout_shift_buffer_;
  HeapVector<PerformanceEntry> resource_timing_buffer_;
  HeapVector<PerformanceEntry> resource_timing_secondary_buffer_;
  uint32_t resource_timing_buffer_size_limit_;
  bool resource_timing_buffer_full_event_pending_ = false;
  // UserTiming's buffers, each in the timeline's order.
  HeapVector<PerformanceEntry> marks_;
  HeapVector<PerformanceEntry> measures_;
  // The page's visibility, which only the first entry gives a Page.
  HeapVector<PerformanceEntry> visibility_state_buffer_;
  // The registered observers, in the order they registered, and the types
  // that they observe.
  HeapVector<PerformanceObserver> observers_;
  uint32_t observer_filter_options_ = 0;
  // Those that wait for the next delivery, in the order they began to wait.
  HeapVector<PerformanceObserver> active_observers_;
  // The resource entries that went to the secondary buffer, and the others that
  // found their buffer full: of Blink's droppable types, those that a Page
  // makes.
  uint64_t dropped_resource_entries_ = 0;
  uint64_t dropped_event_entries_ = 0;
  uint64_t dropped_largest_contentful_paint_entries_ = 0;
  uint64_t dropped_layout_shift_entries_ = 0;
};

}  // namespace mitto

#endif  // MITTO_DOM_PERFORMANCE_H_
