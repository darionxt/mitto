// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// How a pen's tilt from the screen's normal gives the angles of the Pointer
// Events specification, and they its tilt.
//
// Upstream: third_party/blink/renderer/core/events/pointer_event_util.h
// Upstream: third_party/blink/renderer/core/events/pointer_event_util.cc

#ifndef MITTO_DOM_POINTER_EVENT_UTIL_H_
#define MITTO_DOM_POINTER_EVENT_UTIL_H_

#include <stdint.h>

namespace mitto {

class PointerEventUtil {
 public:
  PointerEventUtil() = delete;

  static double AzimuthFromTilt(double tilt_x_degrees, double tilt_y_degrees);
  static double AltitudeFromTilt(double tilt_x_degrees, double tilt_y_degrees);
  static int32_t TiltXFromSpherical(double azimuth_radians,
                                    double altitude_radians);
  static int32_t TiltYFromSpherical(double azimuth_radians,
                                    double altitude_radians);
  // Returns tilt in range [-90, 90] by using formula
  // tilt = tilt_degrees - k*180
  static int32_t TransformToTiltInValidRange(int32_t tilt_degrees);
  // Returns azimuth in range [0,2*PI] by using formula
  // azimuth = azimuth_radians - 2*k*PI
  static double TransformToAzimuthInValidRange(double azimuth_radians);
  // Returns altitude in range [0,PI/2]
  // altitude = altitude_radians - k*PI/2
  static double TransformToAltitudeInValidRange(double altitude_radians);
};

}  // namespace mitto

#endif  // MITTO_DOM_POINTER_EVENT_UTIL_H_
