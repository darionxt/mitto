// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The HTML Standard's SubmitEvent, which a form fires as it submits, with the
// submit button that submitted it, as Blink's SubmitEvent. The submitter
// shapes the event's path with reference targets, and is not retargeted.
//
// Upstream: third_party/blink/renderer/core/html/forms/submit_event.h
// Upstream: third_party/blink/renderer/core/html/forms/submit_event.cc

#ifndef MITTO_DOM_SUBMIT_EVENT_H_
#define MITTO_DOM_SUBMIT_EVENT_H_

#include <string>

#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/event.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

class HTMLElement;

class SubmitEvent final : public Event {
 public:
  static SubmitEvent* Create(const std::u16string& type,
                             const bindings::SubmitEventInit& init);

  SubmitEvent(const std::u16string& type,
              const bindings::SubmitEventInit& init);
  ~SubmitEvent() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The member of the interface.
  HTMLElement* Submitter() const { return submitter_.Get(); }

  // Event's: the submitter shapes the path with reference targets.
  EventTarget* ReferenceSource() const override;

 private:
  const cppgc::Member<HTMLElement> submitter_;
};

}  // namespace mitto

#endif  // MITTO_DOM_SUBMIT_EVENT_H_
