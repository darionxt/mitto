// Copyright 2016 The Chromium Authors
// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/machine_mouse.h"

#include <cmath>
#include <utility>
#include <vector>

#include "base/time/time.h"
#include "mitto/page_messages.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/point_conversions.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/size.h"

namespace mitto {

// static
MachineMouse::Display MachineMouse::Display::Of(const PageStart& start) {
  Display display;
  display.scale = start.scale;
  display.viewport = gfx::Size(start.viewport_width, start.viewport_height);
  // A window's borders at its sides and its bottom are alike, and a maximised
  // window has none; what is left over the viewport is Chrome's bars.
  const double border = start.window_state == WindowState::kMaximised
                            ? 0
                            : (start.window_width - start.viewport_width) / 2.0;
  const auto to_whole_pixel = [&start](double dips) {
    return static_cast<float>(std::round(dips * start.scale) / start.scale);
  };
  display.origin =
      gfx::PointF(to_whole_pixel(start.window_x + border),
                  to_whole_pixel(start.window_y + start.window_height -
                                 start.viewport_height - border));
  return display;
}

MachineMouse::MachineMouse() = default;
MachineMouse::~MachineMouse() = default;

std::vector<MachineMouse::Report> MachineMouse::Move(uint64_t window,
                                                     const gfx::Point& place,
                                                     uint32_t modifiers) {
  std::vector<Report> reports;
  const gfx::PointF location = ToDips(place);
  const bool is_inside =
      place.x() >= 0 && place.y() >= 0 &&
      location.x() < static_cast<float>(display_.viewport.width()) &&
      location.y() < static_cast<float>(display_.viewport.height());

  // WM_MOUSELEAVE.
  if (window_ && (*window_ != window || !is_inside)) {
    reports.push_back(
        {.window = *window_,
         .event = EventAt(place, WebMouseEvent::Type::kMouseLeave, modifiers)});
    window_.reset();
  }
  if (!is_inside) {
    return reports;
  }

  // WindowEventDispatcher sends the view an ET_MOUSE_ENTERED before the first
  // move there, which becomes a move too.
  const bool is_entry = !window_;
  window_ = window;
  // RenderWidgetHostViewAura::OnMouseEvent(): a move that stays in the pixel of
  // the last one goes no further, nor does a first one in the pixel of 0,0.
  const gfx::Point pixel = gfx::ToFlooredPoint(location);
  const bool is_in_new_pixel =
      std::exchange(last_mouse_move_location_[window], pixel) != pixel;
  if (is_entry || is_in_new_pixel) {
    reports.push_back(
        {.window = window,
         .event = EventAt(place, WebMouseEvent::Type::kMouseMove, modifiers),
         .comes_twice = is_entry && is_in_new_pixel});
  }
  return reports;
}

void MachineMouse::OnWindowClosed(uint64_t window) {
  last_mouse_move_location_.erase(window);
  if (window_ == window) {
    window_.reset();
  }
}

WebMouseEvent MachineMouse::EventAt(const gfx::Point& place,
                                    WebMouseEvent::Type type,
                                    uint32_t modifiers) const {
  WebMouseEvent event;
  event.type = type;
  event.modifiers = modifiers;
  event.time_stamp = base::TimeTicks::Now();
  const gfx::PointF location = ToDips(place);
  event.position_in_widget =
      gfx::ScalePoint(location, static_cast<float>(display_.scale));
  event.position_in_screen = location + display_.origin.OffsetFromOrigin();
  return event;
}

gfx::PointF MachineMouse::ToDips(const gfx::Point& place) const {
  return gfx::PointF(static_cast<float>(place.x() / display_.scale),
                     static_cast<float>(place.y() / display_.scale));
}

}  // namespace mitto
