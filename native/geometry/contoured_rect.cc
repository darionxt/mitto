// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/geometry/contoured_rect.cc
// Upstream: third_party/blink/renderer/platform/geometry/path_builder.cc

#include "mitto/geometry/contoured_rect.h"

#include <cmath>
#include <numbers>
#include <utility>
#include <vector>

#include "base/check_op.h"
#include "mitto/geometry/path.h"
#include "mitto/geometry/path_builder.h"
#include "ui/gfx/geometry/line_f.h"

namespace mitto {

namespace {

using Corner = ContouredRect::Corner;
using CornerCurvature = ContouredRect::CornerCurvature;

float CornerRectIntercept(float y,
                          const gfx::RectF& corner_rect,
                          float curvature) {
  DCHECK_GT(corner_rect.height(), 0);

  // Retain existing logic for rounded curvature, to keep backwards
  // compatibility. The general-case version has some floating point rounding
  // differences.
  if (curvature == CornerCurvature::kRound) {
    return corner_rect.width() *
           sqrt(1 - (y * y) / (corner_rect.height() * corner_rect.height()));
  }

  // A concave superellipse is a mirror image of the convex version, rather than
  // the direct superellipse.
  if (curvature < CornerCurvature::kBevel) {
    return corner_rect.width() - CornerRectIntercept(corner_rect.height() - y,
                                                     corner_rect,
                                                     1 / curvature);
  }
  return corner_rect.width() *
         std::pow(1 - std::pow(y / corner_rect.height(), curvature),
                  1 / curvature);
}

std::optional<gfx::PointF> LineIntersection(const gfx::PointF& a0,
                                            const gfx::PointF& a1,
                                            const gfx::PointF& b0,
                                            const gfx::PointF& b1) {
  const gfx::Vector2dF a_length = a1 - a0;
  const gfx::Vector2dF b_length = b1 - b0;
  const double denominator = gfx::CrossProduct(a_length, b_length);
  if (std::abs(denominator) < 1e-6) {
    return std::nullopt;
  }
  const double scale = gfx::CrossProduct(b0 - a0, b_length) / denominator;
  return a0 + gfx::ScaleVector2d(a_length, scale);
}

std::optional<gfx::PointF> SegmentLineIntersection(const gfx::PointF& a0,
                                                   const gfx::PointF& a1,
                                                   const gfx::PointF& b0,
                                                   const gfx::PointF& b1) {
  const gfx::Vector2dF a_length = a1 - a0;
  const gfx::Vector2dF b_length = b1 - b0;
  const double denominator = gfx::CrossProduct(a_length, b_length);
  if (std::abs(denominator) < 1e-6) {
    return std::nullopt;
  }

  const gfx::Vector2dF offset = b0 - a0;
  const double a_scale = gfx::CrossProduct(offset, b_length) / denominator;
  if (a_scale >= 0 && a_scale <= 1) {
    return a0 + gfx::ScaleVector2d(a_length, a_scale);
  }

  const double b_scale = gfx::CrossProduct(offset, a_length) / denominator;
  if (b_scale >= 0 && b_scale <= 1) {
    return b0 + gfx::ScaleVector2d(b_length, b_scale);
  }
  return std::nullopt;
}

// Builds the border-aligned corner clip-out path from CSS Borders 4:
// https://drafts.csswg.org/css-borders-4/#border-aligned-corner-clip-out-path
std::optional<Path> CornerClipOutPath(const Corner& origin,
                                      const Corner& target,
                                      float edge_inset_start,
                                      float edge_inset_end) {
  const float start_radius = origin.v2().Length();
  const float end_radius = origin.v3().Length();
  if (!start_radius || !end_radius || origin.IsStraight()) {
    return std::nullopt;
  }

  // Preserve insets beyond the radius because FloatRoundedRect clamps their
  // target radii to zero.
  const float start_inset = edge_inset_start >= 0 && !target.v2().Length()
                                ? edge_inset_start
                                : start_radius - target.v2().Length();
  const float end_inset = edge_inset_end >= 0 && !target.v3().Length()
                              ? edge_inset_end
                              : end_radius - target.v3().Length();
  const float superellipse_parameter = std::log2(origin.Curvature());
  const float inset_difference =
      std::clamp(end_inset - start_inset, -start_radius, end_radius);
  if (superellipse_parameter <= 0 &&
      (inset_difference == -start_radius || inset_difference == end_radius)) {
    return std::nullopt;
  }

  const Corner aligned =
      target.AlignedToOrigin(origin, edge_inset_start, edge_inset_end);
  const gfx::Vector2dF normalized_v3 = gfx::NormalizeVector2d(origin.v3());
  const gfx::Vector2dF normalized_v2 = gfx::NormalizeVector2d(origin.v2());
  const gfx::PointF original_outer =
      target.Outer() - gfx::ScaleVector2d(normalized_v3, end_inset) -
      gfx::ScaleVector2d(normalized_v2, start_inset);
  const gfx::PointF original_start =
      original_outer + gfx::ScaleVector2d(normalized_v3, end_radius);
  const gfx::PointF original_end =
      original_outer + gfx::ScaleVector2d(normalized_v2, start_radius);

  gfx::PointF miter_start = aligned.Start();
  gfx::PointF miter_end = aligned.End();
  if (superellipse_parameter < 0 && start_inset < 0) {
    const gfx::Vector2dF start_normal =
        gfx::NormalizeVector2d(gfx::ScaleVector2d(
            aligned.Start() - original_start, 1.0f / start_inset));
    const gfx::Vector2dF start_tangent(-start_normal.y(), start_normal.x());
    miter_start =
        LineIntersection(aligned.Start(), aligned.Start() - start_tangent,
                         target.Outer() + normalized_v3, target.Outer())
            .value_or(aligned.Start());
  }
  if (superellipse_parameter < 0 && end_inset < 0) {
    const gfx::Vector2dF end_normal = gfx::NormalizeVector2d(
        gfx::ScaleVector2d(aligned.End() - original_end, 1.0f / end_inset));
    const gfx::Vector2dF end_tangent(-end_normal.y(), end_normal.x());
    miter_end = LineIntersection(aligned.End(), aligned.End() + end_tangent,
                                 target.Outer() + normalized_v2, target.Outer())
                    .value_or(aligned.End());
  }

  std::optional<gfx::PointF> self_intersection;
  if (superellipse_parameter < 0 && start_inset < 0 && end_inset < 0 &&
      (-end_inset >= start_radius || -start_inset >= end_radius)) {
    self_intersection = SegmentLineIntersection(miter_start, aligned.Start(),
                                                miter_end, aligned.End());
  }

  PathBuilder path;
  path.MoveTo(miter_start);
  if (self_intersection) {
    path.LineTo(*self_intersection);
  } else if (origin.IsNotch()) {
    path.LineTo(aligned.Center());
  } else {
    path.AddCorner(aligned);
  }
  path.LineTo(miter_end).LineTo(target.Outer()).Close();
  return path.Finalize();
}

}  // namespace

ContouredRect::Corner::Corner(const gfx::RectF& rect,
                              size_t rotation,
                              float curvature)
    : vertices_{rect.origin(), rect.top_right(), rect.bottom_right(),
                rect.bottom_left()},
      curvature_(curvature) {
  std::ranges::rotate(vertices_, vertices_.begin() + rotation);
}

// static
float ContouredRect::Corner::HalfCornerForCurvature(float curvature) {
  return std::pow(0.5, 1 / ClampCurvature(curvature));
}

Corner ContouredRect::Corner::AlignedToOrigin(const Corner& origin,
                                              float edge_inset_start,
                                              float edge_inset_end) const {
  if (origin.IsEmpty() || *this == origin) {
    return *this;
  }

  const float start_radius = origin.v2().Length();
  const float end_radius = origin.v3().Length();
  // Preserve insets beyond the radius because FloatRoundedRect clamps their
  // target radii to zero.
  const float start_inset = edge_inset_start >= 0 && !v2().Length()
                                ? edge_inset_start
                                : start_radius - v2().Length();
  const float end_inset = edge_inset_end >= 0 && !v3().Length()
                              ? edge_inset_end
                              : end_radius - v3().Length();
  const float superellipse_parameter = std::log2(origin.Curvature());
  const float exponent = std::exp2(std::abs(superellipse_parameter));
  const float convex_half_corner = std::pow(0.5f, 1.0f / exponent);
  const float half_corner = superellipse_parameter < 0
                                ? 1.0f - convex_half_corner
                                : convex_half_corner;
  const float control_point_x =
      std::clamp(half_corner / (std::numbers::sqrt2_v<float> - 1.0f) -
                     1.0f / std::numbers::sqrt2_v<float>,
                 0.0f, 1.0f);
  const float inset_difference =
      std::clamp(end_inset - start_inset, -start_radius, end_radius);

  float start_control_point_x = control_point_x;
  float end_control_point_x = control_point_x;
  if (inset_difference != 0) {
    const float bevel_normal_delta =
        std::sqrt(start_radius * start_radius + end_radius * end_radius -
                  inset_difference * inset_difference);
    const float bevel_normal_x =
        end_radius * inset_difference + start_radius * bevel_normal_delta;
    const float bevel_normal_y =
        -start_radius * inset_difference + end_radius * bevel_normal_delta;
    const float bevel_control_point_x =
        start_radius * bevel_normal_y /
        (start_radius * bevel_normal_y + end_radius * bevel_normal_x);
    start_control_point_x =
        superellipse_parameter < 0
            ? bevel_control_point_x * (2.0f * control_point_x)
            : 1.0f - (1.0f - bevel_control_point_x) *
                         (2.0f * (1.0f - control_point_x));
    end_control_point_x = 2.0f * control_point_x - start_control_point_x;
  }

  const gfx::Vector2dF unmapped_start_normal = gfx::NormalizeVector2d(
      gfx::Vector2dF((1.0f - start_control_point_x) * start_radius,
                     start_control_point_x * end_radius));
  const gfx::Vector2dF unmapped_end_normal = gfx::NormalizeVector2d(
      gfx::Vector2dF(end_control_point_x * start_radius,
                     (1.0f - end_control_point_x) * end_radius));
  const gfx::Vector2dF normalized_v3 = gfx::NormalizeVector2d(origin.v3());
  const gfx::Vector2dF normalized_v2 = gfx::NormalizeVector2d(origin.v2());
  const gfx::Vector2dF start_normal =
      gfx::ScaleVector2d(normalized_v3, unmapped_start_normal.x()) +
      gfx::ScaleVector2d(normalized_v2, unmapped_start_normal.y());
  const gfx::Vector2dF end_normal =
      gfx::ScaleVector2d(normalized_v3, unmapped_end_normal.x()) +
      gfx::ScaleVector2d(normalized_v2, unmapped_end_normal.y());

  const gfx::PointF original_outer =
      Outer() - gfx::ScaleVector2d(normalized_v3, end_inset) -
      gfx::ScaleVector2d(normalized_v2, start_inset);
  gfx::PointF adjusted_start = original_outer +
                               gfx::ScaleVector2d(normalized_v3, end_radius) +
                               gfx::ScaleVector2d(start_normal, start_inset);
  gfx::PointF adjusted_end = original_outer +
                             gfx::ScaleVector2d(normalized_v2, start_radius) +
                             gfx::ScaleVector2d(end_normal, end_inset);

  const gfx::Vector2dF start_tangent(-start_normal.y(), start_normal.x());
  const gfx::Vector2dF end_tangent(-end_normal.y(), end_normal.x());
  if (superellipse_parameter >= 0 && start_inset < 0) {
    adjusted_start =
        gfx::LineF(adjusted_start, adjusted_start - start_tangent)
            .IntersectionWith(gfx::LineF(Outer() + normalized_v3, Outer()))
            .value_or(adjusted_start);
  }
  if (superellipse_parameter >= 0 && end_inset < 0) {
    adjusted_end =
        gfx::LineF(adjusted_end, adjusted_end + end_tangent)
            .IntersectionWith(gfx::LineF(Outer() + normalized_v2, Outer()))
            .value_or(adjusted_end);
  }

  const float adjusted_height =
      gfx::DotProduct(adjusted_end - adjusted_start, normalized_v2);
  const gfx::PointF adjusted_outer =
      adjusted_end - gfx::ScaleVector2d(normalized_v2, adjusted_height);
  const gfx::PointF adjusted_center =
      adjusted_start + gfx::ScaleVector2d(normalized_v2, adjusted_height);
  if (superellipse_parameter <= -1 || superellipse_parameter >= 0) {
    return Corner(
        {adjusted_start, adjusted_outer, adjusted_end, adjusted_center},
        origin.Curvature());
  }

  const gfx::PointF tangent_intersection =
      gfx::LineF(adjusted_start, adjusted_start - start_tangent)
          .IntersectionWith(
              gfx::LineF(adjusted_end, adjusted_end + end_tangent))
          .value_or(adjusted_start);
  return Corner({adjusted_start, tangent_intersection, adjusted_end,
                 adjusted_start + (adjusted_end - tangent_intersection)},
                CornerCurvature::kRound);
}

bool ContouredRect::IntersectsQuad(const gfx::QuadF& quad) const {
  if (HasRoundCurvature()) {
    return rect_.IntersectsQuad(quad);
  }

  // The two ways in which PathBuilder::AddContouredRect() makes a path.
  const FloatRoundedRect& origin_rect = GetOriginRect();
  if (origin_rect == rect_) {
    PathBuilder path;
    path.MoveTo(TopRightCorner().Start())
        .AddCorner(TopRightCorner())
        .AddCorner(BottomRightCorner())
        .AddCorner(BottomLeftCorner())
        .AddCorner(TopLeftCorner())
        .Close();
    return path.Finalize().Intersects(quad);
  }

  // Here Blink takes the corners out of the path of the rect with Skia's path
  // operations.
  const ContouredRect origin(origin_rect, corner_curvature_);
  const float top_inset = Rect().y() - origin.Rect().y();
  const float right_inset = origin.Rect().right() - Rect().right();
  const float bottom_inset = origin.Rect().bottom() - Rect().bottom();
  const float left_inset = Rect().x() - origin.Rect().x();
  std::vector<Path> clip_outs;
  const auto clip_out = [&](const Corner& origin_corner,
                            const Corner& target_corner,
                            float edge_inset_start, float edge_inset_end) {
    if (std::optional<Path> path =
            CornerClipOutPath(origin_corner, target_corner, edge_inset_start,
                              edge_inset_end)) {
      clip_outs.push_back(*std::move(path));
    }
  };
  clip_out(origin.TopRightCorner(), TopRightCorner(), top_inset, right_inset);
  clip_out(origin.BottomRightCorner(), BottomRightCorner(), right_inset,
           bottom_inset);
  clip_out(origin.BottomLeftCorner(), BottomLeftCorner(), bottom_inset,
           left_inset);
  clip_out(origin.TopLeftCorner(), TopLeftCorner(), left_inset, top_inset);
  return Path::MakeRect(Rect()).Intersects(quad, clip_outs);
}

std::optional<ContouredRect::Intercepts> ContouredRect::XInterceptsAtY(
    float y) const {
  if (y < Rect().y() || y > Rect().bottom()) {
    return std::nullopt;
  }

  Intercepts intercepts = {.min_x = Rect().x(), .max_x = Rect().right()};
  if (!IsRounded()) {
    return intercepts;
  }

  const gfx::RectF top_left_rect = rect_.TopLeftCorner();
  const gfx::RectF bottom_left_rect = rect_.BottomLeftCorner();
  if (!top_left_rect.IsEmpty() && y >= top_left_rect.y() &&
      y < top_left_rect.bottom()) {
    intercepts.min_x =
        top_left_rect.right() - CornerRectIntercept(top_left_rect.bottom() - y,
                                                    top_left_rect,
                                                    corner_curvature_.top_left);
  } else if (!bottom_left_rect.IsEmpty() && y >= bottom_left_rect.y() &&
             y <= bottom_left_rect.bottom()) {
    intercepts.min_x =
        bottom_left_rect.right() -
        CornerRectIntercept(y - bottom_left_rect.y(), bottom_left_rect,
                            corner_curvature_.bottom_left);
  }

  const gfx::RectF top_right_rect = rect_.TopRightCorner();
  const gfx::RectF bottom_right_rect = rect_.BottomRightCorner();
  if (!top_right_rect.IsEmpty() && y >= top_right_rect.y() &&
      y <= top_right_rect.bottom()) {
    intercepts.max_x =
        top_right_rect.x() + CornerRectIntercept(top_right_rect.bottom() - y,
                                                 top_right_rect,
                                                 corner_curvature_.top_right);
  } else if (!bottom_right_rect.IsEmpty() && y >= bottom_right_rect.y() &&
             y <= bottom_right_rect.bottom()) {
    intercepts.max_x =
        bottom_right_rect.x() +
        CornerRectIntercept(y - bottom_right_rect.y(), bottom_right_rect,
                            corner_curvature_.bottom_right);
  }

  return intercepts;
}

}  // namespace mitto
