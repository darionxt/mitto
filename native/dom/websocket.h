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
//
// The HTML Standard's WebSocket, as far as Blink's DOMWebSocket goes before
// it opens a connection: its constructor converts its protocols, checks its
// URL, holds it to the Content-Security-Policy's connect-src, which refuses
// it with an error event from a later task, and checks its protocols, each
// as WebSocketCommon::Connect() does, with Blink's errors. A socket that
// passes connects nothing: the connection is a Known Gap, which the
// constructor reports, and the socket stays CONNECTING. Its url and
// readyState are Blink's; its other members are Known Gaps.
//
// Upstream: third_party/blink/renderer/modules/websockets/dom_websocket.h
// Upstream: third_party/blink/renderer/modules/websockets/dom_websocket.cc
// Upstream: third_party/blink/renderer/modules/websockets/websocket_common.h
// Upstream: third_party/blink/renderer/modules/websockets/websocket_common.cc

#ifndef MITTO_DOM_WEBSOCKET_H_
#define MITTO_DOM_WEBSOCKET_H_

#include <stdint.h>

#include <optional>
#include <string>
#include <vector>

#include "mitto/dom/event_target.h"
#include "url/gurl.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-forward.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class Event;
class ExecutionContext;

class WebSocket final : public EventTarget {
 public:
  // WebSocketCommon::State.
  enum State : uint16_t {
    kConnecting = 0,
    kOpen = 1,
    kClosing = 2,
    kClosed = 3
  };

  // `new WebSocket(url, protocols)`, in the current context: DOMWebSocket's
  // Create(), with Chrome 157's WebSocketOptionBag off, so its protocols are a
  // string or a sequence of them.
  static WebSocket* Create(
      const std::u16string& url,
      std::optional<v8::Local<v8::Value>> protocols_or_options,
      bindings::ExceptionState& exception_state);

  explicit WebSocket(ExecutionContext* context);
  ~WebSocket() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  std::u16string Url() const;
  // CLOSED once its execution context has gone, as DOMWebSocket's
  // ContextDestroyed() closes it.
  uint16_t ReadyState();

 private:
  // DOMWebSocket::Connect() with WebSocketCommon::Connect(), up to the
  // channel's connection.
  void Connect(const std::u16string& url,
               const std::vector<std::u16string>& protocols,
               bindings::ExceptionState& exception_state);
  // Whether its execution context has gone, as Blink's
  // ExecutionContextLifecycleObserver::GetExecutionContext() is null then.
  bool HasContextGone(v8::Isolate* isolate);
  // The error event of a socket that connect-src refused, made as it
  // refused it, from a task of the WebSocket task source, as DOMWebSocket's
  // EventQueue dispatches it.
  void DispatchErrorEvent(Event* event);

  const cppgc::WeakMember<ExecutionContext> context_;
  GURL url_;
  uint16_t state_ = kConnecting;
};

}  // namespace mitto

#endif  // MITTO_DOM_WEBSOCKET_H_
