// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2000 Lars Knoll (knoll@kde.org)
//           (C) 2000 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2006 Graham Dennis (graham.dennis@gmail.com)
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

#include "mitto/layout/geometry/contoured_border_geometry.h"

#include <algorithm>
#include <limits>

#include "base/check_op.h"
#include "mitto/geometry/float_rounded_rect.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/length_functions.h"
#include "mitto/style/style_box_types.h"
#include "ui/gfx/geometry/line_f.h"
#include "ui/gfx/geometry/outsets_f.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/quad_f.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/geometry/size_f.h"

namespace mitto {

namespace {

FloatRoundedRect::Radii CalcRadiiFor(const ComputedStyle& style,
                                     const gfx::SizeF& size,
                                     PhysicalBoxSides sides_to_include) {
  return {
      .top_left = sides_to_include.top && sides_to_include.left &&
                          !style.CornerTopLeftShape().IsDegenerate()
                      ? SizeForLengthSize(style.BorderTopLeftRadius(), size)
                      : gfx::SizeF(),
      .top_right = sides_to_include.top && sides_to_include.right &&
                           !style.CornerTopRightShape().IsDegenerate()
                       ? SizeForLengthSize(style.BorderTopRightRadius(), size)
                       : gfx::SizeF(),
      .bottom_left =
          sides_to_include.bottom && sides_to_include.left &&
                  !style.CornerBottomLeftShape().IsDegenerate()
              ? SizeForLengthSize(style.BorderBottomLeftRadius(), size)
              : gfx::SizeF(),
      .bottom_right =
          sides_to_include.bottom && sides_to_include.right &&
                  !style.CornerBottomRightShape().IsDegenerate()
              ? SizeForLengthSize(style.BorderBottomRightRadius(), size)
              : gfx::SizeF(),
  };
}

float EffectiveCurvature(const Superellipse& superellipse,
                         const gfx::SizeF& radius) {
  return radius.IsEmpty() ? ContouredRect::CornerCurvature::kRound
                          : static_cast<float>(superellipse.Exponent());
}

// A quad around the curve, up to the line that touches the middle of it.
gfx::QuadF ComputeHullQuad(const ContouredRect::Corner& corner) {
  const gfx::PointF half_corner = corner.HalfCorner();
  const gfx::PointF perpendicular_line =
      half_corner + gfx::LineF(corner.Outer(), half_corner).Normal();
  const gfx::LineF tangent_line(half_corner, perpendicular_line);
  const gfx::PointF intersection_point_1 =
      tangent_line.IntersectionWith({corner.Start(), corner.Center()})
          .value_or(corner.Center());
  const gfx::PointF intersection_point_2 =
      tangent_line.IntersectionWith({corner.End(), corner.Center()})
          .value_or(corner.Center());

  return gfx::QuadF(corner.Start(), intersection_point_1, intersection_point_2,
                    corner.End());
}

// As Blink's AffineTransform maps it, in doubles.
gfx::QuadF ScaleQuadFromOrigin(const gfx::QuadF& quad,
                               const gfx::PointF& origin,
                               double scale) {
  const auto scaled = [&](const gfx::PointF& point) {
    return gfx::PointF(static_cast<float>(scale * point.x() +
                                          (origin.x() - scale * origin.x())),
                       static_cast<float>(scale * point.y() +
                                          (origin.y() - scale * origin.y())));
  };
  return gfx::QuadF(scaled(quad.p1()), scaled(quad.p2()), scaled(quad.p3()),
                    scaled(quad.p4()));
}

// Constrain the radii so that the opposite hulls don't overlap.
// If they do overlap, compute an optimal scale, which if applied to both quads
// would make them touch but not intersect.
float RadiiConstraintFactorForOppositeCorners(const ContouredRect::Corner& a,
                                              const ContouredRect::Corner& b) {
  if (!a.BoundingBox().Intersects(b.BoundingBox())) {
    return 1;
  }
  const gfx::QuadF hull_a = ComputeHullQuad(a);
  const gfx::QuadF hull_b = ComputeHullQuad(b);
  const auto intersect = [&](float scale) {
    return ScaleQuadFromOrigin(hull_a, a.Outer(), scale)
        .IntersectsQuad(ScaleQuadFromOrigin(hull_b, b.Outer(), scale));
  };
  // Ignore intersections caused by floating-point noise when the hulls should
  // only touch.
  constexpr float kNearTouchingScale =
      1 - 5 * std::numeric_limits<float>::epsilon();
  if (!hull_a.IntersectsQuad(hull_b) || !intersect(kNearTouchingScale)) {
    return 1;
  }

  // SolveOptimalHullScale(): the scale where the hulls touch but do not
  // intersect, by a binary search until the difference between an intersecting
  // and a non-intersecting scale is below a certain threshold.
  constexpr float kEpsilon = 0.05;
  float min_scale = 0;
  float max_scale = 1;
  while (max_scale - min_scale > kEpsilon) {
    const float scale = (min_scale + max_scale) / 2;
    if (intersect(scale)) {
      max_scale = scale;
    } else {
      min_scale = scale;
    }
  }
  return min_scale;
}

ContouredRect ComputeContouredBorderFromStyle(
    const ComputedStyle& style,
    const gfx::RectF& border_rect,
    const PhysicalSize& physical_size_for_radii,
    PhysicalBoxSides sides_to_include) {
  FloatRoundedRect rounded_rect(border_rect);
  if (HasBorderRadius(style)) {
    rounded_rect.SetRadii(CalcRadiiFor(
        style, gfx::SizeF(physical_size_for_radii), sides_to_include));
    rounded_rect.ConstrainRadii();
  }

  ContouredRect result(rounded_rect);
  if (!rounded_rect.IsRounded()) {
    return result;
  }

  FloatRoundedRect::Radii radii = rounded_rect.GetRadii();
  const ContouredRect::CornerCurvature curvature = {
      .top_left =
          EffectiveCurvature(style.CornerTopLeftShape(), radii.top_left),
      .top_right =
          EffectiveCurvature(style.CornerTopRightShape(), radii.top_right),
      .bottom_left =
          EffectiveCurvature(style.CornerBottomLeftShape(), radii.bottom_left),
      .bottom_right = EffectiveCurvature(style.CornerBottomRightShape(),
                                         radii.bottom_right)};
  if (curvature.IsRound()) {
    return result;
  }

  result.SetCornerCurvature(curvature);
  if (!curvature.IsConvex()) {
    const float radii_constraint_factor_for_opposite_corners =
        std::min(RadiiConstraintFactorForOppositeCorners(
                     result.TopLeftCorner(), result.BottomRightCorner()),
                 RadiiConstraintFactorForOppositeCorners(
                     result.BottomLeftCorner(), result.TopRightCorner()));
    CHECK_LE(radii_constraint_factor_for_opposite_corners, 1);
    if (radii_constraint_factor_for_opposite_corners != 1) {
      radii.Scale(radii_constraint_factor_for_opposite_corners);
      result.SetRadii(radii);
    }
  }

  result.SetOriginRect(result.AsRoundedRect());
  return result;
}

ContouredRect PixelSnappedContouredBorderWithOutsets(
    const ComputedStyle& style,
    const PhysicalRect& border_rect,
    const PhysicalBoxStrut& outsets) {
  PhysicalRect rect_with_outsets = border_rect;
  rect_with_outsets.Expand(outsets);
  rect_with_outsets.size.ClampNegativeToZero();

  // The standard ToPixelSnappedRect(const PhysicalRect&) will not
  // let small sizes snap to zero, but that has the side effect here of
  // preventing an inner border for a very thin element from snapping to
  // zero size as occurs when a unit width border is applied to a sub-pixel
  // sized element. So round without forcing non-near-zero sizes to one.
  ContouredRect contoured_rect(FloatRoundedRect(gfx::RectF(gfx::Rect(
      ToRoundedPoint(rect_with_outsets.offset),
      gfx::Size(SnapSizeToPixelAllowingZero(rect_with_outsets.Width(),
                                            rect_with_outsets.X()),
                SnapSizeToPixelAllowingZero(rect_with_outsets.Height(),
                                            rect_with_outsets.Y()))))));

  if (HasBorderRadius(style)) {
    ContouredRect pixel_snapped_rounded_border =
        PixelSnappedContouredBorder(style, border_rect);
    pixel_snapped_rounded_border.Outset(gfx::OutsetsF(outsets));
    contoured_rect.SetRadii(pixel_snapped_rounded_border.GetRadii());
    contoured_rect.SetCornerCurvature(
        pixel_snapped_rounded_border.GetCornerCurvature());
    contoured_rect.SetOriginRect(pixel_snapped_rounded_border.GetOriginRect());
  }
  return contoured_rect;
}

}  // namespace

bool HasBorderRadius(const ComputedStyle& style) {
  // ComputedStyle::HasBorderShape().
  if (style.BorderShape()) {
    return false;
  }
  return !style.BorderTopLeftRadius().Width().IsZero() ||
         !style.BorderTopRightRadius().Width().IsZero() ||
         !style.BorderBottomLeftRadius().Width().IsZero() ||
         !style.BorderBottomRightRadius().Width().IsZero();
}

ContouredRect ContouredBorder(const ComputedStyle& style,
                              const PhysicalRect& border_rect) {
  return ComputeContouredBorderFromStyle(
      style, gfx::RectF(border_rect), border_rect.size, PhysicalBoxSides());
}

ContouredRect PixelSnappedContouredBorder(const ComputedStyle& style,
                                          const PhysicalRect& border_rect,
                                          PhysicalBoxSides sides_to_include) {
  return ComputeContouredBorderFromStyle(
      style, gfx::RectF(ToPixelSnappedRect(border_rect)), border_rect.size,
      sides_to_include);
}

ContouredRect PixelSnappedContouredInnerBorder(
    const ComputedStyle& style,
    const PhysicalRect& border_rect) {
  return PixelSnappedContouredBorderWithOutsets(
      style, border_rect,
      PhysicalBoxStrut::FromInts(
          -style.BorderTopWidth(), -style.BorderRightWidth(),
          -style.BorderBottomWidth(), -style.BorderLeftWidth()));
}

}  // namespace mitto
