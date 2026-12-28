// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/web_mouse_wheel_event.h"

#include "base/check.h"
#include "mitto/dom/web_input_event.h"

namespace mitto {

bool WebMouseWheelEvent::IsPageZoom() const {
  // Scroll events generated from the mouse wheel when the control key is held
  // don't trigger scrolling. Instead, they may cause zooming.
  return !is_precise && (modifiers & WebInputEvent::kControlKey) != 0;
}

bool WebMouseWheelEvent::ScrollsSideways() const {
  return delta_x == 0 && !IsPageZoom() &&
         (modifiers & WebInputEvent::kShiftKey) != 0;
}

bool WebMouseWheelEvent::CanCoalesce(const WebMouseWheelEvent& event) const {
  // It is alright to coalesce a wheel event with synthetic phaseChanged to its
  // previous one with synthetic phaseBegan.
  return modifiers == event.modifiers && is_precise == event.is_precise &&
         (phase == event.phase ||
          (phase == Phase::kBegan && event.phase == Phase::kChanged));
}

void WebMouseWheelEvent::Coalesce(const WebMouseWheelEvent& event) {
  DCHECK(CanCoalesce(event));
  const WebMouseWheelEvent old = *this;
  *this = event;
  delta_x += old.delta_x;
  delta_y += old.delta_y;
  wheel_ticks_x += old.wheel_ticks_x;
  wheel_ticks_y += old.wheel_ticks_y;
  phase = old.phase;
  // MergeDispatchTypes().
  is_blocking |= old.is_blocking;
}

}  // namespace mitto
