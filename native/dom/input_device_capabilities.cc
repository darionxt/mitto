// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/input_device_capabilities.h"

#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/v8_input_device_capabilities.h"

namespace mitto {

// static
InputDeviceCapabilities* InputDeviceCapabilities::Create(
    const bindings::InputDeviceCapabilitiesInit& init) {
  return bindings::MakeGarbageCollected<InputDeviceCapabilities>(
      init.fires_touch_events);
}

InputDeviceCapabilities::InputDeviceCapabilities(bool fires_touch_events)
    : fires_touch_events_(fires_touch_events) {}

InputDeviceCapabilities::~InputDeviceCapabilities() = default;

const bindings::WrapperTypeInfo* InputDeviceCapabilities::GetWrapperTypeInfo()
    const {
  return &bindings::V8InputDeviceCapabilities::kWrapperTypeInfo;
}

InputDeviceCapabilitiesConstants::InputDeviceCapabilitiesConstants() = default;

InputDeviceCapabilitiesConstants::~InputDeviceCapabilitiesConstants() = default;

void InputDeviceCapabilitiesConstants::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(fires_touch_events_);
  visitor->Trace(doesnt_fire_touch_events_);
}

InputDeviceCapabilities* InputDeviceCapabilitiesConstants::FiresTouchEvents(
    bool fires_touch) {
  cppgc::Member<InputDeviceCapabilities>& capabilities =
      fires_touch ? fires_touch_events_ : doesnt_fire_touch_events_;
  if (!capabilities) {
    capabilities =
        bindings::MakeGarbageCollected<InputDeviceCapabilities>(fires_touch);
  }
  return capabilities.Get();
}

}  // namespace mitto
