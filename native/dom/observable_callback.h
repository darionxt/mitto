// Copyright 2017 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A callback function that a page gives an Observable, held and called as
// Blink's generated callbacks are: in its relevant realm, with the incumbent
// realm that gave it backed up, and with the microtasks run once the
// outermost script returns, as V8ScriptRunner::CallFunction() runs them. One
// whose realm has gone since throws an Error of its relevant realm instead,
// which InvokeAndReportException() reports nowhere, as the Page's other
// callbacks run nothing then.
//
// And Blink's ScriptState as an Observable takes one: the realm that a call
// was made in, as the Page's classes take ExecutionContext::OfReceiver(),
// whose context is valid until its frame goes or navigates.
//
// Upstream: third_party/blink/renderer/platform/bindings/callback_function_base.h
// Upstream: third_party/blink/renderer/bindings/core/v8/callback_invoke_helper.cc
// Upstream: third_party/blink/renderer/bindings/scripts/bind_gen/callback_function.py

#ifndef MITTO_DOM_OBSERVABLE_CALLBACK_H_
#define MITTO_DOM_OBSERVABLE_CALLBACK_H_

#include <optional>

#include "base/containers/span.h"
#include "base/types/expected.h"
#include "mitto/dom/execution_context.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-traced-handle.h"
#include "v8/include/v8-value.h"

namespace mitto {

// The context of `script_state`, Blink's ScriptState of its realm, while
// ScriptState::ContextIsValid() would say it is, and none after or without one.
v8::MaybeLocal<v8::Context> ValidContextOf(v8::Isolate* isolate,
                                           ExecutionContext* script_state);

class ObservableCallback final
    : public cppgc::GarbageCollected<ObservableCallback> {
 public:
  ObservableCallback(v8::Isolate* isolate, v8::Local<v8::Function> function);
  ~ObservableCallback();

  void Trace(cppgc::Visitor* visitor) const;

  // The context of its relevant realm, in which its arguments are made, as
  // Blink converts them with its relevant ScriptState.
  v8::MaybeLocal<v8::Context> RelevantContext(v8::Isolate* isolate) const;

  // Invoke(): calls it with `arguments` and undefined as `this`, and gives what
  // it returned, or nothing for what it threw, which a TryCatch outside this
  // call catches.
  v8::MaybeLocal<v8::Value> Invoke(
      v8::Isolate* isolate,
      base::span<v8::Local<v8::Value>> arguments = {});

  // InvokeAndReportException(): Invoke(), with what it threw reported in its
  // relevant realm.
  void InvokeAndReportException(
      v8::Isolate* isolate,
      base::span<v8::Local<v8::Value>> arguments = {});

  // InvokeAndCatch(): Invoke(), giving what it returned or, as unexpected,
  // what it threw, which it catches. Gives nothing when it threw nothing that
  // a page could catch: once a worker's forced termination has stopped it, so
  // that the caller does nothing more while it unwinds, or when its function
  // has no context left to run in.
  [[nodiscard]] std::optional<
      base::expected<v8::Local<v8::Value>, v8::Local<v8::Value>>>
  InvokeAndCatch(v8::Isolate* isolate,
                 base::span<v8::Local<v8::Value>> arguments = {});

 private:
  v8::TracedReference<v8::Function> function_;
  const CallbackRealms realms_;
};

// A callback for `function`, or null for a member of a dictionary that the
// page left out.
ObservableCallback* CallbackOrNull(
    v8::Isolate* isolate,
    const std::optional<v8::Local<v8::Function>>& function);

}  // namespace mitto

#endif  // MITTO_DOM_OBSERVABLE_CALLBACK_H_
