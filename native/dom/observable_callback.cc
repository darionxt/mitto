// Copyright 2017 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/bindings/callback_function_base.cc
// Upstream: third_party/blink/renderer/bindings/core/v8/callback_invoke_helper.cc
// Upstream: third_party/blink/renderer/bindings/scripts/bind_gen/callback_function.py

#include "mitto/dom/observable_callback.h"

#include <optional>

#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_conversions.h"
#include "v8/include/v8-cppgc.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

v8::MaybeLocal<v8::Context> ValidContextOf(v8::Isolate* isolate,
                                           ExecutionContext* script_state) {
  if (!script_state || !script_state->HasContext()) {
    return v8::MaybeLocal<v8::Context>();
  }
  v8::Local<v8::Context> context;
  if (!ExecutionContext::V8ContextOf(isolate, script_state).ToLocal(&context) ||
      bindings::IsContextGone(isolate, context)) {
    return v8::MaybeLocal<v8::Context>();
  }
  return context;
}

ObservableCallback::ObservableCallback(v8::Isolate* isolate,
                                       v8::Local<v8::Function> function)
    : function_(isolate, function), realms_(isolate, function) {}

ObservableCallback::~ObservableCallback() = default;

void ObservableCallback::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(function_);
}

v8::MaybeLocal<v8::Context> ObservableCallback::RelevantContext(
    v8::Isolate* isolate) const {
  return function_.Get(isolate)->GetCreationContext(isolate);
}

v8::MaybeLocal<v8::Value> ObservableCallback::Invoke(
    v8::Isolate* isolate,
    base::span<v8::Local<v8::Value>> arguments) {
  const v8::Local<v8::Function> function = function_.Get(isolate);
  v8::Local<v8::Context> context;
  if (!function->GetCreationContext(isolate).ToLocal(&context)) {
    return v8::MaybeLocal<v8::Value>();
  }
  // IsCallbackFunctionRunnable(): one whose realm, or the realm that gave it,
  // has gone throws an Error of its relevant realm, as Blink's generated
  // callbacks throw it.
  if (!realms_.IsRunnable()) {
    ExecutionContext::ThrowCallbackNotRunnable(isolate, context);
    return v8::MaybeLocal<v8::Value>();
  }
  const v8::Context::Scope context_scope(context);
  // CallbackInvokeHelper backs up the incumbent realm that gave the callback,
  // around the microtasks that it runs once it returns.
  std::optional<v8::Context::BackupIncumbentScope> incumbent_scope;
  if (v8::Local<v8::Context> incumbent_context;
      ExecutionContext::V8ContextOf(isolate, realms_.incumbent())
          .ToLocal(&incumbent_context)) {
    incumbent_scope.emplace(incumbent_context);
  }
  const v8::MicrotasksScope microtasks_scope(
      context, v8::MicrotasksScope::kRunMicrotasks);
  return function->Call(context, v8::Undefined(isolate),
                        static_cast<int>(arguments.size()), arguments.data());
}

void ObservableCallback::InvokeAndReportException(
    v8::Isolate* isolate,
    base::span<v8::Local<v8::Value>> arguments) {
  // One that may no longer run reports nothing, as the Page's other callbacks
  // run nothing then.
  if (!realms_.IsRunnable()) {
    return;
  }
  const v8::HandleScope handle_scope(isolate);
  // The TryCatch is outside the microtasks, as Blink's InvokeAndReportException
  // is outside the scope that V8ScriptRunner::CallFunction() runs them from.
  const v8::TryCatch try_catch(isolate);
  if (Invoke(isolate, arguments).IsEmpty() && try_catch.HasCaught() &&
      try_catch.CanContinue()) {
    bindings::ReportExceptionInCallbackRealm(isolate, function_.Get(isolate),
                                             try_catch);
  }
}

std::optional<base::expected<v8::Local<v8::Value>, v8::Local<v8::Value>>>
ObservableCallback::InvokeAndCatch(v8::Isolate* isolate,
                                   base::span<v8::Local<v8::Value>> arguments) {
  const v8::TryCatch try_catch(isolate);
  v8::Local<v8::Value> result;
  if (Invoke(isolate, arguments).ToLocal(&result)) {
    return base::ok(result);
  }
  if (!try_catch.HasCaught() || !try_catch.CanContinue()) {
    return std::nullopt;
  }
  return base::unexpected(try_catch.Exception());
}

ObservableCallback* CallbackOrNull(
    v8::Isolate* isolate,
    const std::optional<v8::Local<v8::Function>>& function) {
  return function ? bindings::MakeGarbageCollected<ObservableCallback>(
                        isolate, *function)
                  : nullptr;
}

}  // namespace mitto
