// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A time between two others in an animation, in seconds as a double, as
// Blink's AnimationTimeDelta is unless it is built with base::TimeDelta. So a
// page reads back a time that is no whole number of microseconds, and a
// duration can be infinite.
//
// Upstream: third_party/blink/renderer/core/animation/animation_time_delta.h
// Upstream: third_party/blink/renderer/core/animation/animation_time_delta.cc

#ifndef MITTO_DOM_ANIMATION_ANIMATION_TIME_DELTA_H_
#define MITTO_DOM_ANIMATION_ANIMATION_TIME_DELTA_H_

#include <cmath>
#include <limits>
#include <ostream>

#include "base/check.h"
#include "base/time/time.h"

namespace mitto {

class AnimationTimeDelta {
 public:
  constexpr AnimationTimeDelta() = default;
  constexpr explicit AnimationTimeDelta(base::TimeDelta delta)
      : seconds_(delta.InSecondsF()) {}

  static constexpr AnimationTimeDelta FromSeconds(double seconds) {
    AnimationTimeDelta delta;
    delta.seconds_ = seconds;
    return delta;
  }
  static constexpr AnimationTimeDelta FromMilliseconds(double milliseconds) {
    return FromSeconds(milliseconds / 1000.0);
  }
  static constexpr AnimationTimeDelta Max() {
    return FromSeconds(std::numeric_limits<double>::infinity());
  }

  constexpr double InSecondsF() const { return seconds_; }
  constexpr double InMillisecondsF() const { return seconds_ * 1000; }

  bool is_max() const {
    return seconds_ == std::numeric_limits<double>::infinity();
  }
  bool is_inf() const { return std::isinf(seconds_); }
  bool is_zero() const { return seconds_ == 0; }

  AnimationTimeDelta operator+(AnimationTimeDelta other) const {
    return FromSeconds(seconds_ + other.seconds_);
  }
  AnimationTimeDelta operator-(AnimationTimeDelta other) const {
    return FromSeconds(seconds_ - other.seconds_);
  }
  AnimationTimeDelta operator-() const { return FromSeconds(-seconds_); }
  AnimationTimeDelta operator*(double factor) const {
    return FromSeconds(seconds_ * factor);
  }
  AnimationTimeDelta operator/(double divisor) const {
    return FromSeconds(seconds_ / divisor);
  }
  double operator/(AnimationTimeDelta other) const {
    CHECK(!other.is_zero());
    CHECK(!is_inf() || !other.is_inf());
    return seconds_ / other.seconds_;
  }

  friend bool operator==(AnimationTimeDelta a, AnimationTimeDelta b) {
    return a.seconds_ == b.seconds_;
  }
  friend bool operator>(AnimationTimeDelta a, AnimationTimeDelta b) {
    return a.seconds_ > b.seconds_;
  }
  friend bool operator<(AnimationTimeDelta a, AnimationTimeDelta b) {
    return a.seconds_ < b.seconds_;
  }
  friend bool operator>=(AnimationTimeDelta a, AnimationTimeDelta b) {
    return a.seconds_ >= b.seconds_;
  }
  friend bool operator<=(AnimationTimeDelta a, AnimationTimeDelta b) {
    return a.seconds_ <= b.seconds_;
  }

  // For DCHECK_EQ() and its kin.
  friend std::ostream& operator<<(std::ostream& os, AnimationTimeDelta delta) {
    return os << delta.seconds_ << " s";
  }

 private:
  double seconds_ = 0;
};

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_ANIMATION_TIME_DELTA_H_
