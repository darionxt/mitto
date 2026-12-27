// Copyright (C) 2002, 2003 The Karbon Developers
// Copyright (C) 2006 Alexander Kellett <lypanov@kde.org>
// Copyright (C) 2006, 2007 Rob Buis <buis@kde.org>
// Copyright (C) 2007, 2009 Apple Inc. All rights reserved.
// Copyright (C) Research In Motion Limited 2010. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/svg/svg_path_parser.cc
// Upstream: third_party/blink/renderer/core/layout/svg/svg_marker_data.cc

#include "mitto/style/svg_path_normalizer.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "base/notreached.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/geometry/affine_transform.h"
#include "ui/gfx/geometry/vector2d_f.h"

namespace mitto {

namespace {

gfx::PointF PointOf(const SvgPathPoint& point) {
  return gfx::PointF(point.x, point.y);
}

gfx::PointF ReflectedPoint(const gfx::PointF& reflect_in,
                           const gfx::PointF& point_to_reflect) {
  return gfx::PointF(2 * reflect_in.x() - point_to_reflect.x(),
                     2 * reflect_in.y() - point_to_reflect.y());
}

// Blend the points with a ratio (1/3):(2/3).
gfx::PointF BlendPoints(const gfx::PointF& p1, const gfx::PointF& p2) {
  const float kOneOverThree = 1 / 3.f;
  return gfx::PointF((p1.x() + 2 * p2.x()) * kOneOverThree,
                     (p1.y() + 2 * p2.y()) * kOneOverThree);
}

bool IsCubicCommand(SvgPathCommand command) {
  return command == SvgPathCommand::kCurveToCubicAbs ||
         command == SvgPathCommand::kCurveToCubicRel ||
         command == SvgPathCommand::kCurveToCubicSmoothAbs ||
         command == SvgPathCommand::kCurveToCubicSmoothRel;
}

bool IsQuadraticCommand(SvgPathCommand command) {
  return command == SvgPathCommand::kCurveToQuadraticAbs ||
         command == SvgPathCommand::kCurveToQuadraticRel ||
         command == SvgPathCommand::kCurveToQuadraticSmoothAbs ||
         command == SvgPathCommand::kCurveToQuadraticSmoothRel;
}

}  // namespace

SvgPathNormalizer::SvgPathNormalizer(SvgPathConsumer& consumer, Arcs arcs)
    : consumer_(consumer), arcs_(arcs) {}

void SvgPathNormalizer::EmitSegment(const SvgPathSegment& segment) {
  // Convert relative points to absolute points.
  gfx::PointF target_point = PointOf(segment.target);
  gfx::PointF point1 = PointOf(segment.point1);
  gfx::PointF point2 = PointOf(segment.point2);
  if (IsRelative(segment.command)) {
    const gfx::Vector2dF offset = current_point_.OffsetFromOrigin();
    target_point += offset;
    // Those of an arc are its radii and its angle.
    if (segment.command != SvgPathCommand::kArcRel) {
      point1 += offset;
      point2 += offset;
    }
  }

  // Handle smooth segments and convert quadratic curve segments to cubics.
  switch (AbsoluteCommand(segment.command)) {
    case SvgPathCommand::kMoveToAbs:
      sub_path_point_ = target_point;
      consumer_.MoveTo(target_point);
      break;
    case SvgPathCommand::kLineToHorizontalAbs:
      target_point.set_y(current_point_.y());
      consumer_.LineTo(target_point);
      break;
    case SvgPathCommand::kLineToVerticalAbs:
      target_point.set_x(current_point_.x());
      consumer_.LineTo(target_point);
      break;
    case SvgPathCommand::kLineToAbs:
      consumer_.LineTo(target_point);
      break;
    case SvgPathCommand::kClosePath:
      // Reset `current_point_` for the next path.
      target_point = sub_path_point_;
      consumer_.CloseSubpath();
      break;
    case SvgPathCommand::kCurveToCubicSmoothAbs:
      point1 = IsCubicCommand(last_command_)
                   ? ReflectedPoint(current_point_, control_point_)
                   : current_point_;
      [[fallthrough]];
    case SvgPathCommand::kCurveToCubicAbs:
      control_point_ = point2;
      consumer_.CubicBezierTo(point1, point2, target_point);
      break;
    case SvgPathCommand::kCurveToQuadraticSmoothAbs:
      point1 = IsQuadraticCommand(last_command_)
                   ? ReflectedPoint(current_point_, control_point_)
                   : current_point_;
      [[fallthrough]];
    case SvgPathCommand::kCurveToQuadraticAbs:
      // Save the unmodified control point.
      control_point_ = point1;
      consumer_.CubicBezierTo(BlendPoints(current_point_, control_point_),
                              BlendPoints(target_point, control_point_),
                              target_point);
      break;
    case SvgPathCommand::kArcAbs:
      EmitArc(segment, target_point);
      break;
    default:
      NOTREACHED();
  }

  current_point_ = target_point;

  if (!IsCubicCommand(segment.command) &&
      !IsQuadraticCommand(segment.command)) {
    control_point_ = current_point_;
  }

  last_command_ = segment.command;
}

void SvgPathNormalizer::EmitArc(const SvgPathSegment& segment,
                                const gfx::PointF& target_point) {
  std::vector<Curve> curves;
  const bool is_arc = DecomposeArcToCubic(segment, target_point, curves);
  if (arcs_ == Arcs::kOneCurve && !curves.empty()) {
    // Use the first control point from the first curve and the second and
    // last control points from the last curve.
    consumer_.CubicBezierTo(curves.front().control1, curves.back().control2,
                            curves.back().end);
    return;
  }
  for (const Curve& curve : curves) {
    consumer_.CubicBezierTo(curve.control1, curve.control2, curve.end);
  }
  if (!is_arc) {
    // On failure, emit a line segment to the target point.
    consumer_.LineTo(target_point);
  }
}

// This works by converting the SVG arc to "simple" beziers.
// Partly adapted from Niko's code in kdelibs/kdecore/svgicons.
// See also SVG implementation notes:
// http://www.w3.org/TR/SVG/implnote.html#ArcConversionEndpointToCenter
bool SvgPathNormalizer::DecomposeArcToCubic(const SvgPathSegment& segment,
                                            const gfx::PointF& target_point,
                                            std::vector<Curve>& curves) const {
  // If rx = 0 or ry = 0 then this arc is treated as a straight line segment (a
  // "lineto") joining the endpoints.
  // http://www.w3.org/TR/SVG/implnote.html#ArcOutOfRangeParameters
  float rx = fabsf(segment.point1.x);
  float ry = fabsf(segment.point1.y);
  if (!rx || !ry) {
    return false;
  }

  // If the current point and target point for the arc are identical, it should
  // be treated as a zero length path. This ensures continuity in animations.
  if (target_point == current_point_) {
    return false;
  }

  const float angle = segment.point2.x;

  gfx::Vector2dF mid_point_distance = current_point_ - target_point;
  mid_point_distance.Scale(0.5f);

  AffineTransform point_transform;
  point_transform.Rotate(-angle);

  const gfx::PointF transformed_mid_point = point_transform.MapPoint(
      gfx::PointF(mid_point_distance.x(), mid_point_distance.y()));
  const float square_rx = rx * rx;
  const float square_ry = ry * ry;
  const float square_x = transformed_mid_point.x() * transformed_mid_point.x();
  const float square_y = transformed_mid_point.y() * transformed_mid_point.y();

  // Check if the radii are big enough to draw the arc, scale radii if not.
  // http://www.w3.org/TR/SVG/implnote.html#ArcCorrectionOutOfRangeRadii
  const float radii_scale = square_x / square_rx + square_y / square_ry;
  if (radii_scale > 1) {
    rx *= sqrtf(radii_scale);
    ry *= sqrtf(radii_scale);
  }

  point_transform = AffineTransform();
  point_transform.Scale(1 / rx, 1 / ry);
  point_transform.Rotate(-angle);

  gfx::PointF point1 = point_transform.MapPoint(current_point_);
  gfx::PointF point2 = point_transform.MapPoint(target_point);
  gfx::Vector2dF delta = point2 - point1;

  const double scale_factor_squared =
      std::max(1 / delta.LengthSquared() - 0.25, 0.);
  float scale_factor = base::saturated_cast<float>(sqrt(scale_factor_squared));
  if (segment.arc_sweep == segment.arc_large) {
    scale_factor = -scale_factor;
  }

  delta.Scale(scale_factor);
  gfx::PointF center_point = point1 + point2.OffsetFromOrigin();
  center_point.Scale(0.5f, 0.5f);
  center_point.Offset(-delta.y(), delta.x());

  const float theta1 = (point1 - center_point).SlopeAngleRadians();
  const float theta2 = (point2 - center_point).SlopeAngleRadians();

  constexpr float kPi = std::numbers::pi_v<float>;
  float theta_arc = theta2 - theta1;
  if (theta_arc < 0 && segment.arc_sweep) {
    theta_arc += kPi * 2;
  } else if (theta_arc > 0 && !segment.arc_sweep) {
    theta_arc -= kPi * 2;
  }

  point_transform = AffineTransform();
  point_transform.Rotate(angle);
  point_transform.Scale(rx, ry);

  // Some results of atan2 on some platform implementations are not exact
  // enough. So that we get more cubic curves than expected here. Adding 0.001f
  // reduces the count of sgements to the correct count.
  const int segments = ceilf(fabsf(theta_arc / (kPi / 2 + 0.001f)));
  for (int i = 0; i < segments; ++i) {
    const float start_theta = theta1 + i * theta_arc / segments;
    const float end_theta = theta1 + (i + 1) * theta_arc / segments;

    const float t = (8 / 6.f) * tanf(0.25f * (end_theta - start_theta));
    if (!std::isfinite(t)) {
      return false;
    }
    const float sin_start_theta = sinf(start_theta);
    const float cos_start_theta = cosf(start_theta);
    const float sin_end_theta = sinf(end_theta);
    const float cos_end_theta = cosf(end_theta);

    point1 = gfx::PointF(cos_start_theta - t * sin_start_theta,
                         sin_start_theta + t * cos_start_theta);
    point1.Offset(center_point.x(), center_point.y());
    gfx::PointF end_point(cos_end_theta, sin_end_theta);
    end_point.Offset(center_point.x(), center_point.y());
    point2 = end_point;
    point2.Offset(t * sin_end_theta, -t * cos_end_theta);

    curves.push_back({point_transform.MapPoint(point1),
                      point_transform.MapPoint(point2),
                      point_transform.MapPoint(end_point)});
  }
  return true;
}

}  // namespace mitto
