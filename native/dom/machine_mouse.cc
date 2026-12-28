// Copyright 2016 The Chromium Authors
// Copyright 2012 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/machine_mouse.h"

#include <cmath>
#include <cstdlib>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/time/time.h"
#include "mitto/page_messages.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/point_conversions.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/geometry/vector2d.h"
#include "ui/gfx/geometry/vector2d_f.h"

namespace mitto {
namespace {

uint32_t ModifierOf(WebPointerProperties::Button button) {
  switch (button) {
    case WebPointerProperties::Button::kNoButton:
      return WebInputEvent::kNoModifiers;
    case WebPointerProperties::Button::kLeft:
      return WebInputEvent::kLeftButtonDown;
    case WebPointerProperties::Button::kMiddle:
      return WebInputEvent::kMiddleButtonDown;
    case WebPointerProperties::Button::kRight:
      return WebInputEvent::kRightButtonDown;
    case WebPointerProperties::Button::kBack:
      return WebInputEvent::kBackButtonDown;
    case WebPointerProperties::Button::kForward:
      return WebInputEvent::kForwardButtonDown;
  }
}

// MakeWebMouseEventFromUiEvent(): of the buttons that are down, the last that
// it looks at.
WebPointerProperties::Button ButtonOfMove(uint32_t buttons) {
  using enum WebPointerProperties::Button;
  for (const WebPointerProperties::Button button :
       {kRight, kMiddle, kLeft, kForward, kBack}) {
    if (buttons & ModifierOf(button)) {
      return button;
    }
  }
  return kNoButton;
}

// WHEEL_DELTA.
constexpr float kUnitsOfNotch = 120;
// How many CSS pixels a notch scrolls by: SPI_GETWHEELSCROLLLINES' default of 3
// lines, or SPI_GETWHEELSCROLLCHARS' of 3 characters, each 100/3 pixels wide.
constexpr float kPixelsOfNotch = 100;

// 1 or -1 the way that `delta` goes, or 0.
float TickOf(int delta) {
  return static_cast<float>((delta > 0) - (delta < 0));
}

}  // namespace

// static
MachineMouse::Display MachineMouse::Display::Of(const PageStart& start) {
  Display display;
  display.scale = start.scale;
  display.viewport = gfx::Size(start.viewport_width, start.viewport_height);
  // A window's borders at its sides and its bottom are alike, and a maximised
  // window has none; what is left over the viewport is Chrome's bars, which
  // are as many whole DIPs high as its views have them.
  const double border = start.window_state == WindowState::kMaximised
                            ? 0
                            : (start.window_width - start.viewport_width) / 2.0;
  const double bars =
      std::ceil(start.window_height - start.viewport_height - border);
  const auto to_whole_pixel = [&start](double dips) {
    return static_cast<float>(std::round(dips * start.scale) / start.scale);
  };
  display.origin = gfx::PointF(to_whole_pixel(start.window_x + border),
                               to_whole_pixel(start.window_y + bars));
  return display;
}

MachineMouse::MachineMouse() = default;
MachineMouse::~MachineMouse() = default;

std::vector<MachineMouse::Report> MachineMouse::Move(uint64_t window,
                                                     const gfx::Point& place,
                                                     uint32_t modifiers) {
  std::vector<Report> reports;
  place_ = place;
  has_moved_since_press_ = true;
  needs_settling_ = false;
  WebMouseEvent move = EventOf(WebMouseEvent::Type::kMouseMove, modifiers);
  const auto add_move = [&] {
    CountClicks(move);
    reports.push_back({.window = *window_, .event = move});
  };
  // The window has captured the mouse. Its move is an ET_MOUSE_DRAGGED, which
  // always goes on to the page.
  if (window_ && buttons_) {
    add_move();
    return reports;
  }

  const bool is_inside = IsInViewport(place);
  // WM_MOUSELEAVE.
  if (window_ && (*window_ != window || !is_inside)) {
    reports.push_back(
        {.window = *window_,
         .event = EventOf(WebMouseEvent::Type::kMouseLeave, modifiers)});
    window_.reset();
  }
  if (!is_inside) {
    return reports;
  }

  // WindowEventDispatcher sends the view an ET_MOUSE_ENTERED before the first
  // move there, which becomes a move too.
  const bool is_entry = !window_;
  window_ = window;
  // Not with a button that went down in a window that has closed.
  const bool is_in_new_pixel = !buttons_ && IsNewPixel(window);
  if (is_entry || is_in_new_pixel) {
    add_move();
    reports.back().comes_twice = is_entry && is_in_new_pixel;
  }
  return reports;
}

bool MachineMouse::IsDown(Button button) const {
  return (buttons_ & ModifierOf(button)) != 0;
}

std::vector<MachineMouse::Report> MachineMouse::Press(Button button,
                                                      uint32_t modifiers) {
  CHECK(window_);
  CHECK(!IsDown(button));
  buttons_ |= ModifierOf(button);
  WebMouseEvent event = EventOf(WebMouseEvent::Type::kMouseDown, modifiers);
  event.button = button;
  CountClicks(event);
  // Recorded: a second press on the same place has none.
  needs_settling_ = std::exchange(has_moved_since_press_, false);
  return {{.window = *window_, .event = event}};
}

std::vector<MachineMouse::Report> MachineMouse::Release(Button button,
                                                        uint32_t modifiers) {
  CHECK(IsDown(button));
  buttons_ &= ~ModifierOf(button);
  // The window that the button went down in has closed.
  if (!window_) {
    return {};
  }
  WebMouseEvent event = EventOf(WebMouseEvent::Type::kMouseUp, modifiers);
  event.button = button;
  CountClicks(event);
  std::vector<Report> reports = {{.window = *window_, .event = event}};
  // Windows held WM_MOUSELEAVE back while the window had the mouse.
  if (!buttons_ && !IsInViewport(place_)) {
    reports.push_back(
        {.window = *window_,
         .event = EventOf(WebMouseEvent::Type::kMouseLeave, modifiers)});
    window_.reset();
  }
  needs_settling_ = window_.has_value();
  return reports;
}

std::vector<MachineMouse::Report> MachineMouse::Settle(uint32_t modifiers) {
  if (!std::exchange(needs_settling_, false) || !window_ ||
      (!buttons_ && !IsNewPixel(*window_))) {
    return {};
  }
  WebMouseEvent move = EventOf(WebMouseEvent::Type::kMouseMove, modifiers);
  CountClicks(move);
  return {{.window = *window_, .event = move}};
}

bool MachineMouse::IsIn(uint64_t window) const {
  return window_ == window && IsInViewport(place_);
}

std::optional<gfx::Point> MachineMouse::PlaceIn(uint64_t window) const {
  return IsIn(window) ? std::optional(place_) : std::nullopt;
}

gfx::Size MachineMouse::ViewportInPixels() const {
  return gfx::ScaleToCeiledSize(display_.viewport,
                                static_cast<float>(display_.scale));
}

std::vector<WebMouseWheelEvent> MachineMouse::Turn(const gfx::Vector2d& delta,
                                                   uint32_t modifiers) const {
  std::vector<WebMouseWheelEvent> events;
  const auto turn = [&](const gfx::Vector2dF& ticks) {
    if (!ticks.IsZero()) {
      events.push_back(WheelEventOf(gfx::ScaleVector2d(ticks, kPixelsOfNotch),
                                    ticks, modifiers));
    }
  };
  // WM_MOUSEWHEEL and WM_MOUSEHWHEEL.
  turn(gfx::Vector2dF(0, static_cast<float>(delta.y()) / kUnitsOfNotch));
  turn(gfx::Vector2dF(static_cast<float>(delta.x()) / kUnitsOfNotch, 0));
  return events;
}

WebMouseWheelEvent MachineMouse::TurnByPixels(const gfx::Vector2d& delta,
                                              uint32_t modifiers) const {
  // InputHandler::DispatchMouseEvent().
  WebMouseWheelEvent event = WheelEventOf(
      gfx::Vector2dF(delta),
      gfx::Vector2dF(TickOf(delta.x()), TickOf(delta.y())), modifiers);
  event.is_precise = true;
  return event;
}

bool MachineMouse::IsNewPixel(uint64_t window) {
  // Nor is a first one in the pixel of 0,0 new.
  const gfx::Point pixel = gfx::ToFlooredPoint(ToDips(place_));
  return std::exchange(last_mouse_move_location_[window], pixel) != pixel;
}

void MachineMouse::CountClicks(WebMouseEvent& event) {
  // Windows' defaults of SM_CXDOUBLECLK and SM_CYDOUBLECLK, in the display's
  // pixels, and of GetDoubleClickTime().
  constexpr int kDoubleClickSize = 4;
  constexpr base::TimeDelta kDoubleClickTime = base::Milliseconds(500);
  const bool cancels_previous_click =
      std::abs(clicks_.place.x() - place_.x()) > kDoubleClickSize / 2 ||
      std::abs(clicks_.place.y() - place_.y()) > kDoubleClickSize / 2 ||
      event.time_stamp - clicks_.time_stamp > kDoubleClickTime;
  if (event.type == WebMouseEvent::Type::kMouseDown) {
    if (!cancels_previous_click && event.button == clicks_.button) {
      ++clicks_.count;
    } else {
      clicks_.count = 1;
      clicks_.place = place_;
    }
    clicks_.time_stamp = event.time_stamp;
    clicks_.button = event.button;
  } else if (event.type == WebMouseEvent::Type::kMouseMove &&
             cancels_previous_click) {
    clicks_ = {.button = clicks_.button};
  }
  event.click_count = clicks_.count;
}

bool MachineMouse::IsInViewport(const gfx::Point& place) const {
  const gfx::PointF location = ToDips(place);
  return place.x() >= 0 && place.y() >= 0 &&
         location.x() < static_cast<float>(display_.viewport.width()) &&
         location.y() < static_cast<float>(display_.viewport.height());
}

void MachineMouse::OnWindowClosed(uint64_t window) {
  last_mouse_move_location_.erase(window);
  if (window_ == window) {
    window_.reset();
  }
}

WebMouseEvent MachineMouse::EventOf(WebMouseEvent::Type type,
                                    uint32_t modifiers) const {
  WebMouseEvent event;
  event.type = type;
  event.modifiers = modifiers | buttons_;
  event.button = ButtonOfMove(buttons_);
  event.time_stamp = base::TimeTicks::Now();
  const gfx::PointF location = ToDips(place_);
  event.position_in_widget =
      gfx::ScalePoint(location, static_cast<float>(display_.scale));
  event.position_in_screen = location + display_.origin.OffsetFromOrigin();
  return event;
}

WebMouseWheelEvent MachineMouse::WheelEventOf(const gfx::Vector2dF& delta,
                                              const gfx::Vector2dF& ticks,
                                              uint32_t modifiers) const {
  WebMouseWheelEvent event;
  static_cast<WebMouseEvent&>(event) =
      EventOf(WebMouseEvent::Type::kMouseMove, modifiers);
  event.button = WebPointerProperties::Button::kNoButton;
  // The signs are WebKit's, and the browser process scales both.
  const float scale = static_cast<float>(display_.scale);
  event.delta_x = -delta.x() * scale;
  event.delta_y = -delta.y() * scale;
  event.wheel_ticks_x = -ticks.x() * scale;
  event.wheel_ticks_y = -ticks.y() * scale;
  return event;
}

gfx::PointF MachineMouse::ToDips(const gfx::Point& place) const {
  return gfx::PointF(static_cast<float>(place.x() / display_.scale),
                     static_cast<float>(place.y() / display_.scale));
}

}  // namespace mitto
