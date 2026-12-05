// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// WebTransport, as far as Blink's goes before it connects: its constructor
// checks its URL, holds it to the Content-Security-Policy's connect-src,
// which refuses it by rejecting `ready` and `closed` with a WebTransportError
// of the session, and checks its protocols and headers, each as
// WebTransport::Init() does, with Blink's errors. A transport that passes
// connects nothing: the connection is a Known Gap, which the constructor
// reports, and `ready` and `closed` give what their Known Gaps gave, a promise
// resolved with undefined and one resolved with a WebTransportCloseInfo of
// its defaults. Its other members are Known Gaps.
//
// Each promise is made when a page first reads it, as Blink's
// ScriptPromiseProperty makes it, so that a refused transport whose promises
// a page never reads rejects none.
//
// Upstream: third_party/blink/renderer/modules/webtransport/web_transport.h
// Upstream: third_party/blink/renderer/modules/webtransport/web_transport.cc

#ifndef MITTO_DOM_WEB_TRANSPORT_H_
#define MITTO_DOM_WEB_TRANSPORT_H_

#include <string>

#include "mitto/bindings/script_wrappable.h"
#include "url/gurl.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-forward.h"

namespace mitto {

namespace bindings {
class ExceptionState;
class ScriptPromiseResolver;
struct WebTransportOptions;
}  // namespace bindings

class ExecutionContext;
class WebTransportError;

class WebTransport final : public bindings::ScriptWrappable {
 public:
  // `new WebTransport(url, options)`, in the current context.
  static WebTransport* Create(const std::u16string& url,
                              const bindings::WebTransportOptions& options,
                              bindings::ExceptionState& exception_state);

  WebTransport(ExecutionContext* context, const std::u16string& url);
  ~WebTransport() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface. Each gives none once the transport's
  // execution context has gone, as Blink's ScriptPromiseProperty::Promise()
  // gives an empty promise then, which a page reads as undefined.
  v8::Local<v8::Promise> Ready();
  v8::Local<v8::Promise> Closed();

 private:
  // Whether its execution context has gone, as Blink's
  // ExecutionContextLifecycleObserver::GetExecutionContext() is null then.
  bool HasContextGone(v8::Isolate* isolate);
  // WebTransport::Init(), up to the connection.
  void Init(const std::u16string& url_for_diagnostics,
            const bindings::WebTransportOptions& options,
            bindings::ExceptionState& exception_state);

  const cppgc::WeakMember<ExecutionContext> context_;
  // The URL as it was given, which Init() checks.
  const std::u16string url_string_;
  GURL url_;
  // The error that `ready` and `closed` are rejected with, once the
  // Content-Security-Policy has refused the transport.
  cppgc::Member<WebTransportError> refusal_;
  cppgc::Member<bindings::ScriptPromiseResolver> ready_;
  cppgc::Member<bindings::ScriptPromiseResolver> closed_;
};

}  // namespace mitto

#endif  // MITTO_DOM_WEB_TRANSPORT_H_
