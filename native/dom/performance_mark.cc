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

#include "mitto/dom/performance_mark.h"

#include <utility>

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/v8_performance_mark.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/performance.h"
#include "mitto/dom/performance_timing.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

// static
PerformanceMark* PerformanceMark::Create(
    const std::u16string& mark_name,
    const bindings::PerformanceMarkOptions& options,
    bindings::ExceptionState& exception_state) {
  ExecutionContext& context = ExecutionContext::Current();
  Performance& performance = *context.Performance();
  double start = 0;
  if (options.start_time) {
    start = *options.start_time;
    if (start < 0) {
      exception_state.ThrowTypeError(
          base::StrCat({"'", base::UTF16ToUTF8(mark_name),
                        "' cannot have a negative start time."}));
      return nullptr;
    }
  } else {
    start = performance.Now();
  }
  // A window's mark may not take the name of a PerformanceTiming attribute,
  // which a worker's may, as it has no performance.timing.
  if (context.IsWindow() && PerformanceTiming::IsAttributeName(mark_name)) {
    exception_state.ThrowDOMException(
        "SyntaxError",
        base::StrCat({"'", base::UTF16ToUTF8(mark_name),
                      "' is part of the PerformanceTiming interface, and "
                      "cannot be used as a mark name."}));
    return nullptr;
  }
  std::optional<SerializedScriptValue> detail;
  if (options.detail) {
    detail = SerializedScriptValue::Serialize(v8::Isolate::GetCurrent(),
                                              *options.detail);
    if (!detail) {
      return nullptr;
    }
  }
  return bindings::MakeGarbageCollected<PerformanceMark>(
      mark_name, start, std::move(detail), performance.NavigationId());
}

PerformanceMark::PerformanceMark(std::u16string name,
                                 double start_time,
                                 std::optional<SerializedScriptValue> detail,
                                 uint64_t navigation_id)
    : PerformanceEntry(std::move(name), start_time, start_time, navigation_id),
      detail_(std::move(detail)) {}

PerformanceMark::~PerformanceMark() = default;

const bindings::WrapperTypeInfo* PerformanceMark::GetWrapperTypeInfo() const {
  return &bindings::V8PerformanceMark::kWrapperTypeInfo;
}

void PerformanceMark::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(deserialized_detail_);
  PerformanceEntry::Trace(visitor);
}

PerformanceEntry::Kind PerformanceMark::GetKind() const {
  return kMark;
}

std::u16string_view PerformanceMark::TypeName() const {
  return u"mark";
}

v8::Local<v8::Value> PerformanceMark::Detail() {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  if (!detail_) {
    return v8::Null(isolate);
  }
  // A Page has one context at a time, so one copy stands for Blink's copy for
  // each context.
  if (deserialized_detail_.IsEmpty()) {
    deserialized_detail_.Reset(isolate, detail_->Deserialize(isolate));
  }
  return deserialized_detail_.Get(isolate);
}

}  // namespace mitto
