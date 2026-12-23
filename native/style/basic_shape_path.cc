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
#include "mitto/geometry/float_rounded_rect.h"
#include "mitto/geometry/path_builder.h"
#include "mitto/style/css_length_conversion.h"
#include "mitto/style/length.h"
#include "mitto/style/length_functions.h"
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

// BasicShapePolygon::GetPath(). The wind rule decides only what a fill
// covers, which nothing here asks.
Path PolygonPath(const CssPolygonValue& polygon,
                 const gfx::RectF& bounding_box,
                 const ShapeLengths& lengths) {
  PathBuilder builder;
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
  return std::nullopt;
}

bool HasBasicShapePath(const CssValue& shape) {
  return CssCircleValue::Is(shape) || CssEllipseValue::Is(shape) ||
         CssPolygonValue::Is(shape) || CssRectangleValue::Is(shape);
}

bool BasicShapeHasExplicitCenter(const CssValue& shape) {
  if (const auto* const circle = DynamicTo<CssCircleValue>(&shape)) {
    return circle->Center().x != nullptr;
  }
  return To<CssEllipseValue>(shape).Center().x != nullptr;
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
