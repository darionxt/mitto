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

#include "base/time/time.h"
#include "ui/gfx/geometry/point_f.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class EventTarget;
class Node;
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

  // Where the mouse went down or came up, for the light dismiss of a click.
  struct PointerTarget {
    CPPGC_DISALLOW_NEW();

   public:
    void Trace(cppgc::Visitor* visitor) const { visitor->Trace(node); }
    void Set(Node& target, const PointerEvent& event);

    cppgc::WeakMember<Node> node;
    double client_x = 0;
    double client_y = 0;
  };

  // Create(): the event of `mouse_event` in a document of `window`, and moves
  // the last position on to its own. A move stands for `coalesced_events`. The
  // first button that goes down gives "pointerdown" and the last that comes up
  // "pointerup", and any other "pointermove" too.
  PointerEvent* Create(const WebMouseEvent& mouse_event,
                       const std::vector<WebMouseEvent>& coalesced_events,
                       const std::vector<WebMouseEvent>& predicted_events,
                       Window* window);
  // The same for a "pointerrawupdate", which has a last position of its own.
  PointerEvent* CreateRawUpdate(
      const WebMouseEvent& mouse_event,
      const std::vector<WebMouseEvent>& coalesced_events,
      Window* window);

  // CreatePointerCancelEvent(): the mouse gives no more events, as a drag has
  // it.
  PointerEvent* CreateCancel(base::TimeTicks time_stamp);

  // CreatePointerEventFrom(): an event `type` for `pointer_event`, such as a
  // boundary event.
  static PointerEvent* CreateFrom(const PointerEvent& pointer_event,
                                  std::u16string_view type,
                                  EventTarget* related_target);

  // Whether a button was down at the last event.
  bool IsActiveButtonsState() const { return is_active_buttons_; }

  // GetLastPointerPosition(): where on the screen the last event was, or
  // `mouse_event` is if none was.
  gfx::PointF GetLastPointerPosition(const WebMouseEvent& mouse_event) const;
  // The next event has moved by nothing.
  void RemoveLastPosition() {
    last_position_.reset();
    last_rawupdate_position_.reset();
  }

 private:
  bool is_active_buttons_ = false;
  std::optional<gfx::PointF> last_position_;
  std::optional<gfx::PointF> last_rawupdate_position_;
};

}  // namespace mitto

#endif  // MITTO_DOM_POINTER_EVENT_FACTORY_H_
