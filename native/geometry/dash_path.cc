// Copyright 2014 Google Inc.
// Use of this source code is governed by a BSD-style license that can be
// found in the file third_party/skia/LICENSE of Chromium's source tree.

#include "mitto/geometry/dash_path.h"

#include <stddef.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

#include "base/check.h"
#include "base/check_op.h"
#include "base/memory/stack_allocated.h"
#include "third_party/skia/include/core/SkPaint.h"
#include "third_party/skia/include/core/SkPath.h"
#include "third_party/skia/include/core/SkPathBuilder.h"
#include "third_party/skia/include/core/SkPathMeasure.h"
#include "third_party/skia/include/core/SkPoint.h"
#include "third_party/skia/include/core/SkScalar.h"
#include "third_party/skia/include/core/SkStrokeRec.h"

namespace mitto {

namespace {

constexpr float kMaxDashCount = 1'000'000;

// Whether the interval is a dash, and not a gap.
bool IsDash(size_t index) {
  return index % 2 == 0;
}

// SkDashPath::ValidDashPath().
bool IsValid(base::span<const float> intervals, float phase) {
  if (intervals.size() < 2 || intervals.size() % 2 != 0) {
    return false;
  }
  float length = 0;
  for (const float interval : intervals) {
    if (interval < 0) {
      return false;
    }
    length += interval;
  }
  // watch out for values that might make us go out of bounds
  return length > 0 && std::isfinite(phase) && std::isfinite(length);
}

// Where in the intervals a path starts.
struct DashStart {
  // How much is left of the interval there.
  float length;
  size_t index;
};

// find_first_interval().
DashStart FindFirstInterval(base::span<const float> intervals, float phase) {
  for (size_t i = 0; i < intervals.size(); ++i) {
    const float gap = intervals[i];
    if (phase > gap || (phase == gap && gap != 0)) {
      phase -= gap;
    } else {
      return {.length = gap - phase, .index = i};
    }
  }
  // If we get here, phase "appears" to be larger than our length. This
  // shouldn't happen with perfect precision, but we can accumulate errors
  // during the initial length computation (rounding can make our sum be too
  // big or too small. In that event, we just have to eat the error here.
  return {.length = intervals[0], .index = 0};
}

// The part of SkDashPath::CalcDashParameters() that puts the phase between 0
// and `length`, "flipping" it if negative: e.g., if length is 100, then a phase
// of -20 (or -120) is equivalent to 80.
float AdjustPhase(float phase, float length) {
  if (phase < 0) {
    phase = -phase;
    if (phase > length) {
      phase = SkScalarMod(phase, length);
    }
    phase = length - phase;

    // Due to finite precision, it's possible that phase == length, even after
    // the subtract (if length >>> phase), so fix that here.
    // This fixes http://crbug.com/124652 .
    DCHECK_LE(phase, length);
    return phase == length ? 0 : phase;
  }
  return phase >= length ? SkScalarMod(phase, length) : phase;
}

// adjust_zero_length_line(): If line is zero-length, bump out the end by a tiny
// amount to draw endcaps. The bump factor is sized so that SkPoint::Distance()
// computes a non-zero length. Offsets SK_ScalarNearlyZero or smaller create
// empty paths when Iter measures length. Large values are scaled by
// SK_ScalarNearlyZero so significant bits change.
//
// nullopt for any other path.
std::optional<SkPath> AdjustZeroLengthLine(const SkPath& path) {
  std::array<SkPoint, 2> points;
  if (!path.isLine(points.data()) || points[0] != points[1]) {
    return std::nullopt;
  }
  points[1].fX += std::max(1.001f, points[1].fX) * SK_ScalarNearlyZero;
  return SkPathBuilder().moveTo(points[0]).lineTo(points[1]).detach();
}

// SpecialLineRec: a straight line with flat ends, whose dashes are rectangles.
class DashedLine {
  STACK_ALLOCATED();

 public:
  // nullopt for any other path, and for any other stroke.
  static std::optional<DashedLine> Create(const SkPath& path,
                                          const SkStrokeRec& stroke) {
    std::array<SkPoint, 2> points;
    // can relax this in the future, if we handle square and round caps
    if (stroke.isHairlineStyle() || !path.isLine(points.data()) ||
        stroke.getCap() != SkPaint::kButt_Cap) {
      return std::nullopt;
    }
    DashedLine line;
    line.start_ = points[0];
    line.length_ = SkPoint::Distance(points[0], points[1]);
    line.tangent_ = points[1] - points[0];
    if (line.tangent_.isZero()) {
      return std::nullopt;
    }
    line.tangent_.scale(1.0f / line.length_);
    if (!std::isfinite(line.tangent_.fX) || !std::isfinite(line.tangent_.fY)) {
      return std::nullopt;
    }
    line.normal_ = SkVector::Make(line.tangent_.fY, -line.tangent_.fX);
    line.normal_.scale(stroke.getWidth() / 2.f);
    return line;
  }

  void AddSegment(float start, float end, SkPathBuilder& dashes) const {
    DCHECK_LE(start, length_);
    // clamp the segment to our length
    end = std::min(end, length_);

    const float x0 = start_.fX + tangent_.fX * start;
    const float x1 = start_.fX + tangent_.fX * end;
    const float y0 = start_.fY + tangent_.fY * start;
    const float y1 = start_.fY + tangent_.fY * end;
    dashes.moveTo(x0 + normal_.fX, y0 + normal_.fY)
        .lineTo(x1 + normal_.fX, y1 + normal_.fY)
        .lineTo(x1 - normal_.fX, y1 - normal_.fY)
        .lineTo(x0 - normal_.fX, y0 - normal_.fY);
  }

 private:
  DashedLine() = default;

  SkPoint start_ = {};
  SkVector tangent_ = {};
  SkVector normal_ = {};
  float length_ = 0;
};

}  // namespace

bool DashPath(const SkPath& path,
              base::span<const float> intervals,
              float phase,
              SkStrokeRec& stroke,
              SkPathBuilder& dashes) {
  DCHECK(dashes.isEmpty());
  // Skia does nothing for a path that is filled too.
  DCHECK(stroke.getStyle() == SkStrokeRec::kHairline_Style ||
         stroke.getStyle() == SkStrokeRec::kStroke_Style);
  if (!IsValid(intervals, phase)) {
    return false;
  }
  if (path.isEmpty()) {
    return true;
  }

  float interval_length = 0;
  for (const float interval : intervals) {
    interval_length += interval;
  }
  const DashStart dash_start =
      FindFirstInterval(intervals, AdjustPhase(phase, interval_length));
  DCHECK_GE(dash_start.length, 0);

  const std::optional<SkPath> bumped_line = AdjustZeroLengthLine(path);
  const SkPath& source = bumped_line ? *bumped_line : path;

  const std::optional<DashedLine> line = DashedLine::Create(source, stroke);
  if (line) {
    // we will take care of the stroking
    stroke.setFillStyle();
  }

  SkPathMeasure measure(source, false, stroke.getResScale());
  float dash_count = 0;
  do {
    bool skip_first_segment = measure.isClosed();
    bool added_segment = false;
    const float length = measure.getLength();
    size_t index = dash_start.index;

    // Since the path length / dash length ratio may be arbitrarily large, we
    // can exert significant memory pressure while attempting to build the
    // filtered path. To avoid this, we simply give up dashing beyond a certain
    // threshold.
    //
    // The original bug report (http://crbug.com/165432) is based on a path
    // yielding more than 90 million dash segments and crashing the memory
    // allocator. A limit of 1 million segments seems reasonable: at 2 verbs per
    // segment * 9 bytes per verb, this caps the maximum dash memory overhead at
    // roughly 17MB per path.
    dash_count += length * (intervals.size() / 2) / interval_length;
    if (dash_count > kMaxDashCount) {
      dashes.reset();
      return false;
    }

    // Using double precision to avoid looping indefinitely due to single
    // precision rounding (for extreme path_length/dash_length ratios).
    double distance = 0;
    double interval = dash_start.length;

    while (distance < length) {
      DCHECK_GE(interval, 0);
      added_segment = false;
      if (IsDash(index) && !skip_first_segment) {
        added_segment = true;
        const auto start = static_cast<float>(distance);
        const auto end = static_cast<float>(distance + interval);
        if (line) {
          line->AddSegment(start, end, dashes);
        } else {
          measure.getSegment(start, end, &dashes, true);
        }
      }
      distance += interval;

      // clear this so we only respect it the first time around
      skip_first_segment = false;

      // wrap around our intervals array if necessary
      index = (index + 1) % intervals.size();

      // fetch our next interval
      interval = intervals[index];
    }

    // extend if we ended on a segment and we need to join up with the (skipped)
    // initial segment
    if (measure.isClosed() && IsDash(dash_start.index) &&
        dash_start.length >= 0) {
      measure.getSegment(0, dash_start.length, &dashes, !added_segment);
    }
  } while (measure.nextContour());

  return true;
}

}  // namespace mitto
