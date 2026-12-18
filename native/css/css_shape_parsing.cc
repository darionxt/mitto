// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.cc

#include "mitto/css/css_shape_parsing.h"

#include <stddef.h>

#include <array>
#include <optional>
#include <utility>
#include <vector>

#include "base/memory/stack_allocated.h"
#include "mitto/css/css_box_parsing.h"
#include "mitto/css/css_math_type.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_position_parsing.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_shape_values.h"
#include "mitto/css/css_shorthand_parsing.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_uri_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/css/svg_path.h"

namespace mitto::css_parsing_utils {

namespace {

using IdenticalValuesPolicy = CssValuePair::IdenticalValuesPolicy;

// What the parsers of the functions' arguments need. Each returns null for
// arguments that are no such shape, and leaves what could follow them.
struct Arguments {
  STACK_ALLOCATED();

 public:
  scoped_refptr<const CssPrimitiveValue> LengthOrPercent(
      CssValueRange range = CssValueRange::kAll) {
    return ConsumeLengthOrPercent(stream, context, local_context, range);
  }
  std::optional<CssPosition> Position() {
    return ConsumePosition(stream, context, local_context);
  }
  scoped_refptr<const CssValuePair> PositionPair() {
    return ConsumePositionPair(stream, context, local_context);
  }
  CssValueId PeekId() { return stream.Peek().Id(); }
  // The keyword at the next token, which may be any other token too, and even
  // the one that ends the function or starts a block. As Blink takes that one,
  // the sheet loses what follows such a shape().
  CssValueId ConsumeId() {
    const CssValueId id = stream.ConsumeRaw().Id();
    stream.ConsumeWhitespace();
    return id;
  }
  bool ConsumeIf(CssValueId id) {
    if (PeekId() != id) {
      return false;
    }
    stream.ConsumeIncludingWhitespace();
    return true;
  }

  CssTokenStream& stream;
  const CssParserContext& context;
  CssParserLocalContext& local_context;
};

// <fill-rule>, or null without one.
std::optional<WindRule> ConsumeFillRule(Arguments& args) {
  if (args.ConsumeIf(CssValueId::kEvenodd)) {
    return WindRule::kEvenOdd;
  }
  if (args.ConsumeIf(CssValueId::kNonzero)) {
    return WindRule::kNonZero;
  }
  return std::nullopt;
}

scoped_refptr<const CssValue> ConsumeShapeRadius(Arguments& args) {
  if (args.PeekId() == CssValueId::kClosestSide ||
      args.PeekId() == CssValueId::kFarthestSide) {
    return ConsumeIdent(args.stream);
  }
  return args.LengthOrPercent(CssValueRange::kNonNegative);
}

// [at <position>]?, or null for an `at` without a position.
std::optional<CssPosition> ConsumeOptionalCenter(Arguments& args) {
  return args.ConsumeIf(CssValueId::kAt) ? args.Position() : CssPosition();
}

scoped_refptr<const CssValue> ConsumeCircle(Arguments& args) {
  scoped_refptr<const CssValue> radius = ConsumeShapeRadius(args);
  std::optional<CssPosition> center = ConsumeOptionalCenter(args);
  if (!center) {
    return nullptr;
  }
  return base::MakeRefCounted<CssCircleValue>(std::move(radius),
                                              *std::move(center));
}

scoped_refptr<const CssValue> ConsumeEllipse(Arguments& args) {
  scoped_refptr<const CssValue> radius_x = ConsumeShapeRadius(args);
  scoped_refptr<const CssValue> radius_y;
  if (radius_x) {
    radius_y = ConsumeShapeRadius(args);
    if (!radius_y) {
      return nullptr;
    }
  }
  std::optional<CssPosition> center = ConsumeOptionalCenter(args);
  if (!center) {
    return nullptr;
  }
  return base::MakeRefCounted<CssEllipseValue>(
      std::move(radius_x), std::move(radius_y), *std::move(center));
}

scoped_refptr<const CssValue> ConsumePolygon(Arguments& args) {
  const std::optional<WindRule> wind_rule = ConsumeFillRule(args);
  scoped_refptr<const CssPrimitiveValue> rounding_radius;
  const bool is_rounded = args.ConsumeIf(CssValueId::kRound);
  if (is_rounded) {
    if (!args.context.features().IsEnabled(
            bindings::RuntimeFeature::kCSSPolygonRounding)) {
      return nullptr;
    }
    rounding_radius =
        ConsumeLength(args.stream, args.context, args.local_context,
                      CssValueRange::kNonNegative);
    if (!rounding_radius) {
      return nullptr;
    }
  }
  if ((wind_rule || is_rounded) &&
      !ConsumeCommaIncludingWhitespace(args.stream)) {
    return nullptr;
  }
  std::vector<CssPosition> points;
  do {
    scoped_refptr<const CssValue> x = args.LengthOrPercent();
    scoped_refptr<const CssValue> y = x ? args.LengthOrPercent() : nullptr;
    if (!y) {
      return nullptr;
    }
    points.push_back({std::move(x), std::move(y)});
  } while (ConsumeCommaIncludingWhitespace(args.stream));
  return base::MakeRefCounted<CssPolygonValue>(
      wind_rule.value_or(WindRule::kNonZero), std::move(rounding_radius),
      std::move(points));
}

// inset(), rect() or xywh() of `values`, with the corners that follow them.
scoped_refptr<const CssValue> ConsumeCornersOfRectangle(
    Arguments& args,
    CssRectangleValue::Function function,
    std::array<scoped_refptr<const CssValue>, 4> values) {
  std::optional<CssRectangleValue::Radii> radii;
  if (args.ConsumeIf(CssValueId::kRound)) {
    std::array<scoped_refptr<const CssValue>, 4> horizontal;
    std::array<scoped_refptr<const CssValue>, 4> vertical;
    if (!ConsumeRadii(horizontal, vertical, args.stream, args.context,
                      args.local_context)) {
      return nullptr;
    }
    radii.emplace();
    for (size_t i = 0; i < radii->size(); ++i) {
      (*radii)[i] = base::MakeRefCounted<CssValuePair>(
          std::move(horizontal[i]), std::move(vertical[i]),
          IdenticalValuesPolicy::kDropIdenticalValues);
    }
  }
  return base::MakeRefCounted<CssRectangleValue>(function, std::move(values),
                                                 std::move(radii));
}

scoped_refptr<const CssValue> ConsumeInset(Arguments& args) {
  std::array<scoped_refptr<const CssValue>, 4> sides;
  for (scoped_refptr<const CssValue>& side : sides) {
    side = args.LengthOrPercent();
    if (!side) {
      break;
    }
  }
  if (!sides[0]) {
    return nullptr;
  }
  Complete4Sides(sides);
  return ConsumeCornersOfRectangle(args, CssRectangleValue::Function::kInset,
                                   std::move(sides));
}

scoped_refptr<const CssValue> ConsumeRect(Arguments& args) {
  std::array<scoped_refptr<const CssValue>, 4> sides;
  for (scoped_refptr<const CssValue>& side : sides) {
    side = args.LengthOrPercent();
    if (!side) {
      side = ConsumeIdent<CssValueId::kAuto>(args.stream);
    }
    if (!side) {
      return nullptr;
    }
  }
  return ConsumeCornersOfRectangle(args, CssRectangleValue::Function::kRect,
                                   std::move(sides));
}

scoped_refptr<const CssValue> ConsumeXywh(Arguments& args) {
  std::array<scoped_refptr<const CssValue>, 4> lengths;
  for (size_t i = 0; i < lengths.size(); ++i) {
    // The width and the height may not be negative.
    lengths[i] = args.LengthOrPercent(i < 2 ? CssValueRange::kAll
                                            : CssValueRange::kNonNegative);
    if (!lengths[i]) {
      return nullptr;
    }
  }
  return ConsumeCornersOfRectangle(args, CssRectangleValue::Function::kXywh,
                                   std::move(lengths));
}

// Null for a string that is no path data too.
std::optional<SvgPath> ConsumePathString(CssTokenStream& stream) {
  if (stream.Peek().type != CssTokenType::kString) {
    return std::nullopt;
  }
  return ParseSvgPath(stream.ConsumeIncludingWhitespace().value);
}

// https://drafts.csswg.org/css-shapes/#funcdef-basic-shape-path
scoped_refptr<const CssValue> ConsumePath(Arguments& args) {
  const std::optional<WindRule> wind_rule = ConsumeFillRule(args);
  if (wind_rule && !ConsumeCommaIncludingWhitespace(args.stream)) {
    return nullptr;
  }
  std::optional<SvgPath> path = ConsumePathString(args.stream);
  if (!path || path->empty()) {
    return nullptr;
  }
  return base::MakeRefCounted<CssPathValue>(
      *std::move(path), wind_rule.value_or(WindRule::kNonZero));
}

// <coordinate-pair>
scoped_refptr<const CssValuePair> ConsumeCoordinatePair(Arguments& args) {
  scoped_refptr<const CssValue> x = args.LengthOrPercent();
  scoped_refptr<const CssValue> y = x ? args.LengthOrPercent() : nullptr;
  return y ? base::MakeRefCounted<CssValuePair>(
                 std::move(x), std::move(y),
                 IdenticalValuesPolicy::kKeepIdenticalValues)
           : nullptr;
}

// <command-end-point>, whose `to` or `by` goes into `is_absolute`.
scoped_refptr<const CssValuePair> ConsumeCommandEndPoint(Arguments& args,
                                                         bool& is_absolute) {
  switch (args.ConsumeId()) {
    case CssValueId::kTo:
      is_absolute = true;
      return args.PositionPair();
    case CssValueId::kBy:
      is_absolute = false;
      return ConsumeCoordinatePair(args);
    default:
      return nullptr;
  }
}

bool ConsumeControlPoint(Arguments& args,
                         bool is_absolute,
                         CssShapeCommand& command) {
  CssShapeCommand::ControlPoint result = {
      .origin = is_absolute ? CssValueId::kOrigin : CssValueId::kStart,
      .point = is_absolute ? args.PositionPair() : ConsumeCoordinatePair(args)};
  if (!result.point) {
    return false;
  }
  // One with a keyword is relative to the shape's box alone.
  const bool has_keyword = IsA<CssIdentifierValue>(result.point->First()) ||
                           IsA<CssIdentifierValue>(result.point->Second());
  if (!(is_absolute && has_keyword) && args.ConsumeIf(CssValueId::kFrom)) {
    if (args.stream.AtEnd()) {
      return false;
    }
    result.origin = args.ConsumeId();
    if (result.origin != CssValueId::kStart &&
        result.origin != CssValueId::kEnd &&
        result.origin != CssValueId::kOrigin) {
      return false;
    }
  }
  command.control_points.push_back(std::move(result));
  return true;
}

bool ConsumeCurve(Arguments& args, CssShapeCommand& command) {
  bool is_absolute = false;
  command.end_point = ConsumeCommandEndPoint(args, is_absolute);
  if (!command.end_point || !args.ConsumeIf(CssValueId::kWith) ||
      !ConsumeControlPoint(args, is_absolute, command)) {
    return false;
  }
  if (!ConsumeSlashIncludingWhitespace(args.stream)) {
    command.type = is_absolute ? SvgPathCommand::kCurveToQuadraticAbs
                               : SvgPathCommand::kCurveToQuadraticRel;
    return true;
  }
  command.type = is_absolute ? SvgPathCommand::kCurveToCubicAbs
                             : SvgPathCommand::kCurveToCubicRel;
  return ConsumeControlPoint(args, is_absolute, command);
}

bool ConsumeSmoothCurve(Arguments& args, CssShapeCommand& command) {
  bool is_absolute = false;
  command.end_point = ConsumeCommandEndPoint(args, is_absolute);
  if (!command.end_point) {
    return false;
  }
  if (!args.ConsumeIf(CssValueId::kWith)) {
    command.type = is_absolute ? SvgPathCommand::kCurveToQuadraticSmoothAbs
                               : SvgPathCommand::kCurveToQuadraticSmoothRel;
    return true;
  }
  command.type = is_absolute ? SvgPathCommand::kCurveToCubicSmoothAbs
                             : SvgPathCommand::kCurveToCubicSmoothRel;
  return ConsumeControlPoint(args, is_absolute, command);
}

// hline and vline.
bool ConsumeStraightLine(Arguments& args,
                         bool is_horizontal,
                         CssShapeCommand& command) {
  const CssValueId origin = args.ConsumeId();
  if (origin == CssValueId::kBy) {
    command.type = is_horizontal ? SvgPathCommand::kLineToHorizontalRel
                                 : SvgPathCommand::kLineToVerticalRel;
    command.end_point = args.LengthOrPercent();
    return command.end_point != nullptr;
  }
  if (origin != CssValueId::kTo) {
    return false;
  }
  command.type = is_horizontal ? SvgPathCommand::kLineToHorizontalAbs
                               : SvgPathCommand::kLineToVerticalAbs;
  command.end_point =
      is_horizontal
          ? ConsumeIdent<CssValueId::kXStart, CssValueId::kXEnd>(args.stream)
          : ConsumeIdent<CssValueId::kYStart, CssValueId::kYEnd>(args.stream);
  if (!command.end_point) {
    // The edges of the other axis are no place on this one.
    PositionEdges edges = {.horizontal = !is_horizontal,
                           .vertical = is_horizontal};
    command.end_point =
        ConsumePositionComponent(args.stream, args.context, args.local_context,
                                 UnitlessQuirk::kForbid, edges);
  }
  return command.end_point != nullptr;
}

// https://drafts.csswg.org/css-shapes-2/#typedef-shape-arc-command
bool ConsumeArc(Arguments& args, CssShapeCommand& command) {
  bool is_absolute = false;
  command.end_point = ConsumeCommandEndPoint(args, is_absolute);
  if (!command.end_point) {
    return false;
  }
  command.type =
      is_absolute ? SvgPathCommand::kArcAbs : SvgPathCommand::kArcRel;
  bool has_sweep = false;
  bool has_size = false;
  while (!args.stream.AtEnd() &&
         args.stream.Peek().type != CssTokenType::kComma) {
    const CssValueId id = args.PeekId();
    if (id == CssValueId::kInvalid) {
      return false;
    }
    args.ConsumeId();
    switch (id) {
      case CssValueId::kOf: {
        scoped_refptr<const CssValue> x =
            command.arc.radius ? nullptr : args.LengthOrPercent();
        if (!x) {
          return false;
        }
        scoped_refptr<const CssValue> y = args.LengthOrPercent();
        const IdenticalValuesPolicy policy =
            y ? IdenticalValuesPolicy::kKeepIdenticalValues
              : IdenticalValuesPolicy::kDropIdenticalValues;
        if (!y) {
          y = x;
        }
        command.arc.radius = base::MakeRefCounted<CssValuePair>(
            std::move(x), std::move(y), policy);
        break;
      }
      case CssValueId::kCw:
      case CssValueId::kCcw:
        if (has_sweep) {
          return false;
        }
        has_sweep = true;
        command.arc.is_clockwise = id == CssValueId::kCw;
        break;
      case CssValueId::kLarge:
      case CssValueId::kSmall:
        if (has_size) {
          return false;
        }
        has_size = true;
        command.arc.is_large = id == CssValueId::kLarge;
        break;
      case CssValueId::kRotate:
        if (command.arc.angle) {
          return false;
        }
        command.arc.angle =
            ConsumeAngle(args.stream, args.context, args.local_context);
        if (!command.arc.angle) {
          return false;
        }
        break;
      default:
        return false;
    }
  }
  if (!command.arc.angle) {
    command.arc.angle = CssNumericLiteralValue::Create(0, CssUnit::kDegrees);
  }
  return command.arc.radius != nullptr;
}

bool ConsumeShapeCommand(Arguments& args, CssShapeCommand& command) {
  const CssValueId id = args.ConsumeId();
  switch (id) {
    case CssValueId::kMove:
    case CssValueId::kLine: {
      bool is_absolute = false;
      command.end_point = ConsumeCommandEndPoint(args, is_absolute);
      if (id == CssValueId::kMove) {
        command.type = is_absolute ? SvgPathCommand::kMoveToAbs
                                   : SvgPathCommand::kMoveToRel;
      } else {
        command.type = is_absolute ? SvgPathCommand::kLineToAbs
                                   : SvgPathCommand::kLineToRel;
      }
      return command.end_point != nullptr;
    }
    case CssValueId::kHline:
    case CssValueId::kVline:
      return ConsumeStraightLine(args, id == CssValueId::kHline, command);
    case CssValueId::kCurve:
      return ConsumeCurve(args, command);
    case CssValueId::kSmooth:
      return ConsumeSmoothCurve(args, command);
    case CssValueId::kArc:
      return ConsumeArc(args, command);
    case CssValueId::kClose:
      command.type = SvgPathCommand::kClosePath;
      return true;
    default:
      return false;
  }
}

// https://drafts.csswg.org/css-shapes-2/#funcdef-shape
scoped_refptr<const CssValue> ConsumeShape(Arguments& args) {
  const WindRule wind_rule = ConsumeFillRule(args).value_or(WindRule::kNonZero);
  if (!args.ConsumeIf(CssValueId::kFrom)) {
    return nullptr;
  }
  scoped_refptr<const CssValuePair> origin = args.PositionPair();
  if (!origin || !ConsumeCommaIncludingWhitespace(args.stream)) {
    return nullptr;
  }
  std::vector<CssShapeCommand> commands;
  while (!args.stream.AtEnd()) {
    CssShapeCommand command;
    if (!ConsumeShapeCommand(args, command)) {
      return nullptr;
    }
    commands.push_back(std::move(command));
    // As in Blink, a comma may end the list.
    if (!args.stream.AtEnd() && !ConsumeCommaIncludingWhitespace(args.stream)) {
      return nullptr;
    }
  }
  if (commands.empty()) {
    return nullptr;
  }
  return base::MakeRefCounted<CssShapeValue>(wind_rule, std::move(origin),
                                             std::move(commands));
}

// https://drafts.csswg.org/motion/#ray-function
scoped_refptr<const CssValue> ConsumeRay(Arguments& args) {
  CssParserLocalContext::FunctionLocalContext function_context(
      CssValueId::kRay, args.local_context);
  scoped_refptr<const CssPrimitiveValue> angle;
  scoped_refptr<const CssIdentifierValue> size;
  bool contain = false;
  CssPosition center;
  while (!args.stream.AtEnd()) {
    if (!angle) {
      angle = ConsumeAngle(args.stream, args.context, args.local_context);
      if (angle) {
        continue;
      }
    }
    if (!size) {
      size =
          ConsumeIdent<CssValueId::kClosestSide, CssValueId::kClosestCorner,
                       CssValueId::kFarthestSide, CssValueId::kFarthestCorner,
                       CssValueId::kSides>(args.stream);
      if (size) {
        continue;
      }
    }
    if (!contain && args.ConsumeIf(CssValueId::kContain)) {
      contain = true;
      continue;
    }
    if (!center.x && args.ConsumeIf(CssValueId::kAt)) {
      if (std::optional<CssPosition> position = args.Position()) {
        center = *std::move(position);
        continue;
      }
    }
    return nullptr;
  }
  if (!angle) {
    return nullptr;
  }
  return base::MakeRefCounted<CssRayValue>(
      std::move(angle), size ? size->value_id() : CssValueId::kClosestSide,
      contain, std::move(center));
}

using ShapeParser = scoped_refptr<const CssValue> (*)(Arguments& args);

// Null for a function that is no shape allowed.
ShapeParser ShapeParserOf(CssValueId function, AllowedShapes allowed) {
  switch (function) {
    case CssValueId::kCircle:
      return ConsumeCircle;
    case CssValueId::kEllipse:
      return ConsumeEllipse;
    case CssValueId::kPolygon:
      return ConsumePolygon;
    case CssValueId::kInset:
      return ConsumeInset;
    case CssValueId::kRect:
      return allowed.rect ? ConsumeRect : nullptr;
    case CssValueId::kXywh:
      return allowed.xywh ? ConsumeXywh : nullptr;
    case CssValueId::kPath:
      return allowed.path ? ConsumePath : nullptr;
    case CssValueId::kShape:
      return allowed.shape ? ConsumeShape : nullptr;
    default:
      return nullptr;
  }
}

// Consumes the function that is next, whose arguments `parser` takes, or
// leaves the stream where it was.
scoped_refptr<const CssValue> ConsumeFunction(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    ShapeParser parser) {
  scoped_refptr<const CssValue> value;
  {
    CssTokenStream::RestoringBlockGuard guard(stream);
    stream.ConsumeWhitespace();
    Arguments args = {stream, context, local_context};
    value = parser(args);
    if (!value || !guard.Release()) {
      return nullptr;
    }
  }
  stream.ConsumeWhitespace();
  return value;
}

// path() with a string alone, where one of an empty path is `none` if
// `empty_is_none` and nothing else.
scoped_refptr<const CssValue> ConsumePathFunction(CssTokenStream& stream,
                                                  bool empty_is_none) {
  if (stream.Peek().FunctionId() != CssValueId::kPath) {
    return nullptr;
  }
  std::optional<SvgPath> path;
  {
    CssTokenStream::RestoringBlockGuard guard(stream);
    stream.ConsumeWhitespace();
    path = ConsumePathString(stream);
    if (!path || (path->empty() && !empty_is_none) || !guard.Release()) {
      return nullptr;
    }
  }
  stream.ConsumeWhitespace();
  if (path->empty()) {
    return base::MakeRefCounted<CssIdentifierValue>(CssValueId::kNone);
  }
  return base::MakeRefCounted<CssPathValue>(*std::move(path));
}

}  // namespace

scoped_refptr<const CssIdentifierValue> ConsumeShapeBox(
    CssTokenStream& stream) {
  return ConsumeIdent<CssValueId::kContentBox, CssValueId::kPaddingBox,
                      CssValueId::kBorderBox, CssValueId::kMarginBox>(stream);
}

scoped_refptr<const CssIdentifierValue> ConsumeCoordBox(
    CssTokenStream& stream) {
  return ConsumeIdent<CssValueId::kContentBox, CssValueId::kPaddingBox,
                      CssValueId::kBorderBox, CssValueId::kFillBox,
                      CssValueId::kStrokeBox, CssValueId::kViewBox>(stream);
}

scoped_refptr<const CssIdentifierValue> ConsumeGeometryBox(
    CssTokenStream& stream) {
  if (scoped_refptr<const CssIdentifierValue> box =
          ConsumeIdent<CssValueId::kMarginBox>(stream)) {
    return box;
  }
  return ConsumeCoordBox(stream);
}

scoped_refptr<const CssIdentifierValue> ConsumeGeometryBoxForBorderShape(
    CssTokenStream& stream) {
  if (scoped_refptr<const CssIdentifierValue> box =
          ConsumeIdent<CssValueId::kHalfBorderBox>(stream)) {
    return box;
  }
  return ConsumeGeometryBox(stream);
}

scoped_refptr<const CssValue> ConsumeBasicShape(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    AllowedShapes allowed) {
  const CssValueId function = stream.Peek().FunctionId();
  const ShapeParser parser = ShapeParserOf(function, allowed);
  if (!parser) {
    return nullptr;
  }
  CssParserLocalContext::FunctionLocalContext function_context(function,
                                                               local_context);
  return ConsumeFunction(stream, context, local_context, parser);
}

scoped_refptr<const CssValue> ConsumeOffsetPath(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kNone) {
    return ConsumeIdent(stream);
  }
  scoped_refptr<const CssIdentifierValue> box = ConsumeCoordBox(stream);
  scoped_refptr<const CssValue> path;
  if (stream.Peek().FunctionId() == CssValueId::kRay) {
    path = ConsumeFunction(stream, context, local_context, ConsumeRay);
  }
  if (!path) {
    // path() has no fill rule here.
    path = ConsumeBasicShape(stream, context, local_context, {.path = false});
  }
  if (!path) {
    path = ConsumeUrl(stream, context);
  }
  if (!path) {
    path = ConsumePathFunction(stream, /*empty_is_none=*/false);
  }
  if (!box) {
    box = ConsumeCoordBox(stream);
  }
  if (!path && !box) {
    return nullptr;
  }
  CssValueList::Values values;
  if (path) {
    values.push_back(std::move(path));
  }
  if (values.empty() || (box && box->value_id() != CssValueId::kBorderBox)) {
    values.push_back(std::move(box));
  }
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kSpace,
                                            std::move(values));
}

scoped_refptr<const CssValue> ConsumePathOrNone(CssTokenStream& stream) {
  if (stream.Peek().Id() == CssValueId::kNone) {
    return ConsumeIdent(stream);
  }
  return ConsumePathFunction(stream, /*empty_is_none=*/true);
}

scoped_refptr<const CssValue> ConsumeOffsetRotate(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  scoped_refptr<const CssValue> angle =
      ConsumeAngle(stream, context, local_context);
  scoped_refptr<const CssValue> keyword =
      ConsumeIdent<CssValueId::kAuto, CssValueId::kReverse>(stream);
  if (!angle) {
    if (!keyword) {
      return nullptr;
    }
    angle = ConsumeAngle(stream, context, local_context);
  }
  CssValueList::Values values;
  for (scoped_refptr<const CssValue>& value :
       {std::ref(keyword), std::ref(angle)}) {
    if (value) {
      values.push_back(std::move(value));
    }
  }
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kSpace,
                                            std::move(values));
}

}  // namespace mitto::css_parsing_utils
