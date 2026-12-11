// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The Observable standard's Subscriber, as Blink's: one subscription of an
// Observable, which its producer gives values, an error or its completion,
// and which hands them to its internal observers, one for each subscribe()
// that joined it while it was active. It ends when its producer completes or
// errors, or when the signals of all its observers have aborted: it then
// aborts its own signal, and runs its teardowns, the last added first.
//
// Each observer's signal holds its abort algorithm weakly, as Blink's does
// (abort_signal.h), so that a subscription that no script reaches goes.
//
// Upstream: third_party/blink/renderer/core/dom/subscriber.h
// Upstream: third_party/blink/renderer/core/dom/subscriber.cc

#ifndef MITTO_DOM_SUBSCRIBER_H_
#define MITTO_DOM_SUBSCRIBER_H_

#include <optional>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/abort_signal.h"
#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-value.h"

namespace mitto {

class AbortController;
class ExecutionContext;
class ObservableCallback;
class ObservableInternalObserver;

class Subscriber final : public bindings::ScriptWrappable {
 public:
  // Blink's constructor, which Observable calls: a subscription of `observer`
  // in the realm of `script_state`, whose context is valid, which `signal`,
  // if given, unsubscribes, or closes at once if it has aborted.
  static Subscriber* Create(ExecutionContext* script_state,
                            ObservableInternalObserver* observer,
                            AbortSignal* signal);

  explicit Subscriber(AbortController* subscription_controller);
  ~Subscriber() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface, whose ScriptState is the receiver's realm.
  void Next(v8::Local<v8::Value> value);
  void Error(v8::Local<v8::Value> error);
  void Complete();
  void AddTeardown(v8::Local<v8::Function> teardown);
  bool Active() const { return active_; }
  AbortSignal* Signal() const;

  // error() and complete() as the Page calls them, in the realm of
  // `script_state`.
  void Error(ExecutionContext* script_state, v8::Local<v8::Value> error);
  void Complete(ExecutionContext* script_state);
  // addTeardown() with a callback that the Page made, as finally() adds the
  // same one to each of its subscriptions.
  void AddTeardown(ObservableCallback* teardown);

  // Adds `observer` of another subscribe() to this active subscription, which
  // `signal`, if given, unsubscribes, or does nothing if it has aborted.
  void RegisterNewObserver(ExecutionContext* script_state,
                           ObservableInternalObserver* observer,
                           AbortSignal* signal);

 private:
  class ConsumerAbortSubscriptionAlgorithm;

  // Watches `signal` of `observer`, as the constructor and
  // RegisterNewObserver() do once it has been added.
  void AddConsumerAbortAlgorithm(ExecutionContext* script_state,
                                 ObservableInternalObserver* observer,
                                 AbortSignal* signal);

  // The signal of `associated_observer` aborted with `abort_reason`: it no
  // longer gets values, and the subscription closes once no observer is left.
  // Nothing once the subscription has closed.
  void ConsumerUnsubscribe(ExecutionContext* script_state,
                           ObservableInternalObserver* associated_observer,
                           v8::Local<v8::Value> abort_reason);

  // Closes the subscription, aborting its signal with `abort_reason`, or an
  // AbortError without one, then runs its teardowns. Nothing once it has
  // closed, which a teardown or an abort listener may have done meanwhile.
  void CloseSubscription(ExecutionContext* script_state,
                         std::optional<v8::Local<v8::Value>> abort_reason);

  // The observers that get what the producer gives.
  HeapVector<ObservableInternalObserver> internal_observers_;
  // For each of them that has a signal, the handle that keeps its abort
  // algorithm, which the signal holds only weakly.
  HeapVector<AbortSignal::AlgorithmHandle> consumer_abort_algorithms_;
  // True until complete() or error(), or until the last observer's signal
  // aborts.
  bool active_ = true;
  // Aborted as the subscription closes. Its signal is `signal`.
  const cppgc::Member<AbortController> subscription_controller_;
  HeapVector<ObservableCallback> teardown_callbacks_;
};

}  // namespace mitto

#endif  // MITTO_DOM_SUBSCRIBER_H_
