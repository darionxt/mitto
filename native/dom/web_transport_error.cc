// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/web_transport_error.h"

#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_web_transport_error.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-object.h"

namespace mitto {

// static
WebTransportError* WebTransportError::Create(
    const bindings::WebTransportErrorInit& init) {
  return bindings::MakeGarbageCollected<WebTransportError>(
      init.stream_error_code
          ? std::make_optional<uint32_t>(*init.stream_error_code)
          : std::nullopt,
      init.message.value_or(std::u16string()), ErrorSource::kStream);
}

// static
WebTransportError* WebTransportError::CreateWithStack(
    v8::Isolate* isolate,
    std::optional<uint32_t> stream_error_code,
    const std::u16string& message,
    ErrorSource source) {
  // V8ThrowDOMException::AttachStackProperty(), as for a DOMException that the
  // bindings throw, which is of the current realm.
  const bindings::ReceiverRealmScope current_realm(isolate);
  WebTransportError* const error =
      bindings::MakeGarbageCollected<WebTransportError>(stream_error_code,
                                                        message, source);
  const v8::Local<v8::Object> wrapper = error->ToV8(isolate);
  if (!isolate->IsExecutionTerminating()) {
    v8::Exception::CaptureStackTrace(isolate->GetCurrentContext(), wrapper);
  }
  return error;
}

WebTransportError::WebTransportError(std::optional<uint32_t> stream_error_code,
                                     const std::u16string& message,
                                     ErrorSource source)
    : DOMException(message, u"WebTransportError"),
      stream_error_code_(stream_error_code),
      source_(source) {}

WebTransportError::~WebTransportError() = default;

const bindings::WrapperTypeInfo* WebTransportError::GetWrapperTypeInfo() const {
  return &bindings::V8WebTransportError::kWrapperTypeInfo;
}

std::u16string WebTransportError::Source() const {
  return source_ == ErrorSource::kStream ? u"stream" : u"session";
}

}  // namespace mitto
