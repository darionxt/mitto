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
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS
// FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE
// COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT,
// INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
// SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
// HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
// STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED
// OF THE POSSIBILITY OF SUCH DAMAGE.
//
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
// Upstream: third_party/blink/renderer/core/layout/shapes/shape.cc
// Upstream: third_party/blink/renderer/core/style/basic_shapes.cc

#include "mitto/layout/shapes/shape.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

#include "base/memory/stack_allocated.h"
#include "base/notreached.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_length_resolver.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_shape_values.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/geometry/float_rounded_rect.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/geometry/contoured_rect.h"
#include "mitto/layout/geometry/writing_mode_converter.h"
#include "mitto/layout/shapes/box_shape.h"
#include "mitto/layout/shapes/ellipse_shape.h"
#include "mitto/layout/shapes/polygon_shape.h"
#include "mitto/style/css_length_conversion.h"
#include "mitto/style/length.h"
#include "mitto/style/length_functions.h"
#include "mitto/style/writing_direction_mode.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size_f.h"

namespace mitto {

namespace {

// Returns the distance from |center| to the closest or farthest corner of a
// box of size |box_size|.
float RadiusToCorner(const gfx::PointF& center,
                     const gfx::SizeF& box_size,
                     bool closest) {
  const float dx0 = center.x();
  const float dx1 = box_size.width() - center.x();
  const float dy0 = center.y();
  const float dy1 = box_size.height() - center.y();

  const float dx = closest ? std::min(dx0, dx1) : std::max(dx0, dx1);
  const float dy = closest ? std::min(dy0, dy1) : std::max(dy0, dy1);
  return hypotf(dx, dy);
}

// Makes pixels in a box of the lengths of a computed shape.
class ShapeResolver {
  STACK_ALLOCATED();

 public:
  explicit ShapeResolver(const gfx::SizeF& box_size) : box_size_(box_size) {}

  const gfx::SizeF& BoxSize() const { return box_size_; }

  float Resolve(const CssValue& length, float reference) const {
    const CssFixedLengthResolver resolver({});
    return FloatValueForLength(
        ConvertToLength(To<CssPrimitiveValue>(length), resolver), reference);
  }

  gfx::PointF Point(const CssPosition& position) const {
    // A center that is not given is the box's.
    return {position.x ? Resolve(*position.x, box_size_.width())
                       : box_size_.width() * 50.0f / 100.0f,
            position.y ? Resolve(*position.y, box_size_.height())
                       : box_size_.height() * 50.0f / 100.0f};
  }

  gfx::SizeF Size(const CssValuePair& size) const {
    return {Resolve(size.First(), box_size_.width()),
            Resolve(size.Second(), box_size_.height())};
  }

  float CircleRadius(const CssValue& radius, const gfx::PointF& center) const {
    const auto* const keyword = DynamicTo<CssIdentifierValue>(&radius);
    if (!keyword) {
      return Resolve(radius,
                     hypotf(box_size_.width(), box_size_.height()) / sqrtf(2));
    }
    const float width_delta = std::abs(box_size_.width() - center.x());
    const float height_delta = std::abs(box_size_.height() - center.y());
    switch (keyword->value_id()) {
      case CssValueId::kClosestCorner:
        return RadiusToCorner(center, box_size_, /*closest=*/true);
      case CssValueId::kFarthestCorner:
        return RadiusToCorner(center, box_size_, /*closest=*/false);
      case CssValueId::kClosestSide:
        return std::min(std::min(std::abs(center.x()), width_delta),
                        std::min(std::abs(center.y()), height_delta));
      case CssValueId::kFarthestSide:
        return std::max(std::max(center.x(), width_delta),
                        std::max(center.y(), height_delta));
      default:
        NOTREACHED();
    }
  }

  gfx::SizeF EllipseRadii(const CssEllipseValue& ellipse,
                          const gfx::PointF& center) const {
    return {EllipseRadius(*ellipse.RadiusX(), center, center.x(),
                          box_size_.width()),
            EllipseRadius(*ellipse.RadiusY(), center, center.y(),
                          box_size_.height())};
  }

 private:
  // `center_coordinate` and `box_dimension` are of the axis of the radius.
  float EllipseRadius(const CssValue& radius,
                      const gfx::PointF& center,
                      float center_coordinate,
                      float box_dimension) const {
    const auto* const keyword = DynamicTo<CssIdentifierValue>(&radius);
    if (!keyword) {
      return Resolve(radius, box_dimension);
    }
    const float delta = std::abs(box_dimension - center_coordinate);
    switch (keyword->value_id()) {
      case CssValueId::kClosestCorner:
        return RadiusToCorner(center, box_size_, /*closest=*/true);
      case CssValueId::kFarthestCorner:
        return RadiusToCorner(center, box_size_, /*closest=*/false);
      case CssValueId::kClosestSide:
        return std::min(std::abs(center_coordinate), delta);
      case CssValueId::kFarthestSide:
        return std::max(center_coordinate, delta);
      default:
        NOTREACHED();
    }
  }

  const gfx::SizeF box_size_;
};

// `inset` is the inset() that rect() and xywh() compute to as well.
ContouredRect InsetRect(const CssRectangleValue& inset,
                        const ShapeResolver& resolver) {
  const gfx::SizeF& box_size = resolver.BoxSize();
  const float top = resolver.Resolve(inset.Item(0), box_size.height());
  const float right = resolver.Resolve(inset.Item(1), box_size.width());
  const float bottom = resolver.Resolve(inset.Item(2), box_size.height());
  const float left = resolver.Resolve(inset.Item(3), box_size.width());
  const gfx::RectF rect(left, top,
                        std::max<float>(box_size.width() - left - right, 0),
                        std::max<float>(box_size.height() - top - bottom, 0));
  if (!inset.radii()) {
    return ContouredRect(FloatRoundedRect(rect));
  }
  const CssRectangleValue::Radii& radii = *inset.radii();
  FloatRoundedRect rounded_rect(rect,
                                {.top_left = resolver.Size(*radii[0]),
                                 .top_right = resolver.Size(*radii[1]),
                                 .bottom_left = resolver.Size(*radii[3]),
                                 .bottom_right = resolver.Size(*radii[2])});
  rounded_rect.ConstrainRadii();
  return ContouredRect(rounded_rect);
}

}  // namespace

Shape::Shape(float margin) : margin_(margin) {}

Shape::~Shape() = default;

// static
scoped_refptr<const Shape> Shape::Create(const CssValue& basic_shape,
                                         const LogicalSize& logical_box_size,
                                         WritingMode writing_mode,
                                         float margin) {
  const WritingModeConverter converter({writing_mode, TextDirection::kLtr},
                                       logical_box_size);
  const ShapeResolver resolver(gfx::SizeF(converter.OuterSize()));

  if (const auto* const circle = DynamicTo<CssCircleValue>(&basic_shape)) {
    const gfx::PointF center = resolver.Point(circle->Center());
    const float radius = resolver.CircleRadius(*circle->Radius(), center);
    return base::MakeRefCounted<EllipseShape>(converter.ToLogical(center),
                                              radius, radius, margin);
  }

  if (const auto* const ellipse = DynamicTo<CssEllipseValue>(&basic_shape)) {
    const gfx::PointF center = resolver.Point(ellipse->Center());
    const gfx::SizeF radii = resolver.EllipseRadii(*ellipse, center);
    float inline_radius = radii.width();
    float block_radius = radii.height();
    if (!IsHorizontalWritingMode(writing_mode)) {
      std::swap(inline_radius, block_radius);
    }
    return base::MakeRefCounted<EllipseShape>(
        converter.ToLogical(center), inline_radius, block_radius, margin);
  }

  if (const auto* const polygon = DynamicTo<CssPolygonValue>(&basic_shape)) {
    // BasicShapePolygon::HasRoundingRadius(): the computed radius is in pixels.
    const CssPrimitiveValue* const rounding_radius = polygon->RoundingRadius();
    if (rounding_radius && rounding_radius->GetValueIfKnown() != 0) {
      return nullptr;
    }
    std::vector<gfx::PointF> vertices;
    vertices.reserve(polygon->Points().size());
    for (const CssPosition& point : polygon->Points()) {
      vertices.push_back(converter.ToLogical(resolver.Point(point)));
    }
    return base::MakeRefCounted<PolygonShape>(std::move(vertices), margin);
  }

  if (const auto* const inset = DynamicTo<CssRectangleValue>(&basic_shape)) {
    return base::MakeRefCounted<BoxShape>(
        BoxShape::ToLogical(InsetRect(*inset, resolver), converter), margin);
  }

  return nullptr;
}

// static
scoped_refptr<const Shape> Shape::CreateForLayoutBox(
    const ContouredRect& contoured_rect,
    WritingMode writing_mode,
    float margin) {
  const WritingModeConverter converter(
      {writing_mode, TextDirection::kLtr},
      PhysicalSize::FromSizeFFloor(contoured_rect.Rect().size()));
  return base::MakeRefCounted<BoxShape>(
      BoxShape::ToLogical(contoured_rect, converter), margin);
}

bool Shape::LineOverlapsShapeMarginBounds(LayoutUnit line_top,
                                          LayoutUnit line_height) const {
  const LogicalRect rect = ShapeMarginLogicalBoundingBox();
  if (rect.IsEmpty()) {
    return false;
  }
  const LayoutUnit rect_line_top = rect.offset.block_offset;
  return (line_top < rect.BlockEndOffset() &&
          line_top + line_height > rect_line_top) ||
         (!line_height && line_top == rect_line_top);
}

}  // namespace mitto
