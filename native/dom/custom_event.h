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
//
// The DOM's CustomEvent, an event of the page's own with a `detail`.
//
// Upstream: third_party/blink/renderer/core/dom/events/custom_event.h
// Upstream: third_party/blink/renderer/core/dom/events/custom_event.cc

#ifndef MITTO_DOM_CUSTOM_EVENT_H_
#define MITTO_DOM_CUSTOM_EVENT_H_

#include <string>

#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/event.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-traced-handle.h"
#include "v8/include/v8-value.h"

namespace mitto {

class CustomEvent final : public Event {
 public:
  static CustomEvent* Create(const std::u16string& type,
                             const bindings::CustomEventInit& init);

  CustomEvent(const std::u16string& type,
              const bindings::CustomEventInit& init);
  ~CustomEvent() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  v8::Local<v8::Value> Detail() const;
  void InitCustomEvent(const std::u16string& type,
                       bool bubbles,
                       bool cancelable,
                       v8::Local<v8::Value> detail);

 private:
  // Empty for null, as Blink keeps none for a detail that is null or
  // undefined.
  v8::TracedReference<v8::Value> detail_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CUSTOM_EVENT_H_
