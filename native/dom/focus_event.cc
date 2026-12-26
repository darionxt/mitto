// Copyright (C) 2013 Google Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. AND ITS CONTRIBUTORS ``AS IS''
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
// THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL APPLE INC. OR ITS CONTRIBUTORS
// BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
// CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
// SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
// CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
// THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/focus_event.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_focus_event.h"
#include "mitto/dom/event_dispatcher.h"
#include "mitto/dom/event_path.h"
#include "mitto/dom/event_target.h"

namespace mitto {

// static
FocusEvent* FocusEvent::Create(const std::u16string& type,
                               const bindings::FocusEventInit& init) {
  return bindings::MakeGarbageCollected<FocusEvent>(type, init);
}

FocusEvent::FocusEvent(const std::u16string& type,
                       const bindings::FocusEventInit& init)
    : UIEvent(type, init), related_target_(init.related_target) {}

FocusEvent::~FocusEvent() = default;

const bindings::WrapperTypeInfo* FocusEvent::GetWrapperTypeInfo() const {
  return &bindings::V8FocusEvent::kWrapperTypeInfo;
}

void FocusEvent::Trace(cppgc::Visitor* visitor) const {
  UIEvent::Trace(visitor);
  visitor->Trace(related_target_);
}

EventTarget* FocusEvent::RelatedTarget() const {
  return related_target_.Get();
}

void FocusEvent::SetRelatedTarget(EventTarget* target) {
  related_target_ = target;
}

DispatchEventResult FocusEvent::DispatchEvent(EventDispatcher& dispatcher) {
  GetEventPath()->AdjustForRelatedTarget(dispatcher.GetNode(), RelatedTarget());
  return dispatcher.Dispatch();
}

}  // namespace mitto
