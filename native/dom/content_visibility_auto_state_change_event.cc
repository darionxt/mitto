// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/display_lock/content_visibility_auto_state_change_event.cc

#include "mitto/dom/content_visibility_auto_state_change_event.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_content_visibility_auto_state_change_event.h"

namespace mitto {

// static
ContentVisibilityAutoStateChangeEvent*
ContentVisibilityAutoStateChangeEvent::Create(
    const std::u16string& type,
    const bindings::ContentVisibilityAutoStateChangeEventInit& init) {
  return bindings::MakeGarbageCollected<ContentVisibilityAutoStateChangeEvent>(
      type, init);
}

// static
ContentVisibilityAutoStateChangeEvent*
ContentVisibilityAutoStateChangeEvent::CreateTrusted(bool skipped) {
  bindings::ContentVisibilityAutoStateChangeEventInit init;
  init.bubbles = true;
  init.cancelable = true;
  init.skipped = skipped;
  ContentVisibilityAutoStateChangeEvent* const event =
      Create(u"contentvisibilityautostatechange", init);
  event->SetTrusted(true);
  return event;
}

ContentVisibilityAutoStateChangeEvent::ContentVisibilityAutoStateChangeEvent(
    const std::u16string& type,
    const bindings::ContentVisibilityAutoStateChangeEventInit& init)
    : Event(type, init), skipped_(init.skipped) {}

ContentVisibilityAutoStateChangeEvent::
    ~ContentVisibilityAutoStateChangeEvent() = default;

const bindings::WrapperTypeInfo*
ContentVisibilityAutoStateChangeEvent::GetWrapperTypeInfo() const {
  return &bindings::V8ContentVisibilityAutoStateChangeEvent::kWrapperTypeInfo;
}

}  // namespace mitto
