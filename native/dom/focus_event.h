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
//
// The UI Events specification's FocusEvent, whose related target is the
// element that the focus leaves or goes to, as each tree sees it.
//
// Upstream: third_party/blink/renderer/core/events/focus_event.h
// Upstream: third_party/blink/renderer/core/events/focus_event.cc

#ifndef MITTO_DOM_FOCUS_EVENT_H_
#define MITTO_DOM_FOCUS_EVENT_H_

#include <string>

#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/ui_event.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class FocusEvent final : public UIEvent {
 public:
  static FocusEvent* Create(const std::u16string& type,
                            const bindings::FocusEventInit& init);

  FocusEvent(const std::u16string& type, const bindings::FocusEventInit& init);
  ~FocusEvent() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The member of the interface, and Event's, as a dispatch retargets it.
  EventTarget* RelatedTarget() const override;
  void SetRelatedTarget(EventTarget* target) override;

  // Event:
  DispatchEventResult DispatchEvent(EventDispatcher& dispatcher) override;

 private:
  cppgc::Member<EventTarget> related_target_;
};

}  // namespace mitto

#endif  // MITTO_DOM_FOCUS_EVENT_H_
