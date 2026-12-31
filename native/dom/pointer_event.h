// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The Pointer Events specification's PointerEvent, which Chrome also makes of
// a click, an auxclick and a contextmenu. Those have whole coordinates, as a
// MouseEvent's, and only they are mouse events to the event dispatch, as
// Blink's PointerEvent::IsMouseEvent() has it.
//
// Upstream: third_party/blink/renderer/core/events/pointer_event.h
// Upstream: third_party/blink/renderer/core/events/pointer_event.cc

#ifndef MITTO_DOM_POINTER_EVENT_H_
#define MITTO_DOM_POINTER_EVENT_H_

#include <stdint.h>

#include <string>

#include "base/time/time.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/mouse_event.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class PointerEvent final : public MouseEvent {
 public:
  static PointerEvent* Create(const std::u16string& type,
                              const bindings::PointerEventInit& init);

  PointerEvent(const std::u16string& type,
               const bindings::PointerEventInit& init,
               SyntheticEventType synthetic_event_type);
  ~PointerEvent() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  int32_t PointerId() const { return pointer_id_; }
  int32_t PointerIdForBindings() const { return PointerId(); }
  double Width() const { return width_; }
  double Height() const { return height_; }
  float Pressure() const { return pressure_; }
  float TangentialPressure() const { return tangential_pressure_; }
  int32_t TiltX() const { return tilt_x_; }
  int32_t TiltY() const { return tilt_y_; }
  double AzimuthAngle() const { return azimuth_angle_; }
  double AltitudeAngle() const { return altitude_angle_; }
  int32_t Twist() const { return twist_; }
  const std::u16string& PointerType() const { return pointer_type_; }
  bool IsPrimary() const { return is_primary_; }
  int32_t PersistentDeviceId() const { return persistent_device_id_; }
  HeapValueVector<cppgc::Member<PointerEvent>> GetCoalescedEvents() const;
  HeapValueVector<cppgc::Member<PointerEvent>> GetPredictedEvents() const;
  // Adds one of the events that the person's input made and this event stands
  // for, in their order, before the event is dispatched.
  void AddCoalescedEvent(PointerEvent& event);
  // PlatformTimeStamp() of the first of those, or its own if it has none.
  base::TimeTicks OldestPlatformTimeStamp() const;
  // The same for where the pointer probably goes next.
  void AddPredictedEvent(PointerEvent& event);

  // MouseEvent:
  double ScreenX() const override;
  double ScreenY() const override;
  double ClientX() const override;
  double ClientY() const override;
  double PageX() const override;
  double PageY() const override;
  double OffsetX() const override;
  double OffsetY() const override;
  int16_t Button() const override;
  // Always return null for fromElement and toElement because these fields
  // (inherited from MouseEvents) are non-standard.
  Node* FromElement() const override;
  Node* ToElement() const override;

  // Event:
  bool IsMouseEvent() const override;
  bool IsPointerEvent() const override;
  DispatchEventResult DispatchEvent(EventDispatcher& dispatcher) override;

 private:
  bool ShouldHaveIntegerCoordinates() const;

  int32_t pointer_id_;
  double width_;
  double height_;
  float pressure_;
  float tangential_pressure_;
  int32_t tilt_x_;
  int32_t tilt_y_;
  double azimuth_angle_;
  double altitude_angle_;
  int32_t twist_;
  std::u16string pointer_type_;
  bool is_primary_;
  int32_t persistent_device_id_;
  HeapVector<PointerEvent> coalesced_events_;
  HeapVector<PointerEvent> predicted_events_;
};

}  // namespace mitto

#endif  // MITTO_DOM_POINTER_EVENT_H_
