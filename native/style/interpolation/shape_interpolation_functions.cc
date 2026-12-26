// Copyright 2016 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/basic_shape_interpolation_functions.cc
// Upstream: third_party/blink/renderer/core/animation/css_shape_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/shape_interpolation_functions.cc
// Upstream: third_party/blink/renderer/core/animation/shape_property_functions.cc

#include "mitto/style/interpolation/shape_interpolation_functions.h"

#include <stddef.h>

#include <array>
#include <initializer_list>
#include <memory>
#include <utility>
#include <vector>

#include "base/check_op.h"
#include "base/memory/ref_counted.h"
#include "base/memory/stack_allocated.h"
#include "base/notreached.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_length_resolver.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_shape_values.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/css/svg_path.h"
#include "mitto/css/wind_rule.h"
#include "mitto/style/css_length_conversion.h"
#include "mitto/style/css_length_value.h"
#include "mitto/style/interpolation/interpolable_length.h"
#include "mitto/style/interpolation/interpolable_shape.h"
#include "mitto/style/length.h"

namespace mitto {

namespace {

using PairPolicy = CssValuePair::IdenticalValuesPolicy;

// What of a shape does not go over.
struct ShapeForm {
  enum class Function { kCircle, kEllipse, kInset, kPolygon, kCommands };

  struct Command {
    bool operator==(const Command&) const = default;

    SvgPathCommand type;
    // What each of the control points is relative to.
    std::vector<CssValueId> control_origins;
  };

  bool operator==(const ShapeForm&) const = default;

  Function function;
  CssValueId box;
  WindRule wind_rule = WindRule::kNonZero;
  // Of a polygon.
  size_t point_count = 0;
  std::vector<Command> commands;
};

class ShapeFormValue final : public NonInterpolableValue {
 public:
  explicit ShapeFormValue(ShapeForm form) : form_(std::move(form)) {}

  static const ShapeForm& FormOf(const NonInterpolableValue& value) {
    return static_cast<const ShapeFormValue&>(value).form_;
  }

 private:
  ~ShapeFormValue() override = default;

  const ShapeForm form_;
};

// Takes in the parts of a shape in the order in which ShapeReader gives them
// back.
class ShapeWriter {
  STACK_ALLOCATED();

 public:
  void AddLength(std::unique_ptr<InterpolableLength> length) {
    lengths_.push_back(std::move(length));
  }
  // Null for a length that is not there.
  void AddLength(const CssValue* length) {
    AddLength(length ? InterpolableLength::MaybeConvertCssValue(*length)
                     : InterpolableLength::CreateNeutral());
  }
  void AddPixels(double pixels) {
    AddLength(InterpolableLength::CreatePixels(pixels));
  }
  void AddPoint(const SvgPathPoint& point) {
    AddPixels(point.x);
    AddPixels(point.y);
  }
  void AddNumber(double number) { numbers_.push_back(number); }

  // Which goes to the middle where none is given.
  void AddCenter(const CssPosition& center) {
    for (const CssValue* const axis : {center.x.get(), center.y.get()}) {
      AddLength(axis ? InterpolableLength::ConvertPositionAxis(*axis)
                     : InterpolableLength::CreatePercent(50));
    }
    AddNumber(center.IsExplicit() ? 1 : 0);
  }

  // One axis of a point of shape().
  void AddCoordinate(const CssValue& value) {
    const auto* const side = DynamicTo<CssIdentifierValue>(&value);
    switch (side ? side->value_id() : CssValueId::kInvalid) {
      case CssValueId::kXStart:
      case CssValueId::kYStart:
        AddLength(InterpolableLength::CreatePercent(0));
        break;
      case CssValueId::kXEnd:
      case CssValueId::kYEnd:
        AddLength(InterpolableLength::CreatePercent(100));
        break;
      default:
        AddLength(InterpolableLength::ConvertPositionAxis(value));
    }
  }
  void AddPoint(const CssValuePair& point) {
    AddCoordinate(point.First());
    AddCoordinate(point.Second());
  }

  InterpolationValue Finish(ShapeForm form) {
    return InterpolationValue(
        std::make_unique<InterpolableShape>(std::move(lengths_),
                                            std::move(numbers_)),
        base::MakeRefCounted<ShapeFormValue>(std::move(form)));
  }

 private:
  InterpolableShape::Lengths lengths_;
  InterpolableShape::Numbers numbers_;
};

class ShapeReader {
  STACK_ALLOCATED();

 public:
  ShapeReader(const InterpolableShape& shape, const CssLengthResolver& resolver)
      : shape_(shape), resolver_(resolver) {}

  Length NextLength(Length::ValueRange range) {
    return shape_.lengths()[length_index_++]->CreateLength(resolver_, range);
  }
  double NextNumber() { return shape_.numbers()[number_index_++]; }

  scoped_refptr<const CssPrimitiveValue> NextRadius() {
    return ValueOf(NextLength(Length::ValueRange::kNonNegative));
  }
  scoped_refptr<const CssPrimitiveValue> NextCoordinate() {
    return ValueOf(NextLength(Length::ValueRange::kAll));
  }
  CssPosition NextPosition() {
    scoped_refptr<const CssValue> x = NextCoordinate();
    scoped_refptr<const CssValue> y = NextCoordinate();
    return {.x = std::move(x), .y = std::move(y)};
  }
  scoped_refptr<const CssValuePair> NextPoint() {
    scoped_refptr<const CssValue> x = NextCoordinate();
    scoped_refptr<const CssValue> y = NextCoordinate();
    return base::MakeRefCounted<CssValuePair>(std::move(x), std::move(y),
                                              PairPolicy::kKeepIdenticalValues);
  }
  CssPosition NextCenter() {
    CssPosition center = NextPosition();
    center.is_implied = NextNumber() == 0;
    return center;
  }

  scoped_refptr<const CssPrimitiveValue> ValueOf(const Length& length) const {
    return base::WrapRefCounted(
        &To<CssPrimitiveValue>(*CssValueOfLength(length, resolver_.zoom())));
  }

 private:
  const InterpolableShape& shape_;
  const CssLengthResolver& resolver_;
  size_t length_index_ = 0;
  size_t number_index_ = 0;
};

CssValueId DefaultBoxOf(CssPropertyId property_id) {
  switch (property_id) {
    case CssPropertyId::kClipPath:
    case CssPropertyId::kOffsetPath:
      return CssValueId::kBorderBox;
    case CssPropertyId::kShapeOutside:
      return CssValueId::kMarginBox;
    default:
      return CssValueId::kInvalid;
  }
}

// Null for a radius that is a keyword, which one that is missing is too.
std::unique_ptr<InterpolableLength> ConvertRadius(const CssValue* radius) {
  return radius && !CssIdentifierValue::Is(*radius)
             ? InterpolableLength::MaybeConvertCssValue(*radius)
             : nullptr;
}

// The distance of a side of rect() from that side of the box, where `auto` is
// at it.
std::unique_ptr<InterpolableLength> ConvertRectSide(const CssValue& side,
                                                    bool is_far) {
  if (CssIdentifierValue::Is(side)) {
    return InterpolableLength::CreatePercent(0);
  }
  std::unique_ptr<InterpolableLength> length =
      InterpolableLength::MaybeConvertCssValue(side);
  if (is_far) {
    length->SubtractFromOneHundredPercent();
  }
  return length;
}

// 100% - (offset + size)
std::unique_ptr<InterpolableLength> ConvertFarSide(const CssValue& offset,
                                                   const CssValue& size) {
  std::unique_ptr<InterpolableLength> length =
      InterpolableLength::MaybeConvertCssValue(offset);
  length->Add(*InterpolableLength::MaybeConvertCssValue(size));
  length->SubtractFromOneHundredPercent();
  return length;
}

// rect() and xywh() go over as the inset() that they compute to.
InterpolationValue ConvertRectangle(const CssRectangleValue& rectangle,
                                    CssValueId box) {
  ShapeWriter writer;
  switch (rectangle.function()) {
    case CssRectangleValue::Function::kInset:
      for (size_t i = 0; i < 4; ++i) {
        writer.AddLength(&rectangle.Item(i));
      }
      break;
    case CssRectangleValue::Function::kRect:
      writer.AddLength(ConvertRectSide(rectangle.Item(0), /*is_far=*/false));
      writer.AddLength(ConvertRectSide(rectangle.Item(1), /*is_far=*/true));
      writer.AddLength(ConvertRectSide(rectangle.Item(2), /*is_far=*/true));
      writer.AddLength(ConvertRectSide(rectangle.Item(3), /*is_far=*/false));
      break;
    case CssRectangleValue::Function::kXywh:
      writer.AddLength(&rectangle.Item(1));
      writer.AddLength(ConvertFarSide(rectangle.Item(0), rectangle.Item(2)));
      writer.AddLength(ConvertFarSide(rectangle.Item(1), rectangle.Item(3)));
      writer.AddLength(&rectangle.Item(0));
      break;
  }
  for (size_t i = 0; i < 4; ++i) {
    const CssValuePair* const radius =
        rectangle.radii() ? (*rectangle.radii())[i].get() : nullptr;
    writer.AddLength(radius ? &radius->First() : nullptr);
    writer.AddLength(radius ? &radius->Second() : nullptr);
  }
  return writer.Finish({.function = ShapeForm::Function::kInset, .box = box});
}

InterpolationValue ConvertPolygon(const CssPolygonValue& polygon,
                                  CssValueId box) {
  ShapeWriter writer;
  for (const CssPosition& point : polygon.Points()) {
    writer.AddLength(point.x.get());
    writer.AddLength(point.y.get());
  }
  writer.AddLength(polygon.RoundingRadius());
  return writer.Finish({.function = ShapeForm::Function::kPolygon,
                        .box = box,
                        .wind_rule = polygon.wind_rule(),
                        .point_count = polygon.Points().size()});
}

InterpolationValue ConvertPath(const CssPathValue& path, CssValueId box) {
  // The first segment, where shape() starts from, is a move. One without any
  // other would be a shape() without commands, which there is none of.
  if (path.path().size() < 2) {
    return {};
  }
  ShapeWriter writer;
  writer.AddPoint(path.path().front().target);
  ShapeForm form{.function = ShapeForm::Function::kCommands,
                 .box = box,
                 .wind_rule = path.wind_rule()};
  for (size_t i = 1; i < path.path().size(); ++i) {
    const SvgPathSegment& segment = path.path()[i];
    ShapeForm::Command command{.type = segment.command};
    const auto add_curve = [&](std::initializer_list<SvgPathPoint> controls) {
      writer.AddPoint(segment.target);
      for (const SvgPathPoint& control : controls) {
        writer.AddPoint(control);
        command.control_origins.push_back(IsRelative(segment.command)
                                              ? CssValueId::kStart
                                              : CssValueId::kOrigin);
      }
    };
    switch (AbsoluteCommand(segment.command)) {
      case SvgPathCommand::kClosePath:
        break;
      case SvgPathCommand::kMoveToAbs:
      case SvgPathCommand::kLineToAbs:
      case SvgPathCommand::kCurveToQuadraticSmoothAbs:
        writer.AddPoint(segment.target);
        break;
      case SvgPathCommand::kLineToHorizontalAbs:
        writer.AddPixels(segment.target.x);
        break;
      case SvgPathCommand::kLineToVerticalAbs:
        writer.AddPixels(segment.target.y);
        break;
      case SvgPathCommand::kCurveToCubicAbs:
        add_curve({segment.point1, segment.point2});
        break;
      case SvgPathCommand::kCurveToQuadraticAbs:
        add_curve({segment.point1});
        break;
      case SvgPathCommand::kCurveToCubicSmoothAbs:
        add_curve({segment.point2});
        break;
      case SvgPathCommand::kArcAbs:
        writer.AddPoint(segment.target);
        writer.AddPoint(segment.point1);
        writer.AddPixels(0);
        writer.AddNumber(segment.point2.x);
        writer.AddNumber(segment.arc_large ? 1 : 0);
        writer.AddNumber(segment.arc_sweep ? 1 : 0);
        break;
      default:
        NOTREACHED();
    }
    form.commands.push_back(std::move(command));
  }
  return writer.Finish(std::move(form));
}

InterpolationValue ConvertCommands(const CssShapeValue& shape,
                                   CssValueId box,
                                   const CssLengthResolver& resolver) {
  ShapeWriter writer;
  writer.AddPoint(shape.Origin());
  ShapeForm form{.function = ShapeForm::Function::kCommands,
                 .box = box,
                 .wind_rule = shape.wind_rule()};
  for (const CssShapeCommand& command : shape.Commands()) {
    ShapeForm::Command command_form{.type = command.type};
    if (const auto* const point =
            DynamicTo<CssValuePair>(command.end_point.get());
        point && !IsOneAxis(command.type)) {
      writer.AddPoint(*point);
    } else if (command.end_point) {
      writer.AddCoordinate(*command.end_point);
    }
    for (const CssShapeCommand::ControlPoint& control_point :
         command.control_points) {
      writer.AddPoint(*control_point.point);
      command_form.control_origins.push_back(control_point.origin);
    }
    if (const CssShapeCommand::Arc& arc = command.arc; arc.angle) {
      // One length alone is a radius of both directions.
      if (arc.radius->KeepIdenticalValues()) {
        writer.AddLength(&arc.radius->First());
        writer.AddLength(&arc.radius->Second());
        if (arc.added_radius) {
          writer.AddLength(arc.added_radius.get());
        } else {
          writer.AddPixels(0);
        }
      } else {
        writer.AddPixels(0);
        writer.AddPixels(0);
        writer.AddLength(&arc.radius->First());
      }
      writer.AddNumber(ComputeDegrees(*arc.angle, resolver));
      writer.AddNumber(arc.is_large ? 1 : 0);
      writer.AddNumber(arc.is_clockwise ? 1 : 0);
    }
    form.commands.push_back(std::move(command_form));
  }
  return writer.Finish(std::move(form));
}

CssShapeCommand::Arc ReadArc(ShapeReader& reader) {
  const Length radius_x = reader.NextLength(Length::ValueRange::kAll);
  const Length radius_y = reader.NextLength(Length::ValueRange::kAll);
  const Length radius = reader.NextLength(Length::ValueRange::kAll);
  const bool is_circle = radius_x.IsZero() && radius_y.IsZero();
  CssShapeCommand::Arc arc;
  arc.radius = base::MakeRefCounted<CssValuePair>(
      reader.ValueOf(is_circle ? radius : radius_x),
      reader.ValueOf(is_circle ? radius : radius_y),
      is_circle ? PairPolicy::kDropIdenticalValues
                : PairPolicy::kKeepIdenticalValues);
  if (!is_circle && !radius.IsZero()) {
    arc.added_radius = reader.ValueOf(radius);
  }
  arc.angle =
      CssNumericLiteralValue::Create(reader.NextNumber(), CssUnit::kDegrees);
  arc.is_large = reader.NextNumber() > 0;
  arc.is_clockwise = reader.NextNumber() > 0;
  return arc;
}

CssShapeCommand ReadCommand(const ShapeForm::Command& form,
                            ShapeReader& reader) {
  CssShapeCommand command;
  command.type = form.type;
  if (form.type == SvgPathCommand::kClosePath) {
    return command;
  }
  if (IsOneAxis(form.type)) {
    command.end_point = reader.NextCoordinate();
    return command;
  }
  command.end_point = reader.NextPoint();
  for (const CssValueId origin : form.control_origins) {
    command.control_points.push_back(
        {.origin = origin, .point = reader.NextPoint()});
  }
  if (AbsoluteCommand(form.type) == SvgPathCommand::kArcAbs) {
    command.arc = ReadArc(reader);
  }
  return command;
}

scoped_refptr<const CssValue> ReadShape(const ShapeForm& form,
                                        ShapeReader& reader) {
  switch (form.function) {
    case ShapeForm::Function::kCircle: {
      CssPosition center = reader.NextCenter();
      return base::MakeRefCounted<CssCircleValue>(reader.NextRadius(),
                                                  std::move(center));
    }
    case ShapeForm::Function::kEllipse: {
      CssPosition center = reader.NextCenter();
      scoped_refptr<const CssValue> radius_x = reader.NextRadius();
      scoped_refptr<const CssValue> radius_y = reader.NextRadius();
      return base::MakeRefCounted<CssEllipseValue>(
          std::move(radius_x), std::move(radius_y), std::move(center));
    }
    case ShapeForm::Function::kInset: {
      std::array<scoped_refptr<const CssValue>, 4> sides;
      for (scoped_refptr<const CssValue>& side : sides) {
        side = reader.NextCoordinate();
      }
      CssRectangleValue::Radii radii;
      for (scoped_refptr<const CssValuePair>& radius : radii) {
        scoped_refptr<const CssValue> horizontal = reader.NextRadius();
        scoped_refptr<const CssValue> vertical = reader.NextRadius();
        radius = base::MakeRefCounted<CssValuePair>(
            std::move(horizontal), std::move(vertical),
            PairPolicy::kKeepIdenticalValues);
      }
      return base::MakeRefCounted<CssRectangleValue>(
          CssRectangleValue::Function::kInset, std::move(sides),
          std::move(radii));
    }
    case ShapeForm::Function::kPolygon: {
      std::vector<CssPosition> points;
      for (size_t i = 0; i < form.point_count; ++i) {
        points.push_back(reader.NextPosition());
      }
      return base::MakeRefCounted<CssPolygonValue>(
          form.wind_rule, reader.NextRadius(), std::move(points));
    }
    case ShapeForm::Function::kCommands: {
      scoped_refptr<const CssValuePair> origin = reader.NextPoint();
      std::vector<CssShapeCommand> commands;
      for (const ShapeForm::Command& command : form.commands) {
        commands.push_back(ReadCommand(command, reader));
      }
      return base::MakeRefCounted<CssShapeValue>(
          form.wind_rule, std::move(origin), std::move(commands));
    }
  }
}

}  // namespace

ShapeInBox ShapeInBoxOf(CssPropertyId property_id, const CssValue& value) {
  ShapeInBox result{.shape = base::WrapRefCounted(&value),
                    .box = DefaultBoxOf(property_id)};
  if (const auto* const list = DynamicTo<CssValueList>(&value)) {
    result.shape = base::WrapRefCounted(&list->First());
    if (const auto* const box = DynamicTo<CssIdentifierValue>(&list->Last())) {
      result.box = box->value_id();
    }
  }
  return result;
}

scoped_refptr<const CssValue> ValueOfShape(CssPropertyId property_id,
                                           const ShapeInBox& shape) {
  if (DefaultBoxOf(property_id) == CssValueId::kInvalid) {
    return shape.shape;
  }
  return base::MakeRefCounted<CssValueList>(
      CssValueList::Separator::kSpace,
      CssValueList::Values{
          shape.shape, base::MakeRefCounted<CssIdentifierValue>(shape.box)});
}

InterpolationValue ConvertBasicShape(const ShapeInBox& shape) {
  if (const auto* const circle = DynamicTo<CssCircleValue>(shape.shape.get())) {
    std::unique_ptr<InterpolableLength> radius =
        ConvertRadius(circle->Radius());
    if (!radius) {
      return {};
    }
    ShapeWriter writer;
    writer.AddCenter(circle->Center());
    writer.AddLength(std::move(radius));
    return writer.Finish(
        {.function = ShapeForm::Function::kCircle, .box = shape.box});
  }
  if (const auto* const ellipse =
          DynamicTo<CssEllipseValue>(shape.shape.get())) {
    std::unique_ptr<InterpolableLength> radius_x =
        ConvertRadius(ellipse->RadiusX());
    std::unique_ptr<InterpolableLength> radius_y =
        ConvertRadius(ellipse->RadiusY());
    if (!radius_x || !radius_y) {
      return {};
    }
    ShapeWriter writer;
    writer.AddCenter(ellipse->Center());
    writer.AddLength(std::move(radius_x));
    writer.AddLength(std::move(radius_y));
    return writer.Finish(
        {.function = ShapeForm::Function::kEllipse, .box = shape.box});
  }
  if (const auto* const polygon =
          DynamicTo<CssPolygonValue>(shape.shape.get())) {
    return ConvertPolygon(*polygon, shape.box);
  }
  const auto* const rectangle = DynamicTo<CssRectangleValue>(shape.shape.get());
  return rectangle ? ConvertRectangle(*rectangle, shape.box)
                   : InterpolationValue();
}

InterpolationValue ConvertShapeCommands(const ShapeInBox& shape,
                                        const CssLengthResolver& resolver) {
  if (const auto* const path = DynamicTo<CssPathValue>(shape.shape.get())) {
    return ConvertPath(*path, shape.box);
  }
  const auto* const commands = DynamicTo<CssShapeValue>(shape.shape.get());
  return commands ? ConvertCommands(*commands, shape.box, resolver)
                  : InterpolationValue();
}

bool AreShapesCompatible(const NonInterpolableValue& a,
                         const NonInterpolableValue& b) {
  return ShapeFormValue::FormOf(a) == ShapeFormValue::FormOf(b);
}

ShapeInBox CreateShape(const InterpolableValue& interpolable_value,
                       const NonInterpolableValue& non_interpolable_value,
                       const CssLengthResolver& resolver) {
  const ShapeForm& form = ShapeFormValue::FormOf(non_interpolable_value);
  ShapeReader reader(InterpolableShape::From(interpolable_value), resolver);
  return {.shape = ReadShape(form, reader), .box = form.box};
}

}  // namespace mitto
