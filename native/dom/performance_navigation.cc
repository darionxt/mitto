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

#include "mitto/dom/performance_navigation.h"

#include "mitto/bindings/v8_performance_navigation.h"
#include "mitto/dom/document_load_timing.h"
#include "mitto/dom/performance_entry.h"
#include "v8/include/v8-isolate.h"

namespace mitto {
namespace {

// PerformanceNavigation's TYPE_NAVIGATE, for kWebNavigationTypeOther,
// TYPE_RELOAD and TYPE_BACK_FORWARD.
constexpr uint16_t kTypeNavigate = 0;
constexpr uint16_t kTypeReload = 1;
constexpr uint16_t kTypeBackForward = 2;

}  // namespace

PerformanceNavigation::PerformanceNavigation(DocumentLoadTiming* timing)
    : timing_(timing) {}

PerformanceNavigation::~PerformanceNavigation() = default;

const bindings::WrapperTypeInfo* PerformanceNavigation::GetWrapperTypeInfo()
    const {
  return &bindings::V8PerformanceNavigation::kWrapperTypeInfo;
}

void PerformanceNavigation::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(timing_);
  bindings::ScriptWrappable::Trace(visitor);
}

uint16_t PerformanceNavigation::Type() const {
  if (timing_->is_back_forward) {
    return kTypeBackForward;
  }
  return timing_->is_reload ? kTypeReload : kTypeNavigate;
}

uint16_t PerformanceNavigation::RedirectCount() const {
  if (timing_->has_cross_origin_redirect) {
    return 0;
  }
  return timing_->redirect_count;
}

v8::Local<v8::Object> PerformanceNavigation::ToJSONForBinding() const {
  V8ObjectBuilder builder(v8::Isolate::GetCurrent());
  builder.AddNumber("type", Type());
  builder.AddNumber("redirectCount", RedirectCount());
  return builder.Result();
}

}  // namespace mitto
