// Copyright (C) 2001 Peter Kelly (pmk@post.com)
// Copyright (C) 2001 Tobias Anton (anton@stud.fbi.fh-darmstadt.de)
// Copyright (C) 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2003, 2004, 2005, 2006, 2008, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2013 Samsung Electronics. All rights reserved.
// Copyright (C) 2003, 2005, 2006, 2008, 2010 Apple Inc. All rights reserved.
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
//
// The UI Events specification's WheelEvent, with the legacy members that give
// its distance the other way round.
//
// Upstream: third_party/blink/renderer/core/events/wheel_event.h
// Upstream: third_party/blink/renderer/core/events/wheel_event.cc

#ifndef MITTO_DOM_WHEEL_EVENT_H_
#define MITTO_DOM_WHEEL_EVENT_H_

#include <stdint.h>

#include <string>

#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/mouse_event.h"

namespace mitto {

class Window;
struct WebMouseWheelEvent;

class WheelEvent final : public MouseEvent {
 public:
  static WheelEvent* Create(const std::u16string& type,
                            const bindings::WheelEventInit& init);

  WheelEvent(const std::u16string& type, const bindings::WheelEventInit& init);
  // The event of a wheel that turned, for a node of `window`.
  WheelEvent(const WebMouseWheelEvent& event, Window& window);
  ~WheelEvent() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  // Positive when scrolling right.
  double DeltaX() const { return delta_x_; }
  // Positive when scrolling down.
  double DeltaY() const { return delta_y_; }
  double DeltaZ() const { return delta_z_; }
  uint32_t DeltaMode() const { return delta_mode_; }
  int32_t WheelDelta() const {
    return wheel_delta_y_ ? wheel_delta_y_ : wheel_delta_x_;
  }
  int32_t WheelDeltaX() const { return wheel_delta_x_; }
  int32_t WheelDeltaY() const { return wheel_delta_y_; }
  bool Momentum() const { return momentum_; }

  // Event:
  bool IsMouseEvent() const override;
  // WheelEvent doesn't modify the event path, but its parent MouseEvent does.
  // So we need to override its parent's DispatchEvent.
  DispatchEventResult DispatchEvent(EventDispatcher& dispatcher) override;

 private:
  int32_t wheel_delta_x_;
  int32_t wheel_delta_y_;
  double delta_x_;
  double delta_y_;
  double delta_z_;
  uint32_t delta_mode_;
  bool momentum_;
};

}  // namespace mitto

#endif  // MITTO_DOM_WHEEL_EVENT_H_
