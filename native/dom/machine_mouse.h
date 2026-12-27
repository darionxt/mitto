// Copyright 2016 The Chromium Authors
// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The mouse of the Machine that a Page is on: what Chrome on Windows makes of
// each report that it moved.
//
// Upstream: content/browser/renderer_host/render_widget_host_view_event_handler.cc
// Upstream: content/browser/renderer_host/render_widget_host_view_aura.cc
// Upstream: ui/events/blink/web_input_event.cc

#ifndef MITTO_DOM_MACHINE_MOUSE_H_
#define MITTO_DOM_MACHINE_MOUSE_H_

#include <stdint.h>

#include <map>
#include <optional>
#include <vector>

#include "mitto/dom/web_mouse_event.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/size.h"

namespace mitto {

struct PageStart;

class MachineMouse {
 public:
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
  // events that Chrome's browser process sends, the oldest first.
  std::vector<Report> Move(uint64_t window,
                           const gfx::Point& place,
                           uint32_t modifiers);

  // The window whose viewport the mouse is in.
  const std::optional<uint64_t>& window() const { return window_; }

  void OnWindowClosed(uint64_t window);

 private:
  WebMouseEvent EventAt(const gfx::Point& place,
                        WebMouseEvent::Type type,
                        uint32_t modifiers) const;
  // `place` in CSS pixels.
  gfx::PointF ToDips(const gfx::Point& place) const;

  Display display_;
  // The window whose viewport the mouse is in.
  std::optional<uint64_t> window_;
  // Where in each window the last move was that was no entry, in whole CSS
  // pixels.
  std::map<uint64_t, gfx::Point> last_mouse_move_location_;
};

}  // namespace mitto

#endif  // MITTO_DOM_MACHINE_MOUSE_H_
