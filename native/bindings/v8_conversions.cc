// Copyright 2021 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2017 Google Inc. All rights reserved.
// Copyright (C) 2012 Ericsson AB. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2011 the V8 project authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the file v8/LICENSE of Chromium's source tree.

#include "mitto/bindings/v8_conversions.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>

#include <cmath>
#include <limits>
#include <string>
#include <tuple>
#include <utility>

#include "base/compiler_specific.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_messages.h"
#include "mitto/bindings/per_context_data.h"
#include "v8/include/v8-array-buffer.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-promise.h"
#include "v8/include/v8-typed-array.h"

namespace mitto::bindings {

bool FromV8String(v8::Isolate* isolate,
                  v8::Local<v8::Value> value,
                  std::u16string* result) {
  v8::Local<v8::String> string;
  if (value->IsString()) {
    string = value.As<v8::String>();
  } else if (!value->ToString(isolate->GetCurrentContext()).ToLocal(&string)) {
    return false;
  }
  const uint32_t length = string->Length();
  result->resize(length);
  string->WriteV2(isolate, 0, length,
                  reinterpret_cast<uint16_t*>(result->data()));
  return true;
}

bool FromV8NullableString(v8::Isolate* isolate,
                          v8::Local<v8::Value> value,
                          std::optional<std::u16string>* result) {
  if (value->IsNullOrUndefined()) {
    result->reset();
    return true;
  }
  std::u16string string;
  if (!FromV8String(isolate, value, &string)) {
    return false;
  }
  *result = std::move(string);
  return true;
}

bool FromV8StringNullToEmpty(v8::Isolate* isolate,
                             v8::Local<v8::Value> value,
                             std::u16string* result) {
  if (value->IsNull()) {
    result->clear();
    return true;
  }
  return FromV8String(isolate, value, result);
}

bool FromV8USVString(v8::Isolate* isolate,
                     v8::Local<v8::Value> value,
                     std::u16string* result) {
  if (!FromV8String(isolate, value, result)) {
    return false;
  }
  // Web IDL's "convert a JavaScript value to a USVString": each lone surrogate
  // becomes U+FFFD.
  std::u16string& text = *result;
  for (size_t i = 0; i < text.size(); ++i) {
    const char16_t unit = text[i];
    if (unit >= 0xD800 && unit <= 0xDBFF && i + 1 < text.size() &&
        text[i + 1] >= 0xDC00 && text[i + 1] <= 0xDFFF) {
      ++i;
    } else if (unit >= 0xD800 && unit <= 0xDFFF) {
      text[i] = 0xFFFD;
    }
  }
  return true;
}

bool FromV8NullableUSVString(v8::Isolate* isolate,
                             v8::Local<v8::Value> value,
                             std::optional<std::u16string>* result) {
  if (value->IsNullOrUndefined()) {
    result->reset();
    return true;
  }
  std::u16string string;
  if (!FromV8USVString(isolate, value, &string)) {
    return false;
  }
  *result = std::move(string);
  return true;
}

bool CheckArrayBufferViewNotShared(v8::Local<v8::ArrayBufferView> view,
                                   std::string_view type_name,
                                   ExceptionState& exception_state) {
  // A view that V8 keeps on its heap has no buffer of its own yet, and so is
  // neither shared nor resizable.
  if (!view->HasBuffer()) {
    return true;
  }
  const v8::Local<v8::ArrayBuffer> buffer = view->Buffer();
  if (buffer->GetBackingStore()->IsShared()) {
    exception_state.ThrowTypeError(base::StrCat(
        {"The provided ", type_name, " value must not be shared."}));
    return false;
  }
  if (buffer->IsResizableByUserJavaScript()) {
    exception_state.ThrowTypeError(base::StrCat(
        {"The provided ", type_name, " value must not be resizable."}));
    return false;
  }
  return true;
}

namespace {

// partition_alloc::MaxAllocationSize(), the most that Blink takes: 2 GiB less a
// super page of 2 MiB.
constexpr size_t kMaxAllocationSize = (size_t{1} << 31) - (size_t{1} << 21);

// DoesExceedSizeLimit() of native_value_traits_buffer_sources.cc: throws a
// RangeError and returns true for more bytes than Blink takes.
bool ExceedsSizeLimit(size_t byte_length, ExceptionState& exception_state) {
  if (byte_length <= kMaxAllocationSize) {
    return false;
  }
  exception_state.ThrowRangeError(
      "The ArrayBuffer/ArrayBufferView size exceeds the supported range.");
  return true;
}

}  // namespace

// Upstream: third_party/blink/renderer/bindings/core/v8/native_value_traits_buffer_sources.cc
bool FromV8ArrayBufferMember(v8::Local<v8::Value> value,
                             ExceptionState& exception_state,
                             v8::Local<v8::ArrayBuffer>* result) {
  // ToDOMArrayBuffer() takes no SharedArrayBuffer, which bind_gen's union
  // gives to the ArrayBuffer member all the same.
  if (!value->IsArrayBuffer()) {
    exception_state.ThrowTypeError(
        ExceptionMessages::FailedToConvertJSValue("ArrayBuffer"));
    return false;
  }
  const v8::Local<v8::ArrayBuffer> buffer = value.As<v8::ArrayBuffer>();
  if (buffer->IsResizableByUserJavaScript()) {
    exception_state.ThrowTypeError(
        "The provided ArrayBuffer value must not be resizable.");
    return false;
  }
  if (ExceedsSizeLimit(buffer->ByteLength(), exception_state)) {
    return false;
  }
  *result = buffer;
  return true;
}

bool FromV8ArrayBufferViewMember(v8::Local<v8::Value> value,
                                 ExceptionState& exception_state,
                                 v8::Local<v8::ArrayBufferView>* result) {
  const v8::Local<v8::ArrayBufferView> view = value.As<v8::ArrayBufferView>();
  if (!CheckArrayBufferViewNotShared(view, "ArrayBufferView",
                                     exception_state) ||
      ExceedsSizeLimit(view->ByteLength(), exception_state)) {
    return false;
  }
  *result = view;
  return true;
}

bool CheckMaybeSharedUint8Array(v8::Local<v8::Uint8Array> array,
                                ExceptionState& exception_state) {
  if (array->HasBuffer() && array->Buffer()->IsResizableByUserJavaScript()) {
    exception_state.ThrowTypeError(
        "The provided Uint8Array value must not be resizable.");
    return false;
  }
  return !ExceedsSizeLimit(array->ByteLength(), exception_state);
}

namespace {

// The bytes of `buffer` from `offset`, `length` of them.
base::span<const uint8_t> BytesOf(v8::Local<v8::ArrayBuffer> buffer,
                                  size_t offset,
                                  size_t length) {
  if (!length) {
    return {};
  }
  // SAFETY: V8 gives the buffer's data and its length in bytes, and a view's
  // bytes lie within its buffer.
  return UNSAFE_BUFFERS(base::span(static_cast<const uint8_t*>(buffer->Data()),
                                   buffer->ByteLength()))
      .subspan(offset, length);
}

}  // namespace

// Upstream: third_party/blink/renderer/bindings/core/v8/native_value_traits_impl.h
// Upstream: third_party/blink/renderer/bindings/core/v8/native_value_traits_impl.cc
ByteSpanArgument::ByteSpanArgument() = default;
ByteSpanArgument::ByteSpanArgument(const ByteSpanArgument&) = default;
ByteSpanArgument& ByteSpanArgument::operator=(const ByteSpanArgument&) =
    default;
ByteSpanArgument::~ByteSpanArgument() = default;

void ByteSpanArgument::SetBuffer(v8::Local<v8::ArrayBuffer> buffer,
                                 size_t offset,
                                 size_t length) {
  buffer_ = buffer;
  offset_ = offset;
  length_ = length;
  copied_ = false;
}

void ByteSpanArgument::SetCopy(v8::Local<v8::ArrayBufferView> view) {
  length_ = view->CopyContents(inline_storage_.data(), inline_storage_.size());
  copied_ = true;
}

base::span<const uint8_t> ByteSpanArgument::get() const {
  if (copied_) {
    return base::span(inline_storage_).first(length_);
  }
  // Blink's detach check: a buffer detached since gives no bytes.
  if (buffer_.IsEmpty() || buffer_->WasDetached()) {
    return {};
  }
  return BytesOf(buffer_, offset_, length_);
}

base::span<const uint8_t> SpanAtCall(const ByteSpanArgument& argument) {
  return argument.get();
}

std::optional<base::span<const uint8_t>> SpanAtCall(
    const std::optional<ByteSpanArgument>& argument) {
  if (!argument) {
    return std::nullopt;
  }
  return argument->get();
}

bool FromV8ByteSpan(v8::Local<v8::Value> value,
                    int argument_index,
                    ExceptionState& exception_state,
                    ByteSpanArgument* result) {
  constexpr char kResizable[] =
      "The provided ArrayBuffer value must not be resizable";
  if (value->IsArrayBuffer()) {
    const v8::Local<v8::ArrayBuffer> buffer = value.As<v8::ArrayBuffer>();
    if (buffer->IsResizableByUserJavaScript()) {
      exception_state.ThrowTypeError(kResizable);
      return false;
    }
    result->SetBuffer(buffer, 0, buffer->ByteLength());
  } else if (value->IsArrayBufferView()) {
    const v8::Local<v8::ArrayBufferView> view = value.As<v8::ArrayBufferView>();
    if (view->HasBuffer()) {
      const v8::Local<v8::ArrayBuffer> buffer = view->Buffer();
      if (buffer->IsResizableByUserJavaScript()) {
        exception_state.ThrowTypeError(kResizable);
        return false;
      }
      if (buffer->GetBackingStore()->IsShared()) {
        exception_state.ThrowTypeError(
            "The provided ArrayBufferView value must not be shared.");
        return false;
      }
      result->SetBuffer(buffer, view->ByteOffset(), view->ByteLength());
    } else if (view->ByteLength() <= ByteSpanArgument::kInlineStorageSize) {
      // A view that V8 keeps on its heap, whose bytes Blink copies.
      result->SetCopy(view);
    } else {
      // V8 keeps none this large on its heap; asking for its buffer moves the
      // bytes off it, which a page cannot see.
      result->SetBuffer(view->Buffer(), view->ByteOffset(), view->ByteLength());
    }
  } else {
    exception_state.ThrowTypeError(
        ExceptionMessages::ArgumentNotOfType(argument_index, "ArrayBuffer"));
    return false;
  }
  return !ExceedsSizeLimit(result->size(), exception_state);
}

v8::Local<v8::Value> ToV8NullableNumber(v8::Isolate* isolate,
                                        std::optional<double> number) {
  if (!number) {
    return v8::Null(isolate);
  }
  return v8::Number::New(isolate, *number);
}

v8::Local<v8::Value> ToV8NullableObject(v8::Isolate* isolate,
                                        v8::Local<v8::Object> object) {
  if (object.IsEmpty()) {
    return v8::Null(isolate);
  }
  return object;
}

v8::Local<v8::Value> ToV8NullableString(
    v8::Isolate* isolate,
    const std::optional<std::u16string>& text) {
  if (!text) {
    return v8::Null(isolate);
  }
  return ToV8String(isolate, *text);
}

v8::Local<v8::Value> ToV8StringArray(v8::Isolate* isolate,
                                     const std::vector<std::u16string>& texts) {
  std::vector<v8::Local<v8::Value>> strings;
  strings.reserve(texts.size());
  for (const std::u16string& text : texts) {
    strings.push_back(ToV8String(isolate, text));
  }
  return ToV8Array(isolate, strings);
}

v8::Local<v8::Value> ToV8Array(
    v8::Isolate* isolate,
    const std::vector<v8::Local<v8::Value>>& values) {
  // Of the receiver's realm, as Blink's sequence conversion makes it with the
  // receiver's ScriptState, which FormData's getAll() shows.
  const v8::Context::Scope context_scope(
      ReceiverRealmScope::CreationContext(isolate));
  return v8::Array::New(
      isolate, const_cast<v8::Local<v8::Value>*>(values.data()), values.size());
}

v8::Local<v8::String> ToV8String(v8::Isolate* isolate,
                                 std::u16string_view text) {
  return v8::String::NewFromTwoByte(
             isolate, reinterpret_cast<const uint16_t*>(text.data()),
             v8::NewStringType::kNormal, base::checked_cast<int>(text.size()))
      .ToLocalChecked();
}

v8::Local<v8::String> ToV8StringFromUtf8(v8::Isolate* isolate,
                                         std::string_view text) {
  return v8::String::NewFromUtf8(isolate, text.data(),
                                 v8::NewStringType::kNormal,
                                 base::checked_cast<int>(text.size()))
      .ToLocalChecked();
}

v8::Local<v8::Value> ToV8(v8::Isolate* isolate, ScriptWrappable* object) {
  if (!object) {
    return v8::Null(isolate);
  }
  return object->ToV8(isolate);
}

// Upstream: third_party/blink/renderer/bindings/core/v8/v8_binding_for_core.cc
bool FromV8EnforceRange(v8::Isolate* isolate,
                        v8::Local<v8::Value> value,
                        std::string_view type_name,
                        double minimum,
                        double maximum,
                        ExceptionState& exception_state,
                        double* result) {
  double number;
  if (!value->NumberValue(isolate->GetCurrentContext()).To(&number)) {
    return false;
  }
  if (!std::isfinite(number)) {
    exception_state.ThrowTypeError(
        base::StrCat({"Value is", std::isinf(number) ? " infinite and" : "",
                      " not of type '", type_name, "'."}));
    return false;
  }
  number = std::trunc(number);
  if (number < minimum || number > maximum) {
    exception_state.ThrowTypeError(
        base::StrCat({"Value is outside the '", type_name, "' value range."}));
    return false;
  }
  *result = number + 0.0;
  return true;
}

// Upstream: third_party/blink/renderer/bindings/core/v8/v8_binding_for_core.h
float DoubleToFloat(double number) {
  using Limits = std::numeric_limits<float>;
  if (number > Limits::max()) {
    return Limits::infinity();
  }
  if (number < Limits::lowest()) {
    return -Limits::infinity();
  }
  return static_cast<float>(number);
}

// Upstream: third_party/blink/renderer/bindings/core/v8/v8_binding_for_core.cc
bool FromV8Double(v8::Isolate* isolate,
                  v8::Local<v8::Value> value,
                  bool restricted,
                  std::string_view type_name,
                  double* result) {
  double number;
  if (!value->NumberValue(isolate->GetCurrentContext()).To(&number)) {
    return false;
  }
  if (type_name == "float") {
    number = DoubleToFloat(number);
  }
  if (restricted && !std::isfinite(number)) {
    ThrowTypeError(isolate, base::StrCat({"The provided ", type_name,
                                          " value is non-finite."}));
    return false;
  }
  *result = number;
  return true;
}

bool FromV8ByteString(v8::Isolate* isolate,
                      v8::Local<v8::Value> value,
                      std::string* result) {
  v8::Local<v8::String> string;
  if (value->IsString()) {
    string = value.As<v8::String>();
  } else if (!value->ToString(isolate->GetCurrentContext()).ToLocal(&string)) {
    return false;
  }
  if (!string->ContainsOnlyOneByte()) {
    ThrowTypeError(isolate, "String contains non ISO-8859-1 code point.");
    return false;
  }
  const uint32_t length = string->Length();
  result->resize(length);
  string->WriteOneByteV2(isolate, 0, length,
                         reinterpret_cast<uint8_t*>(result->data()));
  return true;
}

bool FromV8Enumeration(v8::Isolate* isolate,
                       v8::Local<v8::Value> value,
                       base::span<const std::u16string_view> values,
                       std::string_view type_name,
                       std::u16string* result) {
  std::u16string string;
  if (!FromV8String(isolate, value, &string)) {
    return false;
  }
  for (const std::u16string_view item : values) {
    if (item == string) {
      *result = std::move(string);
      return true;
    }
  }
  // As Blink's generated code helper says it.
  ThrowTypeError(
      isolate,
      base::StrCat({"The provided value '", base::UTF16ToUTF8(string),
                    "' is not a valid enum value of type ", type_name, "."}));
  return false;
}

// Upstream: third_party/blink/renderer/bindings/core/v8/generated_code_helper.cc
bool FromV8EnumerationForSetter(v8::Isolate* isolate,
                                v8::Local<v8::Value> value,
                                base::span<const std::u16string_view> values,
                                std::string_view type_name,
                                std::u16string* result) {
  std::u16string string;
  if (!FromV8String(isolate, value, &string)) {
    return false;
  }
  for (const std::u16string_view item : values) {
    if (item == string) {
      *result = std::move(string);
      return true;
    }
  }
  PerIsolateData::From(isolate)->ReportConsoleWarning(
      base::StrCat({"The provided value '", base::UTF16ToUTF8(string),
                    "' is not a valid enum value of type ", type_name, "."}));
  return false;
}

// Upstream: third_party/blink/renderer/bindings/core/v8/generated_code_helper.cc
bool IsIterableObject(v8::Isolate* isolate,
                      v8::Local<v8::Value> value,
                      bool* threw) {
  *threw = false;
  if (!value->IsObject()) {
    return false;
  }
  v8::Local<v8::Value> method;
  if (!value.As<v8::Object>()
           ->Get(isolate->GetCurrentContext(), v8::Symbol::GetIterator(isolate))
           .ToLocal(&method)) {
    *threw = true;
    return false;
  }
  if (method->IsNullOrUndefined()) {
    return false;
  }
  if (!method->IsFunction()) {
    ThrowTypeError(isolate, "@@iterator must be a function");
    *threw = true;
    return false;
  }
  return true;
}

bool GetIteratorMethod(v8::Isolate* isolate,
                       v8::Local<v8::Object> object,
                       v8::Local<v8::Function>* method) {
  v8::Local<v8::Value> value;
  if (!object
           ->Get(isolate->GetCurrentContext(), v8::Symbol::GetIterator(isolate))
           .ToLocal(&value)) {
    return false;
  }
  if (value->IsNullOrUndefined()) {
    *method = v8::Local<v8::Function>();
    return true;
  }
  if (!value->IsFunction()) {
    ThrowTypeError(isolate, "@@iterator must be a callable.");
    return false;
  }
  *method = value.As<v8::Function>();
  return true;
}

// Upstream: third_party/blink/renderer/bindings/core/v8/script_iterator.cc
bool IterateSequenceWithMethod(
    v8::Isolate* isolate,
    v8::Local<v8::Object> object,
    v8::Local<v8::Function> method,
    base::FunctionRef<bool(v8::Local<v8::Value>)> each) {
  const v8::Local<v8::Context> context = isolate->GetCurrentContext();
  v8::Local<v8::Value> iterator;
  if (!method->Call(context, object, 0, nullptr).ToLocal(&iterator)) {
    return false;
  }
  if (!iterator->IsObject()) {
    ThrowTypeError(isolate, "Iterator object must be an object.");
    return false;
  }
  v8::Local<v8::Value> next;
  if (!iterator.As<v8::Object>()
           ->Get(context, v8::String::NewFromUtf8Literal(isolate, "next"))
           .ToLocal(&next)) {
    return false;
  }
  if (!next->IsFunction()) {
    ThrowTypeError(isolate, "Iterator object must have a callable next.");
    return false;
  }
  const v8::Local<v8::String> done_key =
      v8::String::NewFromUtf8Literal(isolate, "done");
  const v8::Local<v8::String> value_key =
      v8::String::NewFromUtf8Literal(isolate, "value");
  while (true) {
    v8::Local<v8::Value> result;
    if (!next.As<v8::Function>()
             ->Call(context, iterator, 0, nullptr)
             .ToLocal(&result)) {
      return false;
    }
    if (!result->IsObject()) {
      ThrowTypeError(isolate,
                     "The result of iterator.next() must be an object.");
      return false;
    }
    v8::Local<v8::Value> done;
    if (!result.As<v8::Object>()->Get(context, done_key).ToLocal(&done)) {
      return false;
    }
    if (done->BooleanValue(isolate)) {
      return true;
    }
    v8::Local<v8::Value> item;
    if (!result.As<v8::Object>()->Get(context, value_key).ToLocal(&item) ||
        !each(item)) {
      return false;
    }
  }
}

size_t SequenceCapacity(IdlTypeKind item_kind, bool item_nullable) {
  // sizeof(NativeValueTraits<T>::ImplType) in Chrome 157, whose release build
  // gives a Vector its modification counter, and std::optional<T> for a
  // nullable number, boolean, enumeration or sequence. Chrome for Testing
  // 157 refuses an array of one item more than this gives, and reads one of
  // this many, for unsigned long, double, DOMString, object, a union and a
  // sequence.
  size_t size = 16;
  size_t nullable_size = size;
  switch (item_kind) {
    case IdlTypeKind::kBoolean:
    case IdlTypeKind::kByte:
    case IdlTypeKind::kOctet:
      size = 1;
      nullable_size = 2;
      break;
    case IdlTypeKind::kShort:
    case IdlTypeKind::kUnsignedShort:
      size = 2;
      nullable_size = 4;
      break;
    case IdlTypeKind::kLong:
    case IdlTypeKind::kUnsignedLong:
    case IdlTypeKind::kFloat:
    case IdlTypeKind::kUnrestrictedFloat:
      size = 4;
      nullable_size = 8;
      break;
    case IdlTypeKind::kLongLong:
    case IdlTypeKind::kUnsignedLongLong:
    case IdlTypeKind::kDouble:
    case IdlTypeKind::kUnrestrictedDouble:
      size = 8;
      nullable_size = 16;
      break;
    case IdlTypeKind::kDOMString:
    case IdlTypeKind::kByteString:
    case IdlTypeKind::kUSVString:
      // A String, null for null.
      size = nullable_size = 8;
      break;
    case IdlTypeKind::kArrayBuffer:
    case IdlTypeKind::kSharedArrayBuffer:
    case IdlTypeKind::kArrayBufferView:
    case IdlTypeKind::kDataView:
    case IdlTypeKind::kTypedArray:
    case IdlTypeKind::kInterface:
    case IdlTypeKind::kCallbackInterface:
    case IdlTypeKind::kCallbackFunction:
    case IdlTypeKind::kDictionary:
    case IdlTypeKind::kUnion:
    case IdlTypeKind::kObservableArray:
      // A compressed Member, null for null.
      size = nullable_size = 4;
      break;
    case IdlTypeKind::kEnumeration:
      // EnumerationBase: its value and its string.
      size = 16;
      nullable_size = 24;
      break;
    case IdlTypeKind::kSequence:
    case IdlTypeKind::kFrozenArray:
    case IdlTypeKind::kRecord:
      // A Vector: its buffer, capacity, size and modification counter.
      size = 24;
      nullable_size = 32;
      break;
    case IdlTypeKind::kBigInt:
      // BigInt: a Vector of its words and its sign.
      size = 32;
      nullable_size = 40;
      break;
    case IdlTypeKind::kAny:
    case IdlTypeKind::kObject:
    case IdlTypeKind::kPromise:
    case IdlTypeKind::kSymbol:
    case IdlTypeKind::kUndefined:
    case IdlTypeKind::kIterator:
      // A ScriptValue: its reference and its world.
      break;
  }
  return kMaxAllocationSize / (item_nullable ? nullable_size : size);
}

bool IterateSequence(v8::Isolate* isolate,
                     v8::Local<v8::Value> value,
                     ExceptionState& exception_state,
                     size_t capacity,
                     base::FunctionRef<bool(v8::Local<v8::Value>)> each) {
  const v8::Local<v8::Context> context = isolate->GetCurrentContext();
  // As Blink, an array is read by its indices, not through its @@iterator,
  // once CreateIDLSequenceFromV8ArraySlow() has checked its length.
  if (value->IsArray()) {
    const v8::Local<v8::Array> array = value.As<v8::Array>();
    if (array->Length() > capacity) {
      exception_state.ThrowRangeError("Array length exceeds supported limit.");
      return false;
    }
    for (uint32_t i = 0; i < array->Length(); ++i) {
      v8::Local<v8::Value> item;
      if (!array->Get(context, i).ToLocal(&item) || !each(item)) {
        return false;
      }
    }
    return true;
  }
  if (!value->IsObject()) {
    exception_state.ThrowTypeError(
        "The provided value cannot be converted to a sequence.");
    return false;
  }
  v8::Local<v8::Function> method;
  if (!GetIteratorMethod(isolate, value.As<v8::Object>(), &method)) {
    return false;
  }
  if (method.IsEmpty()) {
    exception_state.ThrowTypeError(
        "The object must have a callable @@iterator property.");
    return false;
  }
  return IterateSequenceWithMethod(isolate, value.As<v8::Object>(), method,
                                   each);
}

bool IterateRecord(
    v8::Isolate* isolate,
    v8::Local<v8::Value> value,
    ExceptionState& exception_state,
    std::string_view type_name,
    base::FunctionRef<bool(v8::Local<v8::Value>, RecordValueGetter)> each) {
  if (!value->IsObject()) {
    exception_state.ThrowTypeError(
        "Only objects can be converted to record<K,V> types");
    return false;
  }
  const v8::Local<v8::Context> context = isolate->GetCurrentContext();
  const v8::Local<v8::Object> object = value.As<v8::Object>();
  v8::Local<v8::Array> keys;
  if (!object
           ->GetOwnPropertyNames(context,
                                 static_cast<v8::PropertyFilter>(
                                     v8::PropertyFilter::ALL_PROPERTIES),
                                 v8::KeyConversionMode::kConvertToString)
           .ToLocal(&keys)) {
    return false;
  }
  const v8::Local<v8::String> enumerable_key =
      v8::String::NewFromUtf8Literal(isolate, "enumerable");
  const uint32_t length = keys->Length();
  for (uint32_t i = 0; i < length; ++i) {
    v8::Local<v8::Value> key;
    v8::Local<v8::Value> descriptor;
    if (!keys->Get(context, i).ToLocal(&key) ||
        !object->GetOwnPropertyDescriptor(context, key.As<v8::Name>())
             .ToLocal(&descriptor)) {
      return false;
    }
    if (descriptor->IsUndefined()) {
      continue;
    }
    v8::Local<v8::Value> enumerable;
    if (!descriptor.As<v8::Object>()
             ->Get(context, enumerable_key)
             .ToLocal(&enumerable)) {
      return false;
    }
    if (!enumerable->BooleanValue(isolate)) {
      continue;
    }
    const auto get = [&](v8::Local<v8::Value>* item) {
      return object->Get(context, key).ToLocal(item);
    };
    if (!each(key, get)) {
      return false;
    }
  }
  return true;
}

v8::Local<v8::String> ToV8ByteString(v8::Isolate* isolate,
                                     std::string_view bytes) {
  return v8::String::NewFromOneByte(
             isolate, reinterpret_cast<const uint8_t*>(bytes.data()),
             v8::NewStringType::kNormal, base::checked_cast<int>(bytes.size()))
      .ToLocalChecked();
}

v8::Local<v8::Value> ToV8NullableByteString(
    v8::Isolate* isolate,
    const std::optional<std::string>& bytes) {
  if (!bytes) {
    return v8::Null(isolate);
  }
  return ToV8ByteString(isolate, *bytes);
}

v8::Local<v8::Value> ToV8ByteStringArray(
    v8::Isolate* isolate,
    const std::vector<std::string>& texts) {
  std::vector<v8::Local<v8::Value>> strings;
  strings.reserve(texts.size());
  for (const std::string& text : texts) {
    strings.push_back(ToV8ByteString(isolate, text));
  }
  return ToV8Array(isolate, strings);
}

ExceptionToRejectPromiseScope::ExceptionToRejectPromiseScope(
    const v8::FunctionCallbackInfo<v8::Value>& info)
    : info_(info), try_catch_(info.GetIsolate()) {}

ExceptionToRejectPromiseScope::~ExceptionToRejectPromiseScope() {
  if (!try_catch_.HasCaught()) {
    return;
  }
  v8::Isolate* const isolate = info_->GetIsolate();
  v8::Local<v8::Promise::Resolver> resolver;
  if (!v8::Promise::Resolver::New(isolate->GetCurrentContext())
           .ToLocal(&resolver)) {
    return;
  }
  const v8::Local<v8::Value> exception = try_catch_.Exception();
  try_catch_.Reset();
  std::ignore = resolver->Reject(isolate->GetCurrentContext(), exception);
  info_->GetReturnValue().Set(resolver->GetPromise());
}

bool FromV8Promise(v8::Isolate* isolate,
                   v8::Local<v8::Value> value,
                   v8::Local<v8::Promise>* promise) {
  if (value->IsPromise()) {
    *promise = value.As<v8::Promise>();
    return true;
  }
  const v8::Local<v8::Context> context = isolate->GetCurrentContext();
  v8::Local<v8::Promise::Resolver> resolver;
  if (!v8::Promise::Resolver::New(context).ToLocal(&resolver) ||
      resolver->Resolve(context, value).IsNothing()) {
    return false;
  }
  *promise = resolver->GetPromise();
  return true;
}

namespace {

// What `message` says.
std::u16string MessageText(v8::Isolate* isolate,
                           v8::Local<v8::Message> message) {
  std::u16string text;
  std::ignore = FromV8String(isolate, message->Get(), &text);
  return text;
}

void Report(v8::Isolate* isolate,
            v8::Local<v8::Value> exception,
            v8::Local<v8::Message> message,
            std::u16string text) {
  const PerIsolateData::ExceptionReporter& reporter =
      PerIsolateData::From(isolate)->exception_reporter();
  if (reporter) {
    reporter.Run(exception, message, std::move(text));
    return;
  }
  if (exception.IsEmpty()) {
    fprintf(stderr, "%s\n", base::UTF16ToUTF8(text).c_str());
    return;
  }
  const v8::TryCatch try_catch(isolate);
  v8::Local<v8::String> string;
  std::string description = "exception";
  if (exception->ToString(isolate->GetCurrentContext()).ToLocal(&string)) {
    const v8::String::Utf8Value utf8(isolate, string);
    // SAFETY: Utf8Value holds length() bytes at *utf8.
    description.assign(UNSAFE_BUFFERS(std::string_view(*utf8, utf8.length())));
  }
  fprintf(stderr, "Uncaught %s\n", description.c_str());
}

}  // namespace

void ReportException(v8::Isolate* isolate, v8::Local<v8::Value> exception) {
  const v8::Local<v8::Message> message =
      v8::Exception::CreateMessage(isolate, exception);
  Report(isolate, exception, message, MessageText(isolate, message));
}

namespace {

CallbackRunnableCheck g_callback_runnable_check = nullptr;

}  // namespace

void SetCallbackRunnableCheck(CallbackRunnableCheck check) {
  g_callback_runnable_check = check;
}

bool CheckCallbackRunnable(v8::Isolate* isolate,
                           v8::Local<v8::Function> callback,
                           v8::Local<v8::Context> incumbent) {
  if (!g_callback_runnable_check) {
    return true;
  }
  v8::Local<v8::Context> relevant;
  if (!callback->GetCreationContext(isolate).ToLocal(&relevant)) {
    relevant = isolate->GetCurrentContext();
  }
  if (g_callback_runnable_check(isolate, relevant, incumbent)) {
    return true;
  }
  const v8::Context::Scope relevant_scope(relevant);
  isolate->ThrowException(v8::Exception::Error(v8::String::NewFromUtf8Literal(
      isolate, "The provided callback is no longer runnable.")));
  return false;
}

void ReportExceptionInCallbackRealm(v8::Isolate* isolate,
                                    v8::Local<v8::Object> callback,
                                    const v8::TryCatch& try_catch) {
  v8::Local<v8::Context> context;
  if (!callback->GetCreationContext(isolate).ToLocal(&context)) {
    context = isolate->GetCurrentContext();
  }
  const v8::Context::Scope context_scope(context);
  ReportException(isolate, try_catch.Exception(), try_catch.Message());
}

void ReportException(v8::Isolate* isolate,
                     v8::Local<v8::Value> exception,
                     v8::Local<v8::Message> message) {
  if (message.IsEmpty()) {
    ReportException(isolate, exception);
    return;
  }
  // MessageHandler::ReportMessage(): V8's message says "Uncaught %" of the
  // exception, which for an object that is not an error, nor a proxy, is what
  // its toString() gives, under a TryCatch of its own.
  // Upstream: v8/src/execution/messages.cc
  if (!exception->IsObject() || exception->IsProxy() ||
      exception->IsNativeError()) {
    Report(isolate, exception, message, MessageText(isolate, message));
    return;
  }
  std::u16string text;
  {
    v8::TryCatch try_catch(isolate);
    try_catch.SetCaptureMessage(false);
    if (!FromV8String(isolate, exception, &text)) {
      text = u"exception";
    }
  }
  Report(isolate, exception, message, u"Uncaught " + text);
}

void ReportErrorWithoutException(v8::Isolate* isolate, std::u16string text) {
  Report(isolate, v8::Local<v8::Value>(), v8::Local<v8::Message>(),
         std::move(text));
}

}  // namespace mitto::bindings
