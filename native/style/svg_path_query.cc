// Copyright (C) 2004, 2005, 2006, 2007, 2008 Nikolas Zimmermann
// <zimmermann@kde.org>
// Copyright (C) 2004, 2005 Rob Buis <buis@kde.org>
// Copyright (C) 2007 Eric Seidel <eric@webkit.org>
// Copyright (C) Research In Motion Limited 2010. All rights reserved.
// Copyright (C) 2002, 2003 The Karbon Developers
// Copyright (C) 2006 Alexander Kellett <lypanov@kde.org>
// Copyright (C) 2006, 2007 Rob Buis <buis@kde.org>
// Copyright (C) 2007, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2006, 2007 Eric Seidel <eric@webkit.org>
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Upstream: third_party/blink/renderer/core/svg/svg_path_query.cc
// Upstream: third_party/blink/renderer/platform/graphics/path_traversal_state.cc

#include "mitto/style/svg_path_query.h"

#include <cmath>
#include <cstdint>
#include <vector>

#include "base/memory/stack_allocated.h"
#include "mitto/style/svg_path_normalizer.h"
#include "ui/gfx/geometry/vector2d_f.h"

namespace mitto {

namespace {

gfx::PointF MidPoint(const gfx::PointF& first, const gfx::PointF& second) {
  return gfx::PointF((first.x() + second.x()) / 2.0f,
                     (first.y() + second.y()) / 2.0f);
}

float DistanceLine(const gfx::PointF& start, const gfx::PointF& end) {
  return (end - start).Length();
}

double DotSelf(const gfx::PointF& p) {
  return p.OffsetFromOrigin().LengthSquared();
}

struct CubicBezier {
  double MagnitudeSquared() const {
    return (DotSelf(start) + DotSelf(control1) + DotSelf(control2) +
            DotSelf(end)) /
           16.0;
  }

  float ApproximateDistance() const {
    return DistanceLine(start, control1) + DistanceLine(control1, control2) +
           DistanceLine(control2, end);
  }

  void Split(CubicBezier& left, CubicBezier& right) const {
    const gfx::PointF start_to_control1 = MidPoint(control1, control2);

    left.start = start;
    left.control1 = MidPoint(start, control1);
    left.control2 = MidPoint(left.control1, start_to_control1);

    right.control2 = MidPoint(control2, end);
    right.control1 = MidPoint(right.control2, start_to_control1);
    right.end = end;

    const gfx::PointF left_control2_to_right_control1 =
        MidPoint(left.control2, right.control1);
    left.end = left_control2_to_right_control1;
    right.start = left_control2_to_right_control1;

    left.split_depth = right.split_depth = split_depth + 1;
  }

  gfx::PointF start;
  gfx::PointF control1;
  gfx::PointF control2;
  gfx::PointF end;
  uint16_t split_depth = 0;
};

// PathTraversalState: goes along lines and cubic curves with absolute points,
// up to a length if there is one.
class PathTraversal final : public SvgPathConsumer {
  STACK_ALLOCATED();

 public:
  enum class Action { kTotalLength, kPointAtLength };

  explicit PathTraversal(Action action, float desired_length = 0)
      : action_(action), desired_length_(desired_length) {}
  PathTraversal(const PathTraversal&) = delete;
  PathTraversal& operator=(const PathTraversal&) = delete;

  void MoveTo(const gfx::PointF& point) override {
    // Arcs normalize to one or more cubic bezier segments, so if we've already
    // processed enough (sub)segments we need not continue.
    if (is_done_) {
      return;
    }
    current_ = start_ = point;
    ProcessSegment();
  }

  void LineTo(const gfx::PointF& point) override {
    if (is_done_) {
      return;
    }
    total_length_ += DistanceLine(current_, point);
    current_ = point;
    ProcessSegment();
  }

  void CloseSubpath() override { LineTo(start_); }

  void CubicBezierTo(const gfx::PointF& control1,
                     const gfx::PointF& control2,
                     const gfx::PointF& end) override {
    if (is_done_) {
      return;
    }
    total_length_ += CurveLength({current_, control1, control2, end});
    if (action_ != Action::kPointAtLength) {
      current_ = end;
    }
    ProcessSegment();
  }

  bool IsDone() const { return is_done_; }
  float TotalLength() const { return total_length_; }
  const gfx::PointF& CurrentPoint() const { return current_; }

 private:
  float CurveLength(CubicBezier curve);
  void ProcessSegment();

  const Action action_;
  const float desired_length_;
  bool is_done_ = false;
  float total_length_ = 0;
  gfx::PointF current_;
  gfx::PointF start_;
  gfx::PointF previous_;
};

float PathTraversal::CurveLength(CubicBezier curve) {
  static constexpr uint16_t kCurveSplitDepthLimit = 20;
  static constexpr double kPathSegmentLengthToleranceSquared = 1.e-16;

  const double curve_scale_for_tolerance_squared = curve.MagnitudeSquared();
  if (curve_scale_for_tolerance_squared < kPathSegmentLengthToleranceSquared) {
    return 0;
  }

  std::vector<CubicBezier> curve_stack;
  curve_stack.push_back(curve);

  float total_length = 0;
  do {
    const float length = curve.ApproximateDistance();
    const double length_discrepancy =
        length - DistanceLine(curve.start, curve.end);
    if ((length_discrepancy * length_discrepancy) /
                curve_scale_for_tolerance_squared >
            kPathSegmentLengthToleranceSquared &&
        curve.split_depth < kCurveSplitDepthLimit) {
      CubicBezier left_curve;
      CubicBezier right_curve;
      curve.Split(left_curve, right_curve);
      curve = left_curve;
      curve_stack.push_back(right_curve);
    } else {
      total_length += length;
      if (action_ == Action::kPointAtLength) {
        previous_ = curve.start;
        current_ = curve.end;
        if (total_length_ + total_length > desired_length_) {
          return total_length;
        }
      }
      curve = curve_stack.back();
      curve_stack.pop_back();
    }
  } while (!curve_stack.empty());

  return total_length;
}

void PathTraversal::ProcessSegment() {
  if (action_ == Action::kPointAtLength && total_length_ >= desired_length_) {
    const float slope = (current_ - previous_).SlopeAngleRadians();
    const float offset = desired_length_ - total_length_;
    current_.Offset(offset * cosf(slope), offset * sinf(slope));
    is_done_ = true;
  }
  previous_ = current_;
}

void Traverse(const SvgPath& path, PathTraversal& traversal) {
  SvgPathNormalizer normalizer(traversal);
  for (const SvgPathSegment& segment : path) {
    normalizer.EmitSegment(segment);
    if (traversal.IsDone()) {
      break;
    }
  }
}

}  // namespace

float TotalLengthOf(const SvgPath& path) {
  PathTraversal traversal(PathTraversal::Action::kTotalLength);
  Traverse(path, traversal);
  return traversal.TotalLength();
}

gfx::PointF PointAtLengthOf(const SvgPath& path, float length) {
  PathTraversal traversal(PathTraversal::Action::kPointAtLength, length);
  Traverse(path, traversal);
  return traversal.CurrentPoint();
}

}  // namespace mitto
