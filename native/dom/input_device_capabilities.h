// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The Input Device Capabilities specification's InputDeviceCapabilities, which
// says of a UIEvent's device whether it fires touch events. A window keeps the
// two that its events give, as Blink's InputDeviceCapabilitiesConstants does,
// so that each event of a mouse or a keyboard gives the same object.
//
// Upstream: third_party/blink/renderer/core/input/input_device_capabilities.h
// Upstream: third_party/blink/renderer/core/input/input_device_capabilities.cc

#ifndef MITTO_DOM_INPUT_DEVICE_CAPABILITIES_H_
#define MITTO_DOM_INPUT_DEVICE_CAPABILITIES_H_

#include "mitto/bindings/script_wrappable.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace bindings {
struct InputDeviceCapabilitiesInit;
}  // namespace bindings

class InputDeviceCapabilities final : public bindings::ScriptWrappable {
 public:
  static InputDeviceCapabilities* Create(
      const bindings::InputDeviceCapabilitiesInit& init);

  explicit InputDeviceCapabilities(bool fires_touch_events);
  ~InputDeviceCapabilities() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The member of the interface.
  bool FiresTouchEvents() const { return fires_touch_events_; }

 private:
  // Whether this device dispatches touch events. This mainly lets developers
  // avoid handling both touch and mouse events dispatched for a single user
  // action.
  const bool fires_touch_events_;
};

class InputDeviceCapabilitiesConstants final
    : public cppgc::GarbageCollected<InputDeviceCapabilitiesConstants> {
 public:
  InputDeviceCapabilitiesConstants();
  ~InputDeviceCapabilitiesConstants();

  void Trace(cppgc::Visitor* visitor) const;

  // Returns an InputDeviceCapabilities which has `firesTouchEvents` set to
  // value of `fires_touch`.
  InputDeviceCapabilities* FiresTouchEvents(bool fires_touch);

 private:
  cppgc::Member<InputDeviceCapabilities> fires_touch_events_;
  cppgc::Member<InputDeviceCapabilities> doesnt_fire_touch_events_;
};

}  // namespace mitto

#endif  // MITTO_DOM_INPUT_DEVICE_CAPABILITIES_H_
