// Copyright 2013 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Where a smooth scroll that a script asked for is at each time: cc's curve for
// programmatic scrolls with the values that Chrome has on Windows. The curves
// of the wheel, the keyboard and an automatic scroll are not here, nor is
// UpdateTarget(), which only those use.
//
// Upstream: cc/animation/scroll_offset_animation_curve.cc
// Upstream: cc/animation/scroll_offset_animation_curve.h
// Upstream: cc/base/features.cc

#ifndef MITTO_LAYOUT_SCROLL_OFFSET_ANIMATION_CURVE_H_
#define MITTO_LAYOUT_SCROLL_OFFSET_ANIMATION_CURVE_H_

#include "base/time/time.h"
#include "ui/gfx/geometry/point_f.h"

namespace mitto {

class ScrollOffsetAnimationCurve {
 public:
  explicit ScrollOffsetAnimationCurve(const gfx::PointF& target_value);

  // Where the scroll starts from, which sets how long it takes. Until then it
  // takes no time.
  void SetInitialValue(const gfx::PointF& initial_value);

  base::TimeDelta Duration() const { return duration_; }
  // The value `time` after the start.
  gfx::PointF GetValue(base::TimeDelta time) const;

 private:
  gfx::PointF initial_value_;
  gfx::PointF target_value_;
  base::TimeDelta duration_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SCROLL_OFFSET_ANIMATION_CURVE_H_
