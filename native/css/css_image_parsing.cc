// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.cc

#include "mitto/css/css_image_parsing.h"

#include <stddef.h>

#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/compiler_specific.h"
#include "mitto/css/css_color_parsing.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_image_values.h"
#include "mitto/css/css_math_expression.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_position_parsing.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_shape_values.h"
#include "mitto/css/css_string_value.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_uri_value.h"
#include "mitto/css/css_value_id.h"

namespace mitto::css_parsing_utils {

namespace {

using Stop = CssGradientValue::Stop;

// The place of a color stop, which is a <length-percentage> or, around a conic
// gradient, an <angle-percentage>.
enum class StopOffsets { kLengths, kAngles };
// Whether two colors may have a place alone between them.
enum class ColorHints { kAllow, kForbid };

scoped_refptr<const CssPrimitiveValue> ConsumeGradientAngle(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeAngle(stream, context, local_context, UnitlessZero::kAllow);
}

scoped_refptr<const CssPrimitiveValue> ConsumeGradientAngleOrPercent(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  switch (stream.Peek().type) {
    case CssTokenType::kDimension:
    case CssTokenType::kNumber:
      return ConsumeGradientAngle(stream, context, local_context);
    case CssTokenType::kPercentage:
      return ConsumePercent(stream, context, local_context,
                            CssValueRange::kAll);
    default:
      break;
  }
  stream.EnsureLookAhead();
  const CssTokenStream::State start = stream.Save();
  std::optional<CssMathFunction> function =
      CssMathFunction::Consume(stream, context, local_context,
                               CssValueRange::kAll, {.allow_percent = true});
  if (!function) {
    return nullptr;
  }
  const CssCalcCategory category = function->Category();
  if (category != CssCalcCategory::kAngle &&
      category != CssCalcCategory::kPercent &&
      category != CssCalcCategory::kPercentAngle) {
    stream.Restore(start);
    return nullptr;
  }
  return base::MakeRefCounted<CssMathFunctionValue>(*std::move(function));
}

// Appends what follows to `stops`, and returns whether it is a list of color
// stops.
bool ConsumeColorStops(CssTokenStream& stream,
                       const CssParserContext& context,
                       CssParserLocalContext& local_context,
                       ColorHints color_hints,
                       StopOffsets offsets,
                       std::vector<Stop>& stops) {
  // As in Blink, a color stop is no function, but has a context of its own:
  // its percentages are of the gradient's line, while those of a radial or
  // conic gradient's center are of the box.
  CssParserLocalContext::FunctionLocalContext function_context(
      CssValueId::kColorStop, local_context);
  const auto consume_offset = [&] {
    return offsets == StopOffsets::kAngles
               ? ConsumeGradientAngleOrPercent(stream, context, local_context)
               : ConsumeLengthOrPercent(stream, context, local_context,
                                        CssValueRange::kAll);
  };
  // A hint may not come first, after another one or last.
  bool was_hint = true;
  do {
    Stop stop;
    stop.color = ConsumeColor(stream, context, local_context);
    if (!stop.color && (color_hints == ColorHints::kForbid || was_hint)) {
      return false;
    }
    was_hint = !stop.color;
    stop.offset = consume_offset();
    if (!stop.color && !stop.offset) {
      return false;
    }
    stops.push_back(stop);
    if (!stop.color || !stop.offset) {
      continue;
    }
    // The second place of the same color.
    stop.offset = consume_offset();
    if (stop.offset) {
      stops.push_back(std::move(stop));
    }
  } while (ConsumeCommaIncludingWhitespace(stream));
  return !was_hint;
}

// Consumes an `in` with the color space after it into `interpolation`, if it
// is next and `interpolation` is not set yet. Returns false for an `in` with no
// color space.
bool MaybeConsumeInterpolation(
    CssTokenStream& stream,
    const CssParserContext& context,
    std::optional<CssGradientValue::Interpolation>& interpolation) {
  if (interpolation || !ConsumeIdent<CssValueId::kIn>(stream)) {
    return true;
  }
  const std::optional<ColorInterpolationSpace> space =
      ConsumeColorInterpolationSpace(stream, context);
  if (!space) {
    return false;
  }
  interpolation = {.color_space = space->color_space,
                   .hue = space->hue_interpolation};
  return true;
}

// Consumes `at` with the position after it into `center`, if it is next.
// Returns false for an `at` with no position.
bool MaybeConsumeCenter(CssTokenStream& stream,
                        const CssParserContext& context,
                        CssParserLocalContext& local_context,
                        CssPosition& center) {
  if (!ConsumeIdent<CssValueId::kAt>(stream)) {
    return true;
  }
  std::optional<CssPosition> position =
      ConsumePosition(stream, context, local_context);
  if (!position) {
    return false;
  }
  center = *std::move(position);
  return true;
}

// One coordinate of -webkit-gradient().
scoped_refptr<const CssPrimitiveValue> ConsumeDeprecatedGradientCoordinate(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    CssValueId start,
    CssValueId end) {
  if (stream.Peek().type == CssTokenType::kIdent) {
    const CssValueId id = stream.Peek().Id();
    if (id != start && id != end && id != CssValueId::kCenter) {
      return nullptr;
    }
    stream.ConsumeIncludingWhitespace();
    return CssNumericLiteralValue::Create(
        id == start ? 0 : (id == end ? 100 : 50), CssUnit::kPercentage);
  }
  scoped_refptr<const CssPrimitiveValue> value =
      ConsumePercent(stream, context, local_context, CssValueRange::kAll);
  return value ? value
               : ConsumeNumber(stream, context, local_context,
                               CssValueRange::kAll);
}

// A point with the radius after it if `is_radial`.
bool ConsumeDeprecatedGradientEnd(CssTokenStream& stream,
                                  const CssParserContext& context,
                                  CssParserLocalContext& local_context,
                                  bool is_radial,
                                  CssDeprecatedGradientValue::End& end) {
  end.point.x = ConsumeDeprecatedGradientCoordinate(
      stream, context, local_context, CssValueId::kLeft, CssValueId::kRight);
  if (!end.point.x) {
    return false;
  }
  end.point.y = ConsumeDeprecatedGradientCoordinate(
      stream, context, local_context, CssValueId::kTop, CssValueId::kBottom);
  if (!end.point.y) {
    return false;
  }
  if (!is_radial) {
    return true;
  }
  if (!ConsumeCommaIncludingWhitespace(stream)) {
    return false;
  }
  end.radius = ConsumeNumber(stream, context, local_context,
                             CssValueRange::kNonNegative);
  return end.radius != nullptr;
}

// from(), to() or color-stop().
bool ConsumeDeprecatedColorStop(CssTokenStream& stream,
                                const CssParserContext& context,
                                CssParserLocalContext& local_context,
                                Stop& stop) {
  const CssValueId function = stream.Peek().FunctionId();
  if (function != CssValueId::kFrom && function != CssValueId::kTo &&
      function != CssValueId::kColorStop) {
    return false;
  }
  {
    CssTokenStream::RestoringBlockGuard guard(stream);
    stream.ConsumeWhitespace();
    if (function == CssValueId::kColorStop) {
      stop.offset = ConsumeNumberOrPercent(stream, context, local_context,
                                           CssValueRange::kAll);
      if (!stop.offset || !ConsumeCommaIncludingWhitespace(stream)) {
        return false;
      }
    } else {
      stop.offset = CssNumericLiteralValue::Create(
          function == CssValueId::kFrom ? 0 : 1, CssUnit::kNumber);
    }
    // As in Blink, only the color is in the context of a color stop: the
    // offset is in -webkit-gradient()'s.
    const CssParserLocalContext::FunctionLocalContext function_context(
        CssValueId::kColorStop, local_context);
    if (stream.Peek().Id() == CssValueId::kCurrentcolor) {
      return false;
    }
    stop.color = ConsumeColor(stream, context, local_context);
    if (!stop.color || !guard.Release()) {
      return false;
    }
  }
  stream.ConsumeWhitespace();
  return true;
}

// -webkit-gradient()
scoped_refptr<const CssValue> ConsumeDeprecatedGradient(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  CssParserLocalContext::FunctionLocalContext function_context(
      CssValueId::kWebkitGradient, local_context);
  const CssValueId id = stream.Peek().Id();
  if (id != CssValueId::kRadial && id != CssValueId::kLinear) {
    return nullptr;
  }
  const bool is_radial = id == CssValueId::kRadial;
  stream.ConsumeIncludingWhitespace();
  CssDeprecatedGradientValue::End first;
  CssDeprecatedGradientValue::End second;
  if (!ConsumeCommaIncludingWhitespace(stream) ||
      !ConsumeDeprecatedGradientEnd(stream, context, local_context, is_radial,
                                    first) ||
      !ConsumeCommaIncludingWhitespace(stream) ||
      !ConsumeDeprecatedGradientEnd(stream, context, local_context, is_radial,
                                    second)) {
    return nullptr;
  }
  std::vector<Stop> stops;
  while (ConsumeCommaIncludingWhitespace(stream)) {
    Stop stop;
    if (!ConsumeDeprecatedColorStop(stream, context, local_context, stop)) {
      return nullptr;
    }
    stops.push_back(std::move(stop));
  }
  return base::MakeRefCounted<CssDeprecatedGradientValue>(
      std::move(first), std::move(second), std::move(stops));
}

// https://drafts.csswg.org/css-images-4/#linear-gradients
scoped_refptr<const CssValue> ConsumeLinearGradient(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    bool is_prefixed,
    bool is_repeating) {
  CssGradientValue::Common common;
  common.is_repeating = is_repeating;
  if (!MaybeConsumeInterpolation(stream, context, common.interpolation)) {
    return nullptr;
  }

  CssLinearGradientValue::Direction direction;
  direction.angle = ConsumeGradientAngle(stream, context, local_context);
  bool expects_comma = direction.angle != nullptr;
  if (!direction.angle &&
      (is_prefixed || ConsumeIdent<CssValueId::kTo>(stream))) {
    const auto consume_side_x = [&] {
      return ConsumeIdent<CssValueId::kLeft, CssValueId::kRight>(stream);
    };
    direction.side_x = consume_side_x();
    direction.side_y =
        ConsumeIdent<CssValueId::kBottom, CssValueId::kTop>(stream);
    if (!direction.side_x) {
      direction.side_x = direction.side_y ? consume_side_x() : nullptr;
    }
    expects_comma = direction.side_x || direction.side_y;
    if (!expects_comma) {
      if (!is_prefixed) {
        return nullptr;
      }
      direction.side_y =
          base::MakeRefCounted<CssIdentifierValue>(CssValueId::kTop);
    }
  }
  if (!MaybeConsumeInterpolation(stream, context, common.interpolation)) {
    return nullptr;
  }
  if ((expects_comma || common.interpolation) &&
      !ConsumeCommaIncludingWhitespace(stream)) {
    return nullptr;
  }
  if (!ConsumeColorStops(stream, context, local_context,
                         is_prefixed ? ColorHints::kForbid : ColorHints::kAllow,
                         StopOffsets::kLengths, common.stops)) {
    return nullptr;
  }
  return base::MakeRefCounted<CssLinearGradientValue>(
      is_prefixed, std::move(direction), std::move(common));
}

// -webkit-radial-gradient()
scoped_refptr<const CssValue> ConsumePrefixedRadialGradient(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    bool is_repeating) {
  CssParserLocalContext::FunctionLocalContext function_context(
      CssValueId::kWebkitRadialGradient, local_context);
  std::optional<CssPosition> center =
      ConsumeOneOrTwoValuedPosition(stream, context, local_context);
  if (center && !ConsumeCommaIncludingWhitespace(stream)) {
    return nullptr;
  }

  const auto consume_shape = [&] {
    return ConsumeIdent<CssValueId::kCircle, CssValueId::kEllipse>(stream);
  };
  CssRadialGradientValue::EndingShape ending_shape;
  ending_shape.shape = consume_shape();
  ending_shape.size_keyword =
      ConsumeIdent<CssValueId::kClosestSide, CssValueId::kClosestCorner,
                   CssValueId::kFarthestSide, CssValueId::kFarthestCorner,
                   CssValueId::kContain, CssValueId::kCover>(stream);
  if (!ending_shape.shape) {
    ending_shape.shape = consume_shape();
  }
  if (ending_shape.shape || ending_shape.size_keyword) {
    ConsumeCommaIncludingWhitespace(stream);
  } else {
    ending_shape.size_x = ConsumeLengthOrPercent(stream, context, local_context,
                                                 CssValueRange::kNonNegative);
    if (ending_shape.size_x) {
      ending_shape.size_y = ConsumeLengthOrPercent(
          stream, context, local_context, CssValueRange::kNonNegative);
      if (!ending_shape.size_y) {
        return nullptr;
      }
      ConsumeCommaIncludingWhitespace(stream);
    }
  }

  CssGradientValue::Common common;
  common.is_repeating = is_repeating;
  if (!ConsumeColorStops(stream, context, local_context, ColorHints::kForbid,
                         StopOffsets::kLengths, common.stops)) {
    return nullptr;
  }
  return base::MakeRefCounted<CssRadialGradientValue>(
      /*is_prefixed=*/true, std::move(ending_shape),
      std::move(center).value_or(CssPosition()), std::move(common));
}

// Whether a size is known before layout, which says what a percentage is of.
bool IsResolvableBeforeLayout(const CssPrimitiveValue& value) {
  const auto* const function = DynamicTo<CssMathFunctionValue>(&value);
  return !function || function->Category() != CssCalcCategory::kLengthFunction;
}

// [ <radial-shape> || <radial-size> ]?, where false is for what no gradient
// may have.
bool ConsumeEndingShape(CssTokenStream& stream,
                        const CssParserContext& context,
                        CssParserLocalContext& local_context,
                        CssRadialGradientValue::EndingShape& ending_shape) {
  auto& [shape, size_keyword, size_x, size_y] = ending_shape;
  const auto consume_size = [&] {
    return ConsumeLengthOrPercent(stream, context, local_context,
                                  CssValueRange::kNonNegative);
  };
  // As Blink, which reads no more than three values.
  for (int i = 0; i < 3; ++i) {
    if (stream.Peek().type == CssTokenType::kIdent) {
      if (scoped_refptr<const CssIdentifierValue> next_shape =
              ConsumeIdent<CssValueId::kCircle, CssValueId::kEllipse>(stream)) {
        if (shape) {
          return false;
        }
        shape = std::move(next_shape);
        continue;
      }
      scoped_refptr<const CssIdentifierValue> next_keyword =
          ConsumeIdent<CssValueId::kClosestSide, CssValueId::kClosestCorner,
                       CssValueId::kFarthestSide, CssValueId::kFarthestCorner>(
              stream);
      if (!next_keyword) {
        break;
      }
      if (size_keyword) {
        return false;
      }
      size_keyword = std::move(next_keyword);
      continue;
    }
    scoped_refptr<const CssPrimitiveValue> size = consume_size();
    if (!size) {
      break;
    }
    if (size_x) {
      return false;
    }
    size_x = std::move(size);
    size_y = consume_size();
    if (size_y) {
      ++i;
    }
  }

  if (!size_x) {
    return true;
  }
  if (size_keyword) {
    return false;
  }
  // A circle has one size, which is no percentage, and an ellipse has two.
  if (shape &&
      (shape->value_id() == CssValueId::kCircle) != (size_y == nullptr)) {
    return false;
  }
  if (!size_y && size_x->IsPercentage()) {
    return false;
  }
  return IsResolvableBeforeLayout(*size_x) &&
         (!size_y || IsResolvableBeforeLayout(*size_y));
}

// https://drafts.csswg.org/css-images-4/#radial-gradients
scoped_refptr<const CssValue> ConsumeRadialGradient(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    bool is_repeating) {
  CssParserLocalContext::FunctionLocalContext function_context(
      CssValueId::kRadialGradient, local_context);
  CssGradientValue::Common common;
  common.is_repeating = is_repeating;
  CssRadialGradientValue::EndingShape ending_shape;
  CssPosition center;
  if (!MaybeConsumeInterpolation(stream, context, common.interpolation) ||
      !ConsumeEndingShape(stream, context, local_context, ending_shape) ||
      !MaybeConsumeCenter(stream, context, local_context, center) ||
      !MaybeConsumeInterpolation(stream, context, common.interpolation)) {
    return nullptr;
  }
  if ((ending_shape.shape || ending_shape.size_keyword || ending_shape.size_x ||
       center.x || common.interpolation) &&
      !ConsumeCommaIncludingWhitespace(stream)) {
    return nullptr;
  }
  if (!ConsumeColorStops(stream, context, local_context, ColorHints::kAllow,
                         StopOffsets::kLengths, common.stops)) {
    return nullptr;
  }
  return base::MakeRefCounted<CssRadialGradientValue>(
      /*is_prefixed=*/false, std::move(ending_shape), std::move(center),
      std::move(common));
}

// https://drafts.csswg.org/css-images-4/#conic-gradients
scoped_refptr<const CssValue> ConsumeConicGradient(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    bool is_repeating) {
  CssParserLocalContext::FunctionLocalContext function_context(
      CssValueId::kConicGradient, local_context);
  CssGradientValue::Common common;
  common.is_repeating = is_repeating;
  if (!MaybeConsumeInterpolation(stream, context, common.interpolation)) {
    return nullptr;
  }
  scoped_refptr<const CssPrimitiveValue> from_angle;
  if (ConsumeIdent<CssValueId::kFrom>(stream)) {
    from_angle = ConsumeGradientAngle(stream, context, local_context);
    if (!from_angle) {
      return nullptr;
    }
  }
  CssPosition center;
  if (!MaybeConsumeCenter(stream, context, local_context, center) ||
      !MaybeConsumeInterpolation(stream, context, common.interpolation)) {
    return nullptr;
  }
  if ((from_angle || center.x || common.interpolation) &&
      !ConsumeCommaIncludingWhitespace(stream)) {
    return nullptr;
  }
  if (!ConsumeColorStops(stream, context, local_context, ColorHints::kAllow,
                         StopOffsets::kAngles, common.stops)) {
    return nullptr;
  }
  return base::MakeRefCounted<CssConicGradientValue>(
      std::move(from_angle), std::move(center), std::move(common));
}

// -webkit-cross-fade()
scoped_refptr<const CssValue> ConsumeCrossfade(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  CssParserLocalContext::FunctionLocalContext function_context(
      CssValueId::kWebkitCrossFade, local_context);
  scoped_refptr<const CssValue> from =
      ConsumeImageOrNone(stream, context, local_context);
  if (!from || !ConsumeCommaIncludingWhitespace(stream)) {
    return nullptr;
  }
  scoped_refptr<const CssValue> to =
      ConsumeImageOrNone(stream, context, local_context);
  if (!to || !ConsumeCommaIncludingWhitespace(stream)) {
    return nullptr;
  }
  scoped_refptr<const CssPrimitiveValue> percentage = ConsumeNumberOrPercent(
      stream, context, local_context, CssValueRange::kAll);
  if (!percentage) {
    return nullptr;
  }
  if (const auto* const literal =
          DynamicTo<CssNumericLiteralValue>(percentage.get())) {
    percentage = CssNumericLiteralValue::Create(
        std::clamp(literal->ClampedDoubleValue(), 0.0, 1.0), CssUnit::kNumber);
  }
  return base::MakeRefCounted<CssCrossfadeValue>(
      CssCrossfadeValue::Syntax::kPrefixed, std::move(from), std::move(to),
      std::move(percentage));
}

// What is in the parentheses of `function`, if it is one that gives an image,
// or null. The caller looks whether that is all.
NOINLINE scoped_refptr<const CssValue> ConsumeGeneratedImageArguments(
    CssValueId function,
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  switch (function) {
    case CssValueId::kLinearGradient:
    case CssValueId::kRepeatingLinearGradient:
      return ConsumeLinearGradient(
          stream, context, local_context, /*is_prefixed=*/false,
          function == CssValueId::kRepeatingLinearGradient);
    case CssValueId::kWebkitLinearGradient:
    case CssValueId::kWebkitRepeatingLinearGradient:
      return ConsumeLinearGradient(
          stream, context, local_context, /*is_prefixed=*/true,
          function == CssValueId::kWebkitRepeatingLinearGradient);
    case CssValueId::kRadialGradient:
    case CssValueId::kRepeatingRadialGradient:
      return ConsumeRadialGradient(
          stream, context, local_context,
          function == CssValueId::kRepeatingRadialGradient);
    case CssValueId::kWebkitRadialGradient:
    case CssValueId::kWebkitRepeatingRadialGradient:
      return ConsumePrefixedRadialGradient(
          stream, context, local_context,
          function == CssValueId::kWebkitRepeatingRadialGradient);
    case CssValueId::kConicGradient:
    case CssValueId::kRepeatingConicGradient:
      return ConsumeConicGradient(
          stream, context, local_context,
          function == CssValueId::kRepeatingConicGradient);
    case CssValueId::kWebkitGradient:
      return ConsumeDeprecatedGradient(stream, context, local_context);
    case CssValueId::kImage: {
      if (!context.features().IsEnabled(
              bindings::RuntimeFeature::kCSSImageFunction)) {
        return nullptr;
      }
      scoped_refptr<const CssValue> color =
          ConsumeColor(stream, context, local_context);
      return color ? base::MakeRefCounted<CssColorImageValue>(std::move(color))
                   : nullptr;
    }
    case CssValueId::kPaint: {
      scoped_refptr<const CssCustomIdentValue> name =
          context.IsSecureContext()
              ? ConsumeCustomIdent(stream, context, local_context)
              : nullptr;
      return name ? base::MakeRefCounted<CssPaintValue>(std::move(name))
                  : nullptr;
    }
    default:
      return nullptr;
  }
}

scoped_refptr<const CssValue> ConsumeGeneratedImage(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  const CssValueId function = stream.Peek().FunctionId();
  if (function == CssValueId::kInvalid) {
    return nullptr;
  }
  scoped_refptr<const CssValue> image;
  {
    CssTokenStream::RestoringBlockGuard guard(stream);
    stream.ConsumeWhitespace();
    image = function == CssValueId::kWebkitCrossFade
                ? ConsumeCrossfade(stream, context, local_context)
                : ConsumeGeneratedImageArguments(function, stream, context,
                                                 local_context);
    if (!image || !guard.Release()) {
      return nullptr;
    }
  }
  stream.ConsumeWhitespace();
  return image;
}

// The type() of an image of image-set(), or nullopt.
std::optional<std::u16string> ConsumeImageSetType(CssTokenStream& stream) {
  if (stream.Peek().FunctionId() != CssValueId::kType) {
    return std::nullopt;
  }
  scoped_refptr<const CssStringValue> type;
  {
    CssTokenStream::RestoringBlockGuard guard(stream);
    stream.ConsumeWhitespace();
    type = ConsumeString(stream);
    if (!type || !guard.Release()) {
      return std::nullopt;
    }
  }
  stream.ConsumeWhitespace();
  return type->Value();
}

// What follows an image of image-set(), or false for what may not follow it.
NOINLINE bool ConsumeImageSetOptionEnd(CssTokenStream& stream,
                                       const CssParserContext& context,
                                       CssParserLocalContext& local_context,
                                       CssImageSetValue::Option& option) {
  option.type = ConsumeImageSetType(stream);
  option.resolution = ConsumeResolution(stream, context, local_context);
  if (!option.resolution) {
    option.resolution = CssNumericLiteralValue::Create(1, CssUnit::kX);
  } else if (!option.resolution->GetValueIfKnown()) {
    // As in Blink, whose computed values could not give it.
    return false;
  }
  if (!option.type) {
    option.type = ConsumeImageSetType(stream);
  }
  return true;
}

// https://drafts.csswg.org/css-images-4/#image-set-notation
scoped_refptr<const CssValue> ConsumeImageSet(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    bool allows_generated) {
  std::vector<CssImageSetValue::Option> options;
  {
    CssTokenStream::RestoringBlockGuard guard(stream);
    stream.ConsumeWhitespace();
    do {
      CssImageSetValue::Option option;
      option.image = ConsumeImage(stream, context, local_context,
                                  {.generated = allows_generated,
                                   .string_url = true,
                                   .image_set = false});
      if (!option.image ||
          !ConsumeImageSetOptionEnd(stream, context, local_context, option)) {
        return nullptr;
      }
      options.push_back(std::move(option));
    } while (ConsumeCommaIncludingWhitespace(stream));
    if (!guard.Release()) {
      return nullptr;
    }
  }
  stream.ConsumeWhitespace();
  return base::MakeRefCounted<CssImageSetValue>(std::move(options));
}

// A string that is a URL, where one with a part of an attr() makes the value
// invalid: https://drafts.csswg.org/css-values-5/#attr-security
NOINLINE scoped_refptr<const CssValue> ConsumeStringUrl(
    CssTokenStream& stream,
    const CssParserContext& context) {
  stream.EnsureLookAhead();
  const size_t start = stream.LookAheadOffset();
  const scoped_refptr<const CssStringValue> url = ConsumeString(stream);
  if (!url || stream.IsAttrTainted(start, stream.LookAheadOffset())) {
    return nullptr;
  }
  context.DidNameImage();
  return UriValueOf(url->Value(), CssUrlRequestModifiers(), context);
}

}  // namespace

scoped_refptr<const CssValue> ConsumeImage(CssTokenStream& stream,
                                           const CssParserContext& context,
                                           CssParserLocalContext& local_context,
                                           AllowedImages allowed) {
  if (scoped_refptr<const CssValue> url = ConsumeUrl(stream, context)) {
    context.DidNameImage();
    return url;
  }
  if (allowed.string_url && stream.Peek().type == CssTokenType::kString) {
    return ConsumeStringUrl(stream, context);
  }
  switch (stream.Peek().FunctionId()) {
    case CssValueId::kInvalid:
      return nullptr;
    case CssValueId::kImageSet:
    case CssValueId::kWebkitImageSet:
      return allowed.image_set ? ConsumeImageSet(stream, context, local_context,
                                                 allowed.generated)
                               : nullptr;
    case CssValueId::kLightDark:
      if (!IsUaSheetBehavior(context.mode()) &&
          !context.features().IsEnabled(
              bindings::RuntimeFeature::kCSSLightDarkImage)) {
        return nullptr;
      }
      // Neither of the two may be what the whole value may not be.
      return ConsumeLightDark(stream, [&]() -> scoped_refptr<const CssValue> {
        if (stream.Peek().Id() == CssValueId::kNone) {
          return ConsumeIdent(stream);
        }
        return ConsumeImage(stream, context, local_context,
                            {.generated = allowed.generated});
      });
    default:
      return allowed.generated
                 ? ConsumeGeneratedImage(stream, context, local_context)
                 : nullptr;
  }
}

scoped_refptr<const CssValue> ConsumeImageOrNone(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kNone) {
    return ConsumeIdent(stream);
  }
  return ConsumeImage(stream, context, local_context);
}

}  // namespace mitto::css_parsing_utils
