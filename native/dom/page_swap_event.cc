// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/page_swap_event.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_page_swap_event.h"
#include "mitto/dom/navigation_activation.h"
#include "mitto/dom/view_transition.h"

namespace mitto {

// static
PageSwapEvent* PageSwapEvent::Create(const std::u16string& type,
                                     const bindings::PageSwapEventInit& init) {
  return bindings::MakeGarbageCollected<PageSwapEvent>(type, init);
}

PageSwapEvent::PageSwapEvent(const std::u16string& type,
                             const bindings::PageSwapEventInit& init)
    : Event(type, init),
      activation_(init.activation),
      view_transition_(init.view_transition) {}

PageSwapEvent::~PageSwapEvent() = default;

const bindings::WrapperTypeInfo* PageSwapEvent::GetWrapperTypeInfo() const {
  return &bindings::V8PageSwapEvent::kWrapperTypeInfo;
}

void PageSwapEvent::Trace(cppgc::Visitor* visitor) const {
  Event::Trace(visitor);
  visitor->Trace(activation_);
  visitor->Trace(view_transition_);
}

NavigationActivation* PageSwapEvent::Activation() const {
  return activation_.Get();
}

mitto::ViewTransition* PageSwapEvent::ViewTransition() const {
  return view_transition_.Get();
}

}  // namespace mitto
