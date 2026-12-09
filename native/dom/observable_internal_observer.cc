// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/dom/observable_internal_observer.h

#include "mitto/dom/observable_internal_observer.h"

#include "mitto/bindings/v8_conversions.h"
#include "mitto/dom/observable_callback.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

ObservableInternalObserver::~ObservableInternalObserver() = default;

void ObservableInternalObserver::Error(ExecutionContext* script_state,
                                       v8::Local<v8::Value> error) {
  ReportObservableError(script_state, error);
}

void ObservableInternalObserver::Trace(cppgc::Visitor* visitor) const {}

void ReportObservableError(ExecutionContext* script_state,
                           v8::Local<v8::Value> error) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  v8::Local<v8::Context> context;
  if (!ValidContextOf(isolate, script_state).ToLocal(&context)) {
    return;
  }
  const v8::Context::Scope context_scope(context);
  bindings::ReportException(isolate, error);
}

}  // namespace mitto
