// Copyright (C) 2007, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2013 Intel Corporation. All rights reserved.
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

#include "mitto/dom/transition_event.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_transition_event.h"
#include "mitto/dom/animation/animation.h"

namespace mitto {

// static
TransitionEvent* TransitionEvent::Create(
    const std::u16string& type,
    const bindings::TransitionEventInit& init) {
  return bindings::MakeGarbageCollected<TransitionEvent>(type, init);
}

// static
TransitionEvent* TransitionEvent::CreateTrusted(
    const std::u16string& type,
    const std::u16string& property_name,
    double elapsed_time,
    const std::u16string& pseudo_element,
    mitto::Animation* animation) {
  bindings::TransitionEventInit init;
  init.bubbles = true;
  init.cancelable = true;
  init.property_name = property_name;
  init.elapsed_time = elapsed_time;
  init.pseudo_element = pseudo_element;
  init.animation = animation;
  TransitionEvent* const event = Create(type, init);
  event->SetTrusted(true);
  return event;
}

TransitionEvent::TransitionEvent(const std::u16string& type,
                                 const bindings::TransitionEventInit& init)
    : Event(type, init),
      property_name_(init.property_name),
      elapsed_time_(init.elapsed_time),
      pseudo_element_(init.pseudo_element),
      animation_(init.animation) {}

TransitionEvent::~TransitionEvent() = default;

const bindings::WrapperTypeInfo* TransitionEvent::GetWrapperTypeInfo() const {
  return &bindings::V8TransitionEvent::kWrapperTypeInfo;
}

void TransitionEvent::Trace(cppgc::Visitor* visitor) const {
  Event::Trace(visitor);
  visitor->Trace(animation_);
}

}  // namespace mitto
