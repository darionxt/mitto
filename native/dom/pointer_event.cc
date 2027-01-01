// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/pointer_event.h"

#include <numbers>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_pointer_event.h"
#include "mitto/dom/event_dispatcher.h"
#include "mitto/dom/event_path.h"
#include "mitto/dom/event_target.h"
#include "mitto/dom/node.h"
#include "mitto/dom/pointer_event_util.h"

namespace mitto {

// static
PointerEvent* PointerEvent::Create(const std::u16string& type,
                                   const bindings::PointerEventInit& init) {
  return bindings::MakeGarbageCollected<PointerEvent>(
      type, init, SyntheticEventType::kRealOrIndistinguishable);
}

PointerEvent::PointerEvent(const std::u16string& type,
                           const bindings::PointerEventInit& init,
                           SyntheticEventType synthetic_event_type)
    : MouseEvent(type, init, synthetic_event_type),
      pointer_id_(init.pointer_id),
      width_(init.width),
      height_(init.height),
      pressure_(init.pressure),
      tangential_pressure_(init.tangential_pressure),
      tilt_x_(init.tilt_x.value_or(0)),
      tilt_y_(init.tilt_y.value_or(0)),
      azimuth_angle_(init.azimuth_angle.value_or(0)),
      altitude_angle_(init.altitude_angle.value_or(std::numbers::pi / 2)),
      twist_(init.twist),
      pointer_type_(init.pointer_type),
      is_primary_(init.is_primary),
      persistent_device_id_(init.persistent_device_id) {
  for (PointerEvent* const coalesced_event : init.coalesced_events) {
    coalesced_events_.push_back(coalesced_event);
  }
  for (PointerEvent* const predicted_event : init.predicted_events) {
    predicted_events_.push_back(predicted_event);
  }
  const bool has_tilt = init.tilt_x || init.tilt_y;
  const bool has_angle = init.azimuth_angle || init.altitude_angle;
  if (has_tilt && !has_angle) {
    const int32_t tilt_x =
        PointerEventUtil::TransformToTiltInValidRange(tilt_x_);
    const int32_t tilt_y =
        PointerEventUtil::TransformToTiltInValidRange(tilt_y_);
    azimuth_angle_ = PointerEventUtil::AzimuthFromTilt(tilt_x, tilt_y);
    altitude_angle_ = PointerEventUtil::AltitudeFromTilt(tilt_x, tilt_y);
  }
  if (has_angle && !has_tilt) {
    const double azimuth =
        PointerEventUtil::TransformToAzimuthInValidRange(azimuth_angle_);
    const double altitude =
        PointerEventUtil::TransformToAltitudeInValidRange(altitude_angle_);
    tilt_x_ = PointerEventUtil::TiltXFromSpherical(azimuth, altitude);
    tilt_y_ = PointerEventUtil::TiltYFromSpherical(azimuth, altitude);
  }
}

PointerEvent::~PointerEvent() = default;

const bindings::WrapperTypeInfo* PointerEvent::GetWrapperTypeInfo() const {
  return &bindings::V8PointerEvent::kWrapperTypeInfo;
}

void PointerEvent::Trace(cppgc::Visitor* visitor) const {
  MouseEvent::Trace(visitor);
  visitor->Trace(coalesced_events_);
  visitor->Trace(predicted_events_);
}

HeapValueVector<cppgc::Member<PointerEvent>> PointerEvent::GetCoalescedEvents()
    const {
  return coalesced_events_.ToVector();
}

HeapValueVector<cppgc::Member<PointerEvent>> PointerEvent::GetPredictedEvents()
    const {
  return predicted_events_.ToVector();
}

void PointerEvent::AddCoalescedEvent(PointerEvent& event) {
  coalesced_events_.push_back(&event);
}

base::TimeTicks PointerEvent::OldestPlatformTimeStamp() const {
  // Assume that time stamps of coalesced events are in ascending order.
  return coalesced_events_.empty() ? PlatformTimeStamp()
                                   : coalesced_events_[0]->PlatformTimeStamp();
}

void PointerEvent::AddPredictedEvent(PointerEvent& event) {
  predicted_events_.push_back(&event);
}

double PointerEvent::ScreenX() const {
  return ShouldHaveIntegerCoordinates() ? MouseEvent::ScreenX() : screen_x_;
}

double PointerEvent::ScreenY() const {
  return ShouldHaveIntegerCoordinates() ? MouseEvent::ScreenY() : screen_y_;
}

double PointerEvent::ClientX() const {
  return ShouldHaveIntegerCoordinates() ? MouseEvent::ClientX() : client_x_;
}

double PointerEvent::ClientY() const {
  return ShouldHaveIntegerCoordinates() ? MouseEvent::ClientY() : client_y_;
}

double PointerEvent::PageX() const {
  return ShouldHaveIntegerCoordinates() ? MouseEvent::PageX() : page_x_;
}

double PointerEvent::PageY() const {
  return ShouldHaveIntegerCoordinates() ? MouseEvent::PageY() : page_y_;
}

double PointerEvent::OffsetX() const {
  if (ShouldHaveIntegerCoordinates()) {
    return MouseEvent::OffsetX();
  }
  if (!HasPosition()) {
    return 0;
  }
  EnsureRelativePosition();
  return offset_x_;
}

double PointerEvent::OffsetY() const {
  if (ShouldHaveIntegerCoordinates()) {
    return MouseEvent::OffsetY();
  }
  if (!HasPosition()) {
    return 0;
  }
  EnsureRelativePosition();
  return offset_y_;
}

int16_t PointerEvent::Button() const {
  return RawButton();
}

Node* PointerEvent::FromElement() const {
  return nullptr;
}

Node* PointerEvent::ToElement() const {
  return nullptr;
}

bool PointerEvent::IsMouseEvent() const {
  return ShouldHaveIntegerCoordinates();
}

bool PointerEvent::IsPointerEvent() const {
  return true;
}

DispatchEventResult PointerEvent::DispatchEvent(EventDispatcher& dispatcher) {
  if (Type().empty()) {
    return DispatchEventResult::kNotCanceled;  // Shouldn't happen.
  }

  if (IsTrusted()) {
    for (size_t i = 0; i < coalesced_events_.size(); ++i) {
      coalesced_events_[i]->SetTarget(&dispatcher.GetNode());
    }
    for (size_t i = 0; i < predicted_events_.size(); ++i) {
      predicted_events_[i]->SetTarget(&dispatcher.GetNode());
    }
  }

  if (Type() == u"click") {
    return MouseEvent::DispatchEvent(dispatcher);
  }

  GetEventPath()->AdjustForRelatedTarget(dispatcher.GetNode(), RelatedTarget());
  return dispatcher.Dispatch();
}

bool PointerEvent::ShouldHaveIntegerCoordinates() const {
  return Type() == u"click" || Type() == u"contextmenu" ||
         Type() == u"auxclick";
}

}  // namespace mitto
