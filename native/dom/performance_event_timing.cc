// Copyright 2026 The mitto Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.
//
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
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
// Upstream: third_party/blink/renderer/core/timing/performance_event_timing.cc
// Upstream: third_party/blink/renderer/core/timing/performance.cc

#include "mitto/dom/performance_event_timing.h"

#include <utility>

#include "base/check.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_performance_event_timing.h"
#include "mitto/dom/document.h"
#include "mitto/dom/event_target.h"
#include "mitto/dom/node.h"
#include "mitto/dom/performance.h"
#include "v8/include/v8-primitive.h"

namespace mitto {
namespace {

// Performance::CanExposeNode(). A pseudo-element is no target here: its
// element is.
bool CanExposeNode(const Node& node) {
  return node.IsConnected() && !node.IsInShadowTree() &&
         node.GetDocument().GetFrame();
}

}  // namespace

// static
PerformanceEventTiming* PerformanceEventTiming::Create(
    std::u16string event_type,
    const ReportingInfo& reporting_info,
    bool cancelable,
    Performance& performance) {
  return bindings::MakeGarbageCollected<PerformanceEventTiming>(
      kEvent, std::move(event_type), reporting_info, cancelable, performance);
}

// static
PerformanceEventTiming* PerformanceEventTiming::CreateFirstInputTiming(
    const PerformanceEventTiming& entry) {
  PerformanceEventTiming* const first_input =
      bindings::MakeGarbageCollected<PerformanceEventTiming>(
          kFirstInput, entry.Name(), entry.reporting_info_, entry.cancelable_,
          *entry.performance_);
  first_input->rounded_duration_ = entry.rounded_duration_;
  first_input->interaction_id_ = entry.interaction_id_;
  first_input->target_ = entry.target_.Get();
  return first_input;
}

PerformanceEventTiming::PerformanceEventTiming(
    Kind kind,
    std::u16string event_type,
    const ReportingInfo& reporting_info,
    bool cancelable,
    Performance& performance)
    : PerformanceEntry(
          std::move(event_type),
          performance.ToHighResTimeStamp(reporting_info.creation_time),
          performance.ToHighResTimeStamp(reporting_info.creation_time),
          performance.NavigationId()),
      kind_(kind),
      cancelable_(cancelable),
      performance_(&performance),
      reporting_info_(reporting_info) {}

PerformanceEventTiming::~PerformanceEventTiming() = default;

const bindings::WrapperTypeInfo* PerformanceEventTiming::GetWrapperTypeInfo()
    const {
  return &bindings::V8PerformanceEventTiming::kWrapperTypeInfo;
}

void PerformanceEventTiming::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(performance_);
  visitor->Trace(target_);
  PerformanceEntry::Trace(visitor);
}

double PerformanceEventTiming::ProcessingStart() const {
  return performance_->ToHighResTimeStamp(
      reporting_info_.processing_start_time);
}

double PerformanceEventTiming::ProcessingEnd() const {
  return performance_->ToHighResTimeStamp(reporting_info_.processing_end_time);
}

Node* PerformanceEventTiming::Target() const {
  Node* const target = target_.Get();
  return target && CanExposeNode(*target) ? target : nullptr;
}

uint64_t PerformanceEventTiming::InteractionId() const {
  CHECK(HasInteractionId());
  return *interaction_id_;
}

double PerformanceEventTiming::Duration() const {
  return rounded_duration_;
}

PerformanceEntry::Kind PerformanceEventTiming::GetKind() const {
  return kind_;
}

std::u16string_view PerformanceEventTiming::TypeName() const {
  return kind_ == kEvent ? u"event" : u"first-input";
}

void PerformanceEventTiming::SetTarget(EventTarget* target) {
  target_ = target ? target->ToNode() : nullptr;
}

bool PerformanceEventTiming::HasKnownEndTime() const {
  return !reporting_info_.presentation_time.is_null() ||
         !reporting_info_.fallback_time.is_null();
}

bool PerformanceEventTiming::NeedsNextPaintMeasurement() const {
  // Skip events that don't need a next paint measure, and those that haven't
  // finished processing yet.
  return reporting_info_.fallback_time.is_null() &&
         !reporting_info_.processing_end_time.is_null();
}

bool PerformanceEventTiming::IsReadyForReporting() const {
  return !reporting_info_.processing_end_time.is_null() && HasKnownEndTime() &&
         HasInteractionId();
}

base::TimeTicks PerformanceEventTiming::GetEndTime() const {
  CHECK(HasKnownEndTime());
  return reporting_info_.fallback_time.is_null()
             ? reporting_info_.presentation_time
             : reporting_info_.fallback_time;
}

void PerformanceEventTiming::UpdateFallbackTime(base::TimeTicks fallback_time) {
  if (reporting_info_.fallback_time.is_null() ||
      fallback_time < reporting_info_.fallback_time) {
    reporting_info_.fallback_time = fallback_time;
  }
}

void PerformanceEventTiming::BuildJSONValue(V8ObjectBuilder& builder) const {
  PerformanceEntry::BuildJSONValue(builder);
  builder.AddNumber("interactionId", static_cast<double>(InteractionId()));
  builder.AddNumber("processingStart", ProcessingStart());
  builder.AddNumber("processingEnd", ProcessingEnd());
  builder.Add("cancelable", v8::Boolean::New(builder.isolate(), cancelable_));
}

}  // namespace mitto
