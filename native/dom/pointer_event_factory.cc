// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/pointer_event_factory.h"

#include <stdint.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/numerics/safe_conversions.h"
#include "base/time/time.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/event_target.h"
#include "mitto/dom/mouse_event.h"
#include "mitto/dom/mouse_event_manager.h"
#include "mitto/dom/node.h"
#include "mitto/dom/pointer_event.h"
#include "mitto/dom/ui_event_with_key_state.h"
#include "mitto/dom/web_input_event.h"
#include "mitto/dom/web_mouse_event.h"
#include "mitto/dom/window.h"
#include "ui/gfx/geometry/point_f.h"

namespace mitto {
namespace {

// The persistentDeviceId of the first device that a document gets events from,
// as DeviceIdToPointerEventId counts them.
constexpr int32_t kFirstPersistentDeviceId = 1;

uint16_t ButtonToButtonsBitfield(WebPointerProperties::Button button) {
  switch (button) {
    case WebPointerProperties::Button::kNoButton:
      return 0;
    case WebPointerProperties::Button::kLeft:
      return 1;
    case WebPointerProperties::Button::kRight:
      return 2;
    case WebPointerProperties::Button::kMiddle:
      return 4;
    case WebPointerProperties::Button::kBack:
      return 8;
    case WebPointerProperties::Button::kForward:
      return 16;
  }
}

// ConvertIdTypeButtonsEvent(), and what Create() and UpdateCommonPointerEvent-
// Init() add for the mouse, whose tilt, twist, width and height are those of
// the dictionary.
bindings::PointerEventInit CreateMouseInit(const WebMouseEvent& mouse_event,
                                           const gfx::PointF& last_position,
                                           Window* window) {
  bindings::PointerEventInit init;
  init.pointer_id = PointerEventFactory::kMouseId;
  init.pointer_type = u"mouse";
  init.is_primary = true;
  init.button = static_cast<int16_t>(
      mouse_event.IsButton() ? mouse_event.button
                             : WebPointerProperties::Button::kNoButton);
  init.buttons =
      MouseEvent::WebInputEventModifiersToButtons(mouse_event.modifiers);
  init.view = window;
  MouseEventManager::SetCoordinates(mouse_event, window, init);
  // movementX/Y is type int for pointerevent, so we still need to truncated
  // the coordinates before calculate movement.
  init.movement_x =
      base::saturated_cast<int>(mouse_event.position_in_screen.x()) -
      base::saturated_cast<int>(last_position.x());
  init.movement_y =
      base::saturated_cast<int>(mouse_event.position_in_screen.y()) -
      base::saturated_cast<int>(last_position.y());
  // GetPointerEventPressure() of a device that measures none.
  init.pressure = init.buttons ? 0.5 : 0;
  UIEventWithKeyState::SetFromWebInputEventModifiers(init,
                                                     mouse_event.modifiers);
  return init;
}

// SetEventSpecificFields().
void SetEventSpecificFields(bindings::PointerEventInit& init,
                            std::u16string_view type) {
  const bool is_pointer_enter_or_leave =
      type == u"pointerenter" || type == u"pointerleave";
  init.bubbles = !is_pointer_enter_or_leave;
  init.cancelable = !is_pointer_enter_or_leave && type != u"pointercancel" &&
                    type != u"pointerrawupdate" &&
                    type != u"gotpointercapture" &&
                    type != u"lostpointercapture";
  init.composed = !is_pointer_enter_or_leave;
  init.detail = 0;
}

PointerEvent* CreateEvent(std::u16string_view type,
                          const bindings::PointerEventInit& init,
                          base::TimeTicks time_stamp) {
  PointerEvent* const event = bindings::MakeGarbageCollected<PointerEvent>(
      std::u16string(type), init, MouseEvent::kRealOrIndistinguishable);
  event->SetPlatformTimeStamp(time_stamp);
  return event;
}

// CreateEventSequence(): gives `pointer_event` those of `event_list` by `add`,
// one by one, as nothing else holds them.
void AddEventSequence(PointerEvent& pointer_event,
                      void (PointerEvent::*add)(PointerEvent& event),
                      const std::vector<WebMouseEvent>& event_list,
                      std::optional<gfx::PointF> last_position,
                      Window* window) {
  for (const WebMouseEvent& event : event_list) {
    bindings::PointerEventInit init = CreateMouseInit(
        event, last_position.value_or(event.position_in_screen), window);
    init.buttons = pointer_event.Buttons();
    init.pressure = pointer_event.Pressure();
    last_position = event.position_in_screen;
    PointerEvent* const sequence_event =
        CreateEvent(pointer_event.Type(), init, event.time_stamp);
    // Set the trusted flag for these events at the creation time as oppose to
    // the normal events which is done at the dispatch time. This is because
    // we don't want to go over all these events at every dispatch and add the
    // implementation complexity while it has no sensible usecase at this
    // time.
    sequence_event->SetTrusted(true);
    (pointer_event.*add)(*sequence_event);
  }
}

}  // namespace

void PointerEventFactory::PointerTarget::Set(Node& target,
                                             const PointerEvent& event) {
  node = &target;
  client_x = event.ClientX();
  client_y = event.ClientY();
}

PointerEventFactory::PointerEventFactory() = default;
PointerEventFactory::~PointerEventFactory() = default;

gfx::PointF PointerEventFactory::GetLastPointerPosition(
    const WebMouseEvent& mouse_event) const {
  // Without one, returns the current position so the movement will be zero.
  return last_position_.value_or(mouse_event.position_in_screen);
}

PointerEvent* PointerEventFactory::Create(
    const WebMouseEvent& mouse_event,
    const std::vector<WebMouseEvent>& coalesced_events,
    const std::vector<WebMouseEvent>& predicted_events,
    Window* window) {
  bindings::PointerEventInit init =
      CreateMouseInit(mouse_event, GetLastPointerPosition(mouse_event), window);
  is_active_buttons_ = init.buttons != 0;
  // Make sure chorded buttons fire pointermove instead of pointerup/down.
  std::u16string_view type = u"pointermove";
  if (mouse_event.type == WebMouseEvent::Type::kMouseDown &&
      (init.buttons & ~ButtonToButtonsBitfield(mouse_event.button)) == 0) {
    type = u"pointerdown";
  } else if (mouse_event.type == WebMouseEvent::Type::kMouseUp &&
             init.buttons == 0) {
    type = u"pointerup";
  }
  SetEventSpecificFields(init, type);
  init.persistent_device_id = kFirstPersistentDeviceId;
  PointerEvent* const pointer_event =
      CreateEvent(type, init, mouse_event.time_stamp);
  AddEventSequence(*pointer_event, &PointerEvent::AddCoalescedEvent,
                   coalesced_events, last_position_, window);
  AddEventSequence(*pointer_event, &PointerEvent::AddPredictedEvent,
                   predicted_events, last_position_, window);
  last_position_ = mouse_event.position_in_screen;
  return pointer_event;
}

PointerEvent* PointerEventFactory::CreateRawUpdate(
    const WebMouseEvent& mouse_event,
    const std::vector<WebMouseEvent>& coalesced_events,
    Window* window) {
  bindings::PointerEventInit init = CreateMouseInit(
      mouse_event,
      last_rawupdate_position_.value_or(mouse_event.position_in_screen),
      window);
  is_active_buttons_ = init.buttons != 0;
  SetEventSpecificFields(init, u"pointerrawupdate");
  init.persistent_device_id = kFirstPersistentDeviceId;
  PointerEvent* const pointer_event =
      CreateEvent(u"pointerrawupdate", init, mouse_event.time_stamp);
  AddEventSequence(*pointer_event, &PointerEvent::AddCoalescedEvent,
                   coalesced_events, last_rawupdate_position_, window);
  last_rawupdate_position_ = mouse_event.position_in_screen;
  return pointer_event;
}

PointerEvent* PointerEventFactory::CreateCancel(base::TimeTicks time_stamp) {
  is_active_buttons_ = false;
  bindings::PointerEventInit init;
  init.pointer_id = kMouseId;
  init.pointer_type = u"mouse";
  init.is_primary = true;
  SetEventSpecificFields(init, u"pointercancel");
  // The event that Blink makes for a drag knows no device.
  init.persistent_device_id = -1;
  return CreateEvent(u"pointercancel", init, time_stamp);
}

// static
PointerEvent* PointerEventFactory::CreateFrom(const PointerEvent& pointer_event,
                                              std::u16string_view type,
                                              EventTarget* related_target) {
  bindings::PointerEventInit init;
  init.pointer_id = pointer_event.PointerId();
  init.pointer_type = pointer_event.PointerType();
  init.is_primary = pointer_event.IsPrimary();
  init.width = pointer_event.Width();
  init.height = pointer_event.Height();
  init.screen_x = pointer_event.ScreenX();
  init.screen_y = pointer_event.ScreenY();
  init.client_x = pointer_event.ClientX();
  init.client_y = pointer_event.ClientY();
  init.button = pointer_event.Button();
  init.buttons = pointer_event.Buttons();
  init.pressure = pointer_event.Pressure();
  init.tilt_x = pointer_event.TiltX();
  init.tilt_y = pointer_event.TiltY();
  init.tangential_pressure = pointer_event.TangentialPressure();
  init.twist = pointer_event.Twist();
  init.view = pointer_event.View();
  init.persistent_device_id = pointer_event.PersistentDeviceId();
  SetEventSpecificFields(init, type);
  UIEventWithKeyState::SetFromWebInputEventModifiers(
      init, pointer_event.GetModifiers());
  init.related_target = related_target;
  return CreateEvent(type, init, pointer_event.PlatformTimeStamp());
}

}  // namespace mitto
