// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#ifndef MITTO_DOM_WEB_MOUSE_WHEEL_EVENT_H_
#define MITTO_DOM_WEB_MOUSE_WHEEL_EVENT_H_

// The mouse's wheel as Chrome's browser process sends it to a page: Blink's
// WebMouseWheelEvent.
//
// Upstream: third_party/blink/public/common/input/web_mouse_wheel_event.h
// Upstream: third_party/blink/common/input/web_mouse_wheel_event.cc

#include "mitto/dom/web_mouse_event.h"

namespace mitto {

// The members of the event of the mouse, of which `type` says nothing here, and
// where it is.
struct WebMouseWheelEvent : WebMouseEvent {
  // An event for each turn of the wheel, but for the last: that has no delta
  // and ends the sequence.
  enum class Phase { kBegan, kChanged, kEnded };

  // What GetPlatformSpecificDefaultEventAction() tells apart: whether the event
  // zooms the page rather than scrolling it, and whether what turns the wheel
  // up or down scrolls to the side.
  bool IsPageZoom() const;
  bool ScrollsSideways() const;

  // Whether `event`, which came right behind this one, may go out with it as
  // one, and makes it so.
  bool CanCoalesce(const WebMouseWheelEvent& event) const;
  void Coalesce(const WebMouseWheelEvent& event);

  // How far to scroll, in the pixels of the display, and how many notches that
  // is, both positive to the left and up.
  float delta_x = 0;
  float delta_y = 0;
  float wheel_ticks_x = 0;
  float wheel_ticks_y = 0;
  Phase phase = Phase::kBegan;
  // ScrollGranularity::kScrollByPrecisePixel, as WebDriver's wheel has it,
  // whose scroll is not smooth.
  bool is_precise = false;
  // DispatchType::kBlocking: whether a listener can cancel it.
  bool is_blocking = true;
};

}  // namespace mitto

#endif  // MITTO_DOM_WEB_MOUSE_WHEEL_EVENT_H_
