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
// Upstream: third_party/blink/renderer/core/css/basic_shape_functions.cc
// Upstream: third_party/blink/renderer/core/style/basic_shapes.h

#include "mitto/style/basic_shape.h"

#include <stddef.h>

#include <algorithm>
#include <array>
#include <optional>
#include <utility>
#include <vector>

#include "base/notreached.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_shape_values.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/css/svg_path.h"
#include "mitto/style/css_length_conversion.h"
#include "mitto/style/css_length_value.h"
#include "mitto/style/css_to_length_conversion_data.h"
#include "mitto/style/length.h"
#include "mitto/style/length_types.h"
#include "mitto/style/style_builder_converter.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

namespace {

using style_builder_converter::ConvertLength;
using style_builder_converter::ConvertPositionLength;
using Policy = CssValuePair::IdenticalValuesPolicy;

class ShapeComputer {
  STACK_ALLOCATED();

 public:
  // The lengths come out in pixels of a style whose zoom is `output_zoom`.
  ShapeComputer(StyleResolverState& state, float output_zoom)
      : state_(state), output_zoom_(output_zoom) {}

  scoped_refptr<const CssValue> Compute(const CssValue& shape) const {
    if (const auto* const circle = DynamicTo<CssCircleValue>(&shape)) {
      return base::MakeRefCounted<CssCircleValue>(Radius(circle->Radius()),
                                                  Center(circle->Center()));
    }
    if (const auto* const ellipse = DynamicTo<CssEllipseValue>(&shape)) {
      return base::MakeRefCounted<CssEllipseValue>(Radius(ellipse->RadiusX()),
                                                   Radius(ellipse->RadiusY()),
                                                   Center(ellipse->Center()));
    }
    if (const auto* const polygon = DynamicTo<CssPolygonValue>(&shape)) {
      std::vector<CssPosition> points = polygon->Points();
      for (CssPosition& point : points) {
        point = {.x = LengthValue(*point.x), .y = LengthValue(*point.y)};
      }
      // A rounding that comes to 0 is none, as Blink's polygon has a rounding
      // only if it is not 0.
      scoped_refptr<const CssPrimitiveValue> rounding_radius;
      if (polygon->RoundingRadius()) {
        const Length radius = ConvertLength(state_, *polygon->RoundingRadius());
        if (!radius.IsZero()) {
          rounding_radius = ValueOf(radius);
        }
      }
      return base::MakeRefCounted<CssPolygonValue>(
          polygon->wind_rule(), std::move(rounding_radius), std::move(points));
    }
    if (const auto* const rectangle = DynamicTo<CssRectangleValue>(&shape)) {
      return Inset(*rectangle);
    }
    if (const auto* const ray = DynamicTo<CssRayValue>(&shape)) {
      return base::MakeRefCounted<CssRayValue>(AngleValue(ray->Angle()),
                                               ray->Size(), ray->Contain(),
                                               Center(ray->Center()));
    }
    if (const auto* const custom = DynamicTo<CssShapeValue>(&shape)) {
      std::vector<CssShapeCommand> commands = custom->Commands();
      for (CssShapeCommand& command : commands) {
        command = Command(std::move(command));
      }
      return base::MakeRefCounted<CssShapeValue>(
          custom->wind_rule(), Point(custom->Origin()), std::move(commands),
          CssShapeValue::Phase::kComputed);
    }
    // Its numbers are pixels already. It keeps its commands, as one that goes
    // over into a shape() needs the same ones.
    const auto& path = To<CssPathValue>(shape);
    return base::MakeRefCounted<CssPathValue>(
        path.path(), path.wind_rule(), CssPathValue::Serialization::kAbsolute);
  }

 private:
  // A value of `length` for a style with the output zoom.
  scoped_refptr<const CssPrimitiveValue> ValueOf(const Length& length) const {
    // Only a length that no shape takes, such as auto, has a value of another
    // type.
    return base::WrapRefCounted(
        &To<CssPrimitiveValue>(*CssValueOfLength(length, output_zoom_)));
  }

  scoped_refptr<const CssPrimitiveValue> LengthValue(
      const CssValue& value) const {
    return ValueOf(ConvertLength(state_, value));
  }

  scoped_refptr<const CssPrimitiveValue> PositionValue(
      const CssValue& value) const {
    return ValueOf(ConvertPositionLength(state_, value));
  }

  scoped_refptr<const CssPrimitiveValue> AngleValue(
      const CssPrimitiveValue& value) const {
    return CssNumericLiteralValue::Create(
        static_cast<float>(
            ComputeDegrees(value, state_.LengthConversionData())),
        CssUnit::kDegrees);
  }

  CssPosition Center(const CssPosition& center) const {
    if (!center.x) {
      return center;
    }
    return {.x = PositionValue(*center.x),
            .y = PositionValue(*center.y),
            .is_implied = center.is_implied};
  }

  scoped_refptr<const CssValuePair> Point(const CssValuePair& point) const {
    return base::MakeRefCounted<CssValuePair>(PositionValue(point.First()),
                                              PositionValue(point.Second()),
                                              Policy::kKeepIdenticalValues);
  }

  scoped_refptr<const CssValue> Radius(const CssValue* radius) const {
    if (!radius) {
      return base::MakeRefCounted<CssIdentifierValue>(CssValueId::kClosestSide);
    }
    return CssIdentifierValue::Is(*radius) ? base::WrapRefCounted(radius)
                                           : LengthValue(*radius);
  }

  // rect() and xywh() compute to the inset() that is the same.
  scoped_refptr<const CssValue> Inset(
      const CssRectangleValue& rectangle) const {
    std::array<Length, 4> sides;
    switch (rectangle.function()) {
      case CssRectangleValue::Function::kInset:
        for (size_t i = 0; i < sides.size(); ++i) {
          sides[i] = ConvertLength(state_, rectangle.Item(i));
        }
        break;
      case CssRectangleValue::Function::kRect:
        sides = {RectSide(rectangle.Item(0), /*is_far=*/false),
                 RectSide(rectangle.Item(1), /*is_far=*/true),
                 RectSide(rectangle.Item(2), /*is_far=*/true),
                 RectSide(rectangle.Item(3), /*is_far=*/false)};
        break;
      case CssRectangleValue::Function::kXywh: {
        const Length x = ConvertLength(state_, rectangle.Item(0));
        const Length y = ConvertLength(state_, rectangle.Item(1));
        const Length width = ConvertLength(state_, rectangle.Item(2));
        const Length height = ConvertLength(state_, rectangle.Item(3));
        sides = {y, x.Add(width).SubtractFromOneHundredPercent(),
                 y.Add(height).SubtractFromOneHundredPercent(), x};
        break;
      }
    }
    std::optional<CssRectangleValue::Radii> radii = rectangle.radii();
    if (radii) {
      for (scoped_refptr<const CssValuePair>& radius : *radii) {
        radius = base::MakeRefCounted<CssValuePair>(
            LengthValue(radius->First()), LengthValue(radius->Second()),
            Policy::kKeepIdenticalValues);
      }
    }
    return base::MakeRefCounted<CssRectangleValue>(
        CssRectangleValue::Function::kInset,
        std::array<scoped_refptr<const CssValue>, 4>{
            ValueOf(sides[0]), ValueOf(sides[1]), ValueOf(sides[2]),
            ValueOf(sides[3])},
        std::move(radii));
  }

  // How far a side of rect() is from that side of the box, where auto is at it.
  Length RectSide(const CssValue& side, bool is_far) const {
    if (CssIdentifierValue::Is(side)) {
      return Length::Percent(0);
    }
    const Length offset = ConvertLength(state_, side);
    return is_far ? offset.SubtractFromOneHundredPercent() : offset;
  }

  CssShapeCommand Command(CssShapeCommand command) const {
    if (!command.end_point) {
      return command;
    }
    if (const auto* const point =
            DynamicTo<CssValuePair>(command.end_point.get());
        point && !IsOneAxis(command.type)) {
      command.end_point = Point(*point);
    } else {
      command.end_point = AxisValue(*command.end_point);
    }
    for (CssShapeCommand::ControlPoint& control_point :
         command.control_points) {
      control_point.point = Point(*control_point.point);
    }
    if (command.arc.angle) {
      command.arc.angle = AngleValue(*command.arc.angle);
      command.arc.radius = ArcRadius(*command.arc.radius);
      if (command.arc.added_radius) {
        command.arc.added_radius = LengthValue(*command.arc.added_radius);
      }
    }
    return command;
  }

  // One length is the radius of a circle, as two zeros are to Blink.
  scoped_refptr<const CssValuePair> ArcRadius(const CssValuePair& value) const {
    LengthSize radius = style_builder_converter::ConvertRadius(state_, value);
    bool is_circle = !value.KeepIdenticalValues();
    if (radius.Width().IsZero() && radius.Height().IsZero()) {
      radius = LengthSize(Length::Fixed(0), Length::Fixed(0));
      is_circle = true;
    }
    return base::MakeRefCounted<CssValuePair>(
        ValueOf(radius.Width()), ValueOf(radius.Height()),
        is_circle ? Policy::kDropIdenticalValues
                  : Policy::kKeepIdenticalValues);
  }

  // Where a horizontal or a vertical line goes, which may be one of the
  // keywords that follow the writing mode.
  scoped_refptr<const CssPrimitiveValue> AxisValue(
      const CssValue& value) const {
    if (const auto* const side = DynamicTo<CssIdentifierValue>(&value)) {
      switch (side->value_id()) {
        case CssValueId::kXStart:
        case CssValueId::kYStart:
          return ValueOf(Length::Percent(0));
        case CssValueId::kXEnd:
        case CssValueId::kYEnd:
          return ValueOf(Length::Percent(100));
        default:
          break;
      }
    }
    return PositionValue(value);
  }

  StyleResolverState& state_;
  const float output_zoom_;
};

}  // namespace

bool IsBasicShape(const CssValue& value) {
  return CssCircleValue::Is(value) || CssEllipseValue::Is(value) ||
         CssPolygonValue::Is(value) || CssRectangleValue::Is(value) ||
         CssPathValue::Is(value) || CssShapeValue::Is(value) ||
         CssRayValue::Is(value);
}

scoped_refptr<const CssValue> ComputeBasicShape(StyleResolverState& state,
                                                const CssValue& shape) {
  return ShapeComputer(state, state.LengthConversionData().zoom())
      .Compute(shape);
}

scoped_refptr<const CssValue> ComputeZoomedBasicShape(StyleResolverState& state,
                                                      const CssValue& shape) {
  return ShapeComputer(state, /*output_zoom=*/1).Compute(shape);
}

scoped_refptr<const CssValue> WithoutImpliedShapeParts(const CssValue& value) {
  if (const auto* const list = DynamicTo<CssValueList>(&value)) {
    CssValueList::Values values;
    for (const scoped_refptr<const CssValue>& item : *list) {
      values.push_back(WithoutImpliedShapeParts(*item));
    }
    return std::ranges::equal(values, *list)
               ? base::WrapRefCounted(&value)
               : base::MakeRefCounted<CssValueList>(list->separator(),
                                                    std::move(values));
  }
  if (const auto* const circle = DynamicTo<CssCircleValue>(&value);
      circle && circle->Center().is_implied) {
    return base::MakeRefCounted<CssCircleValue>(
        base::WrapRefCounted(circle->Radius()), CssPosition());
  }
  if (const auto* const ellipse = DynamicTo<CssEllipseValue>(&value);
      ellipse && ellipse->Center().is_implied) {
    return base::MakeRefCounted<CssEllipseValue>(
        base::WrapRefCounted(ellipse->RadiusX()),
        base::WrapRefCounted(ellipse->RadiusY()), CssPosition());
  }
  if (const auto* const ray = DynamicTo<CssRayValue>(&value);
      ray && ray->Center().is_implied) {
    return base::MakeRefCounted<CssRayValue>(
        base::WrapRefCounted(&ray->Angle()), ray->Size(), ray->Contain(),
        CssPosition());
  }
  if (const auto* const shape = DynamicTo<CssShapeValue>(&value);
      shape && std::ranges::any_of(shape->Commands(),
                                   [](const CssShapeCommand& command) {
                                     return command.arc.added_radius != nullptr;
                                   })) {
    std::vector<CssShapeCommand> commands = shape->Commands();
    for (CssShapeCommand& command : commands) {
      command.arc.added_radius = nullptr;
    }
    return base::MakeRefCounted<CssShapeValue>(
        shape->wind_rule(), base::WrapRefCounted(&shape->Origin()),
        std::move(commands));
  }
  return base::WrapRefCounted(&value);
}

}  // namespace mitto
