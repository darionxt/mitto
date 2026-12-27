// Copyright (C) 2012 Adobe Systems Incorporated. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1. Redistributions of source code must retain the above
//    copyright notice, this list of conditions and the following
//    disclaimer.
// 2. Redistributions in binary form must reproduce the above
//    copyright notice, this list of conditions and the following
//    disclaimer in the documentation and/or other materials
//    provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDER "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER BE
// LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY,
// OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR
// TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF
// THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
// SUCH DAMAGE.
//
// Copyright 2016 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//

#include "mitto/style/basic_shape_path.h"

#include <stddef.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <vector>

#include "base/memory/stack_allocated.h"
#include "base/notreached.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_length_resolver.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_shape_values.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/css/svg_path.h"
#include "mitto/css/wind_rule.h"
#include "mitto/geometry/float_rounded_rect.h"
#include "mitto/geometry/path_builder.h"
#include "mitto/style/css_length_conversion.h"
#include "mitto/style/length.h"
#include "mitto/style/length_functions.h"
#include "mitto/style/svg_path_builder.h"
#include "third_party/skia/include/core/SkMatrix.h"
#include "ui/gfx/geometry/size_f.h"
#include "ui/gfx/geometry/vector2d_f.h"

namespace mitto {

namespace {

// Minimum length (in pixels) for edges and rounding radii below which rounding
// is skipped. Values smaller than this won't produce visually noticeable
// rounding (sub-pixel), so we avoid the computation entirely.
constexpr float kMinRoundingThreshold = 0.5f;

struct RoundedPolygonEdge {
  gfx::Vector2dF unit;
  float length = 0.0f;
  bool is_valid_for_rounding = false;

  RoundedPolygonEdge(const gfx::PointF& p1, const gfx::PointF& p2) {
    gfx::Vector2dF vector = p2 - p1;
    length = vector.Length();
    if (length > kMinRoundingThreshold) {
      is_valid_for_rounding = true;
      unit = vector;
      unit.InvScale(length);
    }
  }
};

float GetRoundedPolygonRadius(const RoundedPolygonEdge& incoming,
                              const RoundedPolygonEdge& outgoing,
                              float requested_radius) {
  if (requested_radius <= 0 || !incoming.is_valid_for_rounding ||
      !outgoing.is_valid_for_rounding) {
    return 0.0f;
  }

  // The interior angle at the vertex: the angle between the vectors pointing
  // from the vertex toward the previous and next vertices. Since incoming.unit
  // points INTO the vertex, negate it to get the outward direction.
  const double cos_interior =
      std::clamp(-gfx::DotProduct(incoming.unit, outgoing.unit), -1.0, 1.0);
  const double interior_angle = std::acos(cos_interior);

  if (interior_angle <= std::numeric_limits<double>::epsilon() ||
      std::abs(interior_angle - std::numbers::pi) <=
          std::numeric_limits<double>::epsilon()) {
    return 0.0f;
  }

  const double tan_half_interior = std::tan(interior_angle / 2.0);
  if (!std::isfinite(tan_half_interior) ||
      tan_half_interior <= std::numeric_limits<double>::epsilon()) {
    return 0.0f;
  }

  // The spec clamps the radius so it never exceeds
  // tan(interior_angle/2) × segment / 2 for either adjacent segment.
  // Spec: https://www.w3.org/TR/css-shapes-1/#funcdef-basic-shape-polygon
  const double max_radius = std::min(tan_half_interior * incoming.length * 0.5,
                                     tan_half_interior * outgoing.length * 0.5);
  const double radius =
      std::min(static_cast<double>(requested_radius), max_radius);

  if (radius <= std::numeric_limits<double>::epsilon()) {
    return 0.0f;
  }

  return base::saturated_cast<float>(radius);
}

// Compute the distance from |center| to the closest or farthest corner of a
// box of size |box_size|. Named similarly to RadiusToCorner in
// css_gradient_value.cc for discoverability.
float RadiusToCorner(const gfx::PointF& center,
                     const gfx::SizeF& box_size,
                     bool closest) {
  float dx0 = center.x();
  float dx1 = box_size.width() - center.x();
  float dy0 = center.y();
  float dy1 = box_size.height() - center.y();

  float dx = closest ? std::min(dx0, dx1) : std::max(dx0, dx1);
  float dy = closest ? std::min(dy0, dy1) : std::max(dy0, dy1);
  return hypotf(dx, dy);
}

// The lengths of a computed shape in pixels of a style of `zoom`, which Blink's
// shapes hold already.
class ShapeLengths {
  STACK_ALLOCATED();

 public:
  explicit ShapeLengths(float zoom) : zoom_(zoom) {}

  Length Of(const CssValue& length) const {
    const CssFixedLengthResolver resolver({});
    return ConvertToLength(To<CssPrimitiveValue>(length), resolver).Zoom(zoom_);
  }

  float Resolve(const CssValue& length, float reference) const {
    return FloatValueForLength(Of(length), reference);
  }

  // PointForLengthPoint() of a center, where one that isn't given is the
  // box's.
  gfx::PointF Center(const CssPosition& center,
                     const gfx::SizeF& box_size) const {
    if (!center.x) {
      return {box_size.width() / 2, box_size.height() / 2};
    }
    return {Resolve(*center.x, box_size.width()),
            Resolve(*center.y, box_size.height())};
  }

  // PointForLengthPoint() of a point that is given.
  gfx::PointF Point(const CssValuePair& point,
                    const gfx::SizeF& box_size) const {
    return {Resolve(point.First(), box_size.width()),
            Resolve(point.Second(), box_size.height())};
  }

  // SizeForLengthSize().
  gfx::SizeF Size(const CssValuePair& size, const gfx::SizeF& box_size) const {
    return {Resolve(size.First(), box_size.width()),
            Resolve(size.Second(), box_size.height())};
  }

 private:
  const float zoom_;
};

// BasicShapeCircle::FloatValueForRadiusInBox().
float CircleRadiusInBox(const CssValue& radius,
                        const gfx::PointF& center,
                        const gfx::SizeF& box_size,
                        const ShapeLengths& lengths) {
  const auto* const keyword = DynamicTo<CssIdentifierValue>(&radius);
  if (!keyword) {
    return lengths.Resolve(
        radius, hypotf(box_size.width(), box_size.height()) / sqrtf(2));
  }

  switch (keyword->value_id()) {
    case CssValueId::kClosestCorner:
      return RadiusToCorner(center, box_size, /*closest=*/true);
    case CssValueId::kFarthestCorner:
      return RadiusToCorner(center, box_size, /*closest=*/false);
    default:
      break;
  }

  float width_delta = std::abs(box_size.width() - center.x());
  float height_delta = std::abs(box_size.height() - center.y());
  if (keyword->value_id() == CssValueId::kClosestSide) {
    return std::min(std::min(std::abs(center.x()), width_delta),
                    std::min(std::abs(center.y()), height_delta));
  }

  // If radius.type() == BasicShapeRadius::kFarthestSide.
  return std::max(std::max(center.x(), width_delta),
                  std::max(center.y(), height_delta));
}

// BasicShapeEllipse::ResolveRadii() with its FloatValueForRadiusInBox().
gfx::SizeF EllipseRadiiInBox(const CssEllipseValue& ellipse,
                             const gfx::PointF& center,
                             const gfx::SizeF& box_size,
                             const ShapeLengths& lengths) {
  auto resolve_radius = [&](const CssValue& radius, float center_coord,
                            float box_dim) -> float {
    const auto* const keyword = DynamicTo<CssIdentifierValue>(&radius);
    if (!keyword) {
      return lengths.Resolve(radius, box_dim);
    }
    float width_or_height_delta = std::abs(box_dim - center_coord);
    switch (keyword->value_id()) {
      case CssValueId::kClosestCorner:
        return RadiusToCorner(center, box_size, /*closest=*/true);
      case CssValueId::kFarthestCorner:
        return RadiusToCorner(center, box_size, /*closest=*/false);
      case CssValueId::kClosestSide:
        return std::min(std::abs(center_coord), width_or_height_delta);
      case CssValueId::kFarthestSide:
        return std::max(center_coord, width_or_height_delta);
      default:
        NOTREACHED();
    }
  };

  return gfx::SizeF(
      resolve_radius(*ellipse.RadiusX(), center.x(), box_size.width()),
      resolve_radius(*ellipse.RadiusY(), center.y(), box_size.height()));
}

// BasicShapePolygon::GetPath().
Path PolygonPath(const CssPolygonValue& polygon,
                 const gfx::RectF& bounding_box,
                 const ShapeLengths& lengths) {
  PathBuilder builder;
  SetWindRule(builder, polygon.wind_rule());
  const std::vector<CssPosition>& values = polygon.Points();
  if (values.empty()) {
    return builder.Finalize();
  }

  std::vector<gfx::PointF> points;
  points.reserve(values.size());
  for (const CssPosition& value : values) {
    points.emplace_back(
        lengths.Resolve(*value.x, bounding_box.width()) + bounding_box.x(),
        lengths.Resolve(*value.y, bounding_box.height()) + bounding_box.y());
  }

  // The rounding radius is a <length>, so the reference size for percentage
  // resolution is irrelevant here.
  const float requested_radius =
      polygon.RoundingRadius() ? lengths.Resolve(*polygon.RoundingRadius(), 0)
                               : 0;
  if (requested_radius <= kMinRoundingThreshold || points.size() < 3) {
    builder.MoveTo(points.front());
    for (size_t i = 1; i < points.size(); ++i) {
      builder.LineTo(points.at(i));
    }
    builder.Close();
    return builder.Finalize();
  }

  // Start the path at the midpoint between the last and first vertices,
  // rather than exactly at points.front(). This achieves two things:
  // 1. Tangent Generation: The underlying Skia implementation of arcTo(SkPoint
  //    p1, SkPoint p2, SkScalar radius) requires an existing path coordinate
  //    to construct the incoming tangent ray.
  // 2. Correctness: To prevent the final close() command from drawing backwards
  //    across the last rounded corner, AND to prevent the first arcTo() from
  //    drawing backwards because the initial position overshot the arc's start,
  //    the path's starting position must be outside the radii of both arcs.
  //    It must also be collinear with the original edge. Because the CSS spec
  //    clamps rounding radii to never consume more than 50% of an adjacent
  //    segment, the segment's midpoint is the only point guaranteed to satisfy
  //    all these conditions.
  //
  //    https://www.w3.org/TR/css-shapes-1/#funcdef-basic-shape-polygon
  const gfx::PointF& p_last = points.back();
  const gfx::PointF& p_first = points.front();
  builder.MoveTo(gfx::PointF(0.5f * p_last.x() + 0.5f * p_first.x(),
                             0.5f * p_last.y() + 0.5f * p_first.y()));
  RoundedPolygonEdge incoming_edge(p_last, p_first);
  for (size_t i = 0; i < points.size(); ++i) {
    const gfx::PointF& current = points[i];
    const gfx::PointF& next = points[(i + 1) % points.size()];

    RoundedPolygonEdge outgoing_edge(current, next);

    float radius =
        GetRoundedPolygonRadius(incoming_edge, outgoing_edge, requested_radius);

    if (radius > 0.0f) {
      builder.ArcTo(current, next, radius);
    } else {
      builder.LineTo(current);
    }
    incoming_edge = outgoing_edge;
  }

  builder.Close();
  return builder.Finalize();
}

// BasicShapeInset::GetPath().
Path InsetPath(const CssRectangleValue& inset,
               const gfx::RectF& bounding_box,
               const ShapeLengths& lengths) {
  const float left = lengths.Resolve(inset.Item(3), bounding_box.width());
  const float top = lengths.Resolve(inset.Item(0), bounding_box.height());
  const gfx::RectF rect(
      left + bounding_box.x(), top + bounding_box.y(),
      std::max<float>(bounding_box.width() - left -
                          lengths.Resolve(inset.Item(1), bounding_box.width()),
                      0),
      std::max<float>(bounding_box.height() - top -
                          lengths.Resolve(inset.Item(2), bounding_box.height()),
                      0));
  const gfx::SizeF box_size = bounding_box.size();
  FloatRoundedRect::Radii radii;
  if (const std::optional<CssRectangleValue::Radii>& corners = inset.radii()) {
    radii = {.top_left = lengths.Size(*(*corners)[0], box_size),
             .top_right = lengths.Size(*(*corners)[1], box_size),
             .bottom_left = lengths.Size(*(*corners)[3], box_size),
             .bottom_right = lengths.Size(*(*corners)[2], box_size)};
  }

  FloatRoundedRect final_rect(rect, radii);
  final_rect.ConstrainRadii();

  return Path::MakeRoundedRect(final_rect);
}

SvgPathPoint SvgPointOf(const gfx::PointF& point) {
  return {.x = point.x(), .y = point.y()};
}

// StyleShape::GetPath(), a segment at a time.
class ShapeCommandEmitter {
  STACK_ALLOCATED();

 public:
  ShapeCommandEmitter(SvgPathBuilder& builder,
                      const gfx::SizeF& box_size,
                      const ShapeLengths& lengths)
      : builder_(builder), box_size_(box_size), lengths_(lengths) {}

  void Emit(const CssShapeCommand& command) {
    switch (command.type) {
      case SvgPathCommand::kUnknown:
        NOTREACHED();
      case SvgPathCommand::kClosePath:
        builder_.EmitSegment({.command = command.type});
        return;
      case SvgPathCommand::kLineToHorizontalAbs:
      case SvgPathCommand::kLineToHorizontalRel:
        builder_.EmitSegment(
            {.command = command.type,
             .target = {.x = lengths_.Resolve(*command.end_point,
                                              box_size_.width())}});
        return;
      case SvgPathCommand::kLineToVerticalAbs:
      case SvgPathCommand::kLineToVerticalRel:
        builder_.EmitSegment(
            {.command = command.type,
             .target = {.y = lengths_.Resolve(*command.end_point,
                                              box_size_.height())}});
        return;
      case SvgPathCommand::kArcAbs:
      case SvgPathCommand::kArcRel:
        EmitArc(command);
        return;
      default:
        break;
    }
    if (!command.control_points.empty()) {
      EmitCurve(command);
      return;
    }
    builder_.EmitSegment({.command = command.type,
                          .target = SvgPointOf(TargetPointOf(command))});
  }

 private:
  gfx::PointF TargetPointOf(const CssShapeCommand& command) const {
    return lengths_.Point(To<CssValuePair>(*command.end_point), box_size_);
  }

  gfx::PointF PointForControlPoint(
      const CssShapeCommand::ControlPoint& control_point,
      const gfx::PointF& start,
      const gfx::PointF& end) const {
    const gfx::PointF point = lengths_.Point(*control_point.point, box_size_);
    switch (control_point.origin) {
      case CssValueId::kOrigin:
        return point;
      case CssValueId::kStart:
        return point + start.OffsetFromOrigin();
      case CssValueId::kEnd:
        return point + end.OffsetFromOrigin();
      default:
        NOTREACHED();
    }
  }

  // Of a curve with control points, as the absolute one.
  void EmitCurve(const CssShapeCommand& command) {
    const gfx::PointF start = builder_.CurrentPoint();
    const gfx::PointF target = TargetPointOf(command);
    const gfx::PointF end =
        IsRelative(command.type) ? start + target.OffsetFromOrigin() : target;
    SvgPathSegment segment = {.command = AbsoluteCommand(command.type),
                              .target = SvgPointOf(end)};

    const SvgPathPoint point1 =
        SvgPointOf(PointForControlPoint(command.control_points[0], start, end));
    if (segment.command == SvgPathCommand::kCurveToCubicSmoothAbs) {
      segment.point2 = point1;
    } else {
      segment.point1 = point1;
    }
    if (command.control_points.size() == 2) {
      segment.point2 = SvgPointOf(
          PointForControlPoint(command.control_points[1], start, end));
    }
    builder_.EmitSegment(segment);
  }

  void EmitArc(const CssShapeCommand& command) {
    const CssShapeCommand::Arc& arc = command.arc;
    // https://drafts.csswg.org/css-shapes-2/#direction-agnostic-size:
    // The direction-agnostic size of a box is equal to the length of the
    // diagonal of the box, divided by sqrt(2).
    const float direction_agnostic_size =
        std::hypot(box_size_.width(), box_size_.height()) / std::numbers::sqrt2;
    SvgPathPoint radius;
    if (arc.radius->KeepIdenticalValues()) {
      radius = {
          .x = lengths_.Resolve(arc.radius->First(), box_size_.width()),
          .y = lengths_.Resolve(arc.radius->Second(), box_size_.height())};
    } else {
      radius.x = radius.y =
          lengths_.Resolve(arc.radius->First(), direction_agnostic_size);
    }
    if (arc.added_radius) {
      const float added_radius =
          lengths_.Resolve(*arc.added_radius, direction_agnostic_size);
      radius.x += added_radius;
      radius.y += added_radius;
    }
    builder_.EmitSegment({.command = command.type,
                          .target = SvgPointOf(TargetPointOf(command)),
                          .point1 = radius,
                          .point2 = {.x = DegreesOf(*arc.angle)},
                          .arc_large = arc.is_large,
                          .arc_sweep = arc.is_clockwise});
  }

  // A computed angle is in degrees.
  static float DegreesOf(const CssPrimitiveValue& angle) {
    return static_cast<float>(To<CssNumericLiteralValue>(angle).DoubleValue());
  }

  SvgPathBuilder& builder_;
  const gfx::SizeF box_size_;
  const ShapeLengths& lengths_;
};

Path ShapePath(const CssShapeValue& shape,
               const gfx::RectF& bounding_box,
               const ShapeLengths& lengths) {
  SvgPathBuilder builder(shape.wind_rule());
  builder.EmitSegment({.command = SvgPathCommand::kMoveToAbs,
                       .target = SvgPointOf(lengths.Point(
                           shape.Origin(), bounding_box.size()))});

  ShapeCommandEmitter emitter(builder, bounding_box.size(), lengths);
  for (const CssShapeCommand& command : shape.Commands()) {
    emitter.Emit(command);
  }

  builder.Transform(SkMatrix::Translate(bounding_box.x(), bounding_box.y()));
  return builder.Finalize();
}

// Draws what a path() draws.
void EmitPath(const SvgPath& path, SvgPathBuilder& builder) {
  for (const SvgPathSegment& segment : path) {
    builder.EmitSegment(segment);
  }
}

}  // namespace

std::optional<Path> GetBasicShapePath(const CssValue& shape,
                                      const gfx::RectF& bounding_box,
                                      float zoom) {
  const ShapeLengths lengths(zoom);
  if (const auto* const circle = DynamicTo<CssCircleValue>(&shape)) {
    return GetBasicShapePathFromCenter(
        shape, lengths.Center(circle->Center(), bounding_box.size()),
        bounding_box, zoom);
  }
  if (const auto* const ellipse = DynamicTo<CssEllipseValue>(&shape)) {
    return GetBasicShapePathFromCenter(
        shape, lengths.Center(ellipse->Center(), bounding_box.size()),
        bounding_box, zoom);
  }
  if (const auto* const polygon = DynamicTo<CssPolygonValue>(&shape)) {
    return PolygonPath(*polygon, bounding_box, lengths);
  }
  if (const auto* const inset = DynamicTo<CssRectangleValue>(&shape)) {
    return InsetPath(*inset, bounding_box, lengths);
  }
  if (const auto* const css_shape = DynamicTo<CssShapeValue>(&shape)) {
    return ShapePath(*css_shape, bounding_box, lengths);
  }
  if (const auto* const path = DynamicTo<CssPathValue>(&shape)) {
    // StylePath::GetPath().
    SvgPathBuilder builder(path->wind_rule());
    EmitPath(path->path(), builder);
    builder.Transform(SkMatrix::Translate(bounding_box.x(), bounding_box.y())
                          .preScale(zoom, zoom));
    return builder.Finalize();
  }
  return std::nullopt;
}

Path GetUnzoomedPath(const CssPathValue& path) {
  SvgPathBuilder builder(path.wind_rule());
  EmitPath(path.path(), builder);
  return builder.Finalize();
}

Path GetUnzoomedPath(const SvgPath& path) {
  SvgPathBuilder builder(WindRule::kNonZero);
  EmitPath(path, builder);
  return builder.Finalize();
}

bool BasicShapeHasExplicitCenter(const CssValue& shape) {
  if (const auto* const circle = DynamicTo<CssCircleValue>(&shape)) {
    return circle->Center().IsExplicit();
  }
  return To<CssEllipseValue>(shape).Center().IsExplicit();
}

Path GetBasicShapePathFromCenter(const CssValue& shape,
                                 const gfx::PointF& center,
                                 const gfx::RectF& bounding_box,
                                 float zoom) {
  const ShapeLengths lengths(zoom);
  const gfx::PointF center_in_box = center + bounding_box.OffsetFromOrigin();
  if (const auto* const circle = DynamicTo<CssCircleValue>(&shape)) {
    const float radius = CircleRadiusInBox(*circle->Radius(), center,
                                           bounding_box.size(), lengths);
    return Path::MakeEllipse(center_in_box, radius, radius);
  }
  const gfx::SizeF radii = EllipseRadiiInBox(To<CssEllipseValue>(shape), center,
                                             bounding_box.size(), lengths);
  return Path::MakeEllipse(center_in_box, radii.width(), radii.height());
}

}  // namespace mitto
