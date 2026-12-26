// Copyright (C) 2001 Peter Kelly (pmk@post.com)
// Copyright (C) 2001 Tobias Anton (anton@stud.fbi.fh-darmstadt.de)
// Copyright (C) 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2003, 2005, 2006, 2008, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2013 Samsung Electronics. All rights reserved.
// Copyright (C) 2003, 2004, 2005, 2006, 2008, 2010 Apple Inc. All rights
// reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.

#include "mitto/dom/wheel_event.h"

#include "base/numerics/safe_conversions.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_wheel_event.h"
#include "mitto/dom/event_dispatcher.h"
#include "mitto/dom/event_target.h"
#include "mitto/dom/mouse_event_manager.h"
#include "mitto/dom/ui_event_with_key_state.h"
#include "mitto/dom/web_mouse_wheel_event.h"
#include "mitto/dom/window.h"

namespace mitto {

namespace {

// What stands for `value` if it is not 0, or else for its counterpart, which
// has the same sign for wheelDelta and the other one for delta.
int32_t WheelDeltaFromInit(int32_t wheel_delta, double delta) {
  return wheel_delta ? wheel_delta : base::saturated_cast<int32_t>(delta);
}

double DeltaFromInit(double delta, int32_t wheel_delta) {
  return delta
             ? delta
             : base::saturated_cast<int32_t>(-static_cast<double>(wheel_delta));
}

// kTickMultiplier: how much of wheelDelta a notch is.
constexpr int kTickMultiplier = 120;

// The interface's DOM_DELTA_PIXEL.
constexpr uint32_t kDomDeltaPixel = 0;

bindings::MouseEventInit GetMouseEventInitForWheel(
    const WebMouseWheelEvent& event,
    Window& window) {
  bindings::MouseEventInit init;
  init.bubbles = true;
  init.cancelable = event.is_blocking;
  MouseEventManager::SetCoordinates(event, &window, init);
  init.button = static_cast<int16_t>(event.button);
  init.buttons = MouseEvent::WebInputEventModifiersToButtons(event.modifiers);
  init.view = &window;
  init.composed = true;
  init.detail = event.click_count;
  UIEventWithKeyState::SetFromWebInputEventModifiers(init, event.modifiers);
  return init;
}

}  // namespace

// static
WheelEvent* WheelEvent::Create(const std::u16string& type,
                               const bindings::WheelEventInit& init) {
  return bindings::MakeGarbageCollected<WheelEvent>(type, init);
}

// crbug.com/1173525: tweak the initialization behavior.
WheelEvent::WheelEvent(const std::u16string& type,
                       const bindings::WheelEventInit& init)
    : MouseEvent(type, init),
      wheel_delta_x_(WheelDeltaFromInit(init.wheel_delta_x, init.delta_x)),
      wheel_delta_y_(WheelDeltaFromInit(init.wheel_delta_y, init.delta_y)),
      delta_x_(DeltaFromInit(init.delta_x, init.wheel_delta_x)),
      delta_y_(DeltaFromInit(init.delta_y, init.wheel_delta_y)),
      delta_z_(init.delta_z),
      delta_mode_(init.delta_mode),
      momentum_(init.momentum) {}

WheelEvent::WheelEvent(const WebMouseWheelEvent& event, Window& window)
    : MouseEvent(u"wheel", GetMouseEventInitForWheel(event, window)),
      wheel_delta_x_(base::saturated_cast<int32_t>(
          event.wheel_ticks_x * kTickMultiplier / window.DevicePixelRatio())),
      wheel_delta_y_(base::saturated_cast<int32_t>(
          event.wheel_ticks_y * kTickMultiplier / window.DevicePixelRatio())),
      delta_x_(-event.delta_x / window.DevicePixelRatio()),
      delta_y_(-event.delta_y / window.DevicePixelRatio()),
      delta_z_(0),
      delta_mode_(kDomDeltaPixel),
      momentum_(false) {}

WheelEvent::~WheelEvent() = default;

const bindings::WrapperTypeInfo* WheelEvent::GetWrapperTypeInfo() const {
  return &bindings::V8WheelEvent::kWrapperTypeInfo;
}

bool WheelEvent::IsMouseEvent() const {
  return false;
}

DispatchEventResult WheelEvent::DispatchEvent(EventDispatcher& dispatcher) {
  return dispatcher.Dispatch();
}

}  // namespace mitto
