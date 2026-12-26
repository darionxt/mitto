// Copyright 2013 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/scroll_offset_animation_curve.h"

#include <algorithm>
#include <cmath>

#include "ui/gfx/geometry/cubic_bezier.h"
#include "ui/gfx/geometry/vector2d_f.h"

namespace mitto {
namespace {

constexpr double kDurationDivisor = 60.0;

// kProgrammaticScrollAnimationOverride, which is on by default, with the
// parameters of every platform but Android.
constexpr double kCubicBezierX1 = 0.4;
constexpr double kCubicBezierY1 = 0.0;
constexpr double kCubicBezierX2 = 0.0;
constexpr double kCubicBezierY2 = 1.0;
constexpr base::TimeDelta kMaxAnimationDuration = base::Milliseconds(1500);

float MaximumDimension(const gfx::Vector2dF& delta) {
  return std::abs(delta.x()) > std::abs(delta.y()) ? delta.x() : delta.y();
}

// gfx::Tween::FloatValueBetween().
float ValueBetween(double progress, float start, float target) {
  return static_cast<float>(start + (target - start) * progress);
}

}  // namespace

ScrollOffsetAnimationCurve::ScrollOffsetAnimationCurve(
    const gfx::PointF& target_value)
    : initial_value_(target_value), target_value_(target_value) {}

void ScrollOffsetAnimationCurve::SetInitialValue(
    const gfx::PointF& initial_value) {
  initial_value_ = initial_value;
  // EaseInOutSegmentDuration() with DurationBehavior::kDeltaBased.
  const gfx::Vector2dF delta = target_value_ - initial_value_;
  const double duration =
      std::min<double>(std::sqrt(std::abs(MaximumDimension(delta))),
                       kMaxAnimationDuration.InSecondsF() * kDurationDivisor);
  duration_ = base::Seconds(duration / kDurationDivisor);
}

gfx::PointF ScrollOffsetAnimationCurve::GetValue(base::TimeDelta time) const {
  if (duration_.is_zero() || time >= duration_) {
    return target_value_;
  }
  if (time <= base::TimeDelta()) {
    return initial_value_;
  }
  const double progress = gfx::CubicBezier(kCubicBezierX1, kCubicBezierY1,
                                           kCubicBezierX2, kCubicBezierY2)
                              .Solve(time / duration_);
  return gfx::PointF(
      ValueBetween(progress, initial_value_.x(), target_value_.x()),
      ValueBetween(progress, initial_value_.y(), target_value_.y()));
}

}  // namespace mitto
