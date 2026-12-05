// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/web_transport.h"

#include <optional>
#include <set>
#include <string_view>
#include <tuple>

#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/script_promise.h"
#include "mitto/bindings/v8_web_transport.h"
#include "mitto/dom/content_security_policy.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/headers.h"
#include "mitto/dom/pending_script.h"
#include "mitto/dom/resolved_url.h"
#include "mitto/dom/web_transport_error.h"
#include "url/gurl.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-promise.h"

namespace mitto {

namespace {

// ValidateProtocolName(): a message for a protocol that is not valid, or none.
[[nodiscard]] std::optional<std::string_view> ValidateProtocolName(
    std::u16string_view protocol) {
  if (protocol.empty()) {
    return "Protocol name cannot be empty.";
  }
  for (const char16_t c : protocol) {
    // Protocol names are sf-strings, which are defined as sequences of
    // printable ASCII characters.
    // See <https://www.rfc-editor.org/rfc/rfc8941.html#name-strings>.
    if (c < 32 || c >= 127) {
      return "Protocol name contains invalid characters.";
    }
  }
  if (protocol.length() >= 512) {
    return "Protocol name is longer than 512 bytes.";
  }
  return std::nullopt;
}

}  // namespace

// static
WebTransport* WebTransport::Create(const std::u16string& url,
                                   const bindings::WebTransportOptions& options,
                                   bindings::ExceptionState& exception_state) {
  WebTransport* const transport = bindings::MakeGarbageCollected<WebTransport>(
      &ExecutionContext::Current());
  transport->Init(url, options, exception_state);
  if (exception_state.HadException()) {
    return nullptr;
  }
  return transport;
}

WebTransport::WebTransport(ExecutionContext* context) : context_(context) {}

WebTransport::~WebTransport() = default;

const bindings::WrapperTypeInfo* WebTransport::GetWrapperTypeInfo() const {
  return &bindings::V8WebTransport::kWrapperTypeInfo;
}

void WebTransport::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(context_);
  visitor->Trace(refusal_);
  visitor->Trace(ready_);
  visitor->Trace(closed_);
  bindings::ScriptWrappable::Trace(visitor);
}

void WebTransport::Init(const std::u16string& url_for_diagnostics,
                        const bindings::WebTransportOptions& options,
                        bindings::ExceptionState& exception_state) {
  v8::Isolate* const isolate = exception_state.GetIsolate();
  // This is an intentional spec violation due to our limited support for
  // detached realms.
  if (bindings::IsContextGone(isolate, isolate->GetCurrentContext())) {
    exception_state.ThrowDOMException("InvalidStateError",
                                      "Frame is detached.");
    return;
  }
  // KURL(NullURL(), url).
  const ResolvedURL resolved(url_for_diagnostics);
  if (!resolved.IsValid()) {
    // Do not use the parsed URL in the error message, since we want to
    // display the original URL and not the canonicalized version.
    exception_state.ThrowDOMException(
        "SyntaxError",
        base::StrCat({"The URL '", base::UTF16ToUTF8(url_for_diagnostics),
                      "' is invalid."}));
    return;
  }

  const std::u16string protocol = resolved.Protocol();
  if (protocol != u"https") {
    exception_state.ThrowDOMException(
        "SyntaxError",
        base::StrCat({"The URL's scheme must be 'https'. '",
                      base::UTF16ToUTF8(protocol), "' is not allowed."}));
    return;
  }

  if (resolved.HasFragmentIdentifier()) {
    exception_state.ThrowDOMException(
        "SyntaxError",
        base::StrCat({"The URL contains a fragment identifier ('#",
                      base::UTF16ToUTF8(resolved.FragmentIdentifier()),
                      "'). Fragment identifiers are not allowed in "
                      "WebTransport URLs."}));
    return;
  }
  const GURL url(resolved.GetString());

  ExecutionContext* const execution_context = context_.Get();
  ContentSecurityPolicy* const csp =
      execution_context->GetContentSecurityPolicy();
  if (csp &&
      !csp->AllowConnectToSource(
          url, url, ContentSecurityPolicy::RedirectStatus::kNoRedirect)) {
    refusal_ = WebTransportError::CreateWithStack(
        isolate, /*stream_error_code=*/std::nullopt,
        base::UTF8ToUTF16(base::StrCat(
            {"Refused to connect to '", ElidedUrl(url),
             "' because it violates the document's Content Security "
             "Policy"})),
        WebTransportError::ErrorSource::kSession);
  }

  // The server's certificate hashes go to the connection, and throw nothing.

  if (options.protocols) {
    std::set<std::u16string_view> encountered_protocols;
    for (const std::u16string& name : *options.protocols) {
      if (const std::optional<std::string_view> validation_error =
              ValidateProtocolName(name)) {
        exception_state.ThrowDOMException("SyntaxError", *validation_error);
        return;
      }
      if (!encountered_protocols.insert(name).second) {
        exception_state.ThrowDOMException(
            "SyntaxError", "Duplicate protocols are not allowed.");
        return;
      }
    }
  }

  if (options.headers) {
    Headers* const parsed_headers =
        Headers::Create(options.headers, exception_state);
    if (exception_state.HadException()) {
      return;
    }
    for (const auto& [name, value] : parsed_headers->list()) {
      if (base::EqualsCaseInsensitiveASCII(name, "wt-available-protocols")) {
        exception_state.ThrowTypeError(
            "The 'wt-available-protocols' header cannot be set.");
        return;
      }
      // A forbidden request header would be dropped from the connection.
    }
  }

  if (!refusal_) {
    // The connection is a Known Gap.
    bindings::PerIsolateData::From(isolate)->ReportKnownGapOfBehaviour(
        "new WebTransport");
  }
}

bool WebTransport::HasContextGone(v8::Isolate* isolate) {
  if (!context_) {
    return true;
  }
  v8::Local<v8::Context> context;
  return !ToV8(isolate)->GetCreationContext(isolate).ToLocal(&context) ||
         bindings::IsContextGone(isolate, context);
}

v8::Local<v8::Promise> WebTransport::Ready() {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  if (HasContextGone(isolate)) {
    return v8::Local<v8::Promise>();
  }
  if (!ready_) {
    ready_ = bindings::MakeGarbageCollected<bindings::ScriptPromiseResolver>(
        isolate);
    if (refusal_) {
      ready_->Reject(isolate, refusal_->ToV8(isolate));
    } else {
      ready_->Resolve(isolate);
    }
  }
  return ready_->Promise(isolate);
}

v8::Local<v8::Promise> WebTransport::Closed() {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  if (HasContextGone(isolate)) {
    return v8::Local<v8::Promise>();
  }
  if (!closed_) {
    closed_ = bindings::MakeGarbageCollected<bindings::ScriptPromiseResolver>(
        isolate);
    if (refusal_) {
      closed_->Reject(isolate, refusal_->ToV8(isolate));
    } else {
      // A WebTransportCloseInfo of its defaults, of the promise's realm, as
      // Blink converts it with the property's ScriptState.
      const v8::Local<v8::Context> context =
          bindings::ReceiverRealmScope::CreationContext(isolate);
      const v8::Context::Scope context_scope(context);
      const v8::Local<v8::Object> info = v8::Object::New(isolate);
      std::ignore = info->CreateDataProperty(
          context, v8::String::NewFromUtf8Literal(isolate, "closeCode"),
          v8::Integer::NewFromUnsigned(isolate, 0));
      std::ignore = info->CreateDataProperty(
          context, v8::String::NewFromUtf8Literal(isolate, "reason"),
          v8::String::Empty(isolate));
      closed_->Resolve(isolate, info);
    }
  }
  return closed_->Promise(isolate);
}

}  // namespace mitto
