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

#include "mitto/dom/performance.h"

#include <utility>
#include <variant>

#include "base/check.h"
#include "base/functional/bind.h"
#include "base/location.h"
#include "base/no_destructor.h"
#include "base/rand_util.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/single_thread_task_runner.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_performance.h"
#include "mitto/bindings/v8_window.h"
#include "mitto/dom/document.h"
#include "mitto/dom/event.h"
#include "mitto/dom/event_counts.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/event_timing_queue.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/largest_contentful_paint.h"
#include "mitto/dom/layout_shift.h"
#include "mitto/dom/layout_shift_tracker.h"
#include "mitto/dom/memory_info.h"
#include "mitto/dom/node.h"
#include "mitto/dom/paint_timing.h"
#include "mitto/dom/performance_element_timing.h"
#include "mitto/dom/performance_entry.h"
#include "mitto/dom/performance_event_timing.h"
#include "mitto/dom/performance_mark.h"
#include "mitto/dom/performance_measure.h"
#include "mitto/dom/performance_navigation.h"
#include "mitto/dom/performance_navigation_timing.h"
#include "mitto/dom/performance_observer.h"
#include "mitto/dom/performance_paint_timing.h"
#include "mitto/dom/performance_resource_timing.h"
#include "mitto/dom/performance_timing.h"
#include "mitto/dom/serialized_script_value.h"
#include "mitto/dom/time_clamper.h"
#include "mitto/dom/visibility_state_entry.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_task.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-persistent-handle.h"

namespace mitto {
namespace {

// Blink's kDefaultResourceTimingBufferSize.
constexpr uint32_t kDefaultResourceTimingBufferSize = 250;
// Its kDefaultVisibilityStateEntrySize and kDefaultEventTimingBufferSize.
constexpr size_t kMaxVisibilityStateEntries = 50;
constexpr size_t kMaxEventTimingEntries = 150;
// Its kDefaultPaintEntriesBufferSize, kDefaultLargestContenfulPaintSize and
// kDefaultElementTimingBufferSize.
constexpr size_t kMaxPaintEntries = 102;
constexpr size_t kMaxLargestContentfulPaintEntries = 150;
constexpr size_t kMaxLayoutShiftEntries = 150;
constexpr size_t kMaxElementTimingEntries = 150;

// PerformanceTimelineEntryIdInfo's kMinId and kMaxIdForReset.
constexpr int kMinNavigationId = 100;
constexpr int kMaxNavigationIdForReset = 10000;

// Blink's GetUnixAtZeroMonotonic().
base::Time UnixAtZeroMonotonic() {
  return base::Time::Now() - (base::TimeTicks::Now() - base::TimeTicks());
}

bool HasName(const PerformanceEntry* entry,
             const std::optional<std::u16string>& name) {
  return !name || entry->Name() == *name;
}

// MergePerformanceEntryVectors(): the two in the timeline's order, the first
// winning ties, of the second only those named `name` if it has a value.
std::vector<PerformanceEntry*> Merge(
    const std::vector<PerformanceEntry*>& first,
    const std::vector<PerformanceEntry*>& second,
    const std::optional<std::u16string>& name) {
  std::vector<PerformanceEntry*> merged;
  merged.reserve(first.size() + second.size());
  auto first_it = first.begin();
  auto second_it = second.begin();
  const auto skip = [&] {
    while (second_it != second.end() && !HasName(*second_it, name)) {
      ++second_it;
    }
  };
  skip();
  while (first_it != first.end()) {
    if (second_it == second.end()) {
      merged.insert(merged.end(), first_it, first.end());
      break;
    }
    if (PerformanceEntry::StartTimeCompareLessThan(*second_it, *first_it)) {
      merged.push_back(*second_it++);
      skip();
    } else {
      merged.push_back(*first_it++);
    }
  }
  while (second_it != second.end()) {
    merged.push_back(*second_it++);
    skip();
  }
  return merged;
}

// Performance::InsertEntryIntoSortedBuffer(): at the end, then moved back
// past those that start later.
void InsertEntryIntoSortedBuffer(HeapVector<PerformanceEntry>& entries,
                                 PerformanceEntry& entry) {
  size_t index = entries.size();
  while (index > 0 && entries[index - 1]->StartTime() > entry.StartTime()) {
    --index;
  }
  entries.insert(index, &entry);
}

// The same for a list that the caller makes.
void InsertEntryIntoSortedList(std::vector<PerformanceEntry*>& entries,
                               PerformanceEntry& entry) {
  auto at = entries.end();
  while (at != entries.begin() &&
         (*(at - 1))->StartTime() > entry.StartTime()) {
    --at;
  }
  entries.insert(at, &entry);
}

std::vector<PerformanceEntry*> Named(
    const HeapVector<PerformanceEntry>& list,
    const std::optional<std::u16string>& name) {
  std::vector<PerformanceEntry*> entries;
  for (PerformanceEntry* const entry : list.ToVector()) {
    if (HasName(entry, name)) {
      entries.push_back(entry);
    }
  }
  return entries;
}

// UserTiming::ClearPerformanceEntries().
void ClearEntries(HeapVector<PerformanceEntry>& list,
                  const std::optional<std::u16string>& name) {
  if (!name) {
    list.clear();
    return;
  }
  list.EraseIf([&](PerformanceEntry* entry) { return entry->Name() == *name; });
}

std::string Utf8(const std::u16string& text) {
  return base::UTF16ToUTF8(text);
}

}  // namespace

// static
Performance* Performance::Create(Window& window,
                                 base::TimeTicks time_origin,
                                 DocumentLoadTiming* timing,
                                 bool cross_origin_isolated_capability) {
  return bindings::MakeGarbageCollected<Performance>(
      &window, time_origin, timing, cross_origin_isolated_capability);
}

// static
Performance* Performance::CreateForWorker(
    base::TimeTicks time_origin,
    bool cross_origin_isolated_capability) {
  return bindings::MakeGarbageCollected<Performance>(
      nullptr, time_origin, nullptr, cross_origin_isolated_capability);
}

Performance::Performance(Window* window,
                         base::TimeTicks time_origin,
                         DocumentLoadTiming* timing,
                         bool cross_origin_isolated_capability)
    : time_origin_(time_origin),
      cross_origin_isolated_capability_(cross_origin_isolated_capability),
      unix_at_zero_monotonic_(UnixAtZeroMonotonic()),
      document_timing_(timing),
      navigation_id_(static_cast<uint64_t>(
          base::RandIntInclusive(kMinNavigationId, kMaxNavigationIdForReset))),
      event_timings_(
          window
              ? bindings::MakeGarbageCollected<EventTimingQueue>(*window, *this)
              : nullptr),
      resource_timing_buffer_size_limit_(kDefaultResourceTimingBufferSize) {
  // WindowPerformance's AddVisibilityStateEntry() for the page's visibility
  // when it is made, at no time, which reads as 0. A worker has none.
  if (timing) {
    visibility_state_buffer_.push_back(
        bindings::MakeGarbageCollected<VisibilityStateEntry>(u"visible", 0.0,
                                                             navigation_id_));
  }
}

Performance::~Performance() = default;

const bindings::WrapperTypeInfo* Performance::GetWrapperTypeInfo() const {
  return &bindings::V8Performance::kWrapperTypeInfo;
}

void Performance::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(document_timing_);
  visitor->Trace(timing_);
  visitor->Trace(navigation_);
  visitor->Trace(navigation_timing_);
  visitor->Trace(event_timings_);
  visitor->Trace(first_input_timing_);
  event_timing_buffer_.Trace(visitor);
  paint_timing_buffer_.Trace(visitor);
  largest_contentful_paint_buffer_.Trace(visitor);
  layout_shift_buffer_.Trace(visitor);
  element_timing_buffer_.Trace(visitor);
  resource_timing_buffer_.Trace(visitor);
  resource_timing_secondary_buffer_.Trace(visitor);
  marks_.Trace(visitor);
  measures_.Trace(visitor);
  visibility_state_buffer_.Trace(visitor);
  observers_.Trace(visitor);
  active_observers_.Trace(visitor);
  EventTarget::Trace(visitor);
}

double Performance::Now() const {
  return ToHighResTimeStamp(base::TimeTicks::Now());
}

double Performance::TimeOrigin() const {
  return ClampTimeResolution(
      (unix_at_zero_monotonic_ - base::Time::UnixEpoch()) +
          (time_origin_ - base::TimeTicks()),
      cross_origin_isolated_capability_);
}

PerformanceNavigationTiming* Performance::NavigationTiming() {
  // Blink makes it when the document commits, which a document of a response
  // does before any of its scripts runs. A worker has none.
  if (!navigation_timing_ && document_timing_ &&
      document_timing_->has_response) {
    navigation_timing_ =
        bindings::MakeGarbageCollected<PerformanceNavigationTiming>(
            document_timing_.Get(), time_origin_, navigation_id_,
            cross_origin_isolated_capability_);
  }
  return navigation_timing_.Get();
}

Performance::EntryList Performance::EntriesOfFrame(
    const std::optional<std::u16string>& name) {
  EntryList entries =
      Merge(EntryList(), resource_timing_buffer_.ToStdVector(), name);
  if (first_input_timing_ && HasName(first_input_timing_.Get(), name)) {
    InsertEntryIntoSortedList(entries, *first_input_timing_);
  }
  if (PerformanceNavigationTiming* const navigation = NavigationTiming();
      navigation && HasName(navigation, name)) {
    InsertEntryIntoSortedList(entries, *navigation);
  }
  entries = Merge(entries, paint_timing_buffer_.ToStdVector(), name);
  entries = Merge(entries, visibility_state_buffer_.ToStdVector(), name);
  entries = Merge(entries, Named(marks_, name), std::nullopt);
  entries = Merge(entries, Named(measures_, name), std::nullopt);
  return entries;
}

Performance::EntryList Performance::EntriesOfType(
    const std::u16string& entry_type,
    const std::optional<std::u16string>& name) {
  const PerformanceEntry::Kind kind = PerformanceEntry::ToKind(entry_type);
  if (!PerformanceEntry::IsValidTimelineEntryKind(kind)) {
    ExecutionContext::Current().AddConsoleMessage(
        ConsoleLevel::kWarning, "Deprecated API for given entry type.");
    return EntryList();
  }
  return EntriesOfKind(kind, name);
}

Performance::EntryList Performance::EntriesOfKind(
    uint32_t kind,
    const std::optional<std::u16string>& name) {
  EntryList entries;
  switch (kind) {
    case PerformanceEntry::kResource:
      entries = resource_timing_buffer_.ToStdVector();
      break;
    case PerformanceEntry::kNavigation:
      if (PerformanceNavigationTiming* const navigation = NavigationTiming()) {
        entries.push_back(navigation);
      }
      break;
    case PerformanceEntry::kMark:
      return Named(marks_, name);
    case PerformanceEntry::kMeasure:
      return Named(measures_, name);
    case PerformanceEntry::kVisibilityState:
      entries = visibility_state_buffer_.ToStdVector();
      break;
    case PerformanceEntry::kEvent:
      entries = event_timing_buffer_.ToStdVector();
      break;
    case PerformanceEntry::kFirstInput:
      if (first_input_timing_) {
        entries.push_back(first_input_timing_.Get());
      }
      break;
    case PerformanceEntry::kPaint:
      entries = paint_timing_buffer_.ToStdVector();
      break;
    case PerformanceEntry::kLargestContentfulPaint:
      entries = largest_contentful_paint_buffer_.ToStdVector();
      break;
    case PerformanceEntry::kElement:
      entries = element_timing_buffer_.ToStdVector();
      break;
    case PerformanceEntry::kLayoutShift:
      entries = layout_shift_buffer_.ToStdVector();
      break;
    default:
      // The back/forward cache, soft navigations and long animation frames
      // never come to a Page.
      break;
  }
  if (!name) {
    return entries;
  }
  EntryList named;
  for (PerformanceEntry* const entry : entries) {
    if (entry->Name() == *name) {
      named.push_back(entry);
    }
  }
  return named;
}

std::vector<PerformanceEntry*> Performance::GetEntries() {
  return EntriesOfFrame(std::nullopt);
}

std::vector<PerformanceEntry*> Performance::GetEntriesByType(
    const std::u16string& entry_type) {
  return EntriesOfType(entry_type, std::nullopt);
}

std::vector<PerformanceEntry*> Performance::GetEntriesByName(
    const std::u16string& name,
    const std::optional<std::u16string>& entry_type) {
  if (!entry_type) {
    return EntriesOfFrame(name);
  }
  return EntriesOfType(*entry_type, name);
}

void Performance::ClearResourceTimings() {
  resource_timing_buffer_.clear();
}

void Performance::SetResourceTimingBufferSize(uint32_t max_size) {
  resource_timing_buffer_size_limit_ = max_size;
}

PerformanceTiming* Performance::Timing() {
  if (!timing_) {
    timing_ = bindings::MakeGarbageCollected<PerformanceTiming>(
        document_timing_.Get());
  }
  return timing_.Get();
}

PerformanceNavigation* Performance::Navigation() {
  if (!navigation_) {
    navigation_ = bindings::MakeGarbageCollected<PerformanceNavigation>(
        document_timing_.Get());
  }
  return navigation_.Get();
}

PerformanceMark* Performance::Mark(
    const std::u16string& mark_name,
    const bindings::PerformanceMarkOptions& mark_options,
    bindings::ExceptionState& exception_state) {
  PerformanceMark* const mark =
      PerformanceMark::Create(mark_name, mark_options, exception_state);
  if (mark) {
    InsertEntryIntoSortedBuffer(marks_, *mark);
    NotifyObserversOfEntry(*mark);
  }
  return mark;
}

void Performance::ClearMarks(const std::optional<std::u16string>& mark_name) {
  ClearEntries(marks_, mark_name);
}

PerformanceMeasure* Performance::Measure(
    const std::u16string& measure_name,
    const bindings::DOMStringOrPerformanceMeasureOptions&
        start_or_measure_options,
    const std::optional<std::u16string>& end_mark,
    bindings::ExceptionState& exception_state) {
  // Performance::MeasureInternal().
  if (const auto* const options =
          std::get_if<bindings::PerformanceMeasureOptions>(
              &start_or_measure_options)) {
    const bool empty = !options->detail && !options->end && !options->start &&
                       !options->duration;
    if (!empty) {
      if (end_mark) {
        exception_state.ThrowTypeError(
            "If a non-empty PerformanceMeasureOptions object was passed, "
            "|end_mark| must not be passed.");
        return nullptr;
      }
      if (!options->start && !options->end) {
        exception_state.ThrowTypeError(
            "If a non-empty PerformanceMeasureOptions object was passed, at "
            "least one of its 'start' or 'end' properties must be present.");
        return nullptr;
      }
      if (options->start && options->duration && options->end) {
        exception_state.ThrowTypeError(
            "If a non-empty PerformanceMeasureOptions object was passed, it "
            "must not have all of its 'start', 'duration', and 'end' "
            "properties defined");
        return nullptr;
      }
      const auto to_mark_or_time =
          [](const std::optional<bindings::DOMStringOrDouble>& value)
          -> std::optional<MarkOrTime> {
        if (!value) {
          return std::nullopt;
        }
        if (const double* const time = std::get_if<double>(&*value)) {
          return MarkOrTime{.time = *time};
        }
        return MarkOrTime{.mark = std::get<std::u16string>(*value)};
      };
      return MeasureWithDetail(measure_name, to_mark_or_time(options->start),
                               options->duration, to_mark_or_time(options->end),
                               options->detail, exception_state);
    }
  }
  std::optional<MarkOrTime> start;
  if (const auto* const mark =
          std::get_if<std::u16string>(&start_or_measure_options)) {
    start = MarkOrTime{.mark = *mark};
  }
  std::optional<MarkOrTime> end;
  if (end_mark) {
    end = MarkOrTime{.mark = *end_mark};
  }
  return MeasureWithDetail(measure_name, start, std::nullopt, end, std::nullopt,
                           exception_state);
}

double Performance::GetTimeOrFindMarkTime(
    const std::u16string& measure_name,
    const MarkOrTime& mark_or_time,
    bindings::ExceptionState& exception_state) {
  if (!mark_or_time.mark) {
    if (mark_or_time.time < 0) {
      exception_state.ThrowTypeError(base::StrCat(
          {"'", Utf8(measure_name), "' cannot have a negative time stamp."}));
    }
    return mark_or_time.time;
  }
  // UserTiming::FindExistingMarkStartTime(): the latest mark of the name.
  const std::u16string& mark_name = *mark_or_time.mark;
  const std::vector<PerformanceEntry*> marks = Named(marks_, mark_name);
  if (!marks.empty()) {
    return marks.back()->StartTime();
  }
  // Or an attribute of performance.timing, relative to the navigation's
  // start.
  if (!PerformanceTiming::IsAttributeName(mark_name)) {
    exception_state.ThrowDOMException(
        "SyntaxError",
        base::StrCat({"The mark '", Utf8(mark_name), "' does not exist."}));
    return 0;
  }
  // A worker has no performance.timing.
  if (!document_timing_) {
    exception_state.ThrowTypeError(base::StrCat(
        {"When converting a mark name ('", Utf8(mark_name),
         "') to a timestamp given a name that is a read only attribute in the "
         "PerformanceTiming interface, the global object has to be a Window "
         "object."}));
    return 0;
  }
  const std::optional<uint64_t> value = Timing()->GetNamedAttribute(mark_name);
  CHECK(value);
  if (*value == 0) {
    exception_state.ThrowDOMException(
        "InvalidAccessError",
        base::StrCat({"'", Utf8(mark_name),
                      "' is empty: either the event hasn't happened yet, or "
                      "it would provide cross-origin timing information."}));
    return 0;
  }
  return static_cast<double>(*value) -
         static_cast<double>(Timing()->NavigationStart());
}

PerformanceMeasure* Performance::MeasureWithDetail(
    const std::u16string& measure_name,
    const std::optional<MarkOrTime>& start,
    std::optional<double> duration,
    const std::optional<MarkOrTime>& end,
    std::optional<v8::Local<v8::Value>> detail,
    bindings::ExceptionState& exception_state) {
  double start_time =
      start ? GetTimeOrFindMarkTime(measure_name, *start, exception_state) : 0;
  if (exception_state.HadException()) {
    return nullptr;
  }
  double end_time =
      end ? GetTimeOrFindMarkTime(measure_name, *end, exception_state) : Now();
  if (exception_state.HadException()) {
    return nullptr;
  }
  if (duration) {
    // With a duration, exactly one of start and end was given.
    if (!start) {
      start_time = end_time - *duration;
    } else {
      end_time = start_time + *duration;
    }
  }
  // PerformanceMeasure::Create().
  std::optional<SerializedScriptValue> serialized;
  if (detail) {
    serialized =
        SerializedScriptValue::Serialize(v8::Isolate::GetCurrent(), *detail);
    if (!serialized) {
      return nullptr;
    }
  }
  PerformanceMeasure* const measure =
      bindings::MakeGarbageCollected<PerformanceMeasure>(
          measure_name, start_time, end_time, std::move(serialized),
          navigation_id_);
  InsertEntryIntoSortedBuffer(measures_, *measure);
  NotifyObserversOfEntry(*measure);
  return measure;
}

void Performance::ClearMeasures(
    const std::optional<std::u16string>& measure_name) {
  ClearEntries(measures_, measure_name);
}

MemoryInfo* Performance::Memory() const {
  return MemoryInfo::Create(MemoryInfo::IsProcessLockedToSite()
                                ? MemoryInfo::Precision::kPrecise
                                : MemoryInfo::Precision::kBucketized);
}

mitto::EventCounts* Performance::EventCounts() const {
  return event_timings_->EventCounts();
}

uint64_t Performance::InteractionCount() const {
  return event_timings_->InteractionCount();
}

v8::Local<v8::Object> Performance::ToJSONForBinding() {
  // WindowPerformance::BuildJSONValue(): the timing and the navigation as
  // their objects, which JSON.stringify() turns into JSON in turn.
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  V8ObjectBuilder builder(isolate);
  builder.AddNumber("timeOrigin", TimeOrigin());
  // Performance::BuildJSONValue() alone, for a worker.
  if (document_timing_) {
    builder.Add("timing", bindings::ToV8(isolate, Timing()));
    builder.Add("navigation", bindings::ToV8(isolate, Navigation()));
  }
  return builder.Result();
}

bool Performance::CanAddResourceTimingEntry() const {
  return resource_timing_buffer_.size() < resource_timing_buffer_size_limit_;
}

void Performance::AddResourceTiming(ResourceTimingInfo info,
                                    const std::u16string& initiator_type) {
  PerformanceResourceTiming* const entry =
      bindings::MakeGarbageCollected<PerformanceResourceTiming>(
          std::move(info), initiator_type, time_origin_, navigation_id_,
          cross_origin_isolated_capability_);
  // The observers get it before the buffers, as in Blink.
  NotifyObserversOfEntry(*entry);
  // https://w3c.github.io/resource-timing/#dfn-add-a-performanceresourcetiming-entry
  if (CanAddResourceTimingEntry() &&
      !resource_timing_buffer_full_event_pending_) {
    InsertEntryIntoSortedBuffer(resource_timing_buffer_, *entry);
    return;
  }
  // A buffered observer gets only the primary buffer's, so one that goes to
  // the secondary buffer counts as dropped.
  ++dropped_resource_entries_;
  if (!resource_timing_buffer_full_event_pending_) {
    resource_timing_buffer_full_event_pending_ = true;
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    // WindowPerformance's timers run on the performance timeline task source.
    const scoped_refptr<base::SingleThreadTaskRunner> task_runner =
        EventLoop::Get()->TaskRunner(TaskType::kPerformanceTimeline);
    task_runner->PostTask(
        FROM_HERE,
        base::BindOnce(
            &RunResourceTimingBufferFull, base::Unretained(isolate),
            v8::Global<v8::Context>(isolate, isolate->GetCurrentContext()),
            cppgc::Persistent<Performance>(this)));
  }
  resource_timing_secondary_buffer_.push_back(entry);
}

// static
void Performance::RunResourceTimingBufferFull(
    v8::Isolate* isolate,
    v8::Global<v8::Context> context_handle,
    cppgc::Persistent<Performance> performance) {
  const v8::HandleScope handle_scope(isolate);
  const v8::Local<v8::Context> context = context_handle.Get(isolate);
  if (ExecutionContext* const frozen = FrozenContext(isolate, context)) {
    frozen->HoldTask(
        TaskType::kPerformanceTimeline,
        base::BindOnce(&RunResourceTimingBufferFull, base::Unretained(isolate),
                       std::move(context_handle), std::move(performance)));
    return;
  }
  const v8::Context::Scope context_scope(context);
  // A context that has gone fires nothing.
  const ExecutionContext* const execution_context =
      ExecutionContext::From(isolate, context);
  if (!execution_context || !execution_context->HasContext()) {
    return;
  }
  performance->FireResourceTimingBufferFull();
}

void Performance::FireResourceTimingBufferFull() {
  // https://w3c.github.io/resource-timing/#dfn-fire-a-buffer-full-event
  while (!resource_timing_secondary_buffer_.empty()) {
    const size_t excess_before = resource_timing_secondary_buffer_.size();
    if (!CanAddResourceTimingEntry()) {
      // Blink's EventTarget::DispatchEvent() makes the event trusted.
      bindings::EventInit init;
      Event* const event = Event::Create(u"resourcetimingbufferfull", init);
      event->SetTrusted(true);
      DispatchEvent(event);
    }
    // Copies the secondary buffer while there is room.
    while (!resource_timing_secondary_buffer_.empty() &&
           CanAddResourceTimingEntry()) {
      PerformanceEntry* const entry = resource_timing_secondary_buffer_[0];
      resource_timing_secondary_buffer_.EraseIf(
          [entry](PerformanceEntry* item) { return item == entry; });
      resource_timing_buffer_.push_back(entry);
    }
    if (resource_timing_secondary_buffer_.size() >= excess_before) {
      resource_timing_secondary_buffer_.clear();
      break;
    }
  }
  resource_timing_buffer_full_event_pending_ = false;
}

// static
double Performance::ClampTimeResolution(base::TimeDelta time,
                                        bool cross_origin_isolated_capability) {
  // One secret for the process, as Blink keeps one static clamper.
  static const base::NoDestructor<TimeClamper> clamper;
  return clamper->ClampTimeResolution(time, cross_origin_isolated_capability)
      .InMillisecondsF();
}

void Performance::PageVisibilityChanged(bool visible) {
  const base::TimeTicks now = base::TimeTicks::Now();
  if (!visible) {
    event_timings_->FlushOnPageHidden(now);
  }
  // AddVisibilityStateEntry().
  VisibilityStateEntry* const entry =
      bindings::MakeGarbageCollected<VisibilityStateEntry>(
          visible ? u"visible" : u"hidden", ToHighResTimeStamp(now),
          navigation_id_);
  // Its observers get it even once the buffer is full.
  if (HasObserverFor(PerformanceEntry::kVisibilityState)) {
    NotifyObserversOfEntry(*entry);
  }
  if (visibility_state_buffer_.size() < kMaxVisibilityStateEntries) {
    visibility_state_buffer_.push_back(entry);
  }
}

void Performance::AddEventTiming(PerformanceEventTiming& entry) {
  if (!first_input_timing_ && entry.IsInteraction()) {
    PerformanceEventTiming* const first_input =
        PerformanceEventTiming::CreateFirstInputTiming(entry);
    NotifyObserversOfEntry(*first_input);
    first_input_timing_ = first_input;
  }
  NotifyObserversOfEntry(entry);
  if (entry.Duration() < PerformanceObserver::kDefaultDurationThreshold) {
    return;
  }
  if (event_timing_buffer_.size() < kMaxEventTimingEntries) {
    InsertEntryIntoSortedBuffer(event_timing_buffer_, entry);
  } else {
    ++dropped_event_entries_;
  }
}

void Performance::AddPaintTiming(PerformancePaintTiming& entry) {
  if (paint_timing_buffer_.size() < kMaxPaintEntries) {
    InsertEntryIntoSortedBuffer(paint_timing_buffer_, entry);
  }
  NotifyObserversOfEntry(entry);
}

void Performance::AddLargestContentfulPaint(LargestContentfulPaint& entry) {
  NotifyObserversOfEntry(entry);
  if (largest_contentful_paint_buffer_.size() <
      kMaxLargestContentfulPaintEntries) {
    InsertEntryIntoSortedBuffer(largest_contentful_paint_buffer_, entry);
  } else {
    ++dropped_largest_contentful_paint_entries_;
  }
}

void Performance::AddLayoutShift(LayoutShift& entry) {
  NotifyObserversOfEntry(entry);
  if (layout_shift_buffer_.size() < kMaxLayoutShiftEntries) {
    InsertEntryIntoSortedBuffer(layout_shift_buffer_, entry);
  } else {
    ++dropped_layout_shift_entries_;
  }
}

// WindowPerformance::AddElementTiming(), which asks whether the buffer is full
// before AddToElementTimingBuffer() would count what it drops, so that no
// element is ever counted.
void Performance::AddElementTiming(PerformanceElementTiming& entry) {
  NotifyObserversOfEntry(entry);
  if (element_timing_buffer_.size() < kMaxElementTimingEntries) {
    InsertEntryIntoSortedBuffer(element_timing_buffer_, entry);
  }
}

// static
bool Performance::CanExposeNode(const Node& node) {
  return node.IsConnected() && !node.IsInShadowTree() &&
         node.GetDocument().GetFrame();
}

void Performance::RegisterPerformanceObserver(PerformanceObserver& observer) {
  // An observer registers once, until it disconnects.
  observer_filter_options_ |= observer.FilterOptions();
  observers_.push_back(&observer);
  DidChangeObservers();
}

void Performance::UnregisterPerformanceObserver(PerformanceObserver& observer) {
  observers_.EraseIf(
      [&observer](PerformanceObserver* item) { return item == &observer; });
  UpdatePerformanceObserverFilterOptions();
}

void Performance::UpdatePerformanceObserverFilterOptions() {
  observer_filter_options_ = PerformanceEntry::kInvalid;
  for (PerformanceObserver* const observer : observers_.ToVector()) {
    observer_filter_options_ |= observer->FilterOptions();
  }
  DidChangeObservers();
}

void Performance::DidChangeObservers() {
  if (observers_.empty()) {
    return;
  }
  ExecutionContext* const context = observers_.back()->GetExecutionContext();
  if (!context || !context->IsWindow()) {
    return;
  }
  const Window& window = *static_cast<Window*>(context);
  if (!window.HasDocument()) {
    return;
  }
  const Document& document = window.GetDocument();
  if (PaintTiming* const timing = document.GetPaintTiming()) {
    timing->DidChangeObservers();
  }
  if (LayoutShiftTracker* const tracker = document.GetLayoutShiftTracker()) {
    tracker->DidChangeObservers();
  }
}

bool Performance::HasObserverFor(uint32_t kind) const {
  return (observer_filter_options_ & kind) != 0;
}

void Performance::NotifyObserversOfEntry(PerformanceEntry& entry) {
  // Over a copy, though no observer registers or goes as it takes an entry.
  for (PerformanceObserver* const observer : observers_.ToVector()) {
    if ((observer->FilterOptions() & entry.GetKind()) &&
        observer->CanObserve(entry)) {
      observer->EnqueuePerformanceEntry(entry);
    }
  }
}

void Performance::ActivateObserver(PerformanceObserver& observer) {
  // Blink's deliver_observations_timer_, which starts as the first observer
  // begins to wait, runs on the performance timeline task source, in the
  // observers' context, which is this Performance's. The task waits while the
  // back/forward cache keeps the window, as Blink suspends the observers of a
  // frozen frame, and one whose context has gone runs nothing.
  if (active_observers_.empty()) {
    PostTaskInContext(observer.GetExecutionContext(),
                      TaskType::kPerformanceTimeline,
                      base::BindOnce(
                          [](cppgc::Persistent<Performance> performance) {
                            performance->DeliverObservations();
                          },
                          cppgc::Persistent<Performance>(this)));
  }
  // A linked set: one that already waits keeps its place.
  if (!observer.IsActive()) {
    observer.SetActive(true);
    active_observers_.push_back(&observer);
  }
}

void Performance::DeliverObservations() {
  // Those that begin to wait during a callback wait for the next task. They
  // stay held while the callbacks run, which can run the collector.
  std::vector<cppgc::Persistent<PerformanceObserver>> observers;
  for (PerformanceObserver* const observer : active_observers_.ToVector()) {
    observer->SetActive(false);
    observers.emplace_back(observer);
  }
  active_observers_.clear();
  for (const cppgc::Persistent<PerformanceObserver>& observer : observers) {
    observer->Deliver(observer->RequiresDroppedEntries()
                          ? std::optional<uint64_t>(GetDroppedEntriesForTypes(
                                observer->FilterOptions()))
                          : std::nullopt);
  }
}

uint64_t Performance::GetDroppedEntriesForTypes(uint32_t types) const {
  uint64_t dropped = 0;
  if (types & PerformanceEntry::kResource) {
    dropped += dropped_resource_entries_;
  }
  if (types & PerformanceEntry::kEvent) {
    dropped += dropped_event_entries_;
  }
  if (types & PerformanceEntry::kLargestContentfulPaint) {
    dropped += dropped_largest_contentful_paint_entries_;
  }
  if (types & PerformanceEntry::kLayoutShift) {
    dropped += dropped_layout_shift_entries_;
  }
  return dropped;
}

std::vector<PerformanceEntry*> Performance::GetBufferedEntriesByType(
    uint32_t kind) {
  return EntriesOfKind(kind, std::nullopt);
}

void Performance::NotifyNavigationTimingToObservers() {
  if (PerformanceNavigationTiming* const navigation = NavigationTiming()) {
    NotifyObserversOfEntry(*navigation);
  }
}

double Performance::ToHighResTimeStamp(base::TimeTicks time) const {
  return MonotonicTimeToDOMHighResTimeStamp(time_origin_, time,
                                            cross_origin_isolated_capability_);
}

// static
double Performance::MonotonicTimeToDOMHighResTimeStamp(
    base::TimeTicks time_origin,
    base::TimeTicks time,
    bool cross_origin_isolated_capability) {
  // No raw timestamp of the platform's goes out.
  if (time.is_null() || time_origin.is_null()) {
    return 0.0;
  }
  const double clamped_time =
      ClampTimeResolution(time.since_origin(),
                          cross_origin_isolated_capability) -
      ClampTimeResolution(time_origin.since_origin(),
                          cross_origin_isolated_capability);
  return clamped_time < 0 ? 0.0 : clamped_time;
}

}  // namespace mitto
