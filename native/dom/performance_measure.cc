// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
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

#include "mitto/dom/performance_measure.h"

#include <utility>

#include "mitto/bindings/v8_performance_measure.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

PerformanceMeasure::PerformanceMeasure(
    std::u16string name,
    double start_time,
    double end_time,
    std::optional<SerializedScriptValue> detail,
    uint64_t navigation_id)
    : PerformanceEntry(std::move(name), start_time, end_time, navigation_id),
      detail_(std::move(detail)) {}

PerformanceMeasure::~PerformanceMeasure() = default;

const bindings::WrapperTypeInfo* PerformanceMeasure::GetWrapperTypeInfo()
    const {
  return &bindings::V8PerformanceMeasure::kWrapperTypeInfo;
}

void PerformanceMeasure::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(deserialized_detail_);
  PerformanceEntry::Trace(visitor);
}

PerformanceEntry::Kind PerformanceMeasure::GetKind() const {
  return kMeasure;
}

std::u16string_view PerformanceMeasure::TypeName() const {
  return u"measure";
}

v8::Local<v8::Value> PerformanceMeasure::Detail() {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  if (!detail_) {
    return v8::Null(isolate);
  }
  if (deserialized_detail_.IsEmpty()) {
    deserialized_detail_.Reset(isolate, detail_->Deserialize(isolate));
  }
  return deserialized_detail_.Get(isolate);
}

}  // namespace mitto
