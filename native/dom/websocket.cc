// Copyright (C) 2011 Google Inc.  All rights reserved.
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
// Copyright 2018 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/websocket.h"

#include <set>
#include <utility>
#include <variant>

#include "base/functional/bind.h"
#include "base/strings/strcat.h"
#include "base/strings/stringprintf.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_websocket.h"
#include "mitto/dom/content_security_policy.h"
#include "mitto/dom/event.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/mixed_content_checker.h"
#include "mitto/dom/resolved_url.h"
#include "mitto/dom/window_task.h"
#include "mitto/is_potentially_trustworthy.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"

namespace mitto {

namespace {

// WebSocketCommon::IsValidSubprotocolCharacter().
bool IsValidSubprotocolCharacter(char16_t character) {
  const char16_t kMinimumProtocolCharacter = '!';  // U+0021.
  const char16_t kMaximumProtocolCharacter = '~';  // U+007E.
  // Set to true if character does not matches "separators" ABNF defined in
  // RFC2616. SP and HT are excluded since the range check excludes them.
  bool is_not_separator =
      character != '"' && character != '(' && character != ')' &&
      character != ',' && character != '/' &&
      !(character >= ':' &&
        character <=
            '@')  // U+003A - U+0040 (':', ';', '<', '=', '>', '?', '@').
      && !(character >= '[' &&
           character <= ']')  // U+005B - U+005D ('[', '\\', ']').
      && character != '{' && character != '}';
  return character >= kMinimumProtocolCharacter &&
         character <= kMaximumProtocolCharacter && is_not_separator;
}

// WebSocketCommon::IsValidSubprotocolString().
bool IsValidSubprotocolString(std::u16string_view protocol) {
  if (protocol.empty()) {
    return false;
  }
  for (const char16_t character : protocol) {
    if (!IsValidSubprotocolCharacter(character)) {
      return false;
    }
  }
  return true;
}

// WebSocketCommon::EncodeSubprotocolString().
std::string EncodeSubprotocolString(std::u16string_view protocol) {
  std::u16string builder;
  for (const char16_t character : protocol) {
    if (character < 0x20 || character > 0x7E) {
      builder += base::ASCIIToUTF16(
          base::StringPrintf("\\u%04X", static_cast<unsigned>(character)));
    } else if (character == 0x5c) {
      builder += u"\\\\";
    } else {
      builder += character;
    }
  }
  return base::UTF16ToUTF8(builder);
}

}  // namespace

// static
WebSocket* WebSocket::Create(
    const std::u16string& url,
    std::optional<v8::Local<v8::Value>> protocols_or_options,
    bindings::ExceptionState& exception_state) {
  std::vector<std::u16string> protocols_vector;
  // The binding passes an absent or undefined argument as none, for Create()
  // without protocols.
  if (protocols_or_options) {
    // V8UnionStringOrStringSequence::Create(), whose conversion throws
    // through `exception_state` what a page's own toString() or iterator
    // throws too, and ParseGenericConstructorOptions().
    bindings::DOMStringOrDOMStringSequence protocols;
    bool converted;
    {
      const bindings::TryRethrowScope rethrow(exception_state.GetIsolate(),
                                              exception_state);
      converted = bindings::FromV8DOMStringOrDOMStringSequence(
          exception_state.GetIsolate(), *protocols_or_options, exception_state,
          &protocols);
    }
    if (!converted) {
      return nullptr;
    }
    if (auto* protocol = std::get_if<std::u16string>(&protocols)) {
      protocols_vector.push_back(std::move(*protocol));
    } else {
      protocols_vector =
          std::move(std::get<std::vector<std::u16string>>(protocols));
    }
  }

  WebSocket* const websocket =
      bindings::MakeGarbageCollected<WebSocket>(&ExecutionContext::Current());
  websocket->Connect(url, protocols_vector, exception_state);

  if (exception_state.HadException()) {
    return nullptr;
  }

  return websocket;
}

WebSocket::WebSocket(ExecutionContext* context) : context_(context) {}

WebSocket::~WebSocket() = default;

const bindings::WrapperTypeInfo* WebSocket::GetWrapperTypeInfo() const {
  return &bindings::V8WebSocket::kWrapperTypeInfo;
}

void WebSocket::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(context_);
  EventTarget::Trace(visitor);
}

std::u16string WebSocket::Url() const {
  return url_.is_valid() ? base::UTF8ToUTF16(url_.spec()) : std::u16string();
}

uint16_t WebSocket::ReadyState() {
  if (state_ != kClosed && HasContextGone(v8::Isolate::GetCurrent())) {
    state_ = kClosed;
  }
  return state_;
}

bool WebSocket::HasContextGone(v8::Isolate* isolate) {
  if (!context_) {
    return true;
  }
  v8::Local<v8::Context> context;
  return !ToV8(isolate)->GetCreationContext(isolate).ToLocal(&context) ||
         bindings::IsContextGone(isolate, context);
}

void WebSocket::Connect(const std::u16string& url,
                        const std::vector<std::u16string>& protocols,
                        bindings::ExceptionState& exception_state) {
  ExecutionContext* const execution_context = context_.Get();
  // CompleteURL is not used here because this is expected to always be UTF-8,
  // and not match document encoding.
  const GURL base_url = execution_context->BaseUrl();
  ResolvedURL resolved(
      base_url.is_valid()
          ? ResolvedURL(base::UTF8ToUTF16(base_url.possibly_invalid_spec()))
          : ResolvedURL(),
      url);

  if (resolved.IsValid()) {
    if (resolved.Protocol() == u"http") {
      resolved.SetProtocol(u"ws");
    } else if (resolved.Protocol() == u"https") {
      resolved.SetProtocol(u"wss");
    }
  }

  // The context's upgrade-insecure-requests makes an insecure ws: URL wss:,
  // and its port 80 443, before the connect-src check.
  if (resolved.IsValid() &&
      (execution_context->InsecureRequestPolicy() & kUpgradeInsecureRequests) &&
      resolved.Protocol() == u"ws" &&
      !network::IsUrlPotentiallyTrustworthy(GURL(resolved.GetString()))) {
    resolved.SetProtocol(u"wss");
    if (resolved.Port() == 80) {
      resolved.SetPort(u"443");
    }
  }

  if (!resolved.IsValid()) {
    state_ = kClosed;
    exception_state.ThrowDOMException(
        "SyntaxError",
        base::StrCat({"The URL '", base::UTF16ToUTF8(url), "' is invalid."}));
    return;
  }
  const std::u16string protocol = resolved.Protocol();
  if (protocol != u"ws" && protocol != u"wss") {
    state_ = kClosed;
    exception_state.ThrowDOMException(
        "SyntaxError",
        base::StrCat({"The URL's scheme must be either 'http', 'https', 'ws', "
                      "or 'wss'. '",
                      base::UTF16ToUTF8(protocol), "' is not allowed."}));
    return;
  }

  if (resolved.HasFragmentIdentifier()) {
    state_ = kClosed;
    exception_state.ThrowDOMException(
        "SyntaxError",
        base::StrCat({"The URL contains a fragment identifier ('",
                      base::UTF16ToUTF8(resolved.FragmentIdentifier()),
                      "'). Fragment identifiers are not allowed in WebSocket "
                      "URLs."}));
    return;
  }
  url_ = GURL(resolved.GetString());

  ContentSecurityPolicy* const csp =
      execution_context->GetContentSecurityPolicy();
  if (csp &&
      !csp->AllowConnectToSource(
          url_, url_, ContentSecurityPolicy::RedirectStatus::kNoRedirect)) {
    state_ = kClosed;

    // DOMWebSocket's kAsyncError: delay the event dispatch until after the
    // current task, so that a page can listen for it, from a task that keeps
    // the socket until then.
    // The event is made now, with this time stamp, as DOMWebSocket makes it
    // before its EventQueue holds it.
    bindings::EventInit init;
    Event* const event = Event::Create(u"error", init);
    event->SetTrusted(true);
    PostTaskInContext(execution_context, TaskType::kWebSocket,
                      base::BindOnce(
                          [](cppgc::Persistent<WebSocket> websocket,
                             cppgc::Persistent<Event> event) {
                            websocket->DispatchErrorEvent(event.Get());
                          },
                          cppgc::Persistent<WebSocket>(this),
                          cppgc::Persistent<Event>(event)));
    return;
  }

  // Fail if not all elements in |protocols| are valid.
  for (const std::u16string& subprotocol : protocols) {
    if (!IsValidSubprotocolString(subprotocol)) {
      state_ = kClosed;
      exception_state.ThrowDOMException(
          "SyntaxError", base::StrCat({"The subprotocol '",
                                       EncodeSubprotocolString(subprotocol),
                                       "' is invalid."}));
      return;
    }
  }

  // Fail if there're duplicated elements in |protocols|.
  std::set<std::u16string_view> visited;
  for (const std::u16string& subprotocol : protocols) {
    if (!visited.insert(subprotocol).second) {
      state_ = kClosed;
      exception_state.ThrowDOMException(
          "SyntaxError", base::StrCat({"The subprotocol '",
                                       EncodeSubprotocolString(subprotocol),
                                       "' is duplicated."}));
      return;
    }
  }

  // WebSocketChannelImpl::Connect() begins with the mixed content check: an
  // insecure socket of a secure context that it blocks never connects, and
  // the constructor throws.
  if (!MixedContentChecker::IsWebSocketAllowed(*execution_context, url_)) {
    state_ = kClosed;
    exception_state.ThrowDOMException(
        "SecurityError",
        "An insecure WebSocket connection may not be initiated from a page "
        "loaded over HTTPS.");
    return;
  }
  // One that it lets go, to a local network, is deprecated.
  if (MixedContentChecker::IsMixedContent(
          execution_context->GetSecurityOrigin(), url_)) {
    execution_context->AddConsoleMessage(
        ConsoleLevel::kWarning,
        "Connecting to a non-secure WebSocket server from a secure origin is "
        "deprecated.");
  }

  // The channel's connection is a Known Gap: the socket stays CONNECTING.
  bindings::PerIsolateData::From(exception_state.GetIsolate())
      ->ReportKnownGapOfBehaviour("new WebSocket");
}

void WebSocket::DispatchErrorEvent(Event* event) {
  // In the socket's relevant realm, where the event gets its wrapper before
  // any listener of another realm runs, which would make it in its own.
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  v8::Local<v8::Context> context;
  if (ToV8(isolate)->GetCreationContext(isolate).ToLocal(&context)) {
    const v8::Context::Scope context_scope(context);
    event->ToV8(isolate);
  }
  DispatchEvent(event);
}

}  // namespace mitto
