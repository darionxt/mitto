// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/page_reveal_event.h"

#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_page_reveal_event.h"
#include "mitto/dom/view_transition.h"

namespace mitto {

// static
PageRevealEvent* PageRevealEvent::Create(
    const std::u16string& type,
    const bindings::PageRevealEventInit& init) {
  return bindings::MakeGarbageCollected<PageRevealEvent>(type, init);
}

// static
PageRevealEvent* PageRevealEvent::CreateTrusted() {
  PageRevealEvent* const event =
      bindings::MakeGarbageCollected<PageRevealEvent>();
  event->SetTrusted(true);
  return event;
}

// static
bindings::ScriptWrappable* PageRevealEvent::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  return bindings::MakeForKnownGap<PageRevealEvent>(
      info, bindings::V8PageRevealEvent::kWrapperTypeInfo);
}

PageRevealEvent::PageRevealEvent()
    : Event(u"pagereveal", bindings::EventInit()) {}

PageRevealEvent::PageRevealEvent(const std::u16string& type,
                                 const bindings::PageRevealEventInit& init)
    : Event(type, init), view_transition_(init.view_transition) {}

PageRevealEvent::~PageRevealEvent() = default;

const bindings::WrapperTypeInfo* PageRevealEvent::GetWrapperTypeInfo() const {
  return &bindings::V8PageRevealEvent::kWrapperTypeInfo;
}

void PageRevealEvent::Trace(cppgc::Visitor* visitor) const {
  Event::Trace(visitor);
  visitor->Trace(view_transition_);
}

mitto::ViewTransition* PageRevealEvent::ViewTransition() const {
  return view_transition_.Get();
}

}  // namespace mitto
