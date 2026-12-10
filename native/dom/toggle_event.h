// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The HTML Standard's ToggleEvent, which a details element fires once it
// opens or closes, with the state before and after.
//
// Upstream: third_party/blink/renderer/core/events/toggle_event.h
// Upstream: third_party/blink/renderer/core/events/toggle_event.cc

#ifndef MITTO_DOM_TOGGLE_EVENT_H_
#define MITTO_DOM_TOGGLE_EVENT_H_

#include <string>

#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/event.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

class Element;

class ToggleEvent final : public Event {
 public:
  static ToggleEvent* Create(const std::u16string& type,
                             const bindings::ToggleEventInit& init);
  // A trusted event that does not bubble, from `old_state` to `new_state`,
  // "open" or "closed", as Blink's details and dialog elements and popovers
  // make it: a dialog's or a popover's beforetoggle for opening can be
  // canceled, and a popover's events name the element that showed it, if
  // any.
  static ToggleEvent* CreateTrusted(const std::u16string& type,
                                    const std::u16string& old_state,
                                    const std::u16string& new_state,
                                    bool cancelable = false,
                                    Element* source = nullptr);

  ToggleEvent(const std::u16string& type,
              const bindings::ToggleEventInit& init);
  ~ToggleEvent() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  const std::u16string& OldState() const { return old_state_; }
  const std::u16string& NewState() const { return new_state_; }
  // The element that caused it, as the current target's tree sees it, which
  // a shadow tree hides behind its host, as Blink's source() does.
  Element* Source() const;

  // Event's.
  EventTarget* ReferenceSource() const override;

 private:
  const std::u16string old_state_;
  const std::u16string new_state_;
  const cppgc::Member<Element> source_;
};

}  // namespace mitto

#endif  // MITTO_DOM_TOGGLE_EVENT_H_
