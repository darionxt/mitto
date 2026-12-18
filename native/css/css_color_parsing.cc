// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.cc

#include "mitto/css/css_color_parsing.h"

#include <optional>
#include <string>
#include <utility>

#include "base/strings/string_number_conversions.h"
#include "mitto/css/color.h"
#include "mitto/css/css_color_function_parser.h"
#include "mitto/css/css_color_values.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_uri_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/style_color.h"

namespace mitto::css_parsing_utils {

namespace {

// https://www.w3.org/TR/css-color-4/#color-interpolation-method
std::optional<Color::ColorSpace> InterpolationSpaceOf(
    CssValueId id,
    const bindings::RuntimeFeatureSet& features) {
  switch (id) {
    case CssValueId::kXyz:
    case CssValueId::kXyzD65:
      return Color::ColorSpace::kXYZD65;
    case CssValueId::kXyzD50:
      return Color::ColorSpace::kXYZD50;
    case CssValueId::kSRGBLinear:
      return Color::ColorSpace::kSRGBLinear;
    case CssValueId::kDisplayP3:
      return Color::ColorSpace::kDisplayP3;
    case CssValueId::kDisplayP3Linear:
      return features.IsEnabled(
                 bindings::RuntimeFeature::kColorSpaceDisplayP3Linear)
                 ? std::optional(Color::ColorSpace::kDisplayP3Linear)
                 : std::nullopt;
    case CssValueId::kA98Rgb:
      return Color::ColorSpace::kA98RGB;
    case CssValueId::kProphotoRgb:
      return Color::ColorSpace::kProPhotoRGB;
    case CssValueId::kRec2020:
      return Color::ColorSpace::kRec2020;
    case CssValueId::kRec2100Linear:
      return features.IsEnabled(
                 bindings::RuntimeFeature::kColorSpaceRec2100Linear)
                 ? std::optional(Color::ColorSpace::kRec2100Linear)
                 : std::nullopt;
    case CssValueId::kLab:
      return Color::ColorSpace::kLab;
    case CssValueId::kOklab:
      return Color::ColorSpace::kOklab;
    case CssValueId::kLch:
      return Color::ColorSpace::kLch;
    case CssValueId::kOklch:
      return Color::ColorSpace::kOklch;
    case CssValueId::kSRGB:
      return Color::ColorSpace::kSRGB;
    case CssValueId::kHsl:
      return Color::ColorSpace::kHSL;
    case CssValueId::kHwb:
      return Color::ColorSpace::kHWB;
    default:
      return std::nullopt;
  }
}

std::optional<Color::HueInterpolationMethod> HueInterpolationOf(CssValueId id) {
  switch (id) {
    case CssValueId::kShorter:
      return Color::HueInterpolationMethod::kShorter;
    case CssValueId::kLonger:
      return Color::HueInterpolationMethod::kLonger;
    case CssValueId::kDecreasing:
      return Color::HueInterpolationMethod::kDecreasing;
    case CssValueId::kIncreasing:
      return Color::HueInterpolationMethod::kIncreasing;
    default:
      return std::nullopt;
  }
}

// A color with a percentage before it, after it or not at all.
std::optional<CssColorMixValue::Part> ConsumeColorMixPart(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    AllowedColors allowed_colors) {
  scoped_refptr<const CssValue> color =
      ConsumeColor(stream, context, local_context, allowed_colors);
  scoped_refptr<const CssPrimitiveValue> percentage =
      ConsumePercent(stream, context, local_context, CssValueRange::kAll);
  if (!IsAllowedColorValue(percentage.get(), allowed_colors)) {
    return std::nullopt;
  }
  // Without a percentage the stream has not moved. Trying again, as Blink does,
  // doubles the work for each color-mix() in another one that does not parse.
  if (!color && percentage) {
    color = ConsumeColor(stream, context, local_context, allowed_colors);
  }
  // Values below 0% and above 100% are refused, but not in calc().
  const auto* literal = DynamicTo<CssNumericLiteralValue>(percentage.get());
  if (!color || (literal && (literal->DoubleValue() < 0.0 ||
                             literal->DoubleValue() > 100.0))) {
    return std::nullopt;
  }
  return CssColorMixValue::Part(std::move(color), std::move(percentage));
}

// https://www.w3.org/TR/css-color-5/#color-mix
scoped_refptr<const CssValue> ConsumeColorMixFunction(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    AllowedColors allowed_colors) {
  CssParserLocalContext::FunctionLocalContext function_context(
      CssValueId::kColorMix, local_context);
  scoped_refptr<const CssValue> result;
  {
    CssTokenStream::RestoringBlockGuard guard(stream);
    stream.ConsumeWhitespace();
    std::optional<ColorInterpolationSpace> space = ColorInterpolationSpace();
    if (ConsumeIdent<CssValueId::kIn>(stream)) {
      space = ConsumeColorInterpolationSpace(stream, context);
      if (!space || !ConsumeCommaIncludingWhitespace(stream)) {
        return nullptr;
      }
    }
    std::optional<CssColorMixValue::Part> first =
        ConsumeColorMixPart(stream, context, local_context, allowed_colors);
    if (!first || !ConsumeCommaIncludingWhitespace(stream)) {
      return nullptr;
    }
    std::optional<CssColorMixValue::Part> second =
        ConsumeColorMixPart(stream, context, local_context, allowed_colors);
    if (!second || !guard.Release()) {
      return nullptr;
    }
    result = base::MakeRefCounted<CssColorMixValue>(
        *std::move(first), *std::move(second), space->color_space,
        space->hue_interpolation);
  }
  stream.ConsumeWhitespace();
  return result;
}

// https://www.w3.org/TR/css-color-5/#contrast-color
scoped_refptr<const CssValue> ConsumeContrastColorFunction(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    AllowedColors allowed_colors) {
  scoped_refptr<const CssValue> color;
  {
    CssTokenStream::RestoringBlockGuard guard(stream);
    stream.ConsumeWhitespace();
    color = ConsumeColor(stream, context, local_context, allowed_colors);
    if (!color || !guard.Release()) {
      return nullptr;
    }
  }
  stream.ConsumeWhitespace();
  return base::MakeRefCounted<CssContrastColorValue>(std::move(color));
}

scoped_refptr<const CssValue> ConsumeColorKeyword(
    CssTokenStream& stream,
    const CssParserContext& context,
    AllowedColors allowed_colors) {
  const CssValueId id = stream.Peek().Id();
  if (allowed_colors == AllowedColors::kAbsolute &&
      (id == CssValueId::kCurrentcolor || IsSystemColor(id))) {
    return nullptr;
  }
  if (!IsColorKeyword(id) || !IsValueAllowedInMode(id, context.mode())) {
    return nullptr;
  }
  if ((id == CssValueId::kAccentcolor || id == CssValueId::kAccentcolortext) &&
      !context.features().IsEnabled(
          bindings::RuntimeFeature::kCSSAccentColorKeyword)) {
    return nullptr;
  }
  return ConsumeIdent(stream);
}

scoped_refptr<const CssValue> ConsumeHexColor(CssTokenStream& stream,
                                              const CssParserContext& context) {
  Color color;
  if (!Color::ParseHexColor(stream.Peek().value, context.features(), color)) {
    return nullptr;
  }
  stream.ConsumeIncludingWhitespace();
  return base::MakeRefCounted<CssColor>(color);
}

scoped_refptr<const CssValue> ConsumeQuirkyHexColor(
    CssTokenStream& stream,
    const CssParserContext& context) {
  const CssToken& token = stream.Peek();
  std::u16string digits;
  if (token.type == CssTokenType::kNumber ||
      token.type == CssTokenType::kDimension) {
    if (token.numeric_value_type != CssNumericValueType::kInteger ||
        token.numeric_value < 0 || token.numeric_value >= 1000000) {
      return nullptr;
    }
    // Such as 112233 or 0001FF, whose zeros the number has lost.
    digits = base::NumberToString16(static_cast<int>(token.numeric_value));
    if (token.type == CssTokenType::kDimension) {
      digits += token.value;
    }
    if (digits.size() < 6) {
      digits.insert(0, 6 - digits.size(), u'0');
    }
  } else if (token.type == CssTokenType::kIdent) {
    digits = token.value;
  }
  Color color;
  if ((digits.size() != 3 && digits.size() != 6) ||
      !Color::ParseHexColor(digits, context.features(), color)) {
    return nullptr;
  }
  stream.ConsumeIncludingWhitespace();
  return base::MakeRefCounted<CssColor>(color);
}

}  // namespace

scoped_refptr<const CssValue> ConsumeLightDark(
    CssTokenStream& stream,
    base::FunctionRef<scoped_refptr<const CssValue>()> consume_value) {
  if (stream.Peek().FunctionId() != CssValueId::kLightDark) {
    return nullptr;
  }
  scoped_refptr<const CssValue> light;
  scoped_refptr<const CssValue> dark;
  {
    CssTokenStream::RestoringBlockGuard guard(stream);
    stream.ConsumeWhitespace();
    light = consume_value();
    if (!light || !ConsumeCommaIncludingWhitespace(stream)) {
      return nullptr;
    }
    dark = consume_value();
    if (!dark || !guard.Release()) {
      return nullptr;
    }
  }
  stream.ConsumeWhitespace();
  return base::MakeRefCounted<CssLightDarkValuePair>(std::move(light),
                                                     std::move(dark));
}

std::optional<ColorInterpolationSpace> ConsumeColorInterpolationSpace(
    CssTokenStream& stream,
    const CssParserContext& context) {
  const std::optional<Color::ColorSpace> color_space =
      InterpolationSpaceOf(stream.Peek().Id(), context.features());
  if (!color_space) {
    return std::nullopt;
  }
  stream.ConsumeIncludingWhitespace();
  ColorInterpolationSpace result = {.color_space = *color_space};
  if (Color::ColorSpaceHasHue(*color_space)) {
    if (const std::optional<Color::HueInterpolationMethod> method =
            HueInterpolationOf(stream.Peek().Id())) {
      stream.ConsumeIncludingWhitespace();
      if (!ConsumeIdent<CssValueId::kHue>(stream)) {
        return std::nullopt;
      }
      result.hue_interpolation = *method;
    }
  }
  return result;
}

bool IsAllowedColorValue(const CssValue* value, AllowedColors allowed_colors) {
  const auto* primitive = DynamicTo<CssPrimitiveValue>(value);
  return !primitive || allowed_colors == AllowedColors::kAll ||
         (!primitive->IsElementDependent() && !primitive->HasRandomFunctions());
}

scoped_refptr<const CssValue> ConsumeColor(CssTokenStream& stream,
                                           const CssParserContext& context,
                                           CssParserLocalContext& local_context,
                                           AllowedColors allowed_colors) {
  switch (stream.Peek().type) {
    case CssTokenType::kIdent:
      return ConsumeColorKeyword(stream, context, allowed_colors);
    case CssTokenType::kHash:
      return ConsumeHexColor(stream, context);
    case CssTokenType::kFunction:
      break;
    default:
      return nullptr;
  }
  switch (stream.Peek().FunctionId()) {
    case CssValueId::kColorMix:
      return ConsumeColorMixFunction(stream, context, local_context,
                                     allowed_colors);
    case CssValueId::kContrastColor:
      return ConsumeContrastColorFunction(stream, context, local_context,
                                          allowed_colors);
    case CssValueId::kLightDark:
      return allowed_colors == AllowedColors::kAll
                 ? ConsumeLightDark(stream,
                                    [&] {
                                      return ConsumeColor(stream, context,
                                                          local_context);
                                    })
                 : nullptr;
    case CssValueId::kAlpha:
      if (!context.features().IsEnabled(
              bindings::RuntimeFeature::kCSSAlphaColorFunction)) {
        return nullptr;
      }
      return ColorFunctionParser(context, local_context, allowed_colors)
          .ConsumeRelativeAlphaFunction(stream);
    default:
      return ColorFunctionParser(context, local_context, allowed_colors)
          .ConsumeFunctionalSyntaxColor(stream);
  }
}

scoped_refptr<const CssValue> ConsumeColorMaybeQuirky(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (scoped_refptr<const CssValue> color =
          ConsumeColor(stream, context, local_context)) {
    return color;
  }
  return IsQuirksModeBehavior(context.mode())
             ? ConsumeQuirkyHexColor(stream, context)
             : nullptr;
}

scoped_refptr<const CssValue> ConsumeAutoOrColor(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kAuto) {
    return ConsumeIdent(stream);
  }
  return ConsumeColor(stream, context, local_context);
}

scoped_refptr<const CssValue> ConsumeSVGPaint(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (scoped_refptr<const CssValue> keyword =
          ConsumeIdent<CssValueId::kNone, CssValueId::kContextFill,
                       CssValueId::kContextStroke>(stream)) {
    return keyword;
  }
  scoped_refptr<const CssValue> url = ConsumeUrl(stream, context);
  if (!url) {
    return ConsumeColor(stream, context, local_context);
  }
  scoped_refptr<const CssValue> fallback =
      ConsumeIdent<CssValueId::kNone>(stream);
  if (!fallback) {
    fallback = ConsumeColor(stream, context, local_context);
  }
  if (!fallback) {
    return url;
  }
  return base::MakeRefCounted<CssValueList>(
      CssValueList::Separator::kSpace,
      CssValueList::Values{std::move(url), std::move(fallback)});
}

}  // namespace mitto::css_parsing_utils
