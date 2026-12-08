// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/events/interest_event.cc

#include "mitto/dom/interest_event.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_interest_event.h"
#include "mitto/dom/element.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

// static
InterestEvent* InterestEvent::Create(const std::u16string& type,
                                     const bindings::InterestEventInit& init) {
  return bindings::MakeGarbageCollected<InterestEvent>(type, init);
}

InterestEvent::InterestEvent(const std::u16string& type,
                             const bindings::InterestEventInit& init)
    : Event(type, init), source_(init.source) {}

InterestEvent::~InterestEvent() = default;

const bindings::WrapperTypeInfo* InterestEvent::GetWrapperTypeInfo() const {
  return &bindings::V8InterestEvent::kWrapperTypeInfo;
}

Element* InterestEvent::Source() const {
  // A shadow root's host, or the source itself: an element either way.
  return static_cast<Element*>(Retarget(source_.Get()));
}

EventTarget* InterestEvent::ReferenceSource() const {
  return source_.Get();
}

void InterestEvent::Trace(cppgc::Visitor* visitor) const {
  Event::Trace(visitor);
  visitor->Trace(source_);
}

}  // namespace mitto
