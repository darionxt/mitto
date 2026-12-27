// Copyright 2015 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the mouse gives the widget of a window: Blink's WebMouseEvent.
//
// Upstream: third_party/blink/common/input/web_mouse_event.cc
// Upstream: third_party/blink/public/common/input/web_mouse_event.h

#ifndef MITTO_DOM_WEB_MOUSE_EVENT_H_
#define MITTO_DOM_WEB_MOUSE_EVENT_H_

#include <stdint.h>

#include "base/time/time.h"
#include "mitto/dom/web_input_event.h"
#include "ui/gfx/geometry/point_f.h"

namespace mitto {

struct WebMouseEvent {
  // Of the types of WebInputEvent, those that a move or a button gives.
  enum class Type { kMouseDown, kMouseUp, kMouseMove, kMouseLeave };

  bool IsButton() const {
    return type == Type::kMouseDown || type == Type::kMouseUp;
  }

  // IsMouseButtonDown().
  bool HasButtonDown() const {
    constexpr uint32_t kMouseButtonModifiers =
        WebInputEvent::kLeftButtonDown | WebInputEvent::kMiddleButtonDown |
        WebInputEvent::kRightButtonDown | WebInputEvent::kBackButtonDown |
        WebInputEvent::kForwardButtonDown;
    return (modifiers & kMouseButtonModifiers) != 0;
  }

  // Whether nothing moved but the page under the mouse: Blink then says what
  // the mouse leaves and enters, and fires no move.
  bool IsFake() const {
    return (modifiers & WebInputEvent::kRelativeMotionEvent) != 0;
  }

  // Whether `event`, a later one of the same frame, may join this one.
  bool CanCoalesce(const WebMouseEvent& event) const {
    return type == Type::kMouseMove && type == event.type &&
           modifiers == event.modifiers;
  }

  Type type = Type::kMouseMove;
  // The bits of WebInputEvent::Modifiers.
  uint32_t modifiers = WebInputEvent::kNoModifiers;
  base::TimeTicks time_stamp;
  // PositionInWidget(), in the pixels of the display, in which layout reckons:
  // from the top left of the window's viewport, and once FrameWidget has found
  // the frame that gets it, of that one's, the topmost of its process.
  gfx::PointF position_in_widget;
  // PositionInScreen(), in CSS pixels.
  gfx::PointF position_in_screen;
  // The one that goes down or comes up, or of a move one that is down.
  WebPointerProperties::Button button = WebPointerProperties::Button::kNoButton;
  // How many presses on one place in a row a kMouseDown or a kMouseUp ends, at
  // most 3.
  int click_count = 0;
};

}  // namespace mitto

#endif  // MITTO_DOM_WEB_MOUSE_EVENT_H_
