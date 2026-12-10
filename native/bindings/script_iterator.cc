// Copyright 2016 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/bindings/core/v8/script_iterator.cc
// Upstream: third_party/blink/renderer/bindings/core/v8/iterable.cc

#include "mitto/bindings/script_iterator.h"

#include <tuple>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/bindings/async_iterable.h"
#include "mitto/bindings/exception_context.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/script_function.h"
#include "mitto/bindings/script_promise.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_conversions.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-promise.h"
#include "v8/include/v8-traced-handle.h"

namespace mitto::bindings {

namespace {

v8::Local<v8::String> Key(v8::Isolate* isolate, const char* name) {
  return v8::String::NewFromUtf8(isolate, name,
                                 v8::NewStringType::kInternalized)
      .ToLocalChecked();
}

// V8ScriptRunner::CallFunction(): calls `function` on `receiver`, with the
// microtasks run once the outermost script returns.
v8::MaybeLocal<v8::Value> CallFunction(v8::Isolate* isolate,
                                       v8::Local<v8::Context> context,
                                       v8::Local<v8::Function> function,
                                       v8::Local<v8::Value> receiver,
                                       int argc,
                                       v8::Local<v8::Value> argv[]) {
  const v8::MicrotasksScope microtasks_scope(
      context, v8::MicrotasksScope::kRunMicrotasks);
  return function->Call(isolate->GetCurrentContext(), receiver, argc, argv);
}

// Takes what `try_catch` caught, as Blink's TryRethrowScope::TakeException()
// does, so that it is no longer pending.
v8::Local<v8::Value> TakeException(v8::TryCatch& try_catch) {
  const v8::Local<v8::Value> exception = try_catch.Exception();
  try_catch.Reset();
  return exception;
}

// 7.3.10 GetMethod(V, P): returns false, with the exception pending, if the
// getter throws or the value is neither callable nor nullish, and otherwise
// true, leaving `*method` empty for null or undefined.
// `not_callable_message` is the message of the TypeError of step 3.
bool GetMethod(v8::Isolate* isolate,
               v8::Local<v8::Context> context,
               v8::Local<v8::Object> object,
               v8::Local<v8::Value> key,
               const char* not_callable_message,
               v8::Local<v8::Function>* method) {
  // 1. Let func be ? GetV(V, P).
  v8::Local<v8::Value> value;
  if (!object->Get(context, key).ToLocal(&value)) {
    return false;
  }
  // 2. If func is either undefined or null, return undefined.
  if (value->IsNullOrUndefined()) {
    *method = v8::Local<v8::Function>();
    return true;
  }
  // 3. If IsCallable(func) is false, throw a TypeError exception.
  if (!value->IsFunction()) {
    ThrowTypeError(isolate, not_callable_message);
    return false;
  }
  // 4. Return func.
  *method = value.As<v8::Function>();
  return true;
}

// Reads "done" and then "value" of an iterator result, as IteratorComplete()
// and IteratorValue() do, as Blink's ESUnpackIterResultObject() does. Returns
// false, with the exception pending, if a getter throws.
bool UnpackIterResultObject(v8::Isolate* isolate,
                            v8::Local<v8::Context> context,
                            v8::Local<v8::Object> iter_result,
                            bool* out_done,
                            v8::Local<v8::Value>* out_value) {
  // The order of the two reads is observable through accessor properties on
  // `iter_result`, so "done" must be read first.
  v8::Local<v8::Value> done;
  if (!iter_result->Get(context, Key(isolate, "done")).ToLocal(&done)) {
    return false;
  }
  *out_done = done->BooleanValue(isolate);
  return iter_result->Get(context, Key(isolate, "value")).ToLocal(out_value);
}

// 7.4.11 IteratorClose(iteratorRecord, completion), for a normal completion
// whose value is `reason`: gives `reason` once return() has been called, and
// nothing if the iterator has no return(), or if anything threw, with the
// exception pending.
v8::MaybeLocal<v8::Value> IteratorClose(v8::Isolate* isolate,
                                        v8::Local<v8::Context> context,
                                        v8::Local<v8::Object> iterator,
                                        v8::Local<v8::Value> reason) {
  // 3. Let innerResult be Completion(GetMethod(iterator, "return")).
  // 4. If innerResult is a normal completion, then
  //    a. Let return be innerResult.[[Value]].
  v8::Local<v8::Function> return_method;
  if (!GetMethod(isolate, context, iterator, Key(isolate, "return"),
                 "return() function must be callable.", &return_method)) {
    // 6. If innerResult is a throw completion, return ? innerResult.
    return {};
  }
  //    b. If return is undefined, return ? completion.
  if (return_method.IsEmpty()) {
    return {};
  }

  //    c. Set innerResult to Completion(Call(return, iterator)).
  v8::Local<v8::Value> return_value;
  if (!CallFunction(isolate, context, return_method, iterator,
                    reason.IsEmpty() ? 0 : 1, &reason)
           .ToLocal(&return_value)) {
    // 6. If innerResult is a throw completion, return ? innerResult.
    return {};
  }

  // 7. If innerResult.[[Value]] is not an Object, throw a TypeError exception.
  if (!return_value->IsObject()) {
    ThrowTypeError(isolate, "Expected return() to return an Object.");
    return {};
  }

  // 8. Return ? completion.
  return reason;
}

// IteratorClose(iteratorRecord, completion) for a throw completion. Its step
// 5, "If completion is a throw completion, return ? completion", runs before
// steps 6-7 look at innerResult, so whatever the return() lookup and call do
// is discarded; only the original completion survives, and the caller
// propagates it.
void IteratorCloseForThrowCompletion(v8::Isolate* isolate,
                                     v8::Local<v8::Context> context,
                                     v8::Local<v8::Object> iterator) {
  v8::TryCatch try_catch(isolate);
  std::ignore =
      IteratorClose(isolate, context, iterator, v8::Local<v8::Value>());
}

class AsyncIteratorCloseFulfillFunction final : public ScriptFunction {
 public:
  explicit AsyncIteratorCloseFulfillFunction(
      ScriptIterator::OperationContext exception_context)
      : exception_context_(exception_context) {}

  v8::Local<v8::Value> Call(v8::Isolate* isolate,
                            v8::Local<v8::Value> value) override {
    // In a detached context, we shouldn't proceed to do things that can run
    // script.
    if (IsContextGone(isolate, isolate->GetCurrentContext())) {
      return {};
    }

    // 9.1. If Type(returnPromiseResult) is not Object, throw a TypeError,
    // with the context that Blink's ThenCallable gives what its reaction
    // throws.
    if (!value->IsObject()) {
      const v8::Local<v8::Value> error =
          v8::Exception::TypeError(ToV8StringFromUtf8(
              isolate, "Expected return() to resolve to an Object."));
      ApplyContextToException(
          isolate, error.As<v8::Object>(), v8::ExceptionContext::kOperation,
          exception_context_.class_name, exception_context_.property_name);
      isolate->ThrowException(error);
      return {};
    }
    // 9.2. Return undefined.
    return {};
  }

 private:
  const ScriptIterator::OperationContext exception_context_;
};

// The onFulfilled steps of AsyncFromSyncIteratorContinuation(): wrap the
// awaited value back into an iterator result object.
// https://tc39.es/ecma262/#sec-asyncfromsynciteratorcontinuation
class AsyncFromSyncIteratorFulfillFunction final : public ScriptFunction {
 public:
  explicit AsyncFromSyncIteratorFulfillFunction(bool done) : done_(done) {}

  void CallRaw(const v8::FunctionCallbackInfo<v8::Value>& info) override {
    v8::Isolate* const isolate = info.GetIsolate();
    // In a detached context, we shouldn't proceed to do things that can run
    // script.
    if (IsContextGone(isolate, isolate->GetCurrentContext())) {
      return;
    }
    // 9. Let unwrap be a new Abstract Closure with parameters (value) that
    //    captures done and performs the following steps when called:
    //    a. Return CreateIteratorResultObject(value, done).
    info.GetReturnValue().Set(CreateIterResultObject(isolate, info[0], done_));
  }

 private:
  const bool done_;
};

// The onRejected steps of AsyncFromSyncIteratorContinuation() when
// closeOnRejection is true: IteratorClose(syncIteratorRecord,
// ThrowCompletion(error)), i.e. close the sync iterator, then rethrow the
// reason unchanged.
// https://tc39.es/ecma262/#sec-asyncfromsynciteratorcontinuation
class AsyncFromSyncIteratorRejectFunction final : public ScriptFunction {
 public:
  AsyncFromSyncIteratorRejectFunction(v8::Isolate* isolate,
                                      v8::Local<v8::Object> sync_iterator)
      : sync_iterator_(isolate, sync_iterator) {}

  void CallRaw(const v8::FunctionCallbackInfo<v8::Value>& info) override {
    v8::Isolate* const isolate = info.GetIsolate();
    const v8::Local<v8::Context> context = isolate->GetCurrentContext();
    // 13.a. Let closeIterator be a new Abstract Closure with parameters
    //       (error) that captures syncIteratorRecord and performs the
    //       following steps when called:
    //       i. Return ? IteratorClose(syncIteratorRecord,
    //          ThrowCompletion(error)).
    //
    // In a detached context, we shouldn't proceed to do things that can run
    // script, but the rejection is propagated either way.
    if (!IsContextGone(isolate, context)) {
      IteratorCloseForThrowCompletion(isolate, context,
                                      sync_iterator_.Get(isolate));
    }
    // A worker's forced termination, which return() may have met, unwinds.
    if (isolate->IsExecutionTerminating()) {
      return;
    }
    isolate->ThrowException(info[0]);
  }

  void Trace(cppgc::Visitor* visitor) const override {
    visitor->Trace(sync_iterator_);
    ScriptFunction::Trace(visitor);
  }

 private:
  v8::TracedReference<v8::Object> sync_iterator_;
};

}  // namespace

// static
ScriptIterator ScriptIterator::FromIterable(v8::Isolate* isolate,
                                            v8::Local<v8::Object> iterable,
                                            Kind kind) {
  CHECK(kind == Kind::kSync || kind == Kind::kAsync);

  // 7.4.3 GetIterator(obj, kind).
  // https://tc39.es/ecma262/#sec-getiterator
  v8::Local<v8::Function> method;

  // 1. If kind is ASYNC, then
  //    a. Let method be ? GetMethod(obj, %Symbol.asyncIterator%).
  //    b. If method is undefined, then
  //       i. Let syncMethod be ? GetMethod(obj, %Symbol.iterator%).
  //       ii. If syncMethod is undefined, throw a TypeError exception.
  //       iii. Let syncIteratorRecord be ? GetIteratorFromMethod(obj,
  //            syncMethod).
  //       iv. Return CreateAsyncFromSyncIterator(syncIteratorRecord).
  if (kind == Kind::kAsync) {
    if (!LookUpAsyncIterableMethod(isolate, iterable, &method, &kind)) {
      return ScriptIterator();
    }
  } else {
    // 2. Else, let method be ? GetMethod(obj, @@iterator).
    if (!GetMethod(isolate, isolate->GetCurrentContext(), iterable,
                   v8::Symbol::GetIterator(isolate),
                   "@@iterator must be a callable.", &method)) {
      return ScriptIterator();
    }
  }

  // 3. If method is undefined, throw a TypeError exception.
  //
  // Deliberate deviation, here and in step 1.b.ii: leave it to the caller to
  // decide whether a non-iterable object should throw.
  if (method.IsEmpty()) {
    return ScriptIterator();
  }

  // 4. Return ? GetIteratorFromMethod(obj, method).
  return FromIteratorMethod(isolate, iterable, method, kind);
}

// static
ScriptIterator ScriptIterator::FromIteratorMethod(
    v8::Isolate* isolate,
    v8::Local<v8::Object> iterable,
    v8::Local<v8::Function> method,
    Kind kind) {
  CHECK_NE(kind, Kind::kNull);

  // 7.4.4 GetIteratorFromMethod(obj, method).
  // https://tc39.es/ecma262/#sec-getiteratorfrommethod
  const v8::Local<v8::Context> current_context = isolate->GetCurrentContext();

  // 1. Let iterator be ? Call(method, obj).
  v8::Local<v8::Value> iterator;
  if (!CallFunction(isolate, current_context, method, iterable, 0, nullptr)
           .ToLocal(&iterator)) {
    return ScriptIterator();
  }

  // 2. If iterator is not Object, throw a TypeError exception.
  if (!iterator->IsObject()) {
    ThrowTypeError(isolate, "Iterator object must be an object.");
    return ScriptIterator();
  }

  // 3. Let nextMethod be ? Get(iterator, "next").
  v8::Local<v8::Value> next_method;
  if (!iterator.As<v8::Object>()
           ->Get(current_context, Key(isolate, "next"))
           .ToLocal(&next_method)) {
    return ScriptIterator();
  }

  // 4. Let iteratorRecord be the Iterator Record { [[Iterator]]: iterator,
  //    [[NextMethod]]: nextMethod, [[Done]]: false }.
  // 5. Return iteratorRecord.
  //
  // For kAsyncFromSync this record is the syncIteratorRecord of
  // CreateAsyncFromSyncIterator(); the async behaviour is layered on top in
  // Next() and CloseAsync().
  return ScriptIterator(isolate, iterator.As<v8::Object>(), next_method, kind);
}

// static
bool ScriptIterator::LookUpAsyncIterableMethod(v8::Isolate* isolate,
                                               v8::Local<v8::Object> object,
                                               v8::Local<v8::Function>* method,
                                               Kind* kind) {
  // Converting a JavaScript value to an IDL async_sequence<T> value, steps
  // 2-4, minus the TypeError for the case where neither method exists:
  // https://webidl.spec.whatwg.org/#js-async-sequence
  //
  // 2. Let method be ? GetMethod(obj, %Symbol.asyncIterator%).
  if (!GetMethod(isolate, isolate->GetCurrentContext(), object,
                 v8::Symbol::GetAsyncIterator(isolate),
                 "@@asyncIterator must be a callable.", method)) {
    return false;
  }
  // 4. Return an IDL async sequence value with object set to V, method set to
  //    method, and type set to "async".
  if (!method->IsEmpty()) {
    *kind = Kind::kAsync;
    return true;
  }

  // 3. If method is undefined:
  //    1. Set syncMethod to ? GetMethod(obj, %Symbol.iterator%).
  if (!GetMethod(isolate, isolate->GetCurrentContext(), object,
                 v8::Symbol::GetIterator(isolate),
                 "@@iterator must be a callable.", method)) {
    return false;
  }
  //    2. If syncMethod is undefined, throw a TypeError.
  //
  // Left to the caller, which may prefer another conversion; `*method` stays
  // empty.
  //
  //    3. Return an IDL async sequence value with object set to V, method
  //       set to syncMethod, and type set to "sync".
  if (!method->IsEmpty()) {
    *kind = Kind::kAsyncFromSync;
  }
  return true;
}

ScriptIterator::ScriptIterator() = default;

ScriptIterator::ScriptIterator(ScriptIterator&& other) noexcept = default;

ScriptIterator& ScriptIterator::operator=(ScriptIterator&& other) noexcept =
    default;

ScriptIterator::~ScriptIterator() = default;

ScriptIterator::ScriptIterator(v8::Isolate* isolate,
                               v8::Local<v8::Object> iterator,
                               v8::Local<v8::Value> next_method,
                               Kind kind)
    : iterator_(isolate, iterator),
      next_method_(isolate, next_method),
      done_(false),
      kind_(kind) {
  DCHECK(!IsNull());
}

bool ScriptIterator::Next(v8::Isolate* isolate) {
  DCHECK(!IsNull());

  const v8::Local<v8::Context> context = isolate->GetCurrentContext();
  const v8::Local<v8::Value> next_method = next_method_.Get(isolate);
  if (!next_method->IsFunction()) {
    ThrowTypeError(isolate, "Expected next() function on iterator.");
    done_ = true;
    return false;
  }

  v8::Local<v8::Value> next_return_value;
  if (!CallFunction(isolate, context, next_method.As<v8::Function>(),
                    iterator_.Get(isolate), 0, nullptr)
           .ToLocal(&next_return_value)) {
    done_ = true;
    return false;
  }
  if (!next_return_value->IsObject()) {
    ThrowTypeError(isolate, "Expected iterator.next() to return an Object.");
    done_ = true;
    return false;
  }
  const v8::Local<v8::Object> next_return_value_object =
      next_return_value.As<v8::Object>();

  if (kind_ == Kind::kAsync) {
    value_.Reset(isolate, next_return_value);
    // Unlike synchronous iterators, in the async case, we don't know whether
    // the iteration is "done" yet, since `value_` is NOT expected to be
    // directly an `IteratorResult` object, but rather a Promise that resolves
    // to one. In that case, we'll return true here since we have no
    // indication that the iterator is exhausted yet.
    return true;
  }
  if (kind_ == Kind::kAsyncFromSync) {
    // 27.1.5.2.1 %AsyncFromSyncIteratorPrototype%.next(), step 8, with the
    // object returned by next() above as |result|:
    //
    // 8. Return AsyncFromSyncIteratorContinuation(result, promiseCapability,
    //    syncIteratorRecord, true).
    //
    // 27.1.5.4 AsyncFromSyncIteratorContinuation(), steps 2-5:
    //
    // 2. Let done be Completion(IteratorComplete(result)).
    // 3. IfAbruptRejectPromise(done, promiseCapability).
    // 4. Let value be Completion(IteratorValue(result)).
    // 5. IfAbruptRejectPromise(value, promiseCapability).
    //
    // Where the spec rejects the promise, this leaves the exception pending
    // like every other failure of Next(); consumers turn that into a rejected
    // promise, which is observably the same.
    bool done = true;
    v8::Local<v8::Value> value;
    if (!UnpackIterResultObject(isolate, context, next_return_value_object,
                                &done, &value)) {
      done_ = true;
      return false;
    }
    // Steps 6-16 of the continuation:
    v8::Local<v8::Promise> promise;
    if (!AsyncFromSyncIteratorContinuation(isolate, context, done, value,
                                           /*close_on_rejection=*/true)
             .ToLocal(&promise)) {
      done_ = true;
      return false;
    }
    value_.Reset(isolate, promise);
    // As in the kAsync case, the consumer learns about exhaustion from the
    // iterator result object that the Promise resolves to.
    return true;
  }

  // The sync kind reads "value" before "done", as Blink does.
  v8::Local<v8::Value> value;
  if (!next_return_value_object->Get(context, Key(isolate, "value"))
           .ToLocal(&value)) {
    value_.Reset();
    done_ = true;
    return false;
  }
  value_.Reset(isolate, value);

  v8::Local<v8::Value> done;
  if (!next_return_value_object->Get(context, Key(isolate, "done"))
           .ToLocal(&done)) {
    done_ = true;
    return false;
  }
  done_ = done->BooleanValue(isolate);
  return !done_;
}

v8::MaybeLocal<v8::Value> ScriptIterator::CloseSync(
    v8::Isolate* isolate,
    v8::Local<v8::Context> context,
    v8::Local<v8::Value> reason) {
  DCHECK_EQ(kind_, Kind::kSync);
  DCHECK(!IsNull());
  return IteratorClose(isolate, context, iterator_.Get(isolate), reason);
}

v8::MaybeLocal<v8::Promise> ScriptIterator::CloseAsync(
    v8::Isolate* isolate,
    v8::Local<v8::Context> context,
    OperationContext exception_context,
    v8::Local<v8::Value> reason) {
  CHECK(kind_ == Kind::kAsync || kind_ == Kind::kAsyncFromSync);
  DCHECK(!IsNull());
  // The promises and reactions below are of `context`, as Blink makes them
  // with the ScriptState that it is given.
  const ReceiverRealmScope realm(isolate, context);

  // To close an async iterator<T> |iterator|, with reason |reason|:
  // https://webidl.spec.whatwg.org/#async-iterator-close
  v8::TryCatch try_catch(isolate);
  // A worker's forced termination gives no promise and unwinds.
  auto reject_with_caught_exception = [&]() -> v8::MaybeLocal<v8::Promise> {
    DCHECK(try_catch.HasCaught());
    if (!try_catch.CanContinue()) {
      return {};
    }
    return RejectedPromise(isolate, TakeException(try_catch));
  };

  const v8::Local<v8::Object> iterator = iterator_.Get(isolate);

  // 3. Let returnMethod be GetMethod(iteratorObj, "return").
  // 4. If returnMethod is an abrupt completion, return a promise rejected
  //    with returnMethod.[[Value]].
  //
  // For kAsyncFromSync, iteratorObj would be the %AsyncFromSyncIterator-
  // Prototype% object of CreateAsyncFromSyncIterator(), whose built-in
  // return() always exists, so steps 3-5 cannot fail and step 6 calls that
  // built-in: 27.1.5.2.2 %AsyncFromSyncIteratorPrototype%.return(). Its steps
  // 5-10 look the sync iterator's return() up and call it exactly as steps
  // 3-7 here do on an async iterator, so both kinds share the code up to
  // |return_result| and part ways there.
  v8::Local<v8::Function> return_method;
  if (!GetMethod(isolate, context, iterator, Key(isolate, "return"),
                 "return() function must be callable", &return_method)) {
    return reject_with_caught_exception();
  }

  // 5. If returnMethod is undefined, return a promise resolved with
  //    undefined.
  //
  // For kAsyncFromSync, .return() step 8 resolves with
  // CreateIteratorResultObject(value, true) instead, which step 9 below would
  // turn into undefined as well.
  if (return_method.IsEmpty()) {
    return ResolvedUndefinedPromise(isolate);
  }

  // 6. Let returnResult be
  //    Call(returnMethod.[[Value]], iteratorObj, « reason »).
  // 7. If returnResult is an abrupt completion, return a promise rejected
  //    with returnResult.[[Value]].
  v8::Local<v8::Value> return_result;
  if (!CallFunction(isolate, context, return_method, iterator,
                    reason.IsEmpty() ? 0 : 1, &reason)
           .ToLocal(&return_result)) {
    return reject_with_caught_exception();
  }

  if (kind_ == Kind::kAsyncFromSync) {
    // 27.1.5.2.2 %AsyncFromSyncIteratorPrototype%.return(), steps 11-12:
    //
    // 11. If result is not an Object, then
    //     a. Perform ! Call(promiseCapability.[[Reject]], undefined, « a
    //        newly created TypeError object »).
    //     b. Return promiseCapability.[[Promise]].
    if (!return_result->IsObject()) {
      return RejectedPromise(
          isolate, v8::Exception::TypeError(ToV8StringFromUtf8(
                       isolate, "Expected return() to return an Object.")));
    }
    // 12. Return AsyncFromSyncIteratorContinuation(result, promiseCapability,
    //     syncIteratorRecord, false).
    //
    // Its steps 2-5 read the sync result (see Next()); the rest produces the
    // Promise that the built-in return() returns, which is the |returnResult|
    // the Web IDL steps below react to.
    bool done = true;
    v8::Local<v8::Value> value;
    if (!UnpackIterResultObject(
            isolate, context, return_result.As<v8::Object>(), &done, &value)) {
      return reject_with_caught_exception();
    }
    v8::Local<v8::Promise> continuation;
    if (!AsyncFromSyncIteratorContinuation(isolate, context, done, value,
                                           /*close_on_rejection=*/false)
             .ToLocal(&continuation)) {
      // Script execution is being terminated.
      return {};
    }
    return_result = continuation;
  }

  // 8. Let returnPromise be a promise resolved with returnResult.[[Value]].
  const v8::Local<v8::Promise> return_promise =
      PromiseResolve(isolate, return_result);

  // 9. Return the result of reacting to returnPromise with the following
  //    fulfillment steps, given returnPromiseResult:
  //
  // (See documentation in AsyncIteratorCloseFulfillFunction for remaining
  // documentation.)
  auto* const on_fulfilled =
      MakeGarbageCollected<AsyncIteratorCloseFulfillFunction>(
          exception_context);
  const v8::Local<v8::Promise> result =
      PromiseThen(isolate, return_promise, on_fulfilled);
  if (result.IsEmpty()) {
    return {};
  }
  return result;
}

v8::MaybeLocal<v8::Value> ScriptIterator::GetValue(v8::Isolate* isolate) const {
  if (value_.IsEmpty()) {
    return {};
  }
  return value_.Get(isolate);
}

void ScriptIterator::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(iterator_);
  visitor->Trace(next_method_);
  visitor->Trace(value_);
}

v8::MaybeLocal<v8::Promise> ScriptIterator::AsyncFromSyncIteratorContinuation(
    v8::Isolate* isolate,
    v8::Local<v8::Context> context,
    bool done,
    v8::Local<v8::Value> value,
    bool close_on_rejection) {
  CHECK_EQ(kind_, Kind::kAsyncFromSync);
  // The wrapper and its reactions are of `context`, as Blink makes them with
  // the ScriptState that it is given.
  const ReceiverRealmScope realm(isolate, context);
  // 27.1.5.4 AsyncFromSyncIteratorContinuation(), from step 6; steps 2-5,
  // which read |result|, run in the caller:
  // https://tc39.es/ecma262/#sec-asyncfromsynciteratorcontinuation
  //
  // 6. Let valueWrapper be Completion(PromiseResolve(%Promise%, value)).
  //
  // Steps 7 and 8 do not apply: Blink's promise wrapping never reads the
  // `constructor` getter, the only way PromiseResolve() can throw.
  const v8::Local<v8::Promise> value_wrapper = PromiseResolve(isolate, value);

  // 9-10. Let onFulfilled be CreateBuiltinFunction(unwrap, 1, "", « »), where
  //       unwrap returns CreateIteratorResultObject(value, done).
  auto* const on_fulfilled =
      MakeGarbageCollected<AsyncFromSyncIteratorFulfillFunction>(done);

  // 12. If done is true or closeOnRejection is false, then
  //     a. Let onRejected be undefined.
  // 13. Else,
  //     a-b. Let onRejected be a function that closes the sync iterator and
  //          rethrows its argument.
  ScriptFunction* on_rejected = nullptr;
  if (!done && close_on_rejection) {
    on_rejected = MakeGarbageCollected<AsyncFromSyncIteratorRejectFunction>(
        isolate, iterator_.Get(isolate));
  }
  // 15. Perform PerformPromiseThen(valueWrapper, onFulfilled, onRejected,
  //     promiseCapability).
  // 16. Return promiseCapability.[[Promise]].
  //
  // v8::Promise::Then() only fails when script execution is being terminated.
  const v8::Local<v8::Promise> result =
      PromiseThen(isolate, value_wrapper, on_fulfilled, on_rejected);
  if (result.IsEmpty()) {
    return {};
  }
  return result;
}

}  // namespace mitto::bindings
