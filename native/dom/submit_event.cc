// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/submit_event.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_submit_event.h"
#include "mitto/dom/html_element.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

// static
SubmitEvent* SubmitEvent::Create(const std::u16string& type,
                                 const bindings::SubmitEventInit& init) {
  return bindings::MakeGarbageCollected<SubmitEvent>(type, init);
}

SubmitEvent::SubmitEvent(const std::u16string& type,
                         const bindings::SubmitEventInit& init)
    : Event(type, init), submitter_(init.submitter) {}

SubmitEvent::~SubmitEvent() = default;

const bindings::WrapperTypeInfo* SubmitEvent::GetWrapperTypeInfo() const {
  return &bindings::V8SubmitEvent::kWrapperTypeInfo;
}

EventTarget* SubmitEvent::ReferenceSource() const {
  return submitter_.Get();
}

void SubmitEvent::Trace(cppgc::Visitor* visitor) const {
  Event::Trace(visitor);
  visitor->Trace(submitter_);
}

}  // namespace mitto
