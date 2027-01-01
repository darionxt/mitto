// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Observable.from(), as Blink's: the Observable of an Observable, an async
// iterable, an iterable or a promise, whose subscribe steps each subscription
// runs anew, getting a new iterator from the object it was given.
//
// Upstream: third_party/blink/renderer/core/dom/observable.cc

#include <string_view>
#include <tuple>

#include "base/check.h"
#include "mitto/bindings/exception_context.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/script_function.h"
#include "mitto/bindings/script_iterator.h"
#include "mitto/bindings/script_promise.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_observable.h"
#include "mitto/dom/abort_signal.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/observable.h"
#include "mitto/dom/observable_callback.h"
#include "mitto/dom/subscriber.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-promise.h"
#include "v8/include/v8-traced-handle.h"

namespace mitto {

namespace {

using bindings::ScriptIterator;

// Takes what `try_catch` caught, as Blink's TryRethrowScope::TakeException()
// does, so that it is no longer pending.
v8::Local<v8::Value> TakeException(v8::TryCatch& try_catch) {
  const v8::Local<v8::Value> exception = try_catch.Exception();
  try_catch.Reset();
  return exception;
}

v8::Local<v8::Value> CreateTypeError(v8::Isolate* isolate,
                                     std::string_view message) {
  return v8::Exception::TypeError(
      bindings::ToV8StringFromUtf8(isolate, message));
}

// Blink's ApplyContextToException(), which changes only an object's message.
void ApplyFromContext(v8::Isolate* isolate,
                      v8::Local<v8::Value> exception,
                      std::string_view property_name) {
  if (exception->IsObject()) {
    bindings::ApplyContextToException(isolate, exception.As<v8::Object>(),
                                      v8::ExceptionContext::kOperation,
                                      "Observable", property_name);
  }
}

// This delegate is used by the `Observer#from()` operator, in the case where
// the given `any` value is a `Promise`. It simply utilizes the promise's
// then/catch handlers to pipe the corresponding fulfilled/rejection value to
// the Observable in a one-shot manner.
class OperatorFromPromiseSubscribeDelegate final
    : public Observable::SubscribeDelegate {
 public:
  OperatorFromPromiseSubscribeDelegate(v8::Isolate* isolate,
                                       v8::Local<v8::Promise> promise)
      : promise_(isolate, promise) {}

  void OnSubscribe(Subscriber* subscriber,
                   ExecutionContext* script_state) override {
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    v8::Local<v8::Context> context;
    if (!ValidContextOf(isolate, script_state).ToLocal(&context)) {
      return;
    }
    // The reactions, and the promise that then() gives, are of the realm of
    // `script_state`, as Blink's ScriptPromise::Then() makes them.
    const bindings::ReceiverRealmScope realm(isolate, context);
    std::ignore = bindings::PromiseThen(
        isolate, promise_.Get(isolate),
        bindings::MakeGarbageCollected<ObservablePromiseResolverFunction>(
            subscriber, script_state,
            ObservablePromiseResolverFunction::ResolveType::kFulfill),
        bindings::MakeGarbageCollected<ObservablePromiseResolverFunction>(
            subscriber, script_state,
            ObservablePromiseResolverFunction::ResolveType::kReject));
  }

  void Trace(cppgc::Visitor* visitor) const override {
    visitor->Trace(promise_);
    Observable::SubscribeDelegate::Trace(visitor);
  }

 private:
  class ObservablePromiseResolverFunction final
      : public bindings::ScriptFunction {
   public:
    enum class ResolveType { kFulfill, kReject };

    ObservablePromiseResolverFunction(Subscriber* subscriber,
                                      ExecutionContext* script_state,
                                      ResolveType type)
        : subscriber_(subscriber), script_state_(script_state), type_(type) {
      CHECK(subscriber_);
    }

    v8::Local<v8::Value> Call(v8::Isolate* isolate,
                              v8::Local<v8::Value> value) override {
      if (type_ == ResolveType::kFulfill) {
        subscriber_->Next(value);
        subscriber_->Complete(script_state_.Get());
      } else {
        subscriber_->Error(script_state_.Get(), value);
      }
      return {};
    }

    void Trace(cppgc::Visitor* visitor) const override {
      visitor->Trace(subscriber_);
      visitor->Trace(script_state_);
      bindings::ScriptFunction::Trace(visitor);
    }

   private:
    const cppgc::Member<Subscriber> subscriber_;
    // The realm that the reaction runs in, Blink's ScriptState of the current
    // realm when it is called.
    const cppgc::WeakMember<ExecutionContext> script_state_;
    const ResolveType type_;
  };

  const v8::TracedReference<v8::Promise> promise_;
};

// This delegate is used by the `Observer#from()` operator, in the case where
// the given `any` value is an async iterable. In that case, we store the async
// iterable in `this` delegate, and upon subscription, push to the subscriber
// all of the async iterable's resolved values, once the internal promises are
// reacted to.
class OperatorFromAsyncIterableSubscribeDelegate final
    : public Observable::SubscribeDelegate {
 public:
  // Upon construction of `this`, we know that `async_iterable` is a valid
  // object that implements the async iterable protocol, however:
  //   1. We don't assert that here, because it has script-observable
  //      consequences that shouldn't be invoked just for assertion/sanity
  //      purposes.
  //   2. In `OnSubscribe()` we still have to confirm that fact, because in
  //      between the constructor and `OnSubscribe()` running, that could have
  //      changed.
  OperatorFromAsyncIterableSubscribeDelegate(
      v8::Isolate* isolate,
      v8::Local<v8::Object> async_iterable)
      : async_iterable_(isolate, async_iterable) {}

  // "Return a new Observable whose subscribe callback is an algorithm that
  // takes a Subscriber |subscriber| and does the following:"
  void OnSubscribe(Subscriber* subscriber,
                   ExecutionContext* script_state) override {
    if (subscriber->Signal()->Aborted()) {
      return;
    }
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    v8::Local<v8::Context> context;
    if (!ValidContextOf(isolate, script_state).ToLocal(&context)) {
      return;
    }

    // The runner is never owned by `this`, since the lifetime of `this` is too
    // long. Instead, we just create it now and leave it alone. This ties the
    // ownership to the underlying iterator that produces values. Specifically,
    // `SubscriptionRunner::next_promise_` is kept alive by the script that owns
    // the resolver. Until its first reaction holds it, the stack does.
    const cppgc::Persistent<SubscriptionRunner> runner =
        bindings::MakeGarbageCollected<SubscriptionRunner>(subscriber,
                                                           script_state);
    runner->Start(isolate, context, async_iterable_.Get(isolate));
  }

  void Trace(cppgc::Visitor* visitor) const override {
    visitor->Trace(async_iterable_);
    Observable::SubscribeDelegate::Trace(visitor);
  }

 private:
  // An instance of this class gets created for every single call of
  // `OperatorFromAsyncIterableSubscribeDelegate::OnSubscribe()`, and is
  // responsible for managing each subscription. That's because each
  // subscription must grab a brand new iterator off of `async_iterable_` and
  // run it to completion, which `SubscriptionRunner` is responsible for.
  //
  // See documentation above its instantiation for ownership details.
  class SubscriptionRunner final : public AbortSignal::Algorithm {
   public:
    SubscriptionRunner(Subscriber* subscriber, ExecutionContext* script_state)
        : subscriber_(subscriber), script_state_(script_state) {
      CHECK(subscriber_);
    }

    // Blink's constructor of the runner, in `context`, that of
    // `script_state_`.
    void Start(v8::Isolate* isolate,
               v8::Local<v8::Context> context,
               v8::Local<v8::Object> v8_async_iterable) {
      Subscriber* const subscriber = subscriber_.Get();
      const bindings::ReceiverRealmScope realm(isolate, context);
      v8::TryCatch try_catch(isolate);

      // "Let |iteratorRecord| be GetIterator(value, async)."
      //
      // This invokes script, so we have to check if there was an exception. In
      // all of the exception-throwing cases in this method, we always catch the
      // exception, clear it, and report it properly through `subscriber`.
      iterator_ = ScriptIterator::FromIterable(isolate, v8_async_iterable,
                                               ScriptIterator::Kind::kAsync);

      // "If |iteratorRecord| is a throw completion, then run |subscriber|'s
      // error() method, given |iteratorRecord|'s [[Value]]."
      if (try_catch.HasCaught()) {
        // A worker's forced termination unwinds, with nothing more run.
        if (!try_catch.CanContinue()) {
          return;
        }
        // Don't ApplyContextToException(), because FromIterable() might return
        // a user-defined exception, which we shouldn't modify.
        subscriber->Error(script_state_.Get(), TakeException(try_catch));
        return;
      }

      // Note that it's possible for `iterator_.IsNull()` to be true here, and
      // we have to handle it appropriately. Here's why:
      //
      // ECMAScript's `GetIterator(value, async)` throws a TypeError when it
      // fails to find both a %Symbol.asyncIterator% or fallback
      // %Symbol.iterator% implementation on the object to convert. However,
      // this implementation of it does not throw an exception in this case, to
      // allow for callers to specify alternate behavior in the case where the
      // object simply doesn't implement the protocols. However, Observables
      // have no alternate behavior, so we treat the `IsNull()` case the same
      // as the error-throwing case.
      if (iterator_.IsNull()) {
        // The object failed to convert to an async or sync iterable.
        subscriber->Error(script_state_.Get(),
                          CreateTypeError(isolate, "Object must be iterable"));
        return;
      }

      // This happens if `ScriptIterator::FromIterable()`, which runs script,
      // aborts the subscription. In that case, we respect the abort and leave
      // the iterator alone.
      if (subscriber->Signal()->Aborted()) {
        return;
      }

      abort_algorithm_handle_ = subscriber->Signal()->AddWeakAlgorithm(this);

      // "Run |nextAlgorithm| given |subscriber| and |iteratorRecord|."
      GetNextValue(isolate);
    }

    // "Let |nextAlgorithm| be the following steps, given a Subscriber
    // |subscriber| and an Iterator Record |iteratorRecord|:"
    void GetNextValue(v8::Isolate* isolate) {
      Subscriber* const subscriber = subscriber_.Get();
      // This can happen when the subscription is aborted in between async
      // values being emitted. The Promise resulting from the previous iteration
      // eventually resolves, but we ensure not to retrieve the value *after
      // that* with this check.
      if (subscriber->Signal()->Aborted()) {
        return;
      }
      DCHECK(!iterator_.IsNull());
      v8::Local<v8::Context> context;
      if (!ValidContextOf(isolate, script_state_.Get()).ToLocal(&context)) {
        return;
      }
      const bindings::ReceiverRealmScope realm(isolate, context);

      // "Let |nextRecord| be IteratorNext(|iteratorRecord|)."
      v8::TryCatch try_catch(isolate);
      const bool is_done_because_exception_was_thrown =
          !iterator_.Next(isolate);

      // "If |nextRecord| is a throw completion:"
      v8::Local<v8::Promise> next_promise;
      if (try_catch.HasCaught()) {
        // Assert: |iteratorRecord|'s [[Done]] is true.
        CHECK(is_done_because_exception_was_thrown);
        // A worker's forced termination unwinds, with no promise made for it.
        if (!try_catch.CanContinue()) {
          return;
        }

        const v8::Local<v8::Value> exception = TakeException(try_catch);
        // Set |nextPromise| to a promise rejected with |nextRecord|'s
        // [[Value]].
        ApplyFromContext(isolate, exception, "from");
        // Reading the error's message may have run the page's script, which
        // termination may have stopped.
        if (isolate->IsExecutionTerminating()) {
          return;
        }
        next_promise = bindings::RejectedPromise(isolate, exception);
      } else {
        // "Otherwise, if |nextRecord| is normal completion, then set
        // |nextPromise| to a promise resolved with |nextRecord|'s [[Value]].
        next_promise = bindings::PromiseResolve(
            isolate, iterator_.GetValue(isolate).ToLocalChecked());
      }

      // "React to |nextPromise|:"
      //
      // See continued documentation in
      // `AsyncIteratorNextResolverFunction::Call()`.
      std::ignore = bindings::PromiseThen(
          isolate, next_promise,
          bindings::MakeGarbageCollected<AsyncIteratorNextResolverFunction>(
              this, AsyncIteratorNextResolverFunction::ResolveType::kFulfill),
          bindings::MakeGarbageCollected<AsyncIteratorNextResolverFunction>(
              this, AsyncIteratorNextResolverFunction::ResolveType::kReject));
      next_promise_.Reset(isolate, next_promise);
    }

    void ClearAbortAlgorithm() {
      subscriber_->Signal()->RemoveWeakAlgorithm(abort_algorithm_handle_);
      abort_algorithm_handle_ = nullptr;
    }

    Subscriber* subscriber() const { return subscriber_.Get(); }
    ExecutionContext* script_state() const { return script_state_.Get(); }

    // This is the abort algorithm that runs when the relevant subscription is
    // aborted. It's responsible for running ECMAScript's AsyncIteratorClose()
    // abstract algorithm on `SubscriptionRunner::iterator_`, which invokes the
    // `return()` method on the iterator if one such exists, to indicate to the
    // underlying object that the consumer is terminating its consumption of
    // values before exhaustion.
    void Run() override {
      // The abort algorithm is only set up once the `iterator_` is established.
      DCHECK(!iterator_.IsNull());
      v8::Isolate* const isolate = v8::Isolate::GetCurrent();
      v8::Local<v8::Context> context;
      if (!ValidContextOf(isolate, script_state_.Get()).ToLocal(&context)) {
        return;
      }
      std::ignore = iterator_.CloseAsync(
          isolate, context,
          {.class_name = "Observable", .property_name = "from"},
          subscriber_->Signal()->Reason());
    }

    void Trace(cppgc::Visitor* visitor) const override {
      visitor->Trace(abort_algorithm_handle_);
      visitor->Trace(subscriber_);
      visitor->Trace(script_state_);
      visitor->Trace(iterator_);
      visitor->Trace(next_promise_);
      AbortSignal::Algorithm::Trace(visitor);
    }

   private:
    // The handle associated with the algorithm that runs in response to the
    // consumer aborting the subscription. Initialized in Start(), and used to
    // "remove" the algorithm from the signal in the case where the iterable
    // becomes exhausted before the signal is aborted.
    cppgc::Member<AbortSignal::AlgorithmHandle> abort_algorithm_handle_;
    // The specific `Subscriber` that `this` will push values to from
    // `iterator_`, as they are asynchronously emitted.
    const cppgc::Member<Subscriber> subscriber_;
    const cppgc::WeakMember<ExecutionContext> script_state_;
    // The `ScriptIterator` that this subscription is associated with. Per the
    // Observable specification's conversion semantics, each subscription from
    // an Observable that was created from an async iterable, will be
    // associated with a new "Iterator Record" grabbed from invoking the
    // @@asyncIterator on the underlying async iterable object. This member
    // represents the |iteratorRecord| variable.
    ScriptIterator iterator_;
    // Represents the |nextPromise| variable in the Observable specification's
    // conversion algorithm. It is obtained by wrapping the latest value
    // returned by the above member's `Next()` method, and is reset each time it
    // resolves.
    v8::TracedReference<v8::Promise> next_promise_;
  };

  class AsyncIteratorNextResolverFunction final
      : public bindings::ScriptFunction {
   public:
    enum class ResolveType { kFulfill, kReject };

    AsyncIteratorNextResolverFunction(SubscriptionRunner* delegate,
                                      ResolveType type)
        : delegate_(delegate), type_(type) {
      CHECK(delegate_);
    }

    v8::Local<v8::Value> Call(v8::Isolate* isolate,
                              v8::Local<v8::Value> value) override {
      Subscriber* const subscriber = delegate_->subscriber();
      ExecutionContext* const script_state = delegate_->script_state();
      if (type_ == ResolveType::kReject) {
        // If |nextPromise| was rejected with reason |r|, then run
        // |subscriber|'s error() method, given |r|.
        delegate_->ClearAbortAlgorithm();
        subscriber->Error(script_state, value);
        return {};
      }

      // "If |nextPromise| was fulfilled with value |iteratorResult|, then:

      // "If Type(|iteratorResult|) is not Object, then run |subscriber|'s
      // error() method with a TypeError and abort these steps.
      if (!value->IsObject()) {
        const v8::Local<v8::Value> type_error = CreateTypeError(
            isolate, "Expected next() Promise to resolve to an Object");
        delegate_->ClearAbortAlgorithm();
        subscriber->Error(script_state, type_error);
        return {};
      }

      const v8::Local<v8::Context> context = isolate->GetCurrentContext();
      v8::TryCatch try_catch(isolate);
      const v8::Local<v8::Object> iterator_result = value.As<v8::Object>();

      // "Let done be IteratorComplete(|iteratorResult|)."
      v8::Local<v8::Value> done;
      // "If done is a throw completion, then run subscriber's error() method
      // with |done|'s [[Value]] and abort these steps."
      if (!iterator_result
               ->Get(context, bindings::ToV8StringFromUtf8(isolate, "done"))
               .ToLocal(&done)) {
        if (!try_catch.CanContinue()) {
          return {};
        }
        const v8::Local<v8::Value> exception = TakeException(try_catch);
        delegate_->ClearAbortAlgorithm();
        subscriber->Error(script_state, exception);
        return {};
      }

      // "Otherwise, if done's [[Value]] is true, then run subscriber's
      // complete() and abort these steps."
      if (done->BooleanValue(isolate)) {
        delegate_->ClearAbortAlgorithm();
        subscriber->Complete(script_state);
        return {};
      }

      // "Let value be IteratorValue(|iteratorResult|)."
      v8::Local<v8::Value> next_value;
      // "If value is a throw completion, then run subscriber's error() method
      // with |value|'s [[Value]] and abort these steps."
      if (!iterator_result
               ->Get(context, bindings::ToV8StringFromUtf8(isolate, "value"))
               .ToLocal(&next_value)) {
        if (!try_catch.CanContinue()) {
          return {};
        }
        const v8::Local<v8::Value> exception = TakeException(try_catch);
        delegate_->ClearAbortAlgorithm();
        subscriber->Error(script_state, exception);
        return {};
      }

      // "Run subscriber's next() method, given value's [[Value]]."
      subscriber->Next(next_value);

      // Run |nextAlgorithm|, given |subscriber| and |iteratorRecord|.
      delegate_->GetNextValue(isolate);
      return {};
    }

    void Trace(cppgc::Visitor* visitor) const override {
      visitor->Trace(delegate_);
      bindings::ScriptFunction::Trace(visitor);
    }

   private:
    const cppgc::Member<SubscriptionRunner> delegate_;
    const ResolveType type_;
  };

  // The iterable that `this` pushes values from, for each subscription.
  const v8::TracedReference<v8::Object> async_iterable_;
};

// This delegate is used by the `Observer#from()` operator, in the case where
// the given `any` value is an iterable. In that case, we store the iterable in
// `this` delegate, and upon subscription, synchronously push to the subscriber
// all of the iterable's values.
class OperatorFromIterableSubscribeDelegate final
    : public Observable::SubscribeDelegate {
 public:
  // Upon construction of `this`, we know that `iterable` is a valid object that
  // implements the iterable protocol, however:
  //   1. We don't assert that here, because it has script-observable
  //      consequences that shouldn't be invoked just for assertion/sanity
  //      purposes.
  //   2. In `OnSubscribe()` we still have to confirm that fact, because in
  //      between the constructor and `OnSubscribe()` running, that could have
  //      changed.
  OperatorFromIterableSubscribeDelegate(v8::Isolate* isolate,
                                        v8::Local<v8::Object> iterable)
      : iterable_(isolate, iterable) {}

  void OnSubscribe(Subscriber* subscriber,
                   ExecutionContext* script_state) override {
    if (subscriber->Signal()->Aborted()) {
      return;
    }
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    v8::Local<v8::Context> context;
    if (!ValidContextOf(isolate, script_state).ToLocal(&context)) {
      return;
    }
    // Held while it runs, as Blink's stack holds it in its constructor.
    const cppgc::Persistent<SubscriptionRunner> runner =
        bindings::MakeGarbageCollected<SubscriptionRunner>(subscriber,
                                                           script_state);
    runner->Start(isolate, context, iterable_.Get(isolate), subscriber);
  }

  void Trace(cppgc::Visitor* visitor) const override {
    visitor->Trace(iterable_);
    Observable::SubscribeDelegate::Trace(visitor);
  }

 private:
  class SubscriptionRunner final : public AbortSignal::Algorithm {
   public:
    SubscriptionRunner(Subscriber* subscriber, ExecutionContext* script_state)
        : signal_(subscriber->Signal()), script_state_(script_state) {
      CHECK(signal_);
    }

    // Blink's constructor of the runner, in `context`, that of
    // `script_state_`.
    void Start(v8::Isolate* isolate,
               v8::Local<v8::Context> context,
               v8::Local<v8::Object> v8_iterable,
               Subscriber* subscriber) {
      const bindings::ReceiverRealmScope realm(isolate, context);
      ExecutionContext* const script_state = script_state_.Get();

      // This invokes script, so we have to check if there was an exception. In
      // all of the exception-throwing cases in this method, we always catch the
      // exception, clear it, and report it properly through `subscriber`.
      v8::TryCatch try_catch(isolate);
      iterator_ = ScriptIterator::FromIterable(isolate, v8_iterable,
                                               ScriptIterator::Kind::kSync);
      if (try_catch.HasCaught()) {
        // A worker's forced termination unwinds, with nothing more run.
        if (!try_catch.CanContinue()) {
          return;
        }
        // Don't ApplyContextToException(), because FromIterable() might return
        // a user-defined exception, which we shouldn't modify.
        subscriber->Error(script_state, TakeException(try_catch));
        return;
      }

      // This happens if the `@@iterator` implementation is undefined or null.
      // When `ScriptIterator::FromIterable()` encounters this, instead of
      // throwing as ECMAScript's `GetIterator()` calls for, it silently
      // returns a null iterator to give callers a chance to override the
      // behavior. We do not want to override the behavior in this case, so we
      // throw, which is called for in the Observable spec.
      if (iterator_.IsNull()) {
        const v8::Local<v8::Value> type_error = CreateTypeError(
            isolate, "@@iterator must not be undefined or null");
        ApplyFromContext(isolate, type_error, "subscribe");
        subscriber->Error(script_state, type_error);
        return;
      }

      // This happens if `ScriptIterator::FromIterable()`, which runs script,
      // aborts the subscription. In that case, we respect the abort and leave
      // the iterator alone.
      if (subscriber->Signal()->Aborted()) {
        return;
      }

      abort_algorithm_handle_ = subscriber->Signal()->AddWeakAlgorithm(this);

      while (true) {
        // Each step's handles go with it, so that a long iteration keeps no
        // value or result that the observer let go of.
        const v8::HandleScope handle_scope(isolate);
        if (!iterator_.Next(isolate)) {
          break;
        }
        CHECK(!try_catch.HasCaught());

        subscriber->Next(iterator_.GetValue(isolate).ToLocalChecked());

        // A worker's forced termination of the observer's callback unwinds,
        // with no further step of the iterator.
        if (isolate->IsExecutionTerminating()) {
          return;
        }
        if (subscriber->Signal()->Aborted()) {
          break;
        }
      }

      // If any call to `ScriptIterator::Next()` above throws an error, then the
      // loop will break, and we'll need to catch any exceptions here and
      // properly report the error to the `subscriber`.
      if (try_catch.HasCaught()) {
        if (!try_catch.CanContinue()) {
          return;
        }
        // Don't ApplyContextToException(), because Next() might return
        // a user-defined exception, which we shouldn't modify.
        ClearAbortAlgorithm();
        subscriber->Error(script_state, TakeException(try_catch));
        return;
      }

      ClearAbortAlgorithm();
      subscriber->Complete(script_state);
    }

    void Run() override {
      // The abort algorithm is only set up once the `iterator_` is established.
      DCHECK(!iterator_.IsNull());
      v8::Isolate* const isolate = v8::Isolate::GetCurrent();
      v8::Local<v8::Context> context;
      if (!ValidContextOf(isolate, script_state_.Get()).ToLocal(&context)) {
        return;
      }
      // Don't ApplyContextToException(), because CloseSync() might return
      // a user-defined exception, which we shouldn't modify. What it throws
      // stays pending, so that the call that aborted the signal throws it.
      std::ignore = iterator_.CloseSync(isolate, context, signal_->Reason());
    }

    void Trace(cppgc::Visitor* visitor) const override {
      visitor->Trace(abort_algorithm_handle_);
      visitor->Trace(iterator_);
      visitor->Trace(signal_);
      visitor->Trace(script_state_);
      AbortSignal::Algorithm::Trace(visitor);
    }

   private:
    void ClearAbortAlgorithm() {
      signal_->RemoveWeakAlgorithm(abort_algorithm_handle_);
      abort_algorithm_handle_ = nullptr;
    }

    cppgc::Member<AbortSignal::AlgorithmHandle> abort_algorithm_handle_;
    ScriptIterator iterator_;
    const cppgc::Member<AbortSignal> signal_;
    const cppgc::WeakMember<ExecutionContext> script_state_;
  };

  // The iterable that `this` synchronously pushes values from, for each
  // subscription.
  const v8::TracedReference<v8::Object> iterable_;
};

}  // namespace

// static
Observable* Observable::From(v8::Local<v8::Value> value,
                             bindings::ExceptionState& exception_state) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();

  // 1. Try to convert to an Observable.
  if (Observable* const converted =
          bindings::V8Observable::ToWrappable(isolate, value)) {
    return converted;
  }

  // 2. Try to convert to an AsyncIterable.
  //
  // 3. Try to convert to an Iterable.
  //
  // Because an array is an object, arrays will be converted into iterables here
  // using the iterable protocol. This means that if an array defines a custom
  // @@iterator, it will be used here instead of deferring to "regular array
  // iteration".
  if (value->IsObject()) {
    const bindings::TryRethrowScope rethrow_scope(isolate, exception_state);
    const v8::Local<v8::Object> v8_obj = value.As<v8::Object>();
    const v8::Local<v8::Context> current_context = isolate->GetCurrentContext();

    // From async iterable: "Let |asyncIteratorMethodRecord| be ?
    // GetMethod(value, %Symbol.asyncIterator%)."
    v8::Local<v8::Value> method;
    if (!v8_obj->Get(current_context, v8::Symbol::GetAsyncIterator(isolate))
             .ToLocal(&method)) {
      CHECK(rethrow_scope.HasCaught());
      return nullptr;
    }

    // "If |asyncIteratorMethodRecord|'s [[Value]] is undefined or null, then
    // jump to the step labeled 'From iterable'."
    if (!method->IsNullOrUndefined()) {
      // "If IsCallable(|asyncIteratorMethodRecord|'s [[Value]]) is false, then
      // throw a TypeError."
      if (!method->IsFunction()) {
        exception_state.ThrowTypeError("@@asyncIterator must be a callable.");
        return nullptr;
      }

      // "Otherwise, ..."
      //
      // As in Blink, the @@asyncIterator method is read again on each
      // subscription, rather than kept alongside `value`.
      return bindings::MakeGarbageCollected<Observable>(
          nullptr,
          bindings::MakeGarbageCollected<
              OperatorFromAsyncIterableSubscribeDelegate>(isolate, v8_obj));
    }

    // From iterable: "Let |iteratorMethodRecord| be ? GetMethod(value,
    // %Symbol.iterator%)."
    if (!v8_obj->Get(current_context, v8::Symbol::GetIterator(isolate))
             .ToLocal(&method)) {
      CHECK(rethrow_scope.HasCaught());
      return nullptr;
    }

    // "If |iteratorMethodRecord|'s [[Value]] is undefined or null, then jump to
    // the step labeled 'From Promise'."
    //
    // This indicates that the passed in object just does not implement the
    // iterator protocol, in which case we silently move on to the next type of
    // conversion.
    if (!method->IsNullOrUndefined()) {
      // "If IsCallable(iteratorMethodRecord's [[Value]]) is false, then throw a
      // TypeError."
      if (!method->IsFunction()) {
        exception_state.ThrowTypeError("@@iterator must be a callable.");
        return nullptr;
      }

      // "Otherwise, return a new Observable whose subscribe callback is an
      // algorithm that takes a Subscriber subscriber and does the following:"
      return bindings::MakeGarbageCollected<Observable>(
          nullptr,
          bindings::MakeGarbageCollected<OperatorFromIterableSubscribeDelegate>(
              isolate, v8_obj));
    }
  }

  // 4. Try to convert to a Promise.
  //
  // "From Promise: If IsPromise(value) is true, then:". See the continued
  // documentation in the above classes.
  if (value->IsPromise()) {
    return bindings::MakeGarbageCollected<Observable>(
        nullptr,
        bindings::MakeGarbageCollected<OperatorFromPromiseSubscribeDelegate>(
            isolate, value.As<v8::Promise>()));
  }

  exception_state.ThrowTypeError(
      "Cannot convert value to an Observable. Input value must be an "
      "Observable, async iterable, iterable, or Promise.");
  return nullptr;
}

}  // namespace mitto
