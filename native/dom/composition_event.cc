// Copyright (C) 2009 Apple Inc. All rights reserved.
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

#include "mitto/dom/composition_event.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_composition_event.h"

namespace mitto {

// static
CompositionEvent* CompositionEvent::Create(
    const std::u16string& type,
    const bindings::CompositionEventInit& init) {
  return bindings::MakeGarbageCollected<CompositionEvent>(type, init);
}

CompositionEvent::CompositionEvent(const std::u16string& type,
                                   const bindings::CompositionEventInit& init)
    : UIEvent(type, init), data_(init.data) {}

CompositionEvent::~CompositionEvent() = default;

const bindings::WrapperTypeInfo* CompositionEvent::GetWrapperTypeInfo() const {
  return &bindings::V8CompositionEvent::kWrapperTypeInfo;
}

void CompositionEvent::InitCompositionEvent(const std::u16string& type,
                                            bool bubbles,
                                            bool cancelable,
                                            Window* view,
                                            const std::u16string& data) {
  if (IsBeingDispatched()) {
    return;
  }
  InitUIEvent(type, bubbles, cancelable, view, 0);
  data_ = data;
}

bool CompositionEvent::IsCompositionEvent() const {
  return true;
}

}  // namespace mitto
