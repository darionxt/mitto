// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/geometry/path_builder.h"

#include <array>
#include <cmath>

#include "base/check_op.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/geometry/float_rounded_rect.h"
#include "third_party/skia/include/core/SkRRect.h"
#include "third_party/skia/include/core/SkRect.h"
#include "third_party/skia/include/core/SkScalar.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/gfx/geometry/vector2d_f.h"

namespace mitto {

namespace {

using Corner = ContouredRect::Corner;

// Given a superellipse with the supplied curvature in the coordinate space
// -1,-1,1,1, returns 3 vectors (2 control points and the end point)
// of a bezier curve, going from t=0 (0, 1) clockwise to t=0.5 (45 degrees),
// and following the path of the superellipse with a small margin of error.
std::array<gfx::Vector2dF, 3> ApproximateSuperellipseHalfCornerAsBezierCurve(
    float curvature) {
  static constexpr std::array<double, 7> p = {
      1.2430920942724248, 2.010479023614843,  0.32922901179443753,
      0.2823023142212073, 1.3473704261055421, 2.9149468637949814,
      0.9106507102917086};

  // This formula only works with convex superellipses. To apply to a concave
  // superellipse, flip the center and the outer point and apply the
  // equivalent convex formula (1/curvature).
  DCHECK_GE(curvature, 1);
  const float s = std::log2(curvature);
  const float slope =
      p[0] + (p[6] - p[0]) * 0.5 * (1 + std::tanh(p[5] * (s - p[1])));
  const float base = 1 / (1 + std::exp(-slope * (0 - p[1])));
  const float logistic = 1 / (1 + std::exp(-slope * (s - p[1])));

  const float a = (logistic - base) / (1 - base);
  const float b = p[2] * std::exp(-p[3] * std::pow(s, p[4]));

  // This is the superellipse formula at t=0.5 (45 degrees),
  // the middle of the corner.
  const float half_corner = Corner::HalfCornerForCurvature(curvature);

  const gfx::Vector2dF p1(a, 1);
  const gfx::Vector2dF p2(half_corner - b, half_corner + b);
  const gfx::Vector2dF p3(half_corner, half_corner);
  return {p1, p2, p3};
}

// The nearest scalar that is finite, and 0 for NaN.
SkScalar ToSkScalar(double value) {
  return base::saturated_cast<SkScalar>(value);
}

}  // namespace

PathBuilder::PathBuilder() = default;

PathBuilder::PathBuilder(const Path& path) : builder_(path.GetSkPath()) {}
PathBuilder::~PathBuilder() = default;

Path PathBuilder::Finalize() {
  return builder_.detach();
}

PathBuilder& PathBuilder::Close() {
  builder_.close();
  return *this;
}

PathBuilder& PathBuilder::MoveTo(const gfx::PointF& pt) {
  builder_.moveTo(gfx::PointFToSkPoint(pt));
  return *this;
}

PathBuilder& PathBuilder::LineTo(const gfx::PointF& pt) {
  builder_.lineTo(gfx::PointFToSkPoint(pt));
  return *this;
}

PathBuilder& PathBuilder::QuadTo(const gfx::PointF& ctrl,
                                 const gfx::PointF& pt) {
  builder_.quadTo(gfx::PointFToSkPoint(ctrl), gfx::PointFToSkPoint(pt));
  return *this;
}

PathBuilder& PathBuilder::CubicTo(const gfx::PointF& ctrl1,
                                  const gfx::PointF& ctrl2,
                                  const gfx::PointF& pt) {
  builder_.cubicTo(gfx::PointFToSkPoint(ctrl1), gfx::PointFToSkPoint(ctrl2),
                   gfx::PointFToSkPoint(pt));
  return *this;
}

PathBuilder& PathBuilder::ArcTo(const gfx::PointF& p,
                                float radius_x,
                                float radius_y,
                                float x_rotate,
                                bool large_arc,
                                bool sweep) {
  builder_.arcTo(
      SkVector{radius_x, radius_y}, x_rotate,
      large_arc ? SkPathBuilder::kLarge_ArcSize : SkPathBuilder::kSmall_ArcSize,
      sweep ? SkPathDirection::kCW : SkPathDirection::kCCW,
      gfx::PointFToSkPoint(p));
  return *this;
}

PathBuilder& PathBuilder::ArcTo(const gfx::PointF& p1,
                                const gfx::PointF& p2,
                                float radius) {
  builder_.arcTo(gfx::PointFToSkPoint(p1), gfx::PointFToSkPoint(p2), radius);
  return *this;
}

PathBuilder& PathBuilder::AddCorner(const ContouredRect::Corner& corner) {
  if (corner.IsConcave()) {
    return AddCorner(corner.Inverse());
  }

  CHECK_GE(corner.Curvature(), 1);
  // Start the path from the beginning of the curve.
  LineTo(corner.Start());

  if (corner.IsStraight() || corner.IsEmpty()) {
    // Straight or very close to it, draw two lines.
    LineTo(corner.Outer());
    LineTo(corner.End());
  } else if (corner.IsBevel()) {
    LineTo(corner.End());
  } else if (corner.IsRound()) {
    builder_.conicTo(gfx::PointFToSkPoint(corner.Outer()),
                     gfx::PointFToSkPoint(corner.End()), SK_ScalarRoot2Over2);
  } else {
    // Approximate 1/2 corner (45 degrees) of the superellipse as a
    // cubic bezier curve, and draw it twice, transposed, meeting at the t=0.5
    // (45 degrees) point.
    const auto [p1, p2, p3] =
        ApproximateSuperellipseHalfCornerAsBezierCurve(corner.Curvature());
    CubicTo(corner.MapPoint(p1), corner.MapPoint(p2), corner.MapPoint(p3));
    CubicTo(corner.MapPoint(gfx::TransposeVector2d(p2)),
            corner.MapPoint(gfx::TransposeVector2d(p1)), corner.End());
  }
  return *this;
}

PathBuilder& PathBuilder::AddRect(const gfx::RectF& rect) {
  // Start at upper-left, add clock-wise.
  builder_.addRect(gfx::RectFToSkRect(rect), SkPathDirection::kCW, 0);
  return *this;
}

PathBuilder& PathBuilder::AddRoundedRect(const FloatRoundedRect& rect,
                                         bool clockwise) {
  builder_.addRRect(SkRRect(rect),
                    clockwise ? SkPathDirection::kCW : SkPathDirection::kCCW,
                    /* start at upper-left after corner radius */ 0);
  return *this;
}

PathBuilder& PathBuilder::AddEllipse(const gfx::PointF& center,
                                     float radius_x,
                                     float radius_y) {
  // Start at 3 o'clock, add clock-wise.
  builder_.addOval(
      SkRect::MakeLTRB(center.x() - radius_x, center.y() - radius_y,
                       center.x() + radius_x, center.y() + radius_y),
      SkPathDirection::kCW, 1);
  return *this;
}

PathBuilder& PathBuilder::SetFillType(SkPathFillType fill_type) {
  builder_.setFillType(fill_type);
  return *this;
}

PathBuilder& PathBuilder::Transform(const SkMatrix& transform) {
  builder_.transform(transform);
  return *this;
}

PathBuilder& PathBuilder::Transform(const AffineTransform& transform) {
  // AffineTransform::ToSkMatrix().
  return Transform(SkMatrix::MakeAll(
      ToSkScalar(transform.A()), ToSkScalar(transform.C()),
      ToSkScalar(transform.E()), ToSkScalar(transform.B()),
      ToSkScalar(transform.D()), ToSkScalar(transform.F()), 0, 0, 1));
}

}  // namespace mitto
