// Copyright 2017 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Conversions between V8's values and the C++ values that the Runtime's
// classes take and return, and the checks of a binding call's receiver.
//
// Upstream: third_party/blink/renderer/bindings/core/v8/native_value_traits_impl.h
// Upstream: third_party/blink/renderer/bindings/core/v8/to_v8_traits.h
// Upstream: third_party/blink/renderer/bindings/core/v8/generated_code_helper.cc
// Upstream: third_party/blink/renderer/bindings/core/v8/script_iterator.cc
// Upstream: third_party/blink/renderer/bindings/core/v8/native_value_traits_buffer_sources.cc
// Upstream: third_party/blink/renderer/platform/wtf/vector.h

#ifndef MITTO_BINDINGS_V8_CONVERSIONS_H_
#define MITTO_BINDINGS_V8_CONVERSIONS_H_

#include <stdint.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <concepts>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include "base/containers/span.h"
#include "base/functional/function_ref.h"
#include "base/memory/raw_ref.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/idl_type_info.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/wrapper_type_info.h"
#include "v8/include/v8-array-buffer.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-function-callback.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-message.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-promise.h"
#include "v8/include/v8-typed-array.h"
#include "v8/include/v8-value.h"

namespace mitto::bindings {

// Converts `value` to a DOMString, as String() would, and returns false if that
// threw.
bool FromV8String(v8::Isolate* isolate,
                  v8::Local<v8::Value> value,
                  std::u16string* result);

// The same for a nullable DOMString, which null and undefined convert to
// nullopt.
bool FromV8NullableString(v8::Isolate* isolate,
                          v8::Local<v8::Value> value,
                          std::optional<std::u16string>* result);

// The same for [LegacyNullToEmptyString] DOMString, which null converts to the
// empty string.
bool FromV8StringNullToEmpty(v8::Isolate* isolate,
                             v8::Local<v8::Value> value,
                             std::u16string* result);

// Converts `value` to a USVString: a DOMString whose lone surrogates become
// U+FFFD.
bool FromV8USVString(v8::Isolate* isolate,
                     v8::Local<v8::Value> value,
                     std::u16string* result);
bool FromV8NullableUSVString(v8::Isolate* isolate,
                             v8::Local<v8::Value> value,
                             std::optional<std::u16string>* result);

// Converts `value` to one of Web IDL's integer types of 32 bits or fewer, as
// ConvertToInt() does without [EnforceRange] or [Clamp]: ToNumber(), then the
// integer modulo 2 to the type's bits, which ToInt32() and then the type's low
// bits give for a signed type and an unsigned one alike. Not Uint32Value(),
// whose ToUint32() turns a negative small integer that a string or an object
// gave into 0, so that "-1" would be 0 rather than 4294967295. Returns false
// if that threw.
template <typename T>
bool FromV8Integer(v8::Isolate* isolate, v8::Local<v8::Value> value, T* result)
  requires(std::is_integral_v<T> && sizeof(T) <= 4)
{
  int32_t number;
  if (!value->Int32Value(isolate->GetCurrentContext()).To(&number)) {
    return false;
  }
  *result = static_cast<T>(static_cast<uint32_t>(number));
  return true;
}

// The same for long long and unsigned long long, as Blink's ToInt64() and
// ToUInt64() do: 0 for a value that is not finite, and otherwise its integer
// part modulo 2 to the 64th, as WTF's doubleToInteger() takes it.
template <typename T>
bool FromV8Integer(v8::Isolate* isolate, v8::Local<v8::Value> value, T* result)
  requires(std::is_integral_v<T> && sizeof(T) == 8)
{
  double number;
  if (!value->NumberValue(isolate->GetCurrentContext()).To(&number)) {
    return false;
  }
  uint64_t bits = 0;
  if (std::isfinite(number)) {
    // -2^64 < remainder < 2^64.
    const double remainder = std::fmod(
        std::trunc(number),
        static_cast<double>(std::numeric_limits<uint64_t>::max()) + 1.0);
    bits = remainder >= 0 ? static_cast<uint64_t>(remainder)
                          : std::numeric_limits<uint64_t>::max() -
                                static_cast<uint64_t>(-remainder) + 1;
  }
  *result = static_cast<T>(bits);
  return true;
}

// Converts `value` to one of Web IDL's integer types with [EnforceRange], as
// ConvertToInt() does: ToNumber(), then a TypeError naming `type_name` for a
// value that is not finite or whose integer part is outside the type's range,
// which for the 64-bit types is that of the integers a double holds exactly.
// Returns false if anything threw.
bool FromV8EnforceRange(v8::Isolate* isolate,
                        v8::Local<v8::Value> value,
                        std::string_view type_name,
                        double minimum,
                        double maximum,
                        ExceptionState& exception_state,
                        double* result);
template <typename T>
bool FromV8IntegerEnforceRange(v8::Isolate* isolate,
                               v8::Local<v8::Value> value,
                               std::string_view type_name,
                               ExceptionState& exception_state,
                               T* result)
  requires(std::is_integral_v<T>)
{
  // Blink's kJSMaxInteger, 2^53 - 1.
  constexpr double kMaxSafeInteger = 9007199254740991.0;
  constexpr double kMinimum =
      sizeof(T) == 8 ? (std::is_signed_v<T> ? -kMaxSafeInteger : 0.0)
                     : static_cast<double>(std::numeric_limits<T>::min());
  constexpr double kMaximum =
      sizeof(T) == 8 ? kMaxSafeInteger
                     : static_cast<double>(std::numeric_limits<T>::max());
  double number;
  if (!FromV8EnforceRange(isolate, value, type_name, kMinimum, kMaximum,
                          exception_state, &number)) {
    return false;
  }
  *result = static_cast<T>(number);
  return true;
}

// The same with [Clamp], as Blink's ToSmallerInt() and kin do it: ToNumber(),
// 0 for NaN, and otherwise the number within the type's range, truncated, as
// Blink's ClampTo() gives it.
template <typename T>
bool FromV8ClampedInteger(v8::Isolate* isolate,
                          v8::Local<v8::Value> value,
                          T* result)
  requires(std::is_integral_v<T> && sizeof(T) <= 4)
{
  double number;
  if (!value->NumberValue(isolate->GetCurrentContext()).To(&number)) {
    return false;
  }
  if (std::isnan(number)) {
    *result = 0;
    return true;
  }
  number =
      std::clamp(number, static_cast<double>(std::numeric_limits<T>::min()),
                 static_cast<double>(std::numeric_limits<T>::max()));
  *result = static_cast<T>(std::trunc(number));
  return true;
}

// The same for long long and unsigned long long, as Blink's ToInt64Slow() and
// ToUInt64Slow() clamp: 0 for NaN, and otherwise the number rounded half to
// even, as std::nearbyint() does, within the integers that a double holds
// exactly.
template <typename T>
bool FromV8ClampedInteger(v8::Isolate* isolate,
                          v8::Local<v8::Value> value,
                          T* result)
  requires(std::is_integral_v<T> && sizeof(T) == 8)
{
  // Blink's kJSMaxInteger, 2^53 - 1.
  constexpr double kMaxSafeInteger = 9007199254740991.0;
  constexpr double kMinimum = std::is_signed_v<T> ? -kMaxSafeInteger : 0.0;
  double number;
  if (!value->NumberValue(isolate->GetCurrentContext()).To(&number)) {
    return false;
  }
  if (std::isnan(number)) {
    *result = 0;
    return true;
  }
  *result = static_cast<T>(
      std::clamp(std::nearbyint(number), kMinimum, kMaxSafeInteger));
  return true;
}

// Checks a view that converted to `type_name`, such as "Uint8Array", as
// NativeValueTraits<NotShared<T>> does: its buffer must be neither shared nor
// resizable. Throws a TypeError and returns false if it is.
bool CheckArrayBufferViewNotShared(v8::Local<v8::ArrayBufferView> view,
                                   std::string_view type_name,
                                   ExceptionState& exception_state);

// Converts `value`, an ArrayBuffer or a SharedArrayBuffer, to the ArrayBuffer
// member of a union, as NativeValueTraits<DOMArrayBuffer> does: a buffer that
// is not shared, not resizable and no larger than Blink takes. Throws and
// returns false for any other.
bool FromV8ArrayBufferMember(v8::Local<v8::Value> value,
                             ExceptionState& exception_state,
                             v8::Local<v8::ArrayBuffer>* result);

// Converts `value`, a view, to the ArrayBufferView member of a union, as
// NativeValueTraits<NotShared<DOMArrayBufferView>> does: one whose buffer is
// neither shared nor resizable, no larger than Blink takes. Throws and returns
// false for any other.
bool FromV8ArrayBufferViewMember(v8::Local<v8::Value> value,
                                 ExceptionState& exception_state,
                                 v8::Local<v8::ArrayBufferView>* result);

// Checks `array` as NativeValueTraits<MaybeShared<DOMUint8Array>> does: its
// buffer may be shared, but not resizable, and it is no larger than Blink
// takes. Throws and returns false for any other.
bool CheckMaybeSharedUint8Array(v8::Local<v8::Uint8Array> array,
                                ExceptionState& exception_state);

// The bytes of a [PassAsSpan] argument, as Blink's ByteSpanWithInlineStorage
// holds them with its detach check: those of a buffer, which a page's script
// may detach while the call's later arguments convert, so that the call then
// reads none, or a copy of those of a view that V8 keeps on its heap, which
// no script can take away.
class ByteSpanArgument {
 public:
  // V8 keeps a typed array of at most this many bytes on its heap, and Blink
  // copies one into storage of this size.
  static constexpr size_t kInlineStorageSize = 64;

  ByteSpanArgument();
  ByteSpanArgument(const ByteSpanArgument&);
  ByteSpanArgument& operator=(const ByteSpanArgument&);
  ~ByteSpanArgument();

  // `length` bytes of `buffer` from `offset`.
  void SetBuffer(v8::Local<v8::ArrayBuffer> buffer,
                 size_t offset,
                 size_t length);
  // A copy of the bytes of `view`, which has no buffer of its own yet.
  void SetCopy(v8::Local<v8::ArrayBufferView> view);

  size_t size() const { return length_; }
  // The bytes, none if the buffer has been detached since.
  base::span<const uint8_t> get() const;

 private:
  v8::Local<v8::ArrayBuffer> buffer_;
  size_t offset_ = 0;
  size_t length_ = 0;
  bool copied_ = false;
  std::array<uint8_t, kInlineStorageSize> inline_storage_{};
};

// What the class's method takes for a [PassAsSpan] argument, once every
// argument has converted.
base::span<const uint8_t> SpanAtCall(const ByteSpanArgument& argument);
std::optional<base::span<const uint8_t>> SpanAtCall(
    const std::optional<ByteSpanArgument>& argument);

// Converts the argument at `argument_index` of a [PassAsSpan] BufferSource to
// its bytes, as Blink's NativeValueTraits of PassAsSpan do: an ArrayBuffer or
// a view on one that is neither shared nor resizable, and no larger than
// Blink takes. Throws and returns false for anything else.
bool FromV8ByteSpan(v8::Local<v8::Value> value,
                    int argument_index,
                    ExceptionState& exception_state,
                    ByteSpanArgument* result);

// Blink's ToFloat(): a number beyond a float's range is infinite, even one that
// rounds to the largest float.
float DoubleToFloat(double number);

// Converts `value` to a double or float, by ToNumber(). For one that is not
// unrestricted, `restricted`, throws a TypeError naming `type_name` for a value
// that is not finite, as a float if that is its name. Returns false if anything
// threw.
bool FromV8Double(v8::Isolate* isolate,
                  v8::Local<v8::Value> value,
                  bool restricted,
                  std::string_view type_name,
                  double* result);

// Converts `value` to a ByteString: a DOMString whose code units are all at
// most 0xFF, each of which becomes a byte. Throws a TypeError for one that is
// not, and returns false if anything threw.
bool FromV8ByteString(v8::Isolate* isolate,
                      v8::Local<v8::Value> value,
                      std::string* result);

// Converts `value` to one of `values`, the strings of the enumeration named
// `type_name`, as a DOMString. Throws a TypeError for another string, and
// returns false if anything threw.
bool FromV8Enumeration(v8::Isolate* isolate,
                       v8::Local<v8::Value> value,
                       base::span<const std::u16string_view> values,
                       std::string_view type_name,
                       std::u16string* result);

// The most items that Blink's Vector of a sequence's items holds, as
// Vector::MaxCapacity() works it out: PartitionAlloc's largest allocation over
// the size of Blink's item of `item_kind`, nullable or not, on a 64-bit
// desktop, whose Oilpan compresses its pointers.
size_t SequenceCapacity(IdlTypeKind item_kind, bool item_nullable);

// bind_gen's setter of an attribute of an enumeration: converts `value` to a
// DOMString, and returns true if it is one of `values`, the strings of the
// enumeration named `type_name`. Another string adds Blink's warning to the
// console, as ReportInvalidEnumSetToAttribute() does, and returns false, and
// the setter then does nothing. Returns false too if anything threw.
bool FromV8EnumerationForSetter(v8::Isolate* isolate,
                                v8::Local<v8::Value> value,
                                base::span<const std::u16string_view> values,
                                std::string_view type_name,
                                std::u16string* result);

// Web IDL's conversion of `value` to a sequence: gets its @@iterator and calls
// `each` with each item, until `each` returns false. An array is read by its
// indices instead, as Blink reads one, after Blink's RangeError for more than
// `capacity` items, which SequenceCapacity() gives. Throws a TypeError if
// `value` is not an object or has no @@iterator, and returns false if
// anything threw.
//
// It opens no HandleScope, so an item's handle lives as long as the caller's
// scope. The bindings' lists of C++ objects rely on it, since only the handles
// hold the objects of the items (declared_type() in cpp_types.py).
bool IterateSequence(v8::Isolate* isolate,
                     v8::Local<v8::Value> value,
                     ExceptionState& exception_state,
                     size_t capacity,
                     base::FunctionRef<bool(v8::Local<v8::Value>)> each);

// The same, with the @@iterator method that a union's conversion got.
bool IterateSequenceWithMethod(
    v8::Isolate* isolate,
    v8::Local<v8::Object> object,
    v8::Local<v8::Function> method,
    base::FunctionRef<bool(v8::Local<v8::Value>)> each);

// Whether `value` is an object whose @@iterator is neither undefined nor null,
// as Blink's IsEsIterableObject() decides it for Web IDL's overload
// resolution. Returns false with `*threw` set if reading it threw, or threw a
// TypeError because it is not callable.
bool IsIterableObject(v8::Isolate* isolate,
                      v8::Local<v8::Value> value,
                      bool* threw);

// Gets the @@iterator of `object` into `method`, which stays empty if it is
// undefined or null. Returns false if that threw, or threw a TypeError because
// it is not callable.
bool GetIteratorMethod(v8::Isolate* isolate,
                       v8::Local<v8::Object> object,
                       v8::Local<v8::Function>* method);

// Gets the value of a record's key, which may throw, and then returns false.
using RecordValueGetter = base::FunctionRef<bool(v8::Local<v8::Value>*)>;

// Web IDL's conversion of `value` to a record: calls `each` with the key of
// each own enumerable property, in the order of [[OwnPropertyKeys]], and what
// gets its value, once `each` has converted the key, until `each` returns
// false. Throws a TypeError naming `type_name` if `value` is not an object, and
// returns false if anything threw. As IterateSequence(), it opens no
// HandleScope.
bool IterateRecord(
    v8::Isolate* isolate,
    v8::Local<v8::Value> value,
    ExceptionState& exception_state,
    std::string_view type_name,
    base::FunctionRef<bool(v8::Local<v8::Value>, RecordValueGetter)> each);

v8::Local<v8::String> ToV8String(v8::Isolate* isolate,
                                 std::u16string_view text);

// A ByteString, whose bytes are each a code unit.
v8::Local<v8::String> ToV8ByteString(v8::Isolate* isolate,
                                     std::string_view bytes);
v8::Local<v8::Value> ToV8NullableByteString(
    v8::Isolate* isolate,
    const std::optional<std::string>& bytes);
v8::Local<v8::Value> ToV8ByteStringArray(v8::Isolate* isolate,
                                         const std::vector<std::string>& texts);
// The number, or null.
v8::Local<v8::Value> ToV8NullableNumber(v8::Isolate* isolate,
                                        std::optional<double> number);
// The integer as a Number, or null, as ToV8Traits<IDLNullable<T>> gives a
// nullable integer, such as IDBVersionChangeEvent's newVersion.
template <typename T>
v8::Local<v8::Value> ToV8NullableInteger(v8::Isolate* isolate,
                                         const std::optional<T>& integer) {
  if (!integer) {
    return v8::Null(isolate);
  }
  return v8::Number::New(isolate, static_cast<double>(*integer));
}
// The object, or null for an empty one.
v8::Local<v8::Value> ToV8NullableObject(v8::Isolate* isolate,
                                        v8::Local<v8::Object> object);
// The string, or null.
v8::Local<v8::Value> ToV8NullableString(
    v8::Isolate* isolate,
    const std::optional<std::u16string>& text);
// An array of the strings.
v8::Local<v8::Value> ToV8StringArray(v8::Isolate* isolate,
                                     const std::vector<std::u16string>& texts);
v8::Local<v8::String> ToV8StringFromUtf8(v8::Isolate* isolate,
                                         std::string_view text);

// The wrapper of `object`, or null.
v8::Local<v8::Value> ToV8(v8::Isolate* isolate, ScriptWrappable* object);

// An array of the values.
v8::Local<v8::Value> ToV8Array(v8::Isolate* isolate,
                               const std::vector<v8::Local<v8::Value>>& values);

// An array of the objects' wrappers. A list of Members, such as a
// HeapValueVector, holds the objects while the wrappers are made. For one of
// pointers, such as a std::vector, something else has to.
template <typename List>
  requires std::convertible_to<typename List::value_type, ScriptWrappable*>
v8::Local<v8::Value> ToV8Array(v8::Isolate* isolate, const List& objects) {
  std::vector<v8::Local<v8::Value>> wrappers;
  wrappers.reserve(objects.size());
  for (ScriptWrappable* const object : objects) {
    wrappers.push_back(ToV8(isolate, object));
  }
  return ToV8Array(isolate, wrappers);
}

// The C++ object that `value` wraps, if it is an object of the interface, or
// of one that inherits from it, and otherwise null.
template <typename T>
T* ToWrappableOf(v8::Isolate* isolate,
                 const WrapperTypeInfo& info,
                 v8::Local<v8::Value> value) {
  if (!PerIsolateData::From(isolate)->HasInstance(isolate, info, value)) {
    return nullptr;
  }
  return v8::Object::Unwrap<T>(
      isolate, value.As<v8::Object>(),
      v8::CppHeapPointerTagRange(info.tag, info.max_subclass_tag));
}

// The C++ object of a call's receiver. V8 checked the receiver against the
// member's signature already, and threw "Illegal invocation" if it did not
// pass. This throws the same for a receiver that is not wrapped yet, such as
// during its own constructor.
template <typename T>
T* ReceiverOf(const v8::FunctionCallbackInfo<v8::Value>& info,
              const WrapperTypeInfo& type) {
  T* const object = ToWrappableOf<T>(info.GetIsolate(), type, info.This());
  if (!object) {
    ThrowTypeError(info.GetIsolate(), "Illegal invocation");
  }
  return object;
}

// Converts `value` to a Promise<T> as Blink's NativeValueTraits<IDLPromise<T>>
// do: a promise as it is, and anything else to a new promise resolved with
// it. Returns false if that threw.
bool FromV8Promise(v8::Isolate* isolate,
                   v8::Local<v8::Value> value,
                   v8::Local<v8::Promise>* promise);

// Reports an exception that nothing caught through the isolate's exception
// reporter, which fires the window's error event and tells the console, or
// on standard error if it has none.
//
// With the `message` of the TryCatch that caught what a page's callback or
// script threw, it goes as V8 reports what a verbose TryCatch of Blink's
// caught: MessageHandler::ReportMessage() has the message say what the
// exception's toString() gives, side effects and all, or "exception" if that
// throws, for an object that is not an error, where V8's own message reads
// only its data properties, and so says nothing of a DOMException, whose name
// and message are accessors.
//
// Without one, it goes as Blink's V8ScriptRunner::ReportException() reports
// what a module's evaluation threw or reportError() was given: V8 makes a
// message from the exception, which says where an error was made, and what V8
// reads of it.
void ReportException(v8::Isolate* isolate, v8::Local<v8::Value> exception);
// The same for what `callback`, a page's function, threw, which `try_catch`
// caught, in the callback's own realm, whose window's error event fires, as
// Blink's CallbackFunctionBase::InvokeAndReportException() reports it with
// the callback's relevant ScriptState: a frame's callback that another
// frame's requestAnimationFrame() or timer runs reports in its own frame.
// IsCallbackFunctionRunnable() as the embedder answers it: whether a page's
// callback whose relevant realm is `relevant`, and which a script of
// `incumbent` gave, may still run. The Page program sets it once, before any
// context; without it, every callback may.
using CallbackRunnableCheck = bool (*)(v8::Isolate* isolate,
                                       v8::Local<v8::Context> relevant,
                                       v8::Local<v8::Context> incumbent);
void SetCallbackRunnableCheck(CallbackRunnableCheck check);
// Before a call of `callback`, which a script of `incumbent` gave: whether it
// may run, and if not, throws an Error of its relevant realm, as Blink's
// generated callbacks do, "The provided callback is no longer runnable.".
bool CheckCallbackRunnable(v8::Isolate* isolate,
                           v8::Local<v8::Function> callback,
                           v8::Local<v8::Context> incumbent);
void ReportExceptionInCallbackRealm(v8::Isolate* isolate,
                                    v8::Local<v8::Object> callback,
                                    const v8::TryCatch& try_catch);
void ReportException(v8::Isolate* isolate,
                     v8::Local<v8::Value> exception,
                     v8::Local<v8::Message> message);
// Reports an error of the current context that no script threw and which says
// `text`, such as that of the ResizeObservers' loop. The exception reporter
// gets it with no exception and no message.
void ReportErrorWithoutException(v8::Isolate* isolate, std::u16string text);

// The number of the call's arguments, but for the undefined ones at the end,
// which bind_gen counts to call the class without the optional arguments that
// a page left out.
// Upstream: third_party/blink/renderer/bindings/core/v8/generated_code_helper.h
inline int NonUndefinedArgumentLength(
    const v8::FunctionCallbackInfo<v8::Value>& info) {
  for (int index = info.Length() - 1; 0 <= index; --index) {
    if (!info[index]->IsUndefined()) {
      return index + 1;
    }
  }
  return 0;
}

// What a binding call that returns a promise does with an error thrown before
// it returns: the call gives a promise rejected with it, as Web IDL says,
// instead of throwing.
// Upstream: third_party/blink/renderer/bindings/core/v8/generated_code_helper.h
class ExceptionToRejectPromiseScope {
 public:
  explicit ExceptionToRejectPromiseScope(
      const v8::FunctionCallbackInfo<v8::Value>& info);
  ExceptionToRejectPromiseScope(const ExceptionToRejectPromiseScope&) = delete;
  ExceptionToRejectPromiseScope& operator=(
      const ExceptionToRejectPromiseScope&) = delete;
  ~ExceptionToRejectPromiseScope();

 private:
  const raw_ref<const v8::FunctionCallbackInfo<v8::Value>> info_;
  v8::TryCatch try_catch_;
};

}  // namespace mitto::bindings

#endif  // MITTO_BINDINGS_V8_CONVERSIONS_H_
