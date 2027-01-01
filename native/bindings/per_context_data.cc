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
#include <stdint.h>

#include <bit>
#include <new>
#include <type_traits>

#include "base/check_op.h"
#include "base/compiler_specific.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/wrapper_type_info.h"
#include "v8/include/cppgc/allocation.h"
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
// And the one that holds whether its global object is a worklet's.
constexpr int kContextWorkletIndex = 5;

ContextGoneCheck g_context_gone_check = nullptr;

// The interface objects that a context made, in a table by
// WrapperTypeInfo::index, as V8PerContextData's constructor map, a
// HeapHashMap, holds them, so that its room follows how many the context made.
// The table's entries follow the object on V8's C++ heap, in the room that
// AdditionalBytes gave it, so that V8 finds the object that holds each
// reference and records the young functions of an old one. V8's collector
// traces them on threads of its own while scripts run, so the room of one never
// changes: a context that needs more gets a larger one, and the collector takes
// the old.
class InterfaceObjects final : public v8::Object::Wrappable {
 public:
  using Reference = v8::TracedReference<v8::Function>;

  // The index of an empty entry, which no interface has.
  static constexpr uint16_t kNoIndex = UINT16_MAX;

  // An entry of the table, open addressing with linear probing.
  struct Entry {
    void Trace(cppgc::Visitor* visitor) const { visitor->Trace(reference); }

    Reference reference;
    uint16_t index = kNoIndex;
  };

  // The room of a context's first table, a power of two: a new frame's window
  // makes a few interface objects.
  static constexpr size_t kFirstCapacity = 16;

  // Room for `capacity` entries, a power of two, with those that `smaller`
  // holds, if any.
  static InterfaceObjects* Make(size_t capacity,
                                const InterfaceObjects* smaller) {
    return cppgc::MakeGarbageCollected<InterfaceObjects>(
        v8::Isolate::GetCurrent()->GetCppHeap()->GetAllocationHandle(),
        cppgc::AdditionalBytes(capacity * sizeof(Entry)), capacity, smaller);
  }

  // Only Make() calls this, with the room after the object.
  InterfaceObjects(size_t capacity, const InterfaceObjects* smaller)
      : capacity_(capacity) {
    CHECK(std::has_single_bit(capacity_));
    for (size_t i = 0; i < capacity_; ++i) {
      // SAFETY: AdditionalBytes made room for `capacity_` entries.
      new (UNSAFE_BUFFERS(entries() + i)) Entry();
    }
    if (smaller) {
      CHECK_LE(smaller->size_ * 2, capacity_);
      for (size_t i = 0; i < smaller->capacity_; ++i) {
        const Entry& old = smaller->entry(i);
        if (old.index != kNoIndex) {
          Entry& entry = Find(old.index);
          entry.index = old.index;
          entry.reference = old.reference;
          ++size_;
        }
      }
    }
  }

  const char* GetHumanReadableName() const override {
    return "V8PerContextData";
  }

  void Trace(cppgc::Visitor* visitor) const override {
    v8::Object::Wrappable::Trace(visitor);
    for (size_t i = 0; i < capacity_; ++i) {
      visitor->Trace(entry(i));
    }
  }

  size_t capacity() const { return capacity_; }

  // Whether one more keeps the table at most half full, so that a search
  // always meets an empty entry.
  bool HasRoomForOneMore() const { return (size_ + 1) * 2 <= capacity_; }

  v8::Local<v8::Function> Get(v8::Isolate* isolate, uint16_t index) const {
    const Entry& entry = Find(index);
    if (entry.index == kNoIndex) {
      return v8::Local<v8::Function>();
    }
    return entry.reference.Get(isolate);
  }

  void Set(v8::Isolate* isolate,
           uint16_t index,
           v8::Local<v8::Function> interface_object) {
    CHECK_NE(index, kNoIndex);
    Entry& entry = Find(index);
    if (entry.index == kNoIndex) {
      CHECK(HasRoomForOneMore());
      entry.index = index;
      ++size_;
    }
    entry.reference.Reset(isolate, interface_object);
  }

 private:
  Entry* entries() const {
    // SAFETY: the entries follow the object.
    return reinterpret_cast<Entry*>(UNSAFE_BUFFERS(
        reinterpret_cast<char*>(const_cast<InterfaceObjects*>(this)) +
        sizeof(InterfaceObjects)));
  }

  Entry& entry(size_t position) const {
    CHECK_LT(position, capacity_);
    // SAFETY: checked against the capacity.
    return UNSAFE_BUFFERS(entries()[position]);
  }

  // The entry of `index`, or the empty one where it would go. Fibonacci
  // hashing, which takes the high bits of the product, spreads indexes that
  // are close to each other.
  Entry& Find(uint16_t index) const {
    const size_t mask = capacity_ - 1;
    size_t position =
        (uint32_t{index} * 2654435769u) >> (32 - std::countr_zero(capacity_));
    while (entry(position).index != kNoIndex &&
           entry(position).index != index) {
      position = (position + 1) & mask;
    }
    return entry(position);
  }

  const size_t capacity_;
  size_t size_ = 0;
};

// The entries after the object start where they may.
static_assert(sizeof(InterfaceObjects) % alignof(InterfaceObjects::Entry) == 0);
// Nothing destroys them: the collector frees their references' nodes.
static_assert(std::is_trivially_destructible_v<InterfaceObjects::Entry>);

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
  if (!objects || !objects->HasRoomForOneMore()) {
    InterfaceObjects* const larger = InterfaceObjects::Make(
        objects ? objects->capacity() * 2 : InterfaceObjects::kFirstCapacity,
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
  objects->Set(isolate, info.index, interface_object);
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

void SetWorklet(v8::Local<v8::Context> context) {
  context->SetEmbedderDataV2(kContextWorkletIndex,
                             v8::True(v8::Isolate::GetCurrent()));
}

bool IsWorklet(v8::Local<v8::Context> context) {
  if (context.IsEmpty() || context->GetNumberOfEmbedderDataFields() <=
                               static_cast<uint32_t>(kContextWorkletIndex)) {
    return false;
  }
  const v8::Local<v8::Data> data =
      context->GetEmbedderDataV2(kContextWorkletIndex);
  return data->IsValue() && data.As<v8::Value>()->IsTrue();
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
