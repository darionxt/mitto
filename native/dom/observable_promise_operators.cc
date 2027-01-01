// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The operators of Observable that give a promise: toArray(), forEach(),
// first(), last(), some(), every(), find() and reduce(), as Blink's. Each
// makes its promise in the receiver's realm and subscribes to the Observable
// with an internal observer of its own, which settles the promise once the
// source gives the answer or errors. The signal of the options rejects the
// promise with its reason as it aborts, or at once, without subscribing, if
// it has aborted already. forEach(), first(), some(), every(), find() and
// reduce() subscribe with a signal of their own too, that of a controller
// that unsubscribes once they have the answer or their callback throws.
//
// Upstream: third_party/blink/renderer/core/dom/observable.cc

#include <cstdint>
#include <optional>
#include <vector>

#include "base/check.h"
#include "base/memory/raw_ptr_exclusion.h"
#include "base/types/expected.h"
#include "mitto/bindings/script_promise.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/abort_controller.h"
#include "mitto/dom/abort_signal.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/observable.h"
#include "mitto/dom/observable_callback.h"
#include "mitto/dom/observable_internal_observer.h"
#include "mitto/dom/script_value_holder.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-traced-handle.h"
#include "v8/include/v8-value.h"

namespace mitto {

namespace {

// The index that forEach(), some(), every(), find() and reduce() give their
// callbacks: an unsigned long long, as a JavaScript number.
v8::Local<v8::Value> IndexValue(v8::Isolate* isolate, uint64_t index) {
  return v8::Number::New(isolate, static_cast<double>(index));
}

// Rejects the promise of `resolver` with the reason of `signal` once it
// aborts.
class RejectPromiseAbortAlgorithm final : public AbortSignal::Algorithm {
 public:
  RejectPromiseAbortAlgorithm(bindings::ScriptPromiseResolver* resolver,
                              AbortSignal* signal)
      : resolver_(resolver), signal_(signal) {
    CHECK(resolver_);
    CHECK(signal_);
  }

  void Run() override {
    resolver_->Reject(v8::Isolate::GetCurrent(), signal_->Reason());
  }

  void Trace(cppgc::Visitor* visitor) const override {
    visitor->Trace(resolver_);
    visitor->Trace(signal_);
    AbortSignal::Algorithm::Trace(visitor);
  }

 private:
  const cppgc::Member<bindings::ScriptPromiseResolver> resolver_;
  const cppgc::Member<AbortSignal> signal_;
};

// The promise of an operator, made in the current call's receiver's realm.
// On the stack only, as the garbage collector scans it.
struct OperatorPromise {
  RAW_PTR_EXCLUSION bindings::ScriptPromiseResolver* resolver;
  // What keeps the abort algorithm that rejects it, or null for none.
  RAW_PTR_EXCLUSION AbortSignal::AlgorithmHandle* abort_algorithm_handle;
  // Whether `signal` had aborted already, so that the promise is rejected and
  // nothing subscribes.
  bool aborted;
};

// Blink's CreatePromiseResolverForObservable(): the promise, which `signal`,
// if given, rejects with its reason as it aborts, through an abort algorithm
// that lives only as long as its handle.
OperatorPromise CreateOperatorPromise(v8::Isolate* isolate,
                                      AbortSignal* signal) {
  auto* const resolver =
      bindings::MakeGarbageCollected<bindings::ScriptPromiseResolver>(isolate);
  if (!signal) {
    return {resolver, nullptr, false};
  }
  if (signal->Aborted()) {
    resolver->Reject(isolate, signal->Reason());
    return {resolver, nullptr, true};
  }
  return {resolver,
          signal->AddWeakAlgorithm(
              bindings::MakeGarbageCollected<RejectPromiseAbortAlgorithm>(
                  resolver, signal)),
          false};
}

// The signal that an operator with a controller of its own subscribes with:
// one that the controller aborts, as does the signal of the options, if
// given.
AbortSignal* SignalOfOperator(AbortController* controller,
                              AbortSignal* options_signal) {
  CPPGC_PLUGIN_IGNORE("The callers hold the controller and the options.")
  std::vector<AbortSignal*> signals = {controller->Signal()};
  if (options_signal) {
    signals.push_back(options_signal);
  }
  return AbortSignal::CreateComposite(signals);
}

// What the internal observers of the promise operators share: the promise,
// which the source's error rejects, and the handle of the abort algorithm
// that rejects it, which each lets go of once the promise has its outcome.
class PromiseInternalObserver : public ObservableInternalObserver {
 public:
  PromiseInternalObserver(bindings::ScriptPromiseResolver* resolver,
                          AbortSignal::AlgorithmHandle* abort_algorithm_handle)
      : resolver_(resolver), abort_algorithm_handle_(abort_algorithm_handle) {
    CHECK(resolver_);
  }

  void Error(ExecutionContext*, v8::Local<v8::Value> error) override {
    Reject(error);
  }

  void Trace(cppgc::Visitor* visitor) const override {
    visitor->Trace(resolver_);
    visitor->Trace(abort_algorithm_handle_);
    ObservableInternalObserver::Trace(visitor);
  }

 protected:
  void Resolve(v8::Local<v8::Value> value) {
    abort_algorithm_handle_ = nullptr;
    resolver_->Resolve(v8::Isolate::GetCurrent(), value);
  }
  void Reject(v8::Local<v8::Value> reason) {
    abort_algorithm_handle_ = nullptr;
    resolver_->Reject(v8::Isolate::GetCurrent(), reason);
  }
  // The error that first() and last() reject with for a source that completes
  // without a value, made in the current realm, as Blink's V8ThrowException
  // makes it.
  void RejectWithRangeError() {
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    Reject(v8::Exception::RangeError(
        v8::String::NewFromUtf8Literal(isolate, "No values in Observable")));
  }

 private:
  const cppgc::Member<bindings::ScriptPromiseResolver> resolver_;
  cppgc::Member<AbortSignal::AlgorithmHandle> abort_algorithm_handle_;
};

// What the internal observers of the operators with a controller of their
// own share: the controller, and the callback that each calls with a value
// and its index, if it takes one.
class ControlledInternalObserver : public PromiseInternalObserver {
 public:
  ControlledInternalObserver(
      bindings::ScriptPromiseResolver* resolver,
      AbortSignal::AlgorithmHandle* abort_algorithm_handle,
      AbortController* controller,
      ObservableCallback* callback,
      ExecutionContext* script_state)
      : PromiseInternalObserver(resolver, abort_algorithm_handle),
        controller_(controller),
        callback_(callback),
        script_state_(script_state) {
    CHECK(controller_);
  }

  void Trace(cppgc::Visitor* visitor) const override {
    visitor->Trace(controller_);
    visitor->Trace(callback_);
    visitor->Trace(script_state_);
    PromiseInternalObserver::Trace(visitor);
  }

 protected:
  // Calls the callback with `leading`, if given, then `value` and the next
  // index, and gives what it returned. Nothing is called once the context of
  // the promise's realm is no longer valid, as Blink's early return lets
  // nothing run in a detached document. What the callback throws rejects the
  // promise and unsubscribes with it as the reason, and gives nothing, as
  // does a callback that threw nothing that a page could catch.
  std::optional<v8::Local<v8::Value>> InvokeCallback(
      v8::Local<v8::Value> value,
      std::optional<v8::Local<v8::Value>> leading = std::nullopt) {
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    if (ValidContextOf(isolate, script_state_.Get()).IsEmpty()) {
      return std::nullopt;
    }
    const v8::Local<v8::Value> index = IndexValue(isolate, idx_++);
    std::vector<v8::Local<v8::Value>> arguments;
    if (leading) {
      arguments.push_back(*leading);
    }
    arguments.push_back(value);
    arguments.push_back(index);
    const auto result = callback_->InvokeAndCatch(isolate, arguments);
    if (!result) {
      return std::nullopt;
    }
    if (!result->has_value()) {
      Reject(result->error());
      controller_->Abort(result->error());
      return std::nullopt;
    }
    return result->value();
  }

  // Settles the promise with `value`, then unsubscribes from the source.
  void ResolveAndUnsubscribe(v8::Local<v8::Value> value) {
    Resolve(value);
    controller_->Abort(std::nullopt);
  }

  // Counts a value that the callback does not get, as reduce() counts the
  // first one without an initial value.
  void SkipIndex() { ++idx_; }

 private:
  uint64_t idx_ = 0;
  const cppgc::Member<AbortController> controller_;
  const cppgc::Member<ObservableCallback> callback_;
  const cppgc::WeakMember<ExecutionContext> script_state_;
};

// The internal observer of toArray().
class ToArrayInternalObserver final : public PromiseInternalObserver {
 public:
  ToArrayInternalObserver(bindings::ScriptPromiseResolver* resolver,
                          AbortSignal::AlgorithmHandle* abort_algorithm_handle,
                          ExecutionContext* script_state)
      : PromiseInternalObserver(resolver, abort_algorithm_handle),
        script_state_(script_state) {}

  void Next(v8::Local<v8::Value> value) override {
    values_.push_back(bindings::MakeGarbageCollected<ScriptValueHolder>(
        v8::Isolate::GetCurrent(), value));
  }

  void Complete() override {
    // The array is of the promise's realm, as Blink converts the values in
    // the scope of its resolver's ScriptState, and nothing settles once the
    // context of that realm has gone.
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    v8::Local<v8::Context> context;
    if (!ValidContextOf(isolate, script_state_.Get()).ToLocal(&context)) {
      return;
    }
    const v8::Context::Scope scope(context);
    std::vector<v8::Local<v8::Value>> elements;
    elements.reserve(values_.size());
    for (size_t i = 0; i < values_.size(); ++i) {
      elements.push_back(values_[i]->Value(isolate));
    }
    Resolve(v8::Array::New(isolate, elements.data(), elements.size()));
  }

  void Trace(cppgc::Visitor* visitor) const override {
    visitor->Trace(values_);
    visitor->Trace(script_state_);
    PromiseInternalObserver::Trace(visitor);
  }

 private:
  // On the heap, as the collector traces them while scripts run
  // (heap_vector.h).
  HeapVector<ScriptValueHolder> values_;
  const cppgc::WeakMember<ExecutionContext> script_state_;
};

// The internal observer of forEach().
class OperatorForEachInternalObserver final
    : public ControlledInternalObserver {
 public:
  using ControlledInternalObserver::ControlledInternalObserver;

  void Next(v8::Local<v8::Value> value) override {
    // Calling the callback can detach the context, which nothing after it
    // needs.
    InvokeCallback(value);
  }
  void Complete() override {
    Resolve(v8::Undefined(v8::Isolate::GetCurrent()));
  }
};

// The internal observer of first().
class OperatorFirstInternalObserver final : public ControlledInternalObserver {
 public:
  using ControlledInternalObserver::ControlledInternalObserver;

  void Next(v8::Local<v8::Value> value) override {
    ResolveAndUnsubscribe(value);
  }
  void Complete() override { RejectWithRangeError(); }
};

// The internal observer of last().
class OperatorLastInternalObserver final : public PromiseInternalObserver {
 public:
  using PromiseInternalObserver::PromiseInternalObserver;

  void Next(v8::Local<v8::Value> value) override {
    last_value_.Reset(v8::Isolate::GetCurrent(), value);
  }
  void Complete() override {
    if (last_value_.IsEmpty()) {
      RejectWithRangeError();
      return;
    }
    Resolve(last_value_.Get(v8::Isolate::GetCurrent()));
  }

  void Trace(cppgc::Visitor* visitor) const override {
    visitor->Trace(last_value_);
    PromiseInternalObserver::Trace(visitor);
  }

 private:
  // Empty until the first value comes.
  v8::TracedReference<v8::Value> last_value_;
};

// The internal observer of some(), every() and find(): the predicate's
// result, converted to a boolean, gives the answer once it is true for some()
// and find(), whose answer is the value, or false for every().
class OperatorPredicateInternalObserver final
    : public ControlledInternalObserver {
 public:
  enum class Kind { kSome, kEvery, kFind };

  OperatorPredicateInternalObserver(
      bindings::ScriptPromiseResolver* resolver,
      AbortSignal::AlgorithmHandle* abort_algorithm_handle,
      AbortController* controller,
      ObservableCallback* predicate,
      ExecutionContext* script_state,
      Kind kind)
      : ControlledInternalObserver(resolver,
                                   abort_algorithm_handle,
                                   controller,
                                   predicate,
                                   script_state),
        kind_(kind) {}

  void Next(v8::Local<v8::Value> value) override {
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    const std::optional<v8::Local<v8::Value>> result = InvokeCallback(value);
    if (!result) {
      return;
    }
    const bool matches = (*result)->BooleanValue(isolate);
    switch (kind_) {
      case Kind::kSome:
        if (matches) {
          ResolveAndUnsubscribe(v8::True(isolate));
        }
        return;
      case Kind::kEvery:
        if (!matches) {
          ResolveAndUnsubscribe(v8::False(isolate));
        }
        return;
      case Kind::kFind:
        if (matches) {
          ResolveAndUnsubscribe(value);
        }
        return;
    }
  }

  void Complete() override {
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    switch (kind_) {
      case Kind::kSome:
        Resolve(v8::False(isolate));
        return;
      case Kind::kEvery:
        Resolve(v8::True(isolate));
        return;
      case Kind::kFind:
        Resolve(v8::Undefined(isolate));
        return;
    }
  }

 private:
  const Kind kind_;
};

// The internal observer of reduce().
class OperatorReduceInternalObserver final : public ControlledInternalObserver {
 public:
  OperatorReduceInternalObserver(
      bindings::ScriptPromiseResolver* resolver,
      AbortSignal::AlgorithmHandle* abort_algorithm_handle,
      AbortController* controller,
      ObservableCallback* reducer,
      ExecutionContext* script_state,
      std::optional<v8::Local<v8::Value>> initial_value)
      : ControlledInternalObserver(resolver,
                                   abort_algorithm_handle,
                                   controller,
                                   reducer,
                                   script_state) {
    if (initial_value) {
      accumulator_.Reset(v8::Isolate::GetCurrent(), *initial_value);
    }
  }

  void Next(v8::Local<v8::Value> value) override {
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    // Without an initial value, the first value is the accumulator, and the
    // reducer first gets the second, with its index.
    if (accumulator_.IsEmpty()) [[unlikely]] {
      accumulator_.Reset(isolate, value);
      SkipIndex();
      return;
    }
    // The reducer's result replaces the accumulator once it returns, so that
    // a value that the reducer gave the source meanwhile is reduced with the
    // accumulator before, and its result is lost, as in Blink.
    const std::optional<v8::Local<v8::Value>> result =
        InvokeCallback(value, accumulator_.Get(isolate));
    if (result) {
      accumulator_.Reset(isolate, *result);
    }
  }

  void Complete() override {
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    if (!accumulator_.IsEmpty()) {
      Resolve(accumulator_.Get(isolate));
      return;
    }
    Reject(v8::Exception::TypeError(v8::String::NewFromUtf8Literal(
        isolate, "Reduce of empty array with no initial value")));
  }

  void Trace(cppgc::Visitor* visitor) const override {
    visitor->Trace(accumulator_);
    ControlledInternalObserver::Trace(visitor);
  }

 private:
  // Empty until it has a value: the initial value, or else the first one.
  v8::TracedReference<v8::Value> accumulator_;
};

// Subscribes `observable` with `observer` in the realm of `script_state`,
// with `signal`, unless the promise's signal had aborted already, and gives
// the promise.
v8::Local<v8::Promise> SubscribeForPromise(Observable* observable,
                                           ExecutionContext* script_state,
                                           const OperatorPromise& promise,
                                           ObservableInternalObserver* observer,
                                           AbortSignal* signal) {
  if (!promise.aborted) {
    observable->SubscribeWithNativeObserver(script_state, observer, signal);
  }
  return promise.resolver->Promise(v8::Isolate::GetCurrent());
}

// some(), every() and find().
v8::Local<v8::Promise> PredicateOperator(
    Observable* observable,
    v8::Local<v8::Function> predicate,
    const bindings::SubscribeOptions& options,
    OperatorPredicateInternalObserver::Kind kind) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  ExecutionContext* const script_state = &ExecutionContext::OfReceiver();
  AbortController* const controller = AbortController::Create();
  AbortSignal* const signal =
      SignalOfOperator(controller, options.signal.value_or(nullptr));
  const OperatorPromise promise = CreateOperatorPromise(isolate, signal);
  return SubscribeForPromise(
      observable, script_state, promise,
      bindings::MakeGarbageCollected<OperatorPredicateInternalObserver>(
          promise.resolver, promise.abort_algorithm_handle, controller,
          bindings::MakeGarbageCollected<ObservableCallback>(isolate,
                                                             predicate),
          script_state, kind),
      signal);
}

}  // namespace

v8::Local<v8::Promise> Observable::ToArray(
    const bindings::SubscribeOptions& options) {
  ExecutionContext* const script_state = &ExecutionContext::OfReceiver();
  AbortSignal* const signal = options.signal.value_or(nullptr);
  const OperatorPromise promise =
      CreateOperatorPromise(v8::Isolate::GetCurrent(), signal);
  return SubscribeForPromise(
      this, script_state, promise,
      bindings::MakeGarbageCollected<ToArrayInternalObserver>(
          promise.resolver, promise.abort_algorithm_handle, script_state),
      signal);
}

v8::Local<v8::Promise> Observable::ForEach(
    v8::Local<v8::Function> callback,
    const bindings::SubscribeOptions& options) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  ExecutionContext* const script_state = &ExecutionContext::OfReceiver();
  AbortController* const controller = AbortController::Create();
  AbortSignal* const signal =
      SignalOfOperator(controller, options.signal.value_or(nullptr));
  const OperatorPromise promise = CreateOperatorPromise(isolate, signal);
  return SubscribeForPromise(
      this, script_state, promise,
      bindings::MakeGarbageCollected<OperatorForEachInternalObserver>(
          promise.resolver, promise.abort_algorithm_handle, controller,
          bindings::MakeGarbageCollected<ObservableCallback>(isolate, callback),
          script_state),
      signal);
}

v8::Local<v8::Promise> Observable::First(
    const bindings::SubscribeOptions& options) {
  AbortController* const controller = AbortController::Create();
  AbortSignal* const signal =
      SignalOfOperator(controller, options.signal.value_or(nullptr));
  const OperatorPromise promise =
      CreateOperatorPromise(v8::Isolate::GetCurrent(), signal);
  return SubscribeForPromise(
      this, &ExecutionContext::OfReceiver(), promise,
      bindings::MakeGarbageCollected<OperatorFirstInternalObserver>(
          promise.resolver, promise.abort_algorithm_handle, controller, nullptr,
          nullptr),
      signal);
}

v8::Local<v8::Promise> Observable::Last(
    const bindings::SubscribeOptions& options) {
  AbortSignal* const signal = options.signal.value_or(nullptr);
  const OperatorPromise promise =
      CreateOperatorPromise(v8::Isolate::GetCurrent(), signal);
  return SubscribeForPromise(
      this, &ExecutionContext::OfReceiver(), promise,
      bindings::MakeGarbageCollected<OperatorLastInternalObserver>(
          promise.resolver, promise.abort_algorithm_handle),
      signal);
}

v8::Local<v8::Promise> Observable::Some(
    v8::Local<v8::Function> predicate,
    const bindings::SubscribeOptions& options) {
  return PredicateOperator(this, predicate, options,
                           OperatorPredicateInternalObserver::Kind::kSome);
}

v8::Local<v8::Promise> Observable::Every(
    v8::Local<v8::Function> predicate,
    const bindings::SubscribeOptions& options) {
  return PredicateOperator(this, predicate, options,
                           OperatorPredicateInternalObserver::Kind::kEvery);
}

v8::Local<v8::Promise> Observable::Find(
    v8::Local<v8::Function> predicate,
    const bindings::SubscribeOptions& options) {
  return PredicateOperator(this, predicate, options,
                           OperatorPredicateInternalObserver::Kind::kFind);
}

v8::Local<v8::Promise> Observable::Reduce(
    v8::Local<v8::Function> reducer,
    const std::optional<v8::Local<v8::Value>>& initial_value,
    const bindings::SubscribeOptions& options) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  ExecutionContext* const script_state = &ExecutionContext::OfReceiver();
  AbortController* const controller = AbortController::Create();
  AbortSignal* const signal =
      SignalOfOperator(controller, options.signal.value_or(nullptr));
  const OperatorPromise promise = CreateOperatorPromise(isolate, signal);
  return SubscribeForPromise(
      this, script_state, promise,
      bindings::MakeGarbageCollected<OperatorReduceInternalObserver>(
          promise.resolver, promise.abort_algorithm_handle, controller,
          bindings::MakeGarbageCollected<ObservableCallback>(isolate, reducer),
          script_state, initial_value),
      signal);
}

}  // namespace mitto
