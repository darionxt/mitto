// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/custom_event.h"

#include "mitto/bindings/v8_custom_event.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

// static
CustomEvent* CustomEvent::Create(const std::u16string& type,
                                 const bindings::CustomEventInit& init) {
  return bindings::MakeGarbageCollected<CustomEvent>(type, init);
}

CustomEvent::CustomEvent(const std::u16string& type,
                         const bindings::CustomEventInit& init)
    : Event(type, init) {
  if (!init.detail.IsEmpty() && !init.detail->IsNullOrUndefined()) {
    detail_.Reset(v8::Isolate::GetCurrent(), init.detail);
  }
}

CustomEvent::~CustomEvent() = default;

const bindings::WrapperTypeInfo* CustomEvent::GetWrapperTypeInfo() const {
  return &bindings::V8CustomEvent::kWrapperTypeInfo;
}

void CustomEvent::Trace(cppgc::Visitor* visitor) const {
  Event::Trace(visitor);
  visitor->Trace(detail_);
}

v8::Local<v8::Value> CustomEvent::Detail() const {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  if (detail_.IsEmpty()) {
    return v8::Null(isolate);
  }
  return detail_.Get(isolate);
}

void CustomEvent::InitCustomEvent(const std::u16string& type,
                                  bool bubbles,
                                  bool cancelable,
                                  v8::Local<v8::Value> detail) {
  InitEvent(type, bubbles, cancelable);
  if (!IsBeingDispatched() && !detail.IsEmpty()) {
    detail_.Reset(v8::Isolate::GetCurrent(), detail);
  }
}

}  // namespace mitto
