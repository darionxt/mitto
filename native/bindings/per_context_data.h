// Copyright (C) 2012 Google Inc. All rights reserved.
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
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the bindings keep for each context of a Page's isolate, as Blink keeps
// it in V8PerContextData and ScriptState: the interface objects the context
// made, whether it is a secure context, whether it is a worklet's, whether it
// is still valid, and in which context a binding call makes the wrappers it
// returns.
//
// A Page has a context for each of its frames' windows, so what differs from
// one document to another is kept with its context, not with the isolate.
//
// Upstream: third_party/blink/renderer/platform/bindings/v8_per_context_data.h
// Upstream: third_party/blink/renderer/platform/bindings/v8_per_context_data.cc
// Upstream: third_party/blink/renderer/platform/bindings/script_state.h

#ifndef MITTO_BINDINGS_PER_CONTEXT_DATA_H_
#define MITTO_BINDINGS_PER_CONTEXT_DATA_H_

#include "base/memory/raw_ptr.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"

namespace mitto::bindings {

struct WrapperTypeInfo;

// The interface object that `context` made for `info`, or an empty handle if
// it has made none yet, as Blink's V8PerContextData finds it in its
// constructor map.
v8::Local<v8::Function> FindInterfaceObject(v8::Local<v8::Context> context,
                                            const WrapperTypeInfo& info);

// Keeps the interface object that `context` made for `info`, for as long as
// the context lives, as V8PerContextData::ConstructorForTypeSlowCase() adds it
// to its constructor map.
//
// They are kept on the C++ heap, as Blink keeps them, not in a collection of
// V8's: finding or keeping one runs none of V8's builtins, which fail once a
// script has used its stack up. So a script at the stack limit that makes a
// wrapper of an interface for the first time, as reportError() makes an
// ErrorEvent's, still gets one, as in Chrome.
void AddInterfaceObject(v8::Local<v8::Context> context,
                        const WrapperTypeInfo& info,
                        v8::Local<v8::Function> interface_object);

// Says whether `context` is a secure context, which decides whether it gets
// the members that Web IDL's [SecureContext] puts behind one. Each document's
// origin decides it for the context made for that document, and a dedicated
// worker's creator for the worker's. Set before the context installs what it
// decides.
void SetSecureContext(v8::Local<v8::Context> context, bool secure);

// Whether `context` is a secure context. One that was never told, as the Page
// program's command line makes, is one, as a file: page is.
bool IsSecureContext(v8::Local<v8::Context> context);

// Says whether `context` is cross-origin isolated, which decides whether it
// gets the members that [CrossOriginIsolated] and
// [CrossOriginIsolatedOrRuntimeEnabled] put behind its capability. Set before
// the context installs what it decides.
void SetCrossOriginIsolated(v8::Local<v8::Context> context, bool isolated);

// Whether `context` is cross-origin isolated. One that was never told is not.
bool IsCrossOriginIsolated(v8::Local<v8::Context> context);

// Says that the global object of `context` is a worklet's. Set before the
// context installs what it decides.
void SetWorklet(v8::Local<v8::Context> context);

// Whether the global object of `context` is a worklet's, which a window's
// isolate has beside its windows, as Blink runs a paint worklet on the main
// thread. One that was never told is not.
bool IsWorklet(v8::Local<v8::Context> context);

// Whether the execution context of `context` has gone, as the embedder
// answers it: a window's once its frame goes or navigates to another
// document. The Page program sets it once, before any context; without it,
// none has.
using ContextGoneCheck = bool (*)(v8::Isolate* isolate,
                                  v8::Local<v8::Context> context);
void SetContextGoneCheck(ContextGoneCheck check);

// Whether `context` has gone, as Blink's ScriptState::ContextIsValid() is
// false once LocalWindowProxy::DisposeContext() has disposed its
// V8PerContextData: after that, the promises that the bindings make in it
// settle nothing (script_promise.h), and the constructs that its global
// exposes and no script had read give undefined (idl_member_installer.h).
bool IsContextGone(v8::Isolate* isolate, v8::Local<v8::Context> context);

// The relevant realm of a binding call's receiver, where the call makes the
// wrappers that it returns, as Blink's bindings convert a return value with
// the receiver's ScriptState (ScriptState::ForRelevantRealm()). While one is
// in scope, and the isolate's current context is still the one it was made
// in, ScriptWrappable::ToV8() makes a new wrapper in the receiver's context.
// Outside one, or once a script of another context runs inside it, wrappers
// are made in the current context, as for a constructor's or a static
// operation's call, which have no receiver.
//
// A call of a [CrossOrigin] member, whose receiver may be a window of another
// origin, has a scope of no receiver: what the scripts that run within it make
// is of their own realm.
//
// It lives on the stack, though PerIsolateData points at the innermost one.
class ReceiverRealmScope final {
 public:
  ReceiverRealmScope(v8::Isolate* isolate, v8::Local<v8::Object> receiver);
  // One of no receiver, for what a call makes in the current realm whatever
  // its receiver, such as a DOMException that it throws.
  explicit ReceiverRealmScope(v8::Isolate* isolate);
  // One whose wrappers go in `realm`, as a node that [NodeWrapInOwnContext]
  // returns goes in its own document's.
  ReceiverRealmScope(v8::Isolate* isolate, v8::Local<v8::Context> realm);

  ReceiverRealmScope(const ReceiverRealmScope&) = delete;
  ReceiverRealmScope& operator=(const ReceiverRealmScope&) = delete;

  ~ReceiverRealmScope();

  // The context in which ToV8() makes a new wrapper now: the receiver's of
  // the innermost scope while it holds, and otherwise the current one.
  static v8::Local<v8::Context> CreationContext(v8::Isolate* isolate);

 private:
  const raw_ptr<v8::Isolate> isolate_;
  const raw_ptr<ReceiverRealmScope> outer_;
  // The isolate's current context when the call began.
  v8::Local<v8::Context> current_;
  // The receiver's creation context, or an empty one if it has none.
  v8::Local<v8::Context> receiver_;
};

}  // namespace mitto::bindings

#endif  // MITTO_BINDINGS_PER_CONTEXT_DATA_H_
