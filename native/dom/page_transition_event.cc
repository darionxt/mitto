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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/page_transition_event.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_page_transition_event.h"

namespace mitto {

// static
PageTransitionEvent* PageTransitionEvent::Create(
    const std::u16string& type,
    const bindings::PageTransitionEventInit& init) {
  return bindings::MakeGarbageCollected<PageTransitionEvent>(type, init);
}

// static
PageTransitionEvent* PageTransitionEvent::CreateTrusted(
    const std::u16string& type,
    bool persisted) {
  bindings::PageTransitionEventInit init;
  init.bubbles = true;
  init.cancelable = true;
  init.persisted = persisted;
  PageTransitionEvent* const event = Create(type, init);
  event->SetTrusted(true);
  return event;
}

PageTransitionEvent* PageTransitionEvent::CreatePersistedPageshow(
    base::TimeTicks navigation_start) {
  PageTransitionEvent* const event =
      CreateTrusted(u"pageshow", /*persisted=*/true);
  event->SetPlatformTimeStamp(navigation_start);
  return event;
}

PageTransitionEvent::PageTransitionEvent(
    const std::u16string& type,
    const bindings::PageTransitionEventInit& init)
    : Event(type, init), persisted_(init.persisted.value_or(false)) {}

PageTransitionEvent::~PageTransitionEvent() = default;

const bindings::WrapperTypeInfo* PageTransitionEvent::GetWrapperTypeInfo()
    const {
  return &bindings::V8PageTransitionEvent::kWrapperTypeInfo;
}

}  // namespace mitto
