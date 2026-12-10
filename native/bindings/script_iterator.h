// Copyright 2016 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// An iterator over a page's object that implements the iterable and iterator
// protocols, or their asynchronous kin, as Blink's ScriptIterator gives one:
// ECMAScript's GetIterator(obj, kind), whose iterator record it holds, and the
// steps that drive and close it.
//
// Where Blink takes an ExceptionState, these throw through the isolate, as
// Blink's callers that pass PassThroughException() have it: a function that
// fails returns false or a null iterator with the exception pending.
//
// Upstream: third_party/blink/renderer/bindings/core/v8/script_iterator.h
// Upstream: third_party/blink/renderer/bindings/core/v8/script_iterator.cc
// Upstream: third_party/blink/renderer/bindings/core/v8/iterable.cc

#ifndef MITTO_BINDINGS_SCRIPT_ITERATOR_H_
#define MITTO_BINDINGS_SCRIPT_ITERATOR_H_

#include <string_view>

#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-cppgc.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-traced-handle.h"

namespace v8 {
class Context;
class Function;
class Isolate;
class Object;
class Promise;
class Value;
}  // namespace v8

namespace mitto::bindings {

class ScriptIterator {
 public:
  enum class Kind {
    // The kind of a null iterator only.
    kNull,
    kSync,
    kAsync,
    // A sync iterator driven through the async protocol, as ECMAScript's
    // CreateAsyncFromSyncIterator() wraps one: Next() gives a promise for an
    // iterator result whose value has been awaited, and CloseAsync() calls the
    // sync iterator's return(). Consumers drive it exactly like kAsync.
    kAsyncFromSync,
  };

  // The context of an error that CloseAsync()'s promise rejects with, as
  // Blink's ExceptionContext of an operation names it.
  struct OperationContext {
    std::string_view class_name;
    std::string_view property_name;
  };

  // GetIterator(iterable, kind), with kSync or kAsync. With kAsync, an object
  // that has only an @@iterator method is iterated through the async protocol,
  // and the iterator has kAsyncFromSync. Returns a null iterator, with no
  // exception pending, for an object that has no such method, as Blink leaves
  // its caller to decide whether that throws; or a null iterator with the
  // exception pending if anything threw.
  static ScriptIterator FromIterable(v8::Isolate* isolate,
                                     v8::Local<v8::Object> iterable,
                                     Kind kind);

  // GetIteratorFromMethod(iterable, method): calls `method` on `iterable`,
  // whose result must be an object. `kind` says how the iterator is driven.
  static ScriptIterator FromIteratorMethod(v8::Isolate* isolate,
                                           v8::Local<v8::Object> iterable,
                                           v8::Local<v8::Function> method,
                                           Kind kind);

  // GetMethod(object, @@asyncIterator), then, if that is undefined,
  // GetMethod(object, @@iterator), setting `*method` and `*kind` (kAsync or
  // kAsyncFromSync); `*method` stays empty, and `*kind` untouched, when
  // neither exists. Returns false, with the exception pending, if a getter
  // threw or a method is not callable.
  static bool LookUpAsyncIterableMethod(v8::Isolate* isolate,
                                        v8::Local<v8::Object> object,
                                        v8::Local<v8::Function>* method,
                                        Kind* kind);

  // A null iterator, for a class that keeps one to fill in later.
  ScriptIterator();
  ScriptIterator(ScriptIterator&& other) noexcept;
  ScriptIterator& operator=(ScriptIterator&& other) noexcept;
  ScriptIterator(const ScriptIterator&) = delete;
  ScriptIterator& operator=(const ScriptIterator&) = delete;
  ~ScriptIterator();

  bool IsNull() const { return iterator_.IsEmpty(); }

  // Calls next(). For kSync, true while the iterator is not done, with its
  // value in GetValue(); for the async kinds, true with the promise for the
  // next result in GetValue(). False if it threw, with the exception pending,
  // or, for kSync, once it is done.
  bool Next(v8::Isolate* isolate);

  // ECMAScript's IteratorClose() for kSync, with a normal completion of
  // `reason`: calls return(), if the iterator has one, and gives `reason`.
  // Gives nothing if it has none, or if anything threw, with the exception
  // pending.
  v8::MaybeLocal<v8::Value> CloseSync(v8::Isolate* isolate,
                                      v8::Local<v8::Context> context,
                                      v8::Local<v8::Value> reason);

  // Web IDL's "close an async iterator", for the async kinds: a promise of
  // `context` that resolves with undefined once return(), if any, has given
  // an object, and rejects with whatever went wrong, which gets
  // `exception_context` if it is the TypeError for a result that is not an
  // object. An empty `reason` passes return() no argument. Gives nothing if
  // V8 cannot run script.
  v8::MaybeLocal<v8::Promise> CloseAsync(
      v8::Isolate* isolate,
      v8::Local<v8::Context> context,
      OperationContext exception_context,
      v8::Local<v8::Value> reason = v8::Local<v8::Value>());

  v8::MaybeLocal<v8::Value> GetValue(v8::Isolate* isolate) const;

  void Trace(cppgc::Visitor* visitor) const;

 private:
  ScriptIterator(v8::Isolate* isolate,
                 v8::Local<v8::Object> iterator,
                 v8::Local<v8::Value> next_method,
                 Kind kind);

  // Steps 6-16 of ECMAScript's AsyncFromSyncIteratorContinuation(result,
  // promiseCapability, syncIteratorRecord, closeOnRejection) for
  // kAsyncFromSync, given the `done` and `value` read from the sync result: a
  // promise of `context` for an iterator result whose value is the awaited
  // `value`. If `value` rejects and `close_on_rejection` is true, the sync
  // iterator is closed first. Gives nothing if V8 cannot run script.
  v8::MaybeLocal<v8::Promise> AsyncFromSyncIteratorContinuation(
      v8::Isolate* isolate,
      v8::Local<v8::Context> context,
      bool done,
      v8::Local<v8::Value> value,
      bool close_on_rejection);

  v8::TracedReference<v8::Object> iterator_;
  v8::TracedReference<v8::Value> next_method_;
  bool done_ = true;
  v8::TracedReference<v8::Value> value_;
  Kind kind_ = Kind::kNull;
};

}  // namespace mitto::bindings

#endif  // MITTO_BINDINGS_SCRIPT_ITERATOR_H_
