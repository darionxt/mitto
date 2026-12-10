// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/dom/observable.cc

#include "mitto/dom/observable.h"

#include <optional>
#include <variant>

#include "base/check.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/v8_observable.h"
#include "mitto/dom/abort_signal.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/observable_callback.h"
#include "mitto/dom/observable_internal_observer.h"
#include "mitto/dom/subscriber.h"
#include "third_party/abseil-cpp/absl/functional/overload.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// The internal observer of subscribe(), which calls the page's callbacks, and
// without an error callback, takes the default error algorithm.
class ScriptCallbackInternalObserver final : public ObservableInternalObserver {
 public:
  ScriptCallbackInternalObserver(ObservableCallback* next_callback,
                                 ObservableCallback* error_callback,
                                 ObservableCallback* complete_callback)
      : next_callback_(next_callback),
        error_callback_(error_callback),
        complete_callback_(complete_callback) {}

  void Next(v8::Local<v8::Value> value) override {
    if (next_callback_) {
      v8::Local<v8::Value> arguments[] = {value};
      next_callback_->InvokeAndReportException(v8::Isolate::GetCurrent(),
                                               arguments);
    }
  }

  void Error(ExecutionContext* script_state,
             v8::Local<v8::Value> error) override {
    if (!error_callback_) {
      ObservableInternalObserver::Error(script_state, error);
      return;
    }
    v8::Local<v8::Value> arguments[] = {error};
    error_callback_->InvokeAndReportException(v8::Isolate::GetCurrent(),
                                              arguments);
  }

  void Complete() override {
    if (complete_callback_) {
      complete_callback_->InvokeAndReportException(v8::Isolate::GetCurrent());
    }
  }

  void Trace(cppgc::Visitor* visitor) const override {
    visitor->Trace(next_callback_);
    visitor->Trace(error_callback_);
    visitor->Trace(complete_callback_);
    ObservableInternalObserver::Trace(visitor);
  }

 private:
  const cppgc::Member<ObservableCallback> next_callback_;
  const cppgc::Member<ObservableCallback> error_callback_;
  const cppgc::Member<ObservableCallback> complete_callback_;
};

// The subscribe steps of an Observable that a Known Gap gives: none.
class KnownGapSubscribeDelegate final : public Observable::SubscribeDelegate {
 public:
  void OnSubscribe(Subscriber* subscriber,
                   ExecutionContext* script_state) override {}
};

ObservableCallback* CallbackOrNull(
    v8::Isolate* isolate,
    const std::optional<v8::Local<v8::Function>>& function) {
  return function ? bindings::MakeGarbageCollected<ObservableCallback>(
                        isolate, *function)
                  : nullptr;
}

}  // namespace

Observable::SubscribeDelegate::~SubscribeDelegate() = default;

void Observable::SubscribeDelegate::Trace(cppgc::Visitor* visitor) const {}

// static
Observable* Observable::Create(v8::Local<v8::Function> callback) {
  return bindings::MakeGarbageCollected<Observable>(
      bindings::MakeGarbageCollected<ObservableCallback>(
          v8::Isolate::GetCurrent(), callback),
      nullptr);
}

// static
bindings::ScriptWrappable* Observable::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  return bindings::MakeForKnownGap<Observable>(
      info, bindings::V8Observable::kWrapperTypeInfo, nullptr,
      bindings::MakeGarbageCollected<KnownGapSubscribeDelegate>());
}

Observable::Observable(ObservableCallback* subscribe_callback,
                       SubscribeDelegate* subscribe_delegate)
    : subscribe_callback_(subscribe_callback),
      subscribe_delegate_(subscribe_delegate) {
  CHECK_NE(!subscribe_callback_, !subscribe_delegate_);
}

Observable::~Observable() = default;

const bindings::WrapperTypeInfo* Observable::GetWrapperTypeInfo() const {
  return &bindings::V8Observable::kWrapperTypeInfo;
}

void Observable::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(subscribe_callback_);
  visitor->Trace(subscribe_delegate_);
  visitor->Trace(weak_subscriber_);
}

void Observable::Subscribe(const bindings::ObserverCallbackOrObserver& observer,
                           const bindings::SubscribeOptions& options) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  // An observer of the page's callbacks: a function alone is the next one.
  ObservableInternalObserver* const internal_observer =
      std::visit(absl::Overload{
                     [&](v8::Local<v8::Function> next) {
                       return bindings::MakeGarbageCollected<
                           ScriptCallbackInternalObserver>(
                           bindings::MakeGarbageCollected<ObservableCallback>(
                               isolate, next),
                           nullptr, nullptr);
                     },
                     [&](const bindings::Observer& callbacks) {
                       return bindings::MakeGarbageCollected<
                           ScriptCallbackInternalObserver>(
                           CallbackOrNull(isolate, callbacks.next),
                           CallbackOrNull(isolate, callbacks.error),
                           CallbackOrNull(isolate, callbacks.complete));
                     },
                 },
                 observer);
  SubscribeInternal(&ExecutionContext::OfReceiver(), internal_observer,
                    options.signal.value_or(nullptr));
}

void Observable::SubscribeWithNativeObserver(
    ExecutionContext* script_state,
    ObservableInternalObserver* observer,
    AbortSignal* signal) {
  SubscribeInternal(script_state, observer, signal);
}

void Observable::SubscribeInternal(ExecutionContext* script_state,
                                   ObservableInternalObserver* observer,
                                   AbortSignal* signal) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  // Nothing subscribes in a realm whose context has gone, as reporting an
  // exception there would need it.
  if (ValidContextOf(isolate, script_state).IsEmpty()) {
    return;
  }
  CHECK(observer);
  // An active subscription takes the observer, and the producer does not run
  // again.
  if (weak_subscriber_ && weak_subscriber_->Active()) {
    weak_subscriber_->RegisterNewObserver(script_state, observer, signal);
    return;
  }
  Subscriber* const subscriber =
      Subscriber::Create(script_state, observer, signal);
  weak_subscriber_ = subscriber;
  if (subscribe_delegate_) {
    subscribe_delegate_->OnSubscribe(subscriber, script_state);
    return;
  }
  // The subscriber, wrapped in the callback's relevant realm, as Blink
  // converts a callback's arguments, whatever the receiver's realm.
  v8::Local<v8::Context> relevant;
  if (!subscribe_callback_->RelevantContext(isolate).ToLocal(&relevant)) {
    return;
  }
  v8::Local<v8::Value> arguments[1];
  {
    const v8::Context::Scope relevant_scope(relevant);
    const bindings::ReceiverRealmScope subscriber_realm(isolate, relevant);
    arguments[0] = subscriber->ToV8(isolate);
  }
  // InvokeAndCatch(): what the subscribe callback throws goes to the
  // subscription's error steps while it is active, and so to the observer's
  // error callback or the default error algorithm, and is reported once it has
  // closed. subscribe() itself never throws.
  v8::TryCatch try_catch(isolate);
  if (!subscribe_callback_->Invoke(isolate, arguments).IsEmpty() ||
      !try_catch.HasCaught() || !try_catch.CanContinue()) {
    return;
  }
  const v8::Local<v8::Value> exception = try_catch.Exception();
  try_catch.Reset();
  // The latest subscription, which the callback may have replaced by closing
  // its own and subscribing again, as Blink reads its member again here.
  Subscriber* const latest = weak_subscriber_.Get();
  if (latest && latest->Active()) {
    latest->Error(script_state, exception);
    return;
  }
  ReportObservableError(script_state, exception);
}

}  // namespace mitto
