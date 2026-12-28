// Copyright 2016 The Chromium Authors
// Copyright 2012 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The mouse of the Machine that a Page is on: what Chrome on Windows makes of
// each report that it moved, and of each press of a button.
//
// Upstream: content/browser/devtools/protocol/input_handler.cc
// Upstream: content/browser/renderer_host/render_widget_host_view_event_handler.cc
// Upstream: content/browser/renderer_host/render_widget_host_view_aura.cc
// Upstream: ui/events/blink/web_input_event.cc
// Upstream: ui/events/blink/web_input_event_builders_win.cc
// Upstream: ui/events/win/events_win_utils.cc

#ifndef MITTO_DOM_MACHINE_MOUSE_H_
#define MITTO_DOM_MACHINE_MOUSE_H_

#include <stdint.h>

#include <map>
#include <optional>
#include <vector>

#include "base/time/time.h"
#include "mitto/dom/web_input_event.h"
#include "mitto/dom/web_mouse_event.h"
#include "mitto/dom/web_mouse_wheel_event.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/geometry/vector2d.h"
#include "ui/gfx/geometry/vector2d_f.h"

namespace mitto {

struct PageStart;

class MachineMouse {
 public:
  using Button = WebPointerProperties::Button;

  // How long after a press or a release Windows says once more where the mouse
  // is, as Chrome 157 was recorded with it: 14.6 to 17.2 ms.
  static constexpr base::TimeDelta kSettleDelay = base::Milliseconds(16);

  // Where the pages of the Machine's windows are on its display, which is the
  // same for each window.
  struct Display {
    static Display Of(const PageStart& start);

    double scale = 1;
    // The viewport's size, and its top left corner on the screen, in CSS
    // pixels, the corner on a whole pixel of the display.
    gfx::Size viewport;
    gfx::PointF origin;
  };

  // An event for the Page's window `window`.
  struct Report {
    uint64_t window = 0;
    WebMouseEvent event;
    // Chrome's browser process sends it twice in one task, as the mouse comes
    // into the viewport and as it moves there, so that no frame comes between
    // the two.
    bool comes_twice = false;
  };

  MachineMouse();
  MachineMouse(const MachineMouse&) = delete;
  MachineMouse& operator=(const MachineMouse&) = delete;
  ~MachineMouse();

  void SetDisplay(const Display& display) { display_ = display; }

  // The mouse moves to `place`, from the top left of the viewport of `window`
  // in the pixels of the display, as the keys of `modifiers` are down. The
  // events that Chrome's browser process sends, the oldest first. While a
  // button is down, they go to the window that it went down in.
  std::vector<Report> Move(uint64_t window,
                           const gfx::Point& place,
                           uint32_t modifiers);

  bool IsDown(Button button) const;
  // `button`, which is up, goes down where the mouse is, in the viewport of a
  // window.
  std::vector<Report> Press(Button button, uint32_t modifiers);
  // `button`, which is down, comes up.
  std::vector<Report> Release(Button button, uint32_t modifiers);

  // Whether the mouse is in the viewport of `window`, whose page has the events
  // of the wheel.
  bool IsIn(uint64_t window) const;
  // Where it is there, in the pixels of the display, or nothing if it is not.
  std::optional<gfx::Point> PlaceIn(uint64_t window) const;
  // The size of each window's viewport in the pixels of the display, with those
  // at its end that are in it only in part.
  gfx::Size ViewportInPixels() const;
  // The wheel turns by `delta`, positive to the right and down, in the 120th
  // parts of a notch that Windows counts. A turn both ways is an event for
  // each.
  std::vector<WebMouseWheelEvent> Turn(const gfx::Vector2d& delta,
                                       uint32_t modifiers) const;
  // The wheel of WebDriver, which scrolls by CSS pixels.
  WebMouseWheelEvent TurnByPixels(const gfx::Vector2d& delta,
                                  uint32_t modifiers) const;

  // Whether the last press or release has a move behind it that Settle() gives,
  // kSettleDelay later, unless another event comes before.
  bool NeedsSettling() const { return needs_settling_; }
  std::vector<Report> Settle(uint32_t modifiers);

  // The window whose viewport the mouse is in, or that a button went down in
  // and which has the mouse until all are up.
  const std::optional<uint64_t>& window() const { return window_; }
  const Display& display() const { return display_; }

  void OnWindowClosed(uint64_t window);

 private:
  // The clicks in a row: the button of the last press and its time, and where
  // the first one was.
  struct Clicks {
    Button button = Button::kLeft;
    gfx::Point place;
    base::TimeTicks time_stamp;
    int count = 0;
  };

  bool IsInViewport(const gfx::Point& place) const;
  // An event where the mouse is.
  WebMouseEvent EventOf(WebMouseEvent::Type type, uint32_t modifiers) const;
  // MakeWebMouseWheelEvent(): the same of the wheel, which turns by so many CSS
  // pixels and notches to the right and down.
  WebMouseWheelEvent WheelEventOf(const gfx::Vector2dF& delta,
                                  const gfx::Vector2dF& ticks,
                                  uint32_t modifiers) const;
  // WebMouseEventBuilder::Build(): gives a press, a release or a move, before
  // it goes to the page, its count of the clicks in a row.
  void CountClicks(WebMouseEvent& event);
  // RenderWidgetHostViewAura::OnMouseEvent(): a move without a button that
  // stays in the pixel of the last one goes no further.
  bool IsNewPixel(uint64_t window);
  // `place` in CSS pixels.
  gfx::PointF ToDips(const gfx::Point& place) const;

  Display display_;
  std::optional<uint64_t> window_;
  // Where the mouse is, as Move() takes it.
  gfx::Point place_;
  // The bits of WebInputEvent::Modifiers for the buttons that are down.
  uint32_t buttons_ = 0;
  Clicks clicks_;
  bool has_moved_since_press_ = false;
  bool needs_settling_ = false;
  // Where in each window the last move was that was no entry, in whole CSS
  // pixels.
  std::map<uint64_t, gfx::Point> last_mouse_move_location_;
};

}  // namespace mitto

#endif  // MITTO_DOM_MACHINE_MOUSE_H_
