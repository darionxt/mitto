// Copyright (C) 2009 Google Inc. All rights reserved.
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

#include "mitto/dom/dedicated_worker_global_scope.h"

#include <optional>
#include <utility>

#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_dedicated_worker_global_scope.h"
#include "mitto/dom/animation_frame_controller.h"
#include "mitto/dom/dedicated_worker_messaging.h"
#include "mitto/dom/message_event.h"
#include "mitto/dom/message_port.h"
#include "mitto/dom/serialized_script_value.h"
#include "mitto/dom/user_activation.h"

namespace mitto {

// static
DedicatedWorkerGlobalScope* DedicatedWorkerGlobalScope::Create(
    std::u16string name) {
  return bindings::MakeGarbageCollected<DedicatedWorkerGlobalScope>(
      std::move(name));
}

DedicatedWorkerGlobalScope::DedicatedWorkerGlobalScope(std::u16string name)
    : name_(std::move(name)) {}

DedicatedWorkerGlobalScope::~DedicatedWorkerGlobalScope() = default;

const bindings::WrapperTypeInfo*
DedicatedWorkerGlobalScope::GetWrapperTypeInfo() const {
  return &bindings::V8DedicatedWorkerGlobalScope::kWrapperTypeInfo;
}

void DedicatedWorkerGlobalScope::PostMessage(
    v8::Local<v8::Value> message,
    const std::vector<v8::Local<v8::Object>>& transfer,
    bindings::ExceptionState& exception_state) {
  bindings::PostMessageOptions options;
  options.transfer = transfer;
  PostMessage(message, options, exception_state);
}

void DedicatedWorkerGlobalScope::PostMessage(
    v8::Local<v8::Value> message,
    const bindings::PostMessageOptions& options,
    bindings::ExceptionState& exception_state) {
  v8::Isolate* const isolate = exception_state.GetIsolate();
  if (!HasContext()) {
    return;
  }
  Transferables transferables;
  std::optional<SerializedScriptValue> serialized =
      MessagePort::SerializeMessageByMove(isolate, message, options.transfer,
                                          transferables);
  if (!serialized) {
    return;
  }
  std::optional<std::vector<MessagePortChannel>> channels =
      MessagePort::DisentanglePorts(isolate, transferables.message_ports);
  if (!channels) {
    return;
  }
  // Even once close() has been called, as Blink posts it.
  if (object_proxy_) {
    object_proxy_->PostMessageToWorkerObject(*std::move(serialized),
                                             *std::move(channels));
  }
}

void DedicatedWorkerGlobalScope::ReceiveMessage(
    SerializedScriptValue message,
    std::vector<MessagePortChannel> channels,
    std::optional<UserActivationSnapshot> user_activation) {
  const std::vector<cppgc::Persistent<MessagePort>> ports =
      MessagePort::EntanglePorts(this, std::move(channels));
  // A page that is not secure may have a CryptoKey of a secure window of its
  // origin, and its worker, which is as secure as the page, cannot read it.
  if (!message.CanDeserializeIn(*this)) {
    DispatchEvent(MessageEvent::CreateError(/*origin=*/std::nullopt));
    return;
  }
  // From the Worker, whose origin is the worker's: no origin, no source. The
  // snapshot is the window's, as it was when the message was sent.
  DispatchEvent(MessageEvent::CreateForMessage(
      std::move(message), /*origin=*/std::nullopt, /*source=*/nullptr,
      MessagePort::PortsOf(ports),
      user_activation
          ? bindings::MakeGarbageCollected<UserActivation>(*user_activation)
          : nullptr));
}

// DedicatedWorkerGlobalScope::requestAnimationFrame(): the callback goes to
// WorkerAnimationFrameProvider, which has no frame provider in a worker that a
// worker started, and refuses it.
int32_t DedicatedWorkerGlobalScope::RequestAnimationFrame(
    v8::Local<v8::Function> callback,
    bindings::ExceptionState& exception_state) {
  if (!animation_frames_) {
    exception_state.ThrowDOMException(
        "NotSupportedError",
        "requestAnimationFrame not supported in this Worker.");
    return 0;
  }
  return animation_frames_->RequestAnimationFrame(callback, /*legacy=*/false);
}

void DedicatedWorkerGlobalScope::CancelAnimationFrame(int32_t handle) {
  if (animation_frames_) {
    animation_frames_->CancelAnimationFrame(handle);
  }
}

}  // namespace mitto
