// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The HTML Standard's InterestEvent, which an element whose interestfor
// names a target fires at it as interest is shown or lost. Its source is the
// element that caused it, as the current target's tree sees it, which a
// shadow tree hides behind its host, as Blink's source() retargets it.
//
// Upstream: third_party/blink/renderer/core/events/interest_event.h
// Upstream: third_party/blink/renderer/core/events/interest_event.cc

#ifndef MITTO_DOM_INTEREST_EVENT_H_
#define MITTO_DOM_INTEREST_EVENT_H_

#include <string>

#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/event.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

class Element;

class InterestEvent final : public Event {
 public:
  static InterestEvent* Create(const std::u16string& type,
                               const bindings::InterestEventInit& init);

  InterestEvent(const std::u16string& type,
                const bindings::InterestEventInit& init);
  ~InterestEvent() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  Element* Source() const;

  // Event's: the source shapes the path with reference targets, which no
  // page sees.
  EventTarget* ReferenceSource() const override;

 private:
  const cppgc::Member<Element> source_;
};

}  // namespace mitto

#endif  // MITTO_DOM_INTEREST_EVENT_H_
