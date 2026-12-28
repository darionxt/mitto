// Copyright 2013 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/scroll_offset_animation_curve.h"

#include <algorithm>
#include <cmath>

#include "base/time/time.h"
#include "ui/gfx/geometry/cubic_bezier.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/vector2d_f.h"

namespace mitto {
namespace {

using ScrollType = ScrollOffsetAnimationCurve::ScrollType;

constexpr double kConstantDuration = 9.0;
constexpr double kDurationDivisor = 60.0;

constexpr double kInverseDeltaRampStartPx = 120.0;
constexpr double kInverseDeltaRampEndPx = 480.0;
constexpr double kInverseDeltaMinDuration = 6.0;
constexpr double kInverseDeltaMaxDuration = 12.0;

constexpr double kInverseDeltaSlope =
    (kInverseDeltaMinDuration - kInverseDeltaMaxDuration) /
    (kInverseDeltaRampEndPx - kInverseDeltaRampStartPx);

constexpr double kInverseDeltaOffset =
    kInverseDeltaMaxDuration - kInverseDeltaRampStartPx * kInverseDeltaSlope;

constexpr base::TimeDelta kMaxAnimationDuration = base::Milliseconds(1500);
constexpr double kEpsilon = 0.01f;

struct ControlPoints {
  double x1;
  double y1;
  double x2;
  double y2;
};

// kProgrammaticScrollAnimationOverride, which is on by default, with the
// parameters of every platform but Android.
constexpr ControlPoints kProgrammaticControlPoints = {0.4, 0.0, 0.0, 1.0};
constexpr ControlPoints kEaseInOutControlPoints = {0.42, 0, 0.58, 1};

float MaximumDimension(const gfx::Vector2dF& delta) {
  return std::abs(delta.x()) > std::abs(delta.y()) ? delta.x() : delta.y();
}

// gfx::Tween::FloatValueBetween().
float ValueBetween(double progress, float start, float target) {
  return static_cast<float>(start + (target - start) * progress);
}

base::TimeDelta VelocityBasedDurationBound(double velocity,
                                           const gfx::Vector2dF& new_delta) {
  const double new_delta_max_dimension = MaximumDimension(new_delta);

  // If we are already at the target, stop animating.
  if (std::abs(new_delta_max_dimension) < kEpsilon) {
    return base::TimeDelta();
  }

  // Guard against division by zero.
  if (std::abs(velocity) < kEpsilon) {
    return base::TimeDelta::Max();
  }

  // Estimate how long it will take to reach the new target at our present
  // velocity, with some fudge factor to account for the "ease out".
  const double bound = (new_delta_max_dimension / velocity) * 2.5f;

  // If bound < 0 we are moving in the opposite direction.
  return bound < 0 ? base::TimeDelta::Max() : base::Seconds(bound);
}

}  // namespace

ScrollOffsetAnimationCurve::ScrollOffsetAnimationCurve(
    const gfx::PointF& target_value,
    ScrollType scroll_type)
    : scroll_type_(scroll_type),
      initial_value_(target_value),
      target_value_(target_value) {}

void ScrollOffsetAnimationCurve::SetInitialValue(
    const gfx::PointF& initial_value,
    base::TimeDelta delayed_by) {
  initial_value_ = initial_value;
  duration_ = SegmentDuration(target_value_ - initial_value_, delayed_by);
}

void ScrollOffsetAnimationCurve::UpdateTarget(base::TimeDelta time,
                                              const gfx::PointF& new_target) {
  // If the new UpdateTarget actually happened before the previous one, keep
  // `time` as the most recent, but reduce the duration of any generated
  // animation.
  const base::TimeDelta delayed_by =
      std::max(base::TimeDelta(), last_retarget_ - time);
  time = std::max(time, last_retarget_);

  if (std::abs(MaximumDimension(target_value_ - new_target)) < kEpsilon) {
    // Don't update the animation if the new target is the same as the old one.
    target_value_ = new_target;
    return;
  }

  const gfx::PointF current_position = GetValue(time);
  const gfx::Vector2dF new_delta = new_target - current_position;

  // We are already at or very close to the new target. Stop animating.
  if (std::abs(MaximumDimension(new_delta)) < kEpsilon) {
    last_retarget_ = time;
    duration_ = time;
    target_value_ = new_target;
    return;
  }

  // The last segment was of zero duration.
  if ((duration_ - last_retarget_).is_zero()) {
    duration_ = SegmentDuration(new_delta, delayed_by);
    target_value_ = new_target;
    return;
  }

  // Use the velocity-based duration bound when it is less than the constant
  // segment duration. This minimizes the "rubber-band" bouncing effect when
  // `velocity` is large and `new_delta` is small.
  const double velocity = CalculateVelocity(time);
  const base::TimeDelta new_duration =
      std::min(SegmentDuration(new_delta, delayed_by),
               VelocityBasedDurationBound(velocity, new_delta));
  if (new_duration.InSecondsF() < kEpsilon) {
    // The duration is (close to) 0, so stop the animation.
    target_value_ = new_target;
    duration_ = time;
    return;
  }

  // Adjust the slope of the new animation in order to preserve the velocity of
  // the old animation.
  initial_slope_ =
      velocity * (new_duration.InSecondsF() / MaximumDimension(new_delta));
  initial_value_ = current_position;
  target_value_ = new_target;
  duration_ = time + new_duration;
  last_retarget_ = time;
}

void ScrollOffsetAnimationCurve::ApplyAdjustment(
    const gfx::Vector2dF& adjustment) {
  initial_value_ += adjustment;
  target_value_ += adjustment;
}

gfx::PointF ScrollOffsetAnimationCurve::GetValue(base::TimeDelta time) const {
  const base::TimeDelta duration = duration_ - last_retarget_;
  time -= last_retarget_;
  if (duration.is_zero() || time >= duration) {
    return target_value_;
  }
  if (time <= base::TimeDelta()) {
    return initial_value_;
  }
  const double progress = TimingFunction().Solve(time / duration);
  return gfx::PointF(
      ValueBetween(progress, initial_value_.x(), target_value_.x()),
      ValueBetween(progress, initial_value_.y(), target_value_.y()));
}

gfx::CubicBezier ScrollOffsetAnimationCurve::TimingFunction() const {
  const ControlPoints points = scroll_type_ == ScrollType::kProgrammatic
                                   ? kProgrammaticControlPoints
                                   : kEaseInOutControlPoints;
  if (!initial_slope_) {
    return gfx::CubicBezier(points.x1, points.y1, points.x2, points.y2);
  }
  // Clamp slope to a sane value.
  const double slope = std::clamp(*initial_slope_, -1000.0, 1000.0);
  // Scale the first control point with `slope`.
  return gfx::CubicBezier(points.x1, points.x1 * slope, points.x2, points.y2);
}

base::TimeDelta ScrollOffsetAnimationCurve::SegmentDuration(
    const gfx::Vector2dF& delta,
    base::TimeDelta delayed_by) const {
  // EaseInOutSegmentDuration().
  double duration = kConstantDuration;
  switch (scroll_type_) {
    case ScrollType::kProgrammatic:
      // DurationBehavior::kDeltaBased.
      duration = std::min<double>(
          std::sqrt(std::abs(MaximumDimension(delta))),
          kMaxAnimationDuration.InSecondsF() * kDurationDivisor);
      break;
    case ScrollType::kKeyboard:
      // DurationBehavior::kConstant.
      break;
    case ScrollType::kMouseWheel:
      // DurationBehavior::kInverseDelta.
      duration =
          std::clamp(kInverseDeltaOffset +
                         std::abs(MaximumDimension(delta)) * kInverseDeltaSlope,
                     kInverseDeltaMinDuration, kInverseDeltaMaxDuration);
      break;
  }
  return std::max(base::TimeDelta(),
                  base::Seconds(duration / kDurationDivisor) - delayed_by);
}

double ScrollOffsetAnimationCurve::CalculateVelocity(
    base::TimeDelta time) const {
  const base::TimeDelta duration = duration_ - last_retarget_;
  const double slope =
      TimingFunction().Slope((time - last_retarget_) / duration);
  // The function just gives the slope of the curve. Convert it to units of
  // pixels per second.
  return slope * (MaximumDimension(target_value_ - initial_value_) /
                  duration.InSecondsF());
}

}  // namespace mitto
