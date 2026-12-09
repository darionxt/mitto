// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// WebTransport's WebTransportError: a DOMException with the code of the
// stream that it is the error of, if any, and its source, "stream" or
// "session", as Blink's. A page makes one of a stream; the Runtime gives one
// of the session when a Content-Security-Policy refuses a WebTransport
// (web_transport.h).
//
// Upstream: third_party/blink/renderer/modules/webtransport/web_transport_error.h
// Upstream: third_party/blink/renderer/modules/webtransport/web_transport_error.cc

#ifndef MITTO_DOM_WEB_TRANSPORT_ERROR_H_
#define MITTO_DOM_WEB_TRANSPORT_ERROR_H_

#include <stdint.h>

#include <optional>
#include <string>

#include "mitto/dom/dom_exception.h"
#include "v8/include/v8-forward.h"

namespace mitto {

namespace bindings {
struct WebTransportErrorInit;
}  // namespace bindings

class WebTransportError final : public DOMException {
 public:
  // WebTransportErrorSource.
  enum class ErrorSource { kStream, kSession };

  // `new WebTransportError(init)`, of a stream.
  static WebTransportError* Create(const bindings::WebTransportErrorInit& init);
  // A new error whose wrapper, of the current realm, has the stack of where
  // it is made, as Blink's Create(isolate, ...) attaches it with
  // V8ThrowDOMException::AttachStackProperty().
  static WebTransportError* CreateWithStack(
      v8::Isolate* isolate,
      std::optional<uint32_t> stream_error_code,
      const std::u16string& message,
      ErrorSource source);

  WebTransportError(std::optional<uint32_t> stream_error_code,
                    const std::u16string& message,
                    ErrorSource source);
  ~WebTransportError() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  std::optional<uint32_t> StreamErrorCode() const { return stream_error_code_; }
  std::u16string Source() const;

 private:
  const std::optional<uint32_t> stream_error_code_;
  const ErrorSource source_;
};

}  // namespace mitto

#endif  // MITTO_DOM_WEB_TRANSPORT_ERROR_H_
