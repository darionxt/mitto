// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/timing/layout_shift.cc

#include "mitto/dom/layout_shift.h"

#include <stddef.h>

#include <string>
#include <vector>

#include "mitto/bindings/v8_layout_shift.h"
#include "mitto/dom/layout_shift_attribution.h"
#include "mitto/dom/script_values.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

LayoutShift::LayoutShift(double start_time,
                         double value,
                         bool had_recent_input,
                         double last_input_time,
                         uint64_t navigation_id)
    : PerformanceEntry(std::u16string(),
                       start_time,
                       /*finish_time=*/start_time,
                       navigation_id),
      value_(value),
      had_recent_input_(had_recent_input),
      last_input_time_(last_input_time) {}

LayoutShift::~LayoutShift() = default;

void LayoutShift::AddSource(LayoutShiftAttribution& source) {
  sources_.push_back(&source);
}

const bindings::WrapperTypeInfo* LayoutShift::GetWrapperTypeInfo() const {
  return &bindings::V8LayoutShift::kWrapperTypeInfo;
}

void LayoutShift::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(sources_);
  visitor->Trace(sources_array_);
  PerformanceEntry::Trace(visitor);
}

v8::Local<v8::Value> LayoutShift::Sources() {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  if (sources_array_.IsEmpty()) {
    sources_array_.Reset(isolate, FrozenArray(isolate, SourcesToV8(isolate)));
  }
  return sources_array_.Get(isolate);
}

PerformanceEntry::Kind LayoutShift::GetKind() const {
  return kLayoutShift;
}

std::u16string_view LayoutShift::TypeName() const {
  return u"layout-shift";
}

void LayoutShift::BuildJSONValue(V8ObjectBuilder& builder) const {
  PerformanceEntry::BuildJSONValue(builder);
  builder.AddNumber("value", value_);
  builder.Add("hadRecentInput",
              v8::Boolean::New(builder.isolate(), had_recent_input_));
  builder.AddNumber("lastInputTime", last_input_time_);
  std::vector<v8::Local<v8::Value>> sources = SourcesToV8(builder.isolate());
  builder.Add("sources", v8::Array::New(builder.isolate(), sources.data(),
                                        sources.size()));
}

std::vector<v8::Local<v8::Value>> LayoutShift::SourcesToV8(
    v8::Isolate* isolate) const {
  std::vector<v8::Local<v8::Value>> sources;
  sources.reserve(sources_.size());
  for (size_t i = 0; i < sources_.size(); ++i) {
    sources.push_back(sources_[i]->ToV8(isolate));
  }
  return sources;
}

}  // namespace mitto
