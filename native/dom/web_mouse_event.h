// Copyright 2015 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the mouse gives the widget of a window: Blink's WebMouseEvent.
//
// Upstream: third_party/blink/public/common/input/web_mouse_event.h

#ifndef MITTO_DOM_WEB_MOUSE_EVENT_H_
#define MITTO_DOM_WEB_MOUSE_EVENT_H_

#include <stdint.h>

#include "base/time/time.h"
#include "mitto/dom/web_input_event.h"
#include "ui/gfx/geometry/point_f.h"

namespace mitto {

struct WebMouseEvent {
  // Of the types of WebInputEvent, those that a move gives.
  enum class Type { kMouseMove, kMouseLeave };

  // Whether nothing moved but the page under the mouse, or the mouse from the
  // frame of one process to that of another: Blink then says what the mouse
  // leaves and enters, and fires no move.
  bool IsFake() const {
    return (modifiers & WebInputEvent::kRelativeMotionEvent) != 0;
  }

  Type type = Type::kMouseMove;
  // The bits of WebInputEvent::Modifiers.
  uint32_t modifiers = WebInputEvent::kNoModifiers;
  base::TimeTicks time_stamp;
  // PositionInWidget(), from the top left of the top-level frame's viewport, in
  // the pixels of the display, in which layout reckons. Blink's is from the
  // frame at the top of those in one process.
  gfx::PointF position_in_widget;
  // PositionInScreen(), in CSS pixels.
  gfx::PointF position_in_screen;
  WebPointerProperties::Button button = WebPointerProperties::Button::kNoButton;
};

}  // namespace mitto

#endif  // MITTO_DOM_WEB_MOUSE_EVENT_H_
