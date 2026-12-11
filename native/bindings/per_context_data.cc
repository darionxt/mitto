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

#include "mitto/bindings/per_context_data.h"

#include <stddef.h>

#include <algorithm>
#include <vector>

#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/wrapper_type_info.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-cppgc.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-template.h"
#include "v8/include/v8-traced-handle.h"

namespace mitto::bindings {

namespace {

// The context's embedder data that holds the object that wraps its
// InterfaceObjects. Index 0 is Chrome's debugger's (v8-context.h).
constexpr int kContextInterfaceObjectsIndex = 1;
// And the one that holds whether it is a secure context.
constexpr int kContextSecureIndex = 2;
// And the one that holds whether it is cross-origin isolated. 4 holds the
// execution context bound to it (execution_context.cc).
constexpr int kContextCrossOriginIsolatedIndex = 3;

ContextGoneCheck g_context_gone_check = nullptr;

// The interface objects that a context made, by WrapperTypeInfo::index, as
// V8PerContextData's constructor map holds them. V8's collector traces them on
// threads of its own while scripts run, so the room of one never changes: a
// context that needs more gets a larger one, and the collector takes the old.
class InterfaceObjects final : public v8::Object::Wrappable {
 public:
  // Room for `size`, with those that `smaller` holds, if any.
  InterfaceObjects(size_t size, const InterfaceObjects* smaller)
      : objects_(size) {
    if (smaller) {
      std::ranges::copy(smaller->objects_, objects_.begin());
    }
  }

  const char* GetHumanReadableName() const override {
    return "V8PerContextData";
  }

  void Trace(cppgc::Visitor* visitor) const override {
    v8::Object::Wrappable::Trace(visitor);
    for (const v8::TracedReference<v8::Function>& object : objects_) {
      visitor->Trace(object);
    }
  }

  size_t size() const { return objects_.size(); }

  v8::Local<v8::Function> Get(v8::Isolate* isolate, size_t index) const {
    if (index >= objects_.size()) {
      return v8::Local<v8::Function>();
    }
    return objects_[index].Get(isolate);
  }

  void Set(v8::Isolate* isolate,
           size_t index,
           v8::Local<v8::Function> interface_object) {
    objects_[index].Reset(isolate, interface_object);
  }

 private:
  std::vector<v8::TracedReference<v8::Function>> objects_;
};

InterfaceObjects* InterfaceObjectsOf(v8::Isolate* isolate,
                                     v8::Local<v8::Context> context) {
  if (context->GetNumberOfEmbedderDataFields() <=
      static_cast<uint32_t>(kContextInterfaceObjectsIndex)) {
    return nullptr;
  }
  const v8::Local<v8::Data> data =
      context->GetEmbedderDataV2(kContextInterfaceObjectsIndex);
  if (!data->IsValue() || !data.As<v8::Value>()->IsObject()) {
    return nullptr;
  }
  return v8::Object::Unwrap<kInterfaceObjectsTag, InterfaceObjects>(
      isolate, data.As<v8::Object>());
}

}  // namespace

v8::Local<v8::Function> FindInterfaceObject(v8::Local<v8::Context> context,
                                            const WrapperTypeInfo& info) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const InterfaceObjects* const objects = InterfaceObjectsOf(isolate, context);
  if (!objects) {
    return v8::Local<v8::Function>();
  }
  return objects->Get(isolate, info.index);
}

void AddInterfaceObject(v8::Local<v8::Context> context,
                        const WrapperTypeInfo& info,
                        v8::Local<v8::Function> interface_object) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  InterfaceObjects* objects = InterfaceObjectsOf(isolate, context);
  const size_t index = info.index;
  if (!objects || index >= objects->size()) {
    // Twice the room, at least, so that a context that makes many grows a
    // few times.
    InterfaceObjects* const larger = MakeGarbageCollected<InterfaceObjects>(
        std::max(index + 1, objects ? objects->size() * 2 : size_t{0}),
        objects);
    // Making a holder runs nothing of a script's.
    const v8::Local<v8::Object> holder = PerIsolateData::From(isolate)
                                             ->HolderTemplate(isolate)
                                             ->NewInstance(context)
                                             .ToLocalChecked();
    v8::Object::Wrap<kInterfaceObjectsTag>(isolate, holder, larger);
    context->SetEmbedderDataV2(kContextInterfaceObjectsIndex, holder);
    objects = larger;
  }
  objects->Set(isolate, index, interface_object);
}

void SetContextGoneCheck(ContextGoneCheck check) {
  g_context_gone_check = check;
}

bool IsContextGone(v8::Isolate* isolate, v8::Local<v8::Context> context) {
  return g_context_gone_check && g_context_gone_check(isolate, context);
}

void SetSecureContext(v8::Local<v8::Context> context, bool secure) {
  context->SetEmbedderDataV2(
      kContextSecureIndex, v8::Boolean::New(v8::Isolate::GetCurrent(), secure));
}

bool IsSecureContext(v8::Local<v8::Context> context) {
  if (context.IsEmpty() || context->GetNumberOfEmbedderDataFields() <=
                               static_cast<uint32_t>(kContextSecureIndex)) {
    return true;
  }
  const v8::Local<v8::Data> data =
      context->GetEmbedderDataV2(kContextSecureIndex);
  if (!data->IsValue() || !data.As<v8::Value>()->IsBoolean()) {
    return true;
  }
  return data.As<v8::Boolean>()->Value();
}

void SetCrossOriginIsolated(v8::Local<v8::Context> context, bool isolated) {
  context->SetEmbedderDataV2(
      kContextCrossOriginIsolatedIndex,
      v8::Boolean::New(v8::Isolate::GetCurrent(), isolated));
}

bool IsCrossOriginIsolated(v8::Local<v8::Context> context) {
  if (context.IsEmpty() ||
      context->GetNumberOfEmbedderDataFields() <=
          static_cast<uint32_t>(kContextCrossOriginIsolatedIndex)) {
    return false;
  }
  const v8::Local<v8::Data> data =
      context->GetEmbedderDataV2(kContextCrossOriginIsolatedIndex);
  return data->IsValue() && data.As<v8::Value>()->IsBoolean() &&
         data.As<v8::Boolean>()->Value();
}

ReceiverRealmScope::ReceiverRealmScope(v8::Isolate* isolate,
                                       v8::Local<v8::Object> receiver)
    : isolate_(isolate),
      outer_(PerIsolateData::From(isolate)->receiver_realm_scope()),
      current_(isolate->GetCurrentContext()) {
  // A global proxy whose global was detached, as a frame's window that has
  // gone, has no creation context: its call makes wrappers in the current
  // one.
  v8::Local<v8::Context> receiver_context;
  if (receiver->GetCreationContext(isolate).ToLocal(&receiver_context)) {
    receiver_ = receiver_context;
  }
  PerIsolateData::From(isolate)->set_receiver_realm_scope(this);
}

ReceiverRealmScope::ReceiverRealmScope(v8::Isolate* isolate)
    : isolate_(isolate),
      outer_(PerIsolateData::From(isolate)->receiver_realm_scope()),
      current_(isolate->GetCurrentContext()) {
  PerIsolateData::From(isolate)->set_receiver_realm_scope(this);
}

ReceiverRealmScope::ReceiverRealmScope(v8::Isolate* isolate,
                                       v8::Local<v8::Context> realm)
    : isolate_(isolate),
      outer_(PerIsolateData::From(isolate)->receiver_realm_scope()),
      current_(isolate->GetCurrentContext()),
      receiver_(realm) {
  PerIsolateData::From(isolate)->set_receiver_realm_scope(this);
}

ReceiverRealmScope::~ReceiverRealmScope() {
  PerIsolateData::From(isolate_)->set_receiver_realm_scope(outer_);
}

// static
v8::Local<v8::Context> ReceiverRealmScope::CreationContext(
    v8::Isolate* isolate) {
  const v8::Local<v8::Context> current = isolate->GetCurrentContext();
  const ReceiverRealmScope* const scope =
      PerIsolateData::From(isolate)->receiver_realm_scope();
  if (!scope || scope->receiver_.IsEmpty() || scope->current_ != current) {
    return current;
  }
  return scope->receiver_;
}

}  // namespace mitto::bindings
