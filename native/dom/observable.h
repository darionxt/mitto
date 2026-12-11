// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The Observable standard's Observable, as Blink's: subscribe() runs its
// producer, the page's subscribe callback or the Page's own subscribe steps,
// with a new Subscriber, whose observer calls the callbacks given. While that
// subscription is active, a later subscribe() joins it instead of running the
// producer again. The Observable holds it weakly, so that once no script
// reaches it, the next subscribe() runs the producer anew.
//
// Observable.from() gives one whose subscribe steps are the Page's
// (observable_from.cc), and so do the operators that give an Observable
// (observable_operators.cc). Those that give a promise subscribe with an
// internal observer of their own, which settles it
// (observable_promise_operators.cc).
//
// Upstream: third_party/blink/renderer/core/dom/observable.h
// Upstream: third_party/blink/renderer/core/dom/observable.cc

#ifndef MITTO_DOM_OBSERVABLE_H_
#define MITTO_DOM_OBSERVABLE_H_

#include <cstdint>
#include <optional>

#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/script_wrappable.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-promise.h"
#include "v8/include/v8-value.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class AbortSignal;
class ExecutionContext;
class ObservableCallback;
class ObservableInternalObserver;
class Subscriber;

class Observable final : public bindings::ScriptWrappable {
 public:
  // The subscribe steps of an Observable that the Page makes, which Blink's
  // SubscribeDelegate gives in place of a page's subscribe callback: they get
  // each new Subscriber and the realm it was made in.
  class SubscribeDelegate : public cppgc::GarbageCollected<SubscribeDelegate> {
   public:
    virtual ~SubscribeDelegate();
    virtual void OnSubscribe(Subscriber* subscriber,
                             ExecutionContext* script_state) = 0;
    virtual void Trace(cppgc::Visitor* visitor) const;
  };

  static Observable* Create(v8::Local<v8::Function> callback);
  // Observable.from(): `value` itself if it is an Observable, or else one
  // that converts it, an async iterable, an iterable or a promise, on each
  // subscription. Throws a TypeError for anything else.
  static Observable* From(v8::Local<v8::Value> value,
                          bindings::ExceptionState& exception_state);
  // An Observable that never emits, as a Known Gap gives one.
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);

  // Exactly one of the two is given.
  Observable(ObservableCallback* subscribe_callback,
             SubscribeDelegate* subscribe_delegate);
  ~Observable() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface, whose ScriptState is the receiver's realm.
  void Subscribe(const bindings::ObserverCallbackOrObserver& observer,
                 const bindings::SubscribeOptions& options);

  // The operators that give an Observable, which on each subscription
  // subscribes to this one and gives on what it gives, as each changes it.
  Observable* TakeUntil(Observable* notifier);
  Observable* Map(v8::Local<v8::Function> mapper);
  Observable* Filter(v8::Local<v8::Function> predicate);
  Observable* Take(uint64_t number_to_take);
  Observable* Drop(uint64_t number_to_drop);
  Observable* FlatMap(v8::Local<v8::Function> mapper,
                      bindings::ExceptionState& exception_state);
  Observable* SwitchMap(v8::Local<v8::Function> mapper,
                        bindings::ExceptionState& exception_state);
  Observable* Inspect(
      const bindings::ObserverCallbackOrObservableInspector& inspect_observer);
  // catch(), which is a keyword in C++.
  Observable* CatchImpl(v8::Local<v8::Function> callback,
                        bindings::ExceptionState& exception_state);
  Observable* Finally(v8::Local<v8::Function> callback);

  // The operators that give a promise, made in the receiver's realm, which
  // each settles once the subscription that it makes gives the answer.
  v8::Local<v8::Promise> ToArray(const bindings::SubscribeOptions& options);
  v8::Local<v8::Promise> ForEach(v8::Local<v8::Function> callback,
                                 const bindings::SubscribeOptions& options);
  v8::Local<v8::Promise> First(const bindings::SubscribeOptions& options);
  v8::Local<v8::Promise> Last(const bindings::SubscribeOptions& options);
  v8::Local<v8::Promise> Some(v8::Local<v8::Function> predicate,
                              const bindings::SubscribeOptions& options);
  v8::Local<v8::Promise> Every(v8::Local<v8::Function> predicate,
                               const bindings::SubscribeOptions& options);
  v8::Local<v8::Promise> Find(v8::Local<v8::Function> predicate,
                              const bindings::SubscribeOptions& options);
  // Without an initial value, the first value is the accumulator.
  v8::Local<v8::Promise> Reduce(
      v8::Local<v8::Function> reducer,
      const std::optional<v8::Local<v8::Value>>& initial_value,
      const bindings::SubscribeOptions& options);

  // subscribe() with the Page's own `observer`, in the realm of
  // `script_state`, which `signal`, if given, unsubscribes.
  void SubscribeWithNativeObserver(ExecutionContext* script_state,
                                   ObservableInternalObserver* observer,
                                   AbortSignal* signal);

 private:
  // Subscribes `observer`, which does nothing once the context of
  // `script_state` is no longer valid.
  void SubscribeInternal(ExecutionContext* script_state,
                         ObservableInternalObserver* observer,
                         AbortSignal* signal);

  const cppgc::Member<ObservableCallback> subscribe_callback_;
  const cppgc::Member<SubscribeDelegate> subscribe_delegate_;
  // The latest subscription, which later ones join while it is active.
  cppgc::WeakMember<Subscriber> weak_subscriber_;
};

}  // namespace mitto

#endif  // MITTO_DOM_OBSERVABLE_H_
