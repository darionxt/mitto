// Copyright 2017 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/bindings/callback_function_base.cc
// Upstream: third_party/blink/renderer/bindings/core/v8/callback_invoke_helper.cc
// Upstream: third_party/blink/renderer/bindings/scripts/bind_gen/callback_function.py

#include "mitto/dom/observer_callback.h"

#include <iterator>
#include <optional>
#include <vector>

#include "mitto/bindings/v8_conversions.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-value.h"

namespace mitto {

void InvokeObserverCallback(
    const v8::TracedReference<v8::Function>& callback_reference,
    const CallbackRealms& realms,
    const HeapValueVector<cppgc::Member<bindings::ScriptWrappable>>& entries,
    bindings::ScriptWrappable& observer) {
  if (!realms.IsRunnable()) {
    return;
  }
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  const v8::Local<v8::Function> callback = callback_reference.Get(isolate);
  v8::Local<v8::Context> context;
  if (!callback->GetCreationContext(isolate).ToLocal(&context)) {
    return;
  }
  const v8::Context::Scope context_scope(context);
  std::vector<v8::Local<v8::Value>> wrappers;
  wrappers.reserve(entries.size());
  for (bindings::ScriptWrappable* const entry : entries) {
    wrappers.push_back(entry->ToV8(isolate));
  }
  const v8::Local<v8::Value> receiver = observer.ToV8(isolate);
  v8::Local<v8::Value> arguments[] = {
      v8::Array::New(isolate, wrappers.data(), wrappers.size()), receiver};
  // CallbackInvokeHelper backs up the incumbent realm that gave the callback,
  // around the microtasks that it runs once it returns.
  std::optional<v8::Context::BackupIncumbentScope> incumbent_scope;
  if (v8::Local<v8::Context> incumbent_context;
      ExecutionContext::V8ContextOf(isolate, realms.incumbent())
          .ToLocal(&incumbent_context)) {
    incumbent_scope.emplace(incumbent_context);
  }
  // The TryCatch is outside the microtasks, as Blink's InvokeAndReportException
  // is outside the scope that V8ScriptRunner::CallFunction() runs them from.
  const v8::TryCatch try_catch(isolate);
  const v8::MicrotasksScope microtasks_scope(
      context, v8::MicrotasksScope::kRunMicrotasks);
  if (callback->Call(context, receiver, std::size(arguments), arguments)
          .IsEmpty() &&
      try_catch.HasCaught() && try_catch.CanContinue()) {
    bindings::ReportExceptionInCallbackRealm(isolate, callback, try_catch);
  }
}

}  // namespace mitto
