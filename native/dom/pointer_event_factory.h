// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The pointer events that the mouse gives, and where it was last. Blink's
// factory also keeps the pointers of fingers and pens, which a Page has none
// of.
//
// Upstream: third_party/blink/renderer/core/events/pointer_event_factory.h
// Upstream: third_party/blink/renderer/core/events/pointer_event_factory.cc

#ifndef MITTO_DOM_POINTER_EVENT_FACTORY_H_
#define MITTO_DOM_POINTER_EVENT_FACTORY_H_

#include <stdint.h>

#include <optional>
#include <string_view>
#include <vector>

#include "ui/gfx/geometry/point_f.h"

namespace mitto {

class EventTarget;
class PointerEvent;
class Window;
struct WebMouseEvent;

class PointerEventFactory {
 public:
  // kMouseId.
  static constexpr int32_t kMouseId = 1;

  PointerEventFactory();
  PointerEventFactory(const PointerEventFactory&) = delete;
  PointerEventFactory& operator=(const PointerEventFactory&) = delete;
  ~PointerEventFactory();

  // Create(): the "pointermove" that stands for `coalesced_events` in a
  // document of `window`, and moves the last position on to its own.
  PointerEvent* Create(const WebMouseEvent& mouse_event,
                       const std::vector<WebMouseEvent>& coalesced_events,
                       const std::vector<WebMouseEvent>& predicted_events,
                       Window* window);
  // The same for a "pointerrawupdate", which has a last position of its own.
  PointerEvent* CreateRawUpdate(
      const WebMouseEvent& mouse_event,
      const std::vector<WebMouseEvent>& coalesced_events,
      Window* window);

  // CreatePointerBoundaryEvent(): an event `type` for `pointer_event`.
  static PointerEvent* CreateBoundaryEvent(const PointerEvent& pointer_event,
                                           std::u16string_view type,
                                           EventTarget* related_target);

  // GetLastPointerPosition(): where on the screen the last event was, or
  // `mouse_event` is if none was.
  gfx::PointF GetLastPointerPosition(const WebMouseEvent& mouse_event) const;
  // The next event has moved by nothing.
  void RemoveLastPosition() {
    last_position_.reset();
    last_rawupdate_position_.reset();
  }

 private:
  std::optional<gfx::PointF> last_position_;
  std::optional<gfx::PointF> last_rawupdate_position_;
};

}  // namespace mitto

#endif  // MITTO_DOM_POINTER_EVENT_FACTORY_H_
