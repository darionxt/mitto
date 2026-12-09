// Copyright (C) 2013 Google Inc. All rights reserved.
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

#include "mitto/dom/text_encoder.h"

#include <stdint.h>

#include <string>
#include <tuple>

#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/v8_text_encoder.h"
#include "mitto/encoding/text_codec_utf8.h"
#include "v8/include/v8-array-buffer.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

namespace {

// The bytes that `view` sees, which stay where they are while no script runs.
base::span<uint8_t> BytesOf(v8::Local<v8::ArrayBufferView> view) {
  // Asking for the buffer moves the bytes of a view that V8 keeps on its heap
  // off it, which a page cannot see.
  const v8::Local<v8::ArrayBuffer> buffer = view->Buffer();
  const size_t length = view->ByteLength();
  if (!length) {
    return {};
  }
  // SAFETY: V8 gives the buffer's data and its length in bytes, and a view's
  // bytes lie within its buffer.
  return UNSAFE_BUFFERS(base::span(static_cast<uint8_t*>(buffer->Data()),
                                   buffer->ByteLength()))
      .subspan(view->ByteOffset(), length);
}

}  // namespace

// static
TextEncoder* TextEncoder::Create(bindings::ExceptionState&) {
  return bindings::MakeGarbageCollected<TextEncoder>();
}

TextEncoder::TextEncoder() = default;
TextEncoder::~TextEncoder() = default;

const bindings::WrapperTypeInfo* TextEncoder::GetWrapperTypeInfo() const {
  return &bindings::V8TextEncoder::kWrapperTypeInfo;
}

std::u16string TextEncoder::Encoding() const {
  return u"utf-8";
}

v8::Local<v8::Uint8Array> TextEncoder::Encode(
    const std::u16string& input,
    bindings::ExceptionState& exception_state) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const std::string bytes = EncodeUtf8(input);
  // Blink's kThrowExceptionWhenTextEncodeOOM, on by default: a buffer that
  // cannot be had throws.
  v8::Local<v8::ArrayBuffer> buffer;
  if (!v8::ArrayBuffer::MaybeNew(isolate, bytes.size()).ToLocal(&buffer)) {
    exception_state.ThrowDOMException("UnknownError",
                                      "Failed to allocate buffer.");
    return v8::Local<v8::Uint8Array>();
  }
  if (!bytes.empty()) {
    // SAFETY: the new buffer holds bytes.size() bytes.
    UNSAFE_BUFFERS(
        base::span(static_cast<uint8_t*>(buffer->Data()), bytes.size()))
        .copy_from(base::as_byte_span(bytes));
  }
  return v8::Uint8Array::New(buffer, 0, bytes.size());
}

v8::Local<v8::Object> TextEncoder::EncodeInto(
    const std::u16string& source,
    v8::Local<v8::Uint8Array> destination) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::Local<v8::Context> context = isolate->GetCurrentContext();
  const Utf8EncodeIntoResult result =
      EncodeUtf8Into(source, BytesOf(destination));
  // TextEncoderEncodeIntoResult, as Blink's ToV8 of a dictionary writes it.
  const v8::Local<v8::Object> object = v8::Object::New(isolate);
  std::ignore = object->CreateDataProperty(
      context, v8::String::NewFromUtf8Literal(isolate, "read"),
      v8::Number::New(isolate, static_cast<double>(result.code_units_read)));
  std::ignore = object->CreateDataProperty(
      context, v8::String::NewFromUtf8Literal(isolate, "written"),
      v8::Number::New(isolate, static_cast<double>(result.bytes_written)));
  return object;
}

}  // namespace mitto
