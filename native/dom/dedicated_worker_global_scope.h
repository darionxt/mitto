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
//
// The HTML Standard's DedicatedWorkerGlobalScope, the global object of a
// dedicated worker's context, with the name that `new Worker()` gave it, and
// postMessage() and close(), which reach its Worker through the Page
// program's proxy; its other members are Known Gaps.
//
// Upstream: third_party/blink/renderer/core/workers/dedicated_worker_global_scope.h
// Upstream: third_party/blink/renderer/core/workers/dedicated_worker_global_scope.cc

#ifndef MITTO_DOM_DEDICATED_WORKER_GLOBAL_SCOPE_H_
#define MITTO_DOM_DEDICATED_WORKER_GLOBAL_SCOPE_H_

#include <optional>
#include <string>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "build/build_config.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/user_activation_state.h"
#include "mitto/dom/worker_global_scope.h"
#include "v8/include/v8-forward.h"

#if BUILDFLAG(IS_WIN)
// base/win/windows_types.h defines PostMessage as PostMessageW, as <windows.h>
// does, which would rename the member wherever it came first. Once its guard
// has seen it, the name stays the member's.
#include "base/win/windows_types.h"
#undef PostMessage
#endif  // BUILDFLAG(IS_WIN)

namespace mitto {

class AnimationFrameController;
class MessagePortChannel;
class SerializedScriptValue;
class WorkerObjectProxy;

class DedicatedWorkerGlobalScope final : public WorkerGlobalScope {
 public:
  // A new scope of a worker named `name`, on the current isolate.
  static DedicatedWorkerGlobalScope* Create(std::u16string name);

  explicit DedicatedWorkerGlobalScope(std::u16string name);
  ~DedicatedWorkerGlobalScope() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  const std::u16string& Name() const { return name_; }
  void PostMessage(v8::Local<v8::Value> message,
                   const std::vector<v8::Local<v8::Object>>& transfer,
                   bindings::ExceptionState& exception_state);
  void PostMessage(v8::Local<v8::Value> message,
                   const bindings::PostMessageOptions& options,
                   bindings::ExceptionState& exception_state);
  // close() is WorkerGlobalScope's.
  // A worker that a window started has frames; one that a worker started has
  // none, and throws.
  int32_t RequestAnimationFrame(v8::Local<v8::Function> callback,
                                bindings::ExceptionState& exception_state);
  void CancelAnimationFrame(int32_t handle);

  // What the Page uses.
  // Where postMessage() and the errors that the worker leaves uncaught go:
  // the Page program's proxy of its Worker, which outlives the scope's
  // context. Without one, as in the Page program given a script, nowhere.
  void SetObjectProxy(WorkerObjectProxy* proxy) { object_proxy_ = proxy; }
  // What runs requestAnimationFrame()'s callbacks: none for a worker that a
  // worker started, or once the worker has ended.
  void SetAnimationFrames(AnimationFrameController* animation_frames) {
    animation_frames_ = animation_frames;
  }
  WorkerObjectProxy* GetObjectProxy() const { return object_proxy_; }
  // A message of its Worker's, with the ports it transfers and whether it
  // carries a snapshot of the creator's user activation, from a task of the
  // worker's: a message event, as WorkerGlobalScope::ReceiveMessage()
  // dispatches it.
  void ReceiveMessage(SerializedScriptValue message,
                      std::vector<MessagePortChannel> ports,
                      std::optional<UserActivationSnapshot> user_activation);

 private:
  const std::u16string name_;
  raw_ptr<WorkerObjectProxy> object_proxy_ = nullptr;
  raw_ptr<AnimationFrameController> animation_frames_ = nullptr;
};

}  // namespace mitto

#endif  // MITTO_DOM_DEDICATED_WORKER_GLOBAL_SCOPE_H_
