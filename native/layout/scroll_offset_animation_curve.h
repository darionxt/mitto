// Copyright 2013 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Where a smooth scroll that a script, a key or the mouse's wheel asked for is
// at each time: cc's curves for them with the values that Chrome has on
// Windows. That of an automatic scroll is not here.
//
// Upstream: cc/animation/scroll_offset_animation_curve.cc
// Upstream: cc/animation/scroll_offset_animation_curve.h
// Upstream: cc/base/features.cc

#ifndef MITTO_LAYOUT_SCROLL_OFFSET_ANIMATION_CURVE_H_
#define MITTO_LAYOUT_SCROLL_OFFSET_ANIMATION_CURVE_H_

#include <optional>

#include "base/time/time.h"
#include "ui/gfx/geometry/cubic_bezier.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/vector2d_f.h"

namespace mitto {

class ScrollOffsetAnimationCurve {
 public:
  enum class ScrollType {
    kProgrammatic,
    kKeyboard,
    kMouseWheel,
  };

  explicit ScrollOffsetAnimationCurve(
      const gfx::PointF& target_value,
      ScrollType scroll_type = ScrollType::kProgrammatic);

  // Where the scroll starts from, which sets how long it takes, less the time
  // `delayed_by` since the input that it is for. Until then it takes no time.
  void SetInitialValue(const gfx::PointF& initial_value,
                       base::TimeDelta delayed_by = base::TimeDelta());
  // Turns towards `new_target`, `time` after the start, at the speed that the
  // scroll has by then.
  void UpdateTarget(base::TimeDelta time, const gfx::PointF& new_target);
  const gfx::PointF& target_value() const { return target_value_; }
  // Moves both ends.
  void ApplyAdjustment(const gfx::Vector2dF& adjustment);

  // From the start to the end, however often it turned.
  base::TimeDelta Duration() const { return duration_; }
  // The value `time` after the start.
  gfx::PointF GetValue(base::TimeDelta time) const;

 private:
  base::TimeDelta SegmentDuration(const gfx::Vector2dF& delta,
                                  base::TimeDelta delayed_by) const;
  // In pixels per second.
  double CalculateVelocity(base::TimeDelta time) const;

  gfx::CubicBezier TimingFunction() const;

  ScrollType scroll_type_;
  // Null before the first turn.
  std::optional<double> initial_slope_;
  // Of the part since the last turn.
  gfx::PointF initial_value_;
  gfx::PointF target_value_;
  base::TimeDelta duration_;
  base::TimeDelta last_retarget_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SCROLL_OFFSET_ANIMATION_CURVE_H_
