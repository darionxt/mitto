// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/dom/subscriber.cc

#include "mitto/dom/subscriber.h"

#include <stddef.h>

#include <optional>
#include <vector>

#include "base/check.h"
#include "mitto/bindings/v8_subscriber.h"
#include "mitto/dom/abort_controller.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/observable_callback.h"
#include "mitto/dom/observable_internal_observer.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// The items of `list` as they are now, held while script that may change the
// list runs, as Blink iterates over a copy of its HeapVector.
template <typename T>
std::vector<cppgc::Persistent<T>> HeldCopy(const HeapVector<T>& list) {
  std::vector<cppgc::Persistent<T>> copy;
  copy.reserve(list.size());
  for (size_t i = 0; i < list.size(); ++i) {
    copy.emplace_back(list[i]);
  }
  return copy;
}

}  // namespace

// What an observer's signal does as it aborts: the observer unsubscribes.
class Subscriber::ConsumerAbortSubscriptionAlgorithm final
    : public AbortSignal::Algorithm {
 public:
  ConsumerAbortSubscriptionAlgorithm(Subscriber* subscriber,
                                     ObservableInternalObserver* observer,
                                     AbortSignal* signal,
                                     ExecutionContext* script_state)
      : subscriber_(subscriber),
        associated_observer_(observer),
        signal_(signal),
        script_state_(script_state) {}
  ~ConsumerAbortSubscriptionAlgorithm() override = default;

  void Run() override {
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    const v8::HandleScope handle_scope(isolate);
    subscriber_->ConsumerUnsubscribe(
        script_state_.Get(), associated_observer_.Get(), signal_->Reason());
  }

  void Trace(cppgc::Visitor* visitor) const override {
    visitor->Trace(subscriber_);
    visitor->Trace(associated_observer_);
    visitor->Trace(signal_);
    visitor->Trace(script_state_);
    AbortSignal::Algorithm::Trace(visitor);
  }

  ObservableInternalObserver* associated_observer() const {
    return associated_observer_.Get();
  }

 private:
  const cppgc::Member<Subscriber> subscriber_;
  // The observer that subscribed with `signal_`, which leaves as it aborts.
  const cppgc::Member<ObservableInternalObserver> associated_observer_;
  const cppgc::Member<AbortSignal> signal_;
  const cppgc::WeakMember<ExecutionContext> script_state_;
};

// static
Subscriber* Subscriber::Create(ExecutionContext* script_state,
                               ObservableInternalObserver* observer,
                               AbortSignal* signal) {
  Subscriber* const subscriber =
      bindings::MakeGarbageCollected<Subscriber>(AbortController::Create());
  subscriber->internal_observers_.push_back(observer);
  // A signal given unsubscribes the observer as it aborts, which an aborted
  // one does at once.
  if (signal) {
    if (signal->Aborted()) {
      subscriber->internal_observers_.pop_back();
      subscriber->CloseSubscription(script_state, signal->Reason());
    } else {
      subscriber->AddConsumerAbortAlgorithm(script_state, observer, signal);
    }
  }
  return subscriber;
}

Subscriber::Subscriber(AbortController* subscription_controller)
    : subscription_controller_(subscription_controller) {}

Subscriber::~Subscriber() = default;

const bindings::WrapperTypeInfo* Subscriber::GetWrapperTypeInfo() const {
  return &bindings::V8Subscriber::kWrapperTypeInfo;
}

void Subscriber::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(internal_observers_);
  visitor->Trace(consumer_abort_algorithms_);
  visitor->Trace(subscription_controller_);
  visitor->Trace(teardown_callbacks_);
}

void Subscriber::Next(v8::Local<v8::Value> value) {
  if (!active_) {
    return;
  }
  // Each observer, of those there were before any ran: one's next steps may
  // unsubscribe another, which still gets this value, as Blink iterates over a
  // copy of the list.
  const std::vector<cppgc::Persistent<ObservableInternalObserver>> observers =
      HeldCopy(internal_observers_);
  for (const cppgc::Persistent<ObservableInternalObserver>& observer :
       observers) {
    observer->Next(value);
  }
}

void Subscriber::Error(v8::Local<v8::Value> error) {
  Error(&ExecutionContext::OfReceiver(), error);
}

void Subscriber::Complete() {
  Complete(&ExecutionContext::OfReceiver());
}

void Subscriber::Complete(ExecutionContext* script_state) {
  if (!active_) {
    return;
  }
  // The subscription closes first, so that no observer's callback runs again,
  // even from within another's.
  CloseSubscription(script_state, std::nullopt);
  const std::vector<cppgc::Persistent<ObservableInternalObserver>> observers =
      HeldCopy(internal_observers_);
  for (const cppgc::Persistent<ObservableInternalObserver>& observer :
       observers) {
    observer->Complete();
  }
}

void Subscriber::Error(ExecutionContext* script_state,
                       v8::Local<v8::Value> error) {
  // An error once the subscription has closed is reported, while the realm's
  // context is valid, as "report the exception" needs it to be.
  if (!active_) {
    ReportObservableError(script_state, error);
    return;
  }
  CloseSubscription(script_state, error);
  const std::vector<cppgc::Persistent<ObservableInternalObserver>> observers =
      HeldCopy(internal_observers_);
  for (const cppgc::Persistent<ObservableInternalObserver>& observer :
       observers) {
    observer->Error(script_state, error);
  }
}

void Subscriber::AddTeardown(v8::Local<v8::Function> teardown) {
  AddTeardown(bindings::MakeGarbageCollected<ObservableCallback>(
      v8::Isolate::GetCurrent(), teardown));
}

void Subscriber::AddTeardown(ObservableCallback* teardown) {
  if (active_) {
    teardown_callbacks_.push_back(teardown);
    return;
  }
  // One added once the subscription has closed would never run otherwise.
  teardown->InvokeAndReportException(v8::Isolate::GetCurrent());
}

AbortSignal* Subscriber::Signal() const {
  return subscription_controller_->Signal();
}

void Subscriber::RegisterNewObserver(ExecutionContext* script_state,
                                     ObservableInternalObserver* observer,
                                     AbortSignal* signal) {
  // Only an active subscription, which its first observer made, takes more.
  CHECK(!internal_observers_.empty());
  internal_observers_.push_back(observer);
  if (!signal) {
    return;
  }
  if (signal->Aborted()) {
    internal_observers_.pop_back();
    return;
  }
  AddConsumerAbortAlgorithm(script_state, observer, signal);
}

void Subscriber::AddConsumerAbortAlgorithm(ExecutionContext* script_state,
                                           ObservableInternalObserver* observer,
                                           AbortSignal* signal) {
  // The handle keeps the algorithm while the subscription does, and none comes
  // from a signal that can no longer abort.
  if (AbortSignal::AlgorithmHandle* const handle = signal->AddWeakAlgorithm(
          bindings::MakeGarbageCollected<ConsumerAbortSubscriptionAlgorithm>(
              this, observer, signal, script_state))) {
    consumer_abort_algorithms_.push_back(handle);
  }
}

void Subscriber::ConsumerUnsubscribe(
    ExecutionContext* script_state,
    ObservableInternalObserver* associated_observer,
    v8::Local<v8::Value> abort_reason) {
  // The producer may have closed the subscription first.
  if (!active_) {
    return;
  }
  // The algorithm has run, and its handle need not be kept.
  consumer_abort_algorithms_.EraseIf([&](AbortSignal::AlgorithmHandle* handle) {
    return static_cast<ConsumerAbortSubscriptionAlgorithm*>(handle->algorithm())
               ->associated_observer() == associated_observer;
  });
  // The observer no longer gets what the producer gives.
  bool removed = false;
  internal_observers_.EraseIf([&](ObservableInternalObserver* observer) {
    if (removed || observer != associated_observer) {
      return false;
    }
    removed = true;
    return true;
  });
  DCHECK(removed);
  if (internal_observers_.empty()) {
    CloseSubscription(script_state, abort_reason);
  }
}

void Subscriber::CloseSubscription(
    ExecutionContext* script_state,
    std::optional<v8::Local<v8::Value>> abort_reason) {
  // It may be called again from within: complete() closes it, which runs a
  // teardown or an abort listener, which aborts an observer's signal, whose
  // algorithm closes it.
  if (!active_) {
    return;
  }
  consumer_abort_algorithms_.clear();
  // No observer's callback runs again.
  active_ = false;
  // The signal aborts, which aborts the subscriptions that the producer made
  // with it upstream, and fires abort at it.
  CHECK(!subscription_controller_->Signal()->Aborted());
  subscription_controller_->Abort(abort_reason);
  // Then the teardowns run, the last added first. One that a teardown adds
  // runs at once, as the subscription has closed.
  const std::vector<cppgc::Persistent<ObservableCallback>> teardowns =
      HeldCopy(teardown_callbacks_);
  teardown_callbacks_.clear();
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  for (auto teardown = teardowns.rbegin(); teardown != teardowns.rend();
       ++teardown) {
    (*teardown)->InvokeAndReportException(isolate);
  }
}

}  // namespace mitto
