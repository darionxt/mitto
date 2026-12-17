// Copyright 2022 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2013 Google Inc. All rights reserved.
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/style/color_resolution.h"

#include <algorithm>
#include <array>
#include <optional>
#include <utility>

#include "base/memory/scoped_refptr.h"
#include "base/notreached.h"
#include "mitto/css/color.h"
#include "mitto/css/css_color_function_parser.h"
#include "mitto/css/css_color_values.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_value.h"
#include "mitto/style/calculation_expression_node.h"
#include "mitto/style/calculation_value.h"
#include "mitto/style/css_length_conversion.h"
#include "mitto/style/css_to_length_conversion_data.h"

namespace mitto {

namespace {

StyleColor ResolveColorValueImpl(const CssValue& value,
                                 const ColorContext& context);

const CssValue& ResolveLightDarkPair(const CssLightDarkValuePair& pair,
                                     const ColorContext& context) {
  return context.is_dark ? pair.Dark() : pair.Light();
}

bool IsSystemColorIncludingDeprecated(CssValueId keyword) {
  return (keyword >= CssValueId::kActiveborder &&
          keyword <= CssValueId::kWindowtext) ||
         keyword == CssValueId::kMenu;
}

StyleColor ResolveKeyword(CssValueId keyword, const ColorContext& context) {
  switch (keyword) {
    case CssValueId::kCurrentcolor:
      return StyleColor::CurrentColor();
    case CssValueId::kInternalQuirkInherit:
      return StyleColor(context.text_link_colors.TextColor(context.is_dark));
    // As of a link that was not visited: no script may see the other color.
    case CssValueId::kWebkitLink:
      return StyleColor(context.text_link_colors.LinkColor(context.is_dark));
    case CssValueId::kWebkitActivelink:
      return StyleColor(
          context.text_link_colors.ActiveLinkColor(context.is_dark));
    case CssValueId::kWebkitFocusRingColor:
      return StyleColor(FocusRingColor(context.is_dark));
    default:
      break;
  }
  if (const NamedColor* named_color = FindColor(CssValueName(keyword))) {
    return StyleColor(Color::FromRGBA32(named_color->argb_value));
  }
  const Color color =
      SystemColor(keyword, context.is_dark, context.contrast_theme);
  return IsSystemColorIncludingDeprecated(keyword) ? StyleColor(color, keyword)
                                                   : StyleColor(color);
}

// How far the result of a color-mix() is from its first color to the second,
// and what its alpha is multiplied by.
struct NormalizedPercentages {
  double mix_amount;
  double alpha_multiplier;
};

NormalizedPercentages NormalizePercentages(
    const CssColorMixValue& value,
    const CssToLengthConversionData& resolver) {
  const CssPrimitiveValue* percentage1 = value.First().percentage.get();
  const CssPrimitiveValue* percentage2 = value.Second().percentage.get();
  const auto fraction = [&](const CssPrimitiveValue& percentage) {
    return std::clamp(ComputePercentage(percentage, resolver), 0.0, 100.0) /
           100.0;
  };
  double p1 = percentage1 ? fraction(*percentage1) : 0.5;
  double p2 = percentage2 ? fraction(*percentage2) : 0.5;
  if (percentage1 && !percentage2) {
    p2 = 1.0 - p1;
  } else if (percentage2 && !percentage1) {
    p1 = 1.0 - p2;
  }
  const double sum = p1 + p2;
  // https://www.w3.org/TR/css-color-5/#color-mix-result
  // https://github.com/w3c/csswg-drafts/issues/14013
  if (sum == 0.0) {
    return {.mix_amount = 0.5, .alpha_multiplier = 0.0};
  }
  return {.mix_amount = p2 / sum, .alpha_multiplier = std::min(sum, 1.0)};
}

StyleColor ResolveColorMix(const CssColorMixValue& value,
                           const ColorContext& context) {
  const StyleColor color1 =
      ResolveColorValueImpl(*value.First().color, context);
  const StyleColor color2 =
      ResolveColorValueImpl(*value.Second().color, context);
  const NormalizedPercentages percentages =
      NormalizePercentages(value, context.length_resolver);
  const StyleColor mix = StyleColor::ColorMix(
      value.ColorInterpolationSpace(), value.HueInterpolationMethod(), color1,
      color2, percentages.mix_amount, percentages.alpha_multiplier);
  // https://drafts.csswg.org/css-color-5/#resolving-mix
  return color1.IsAbsoluteColor() && color2.IsAbsoluteColor()
             ? StyleColor(mix.Resolve(Color()))
             : mix;
}

StyleColor::Channel ColorChannelKeywordValue(CssValueId keyword) {
  return CalculationValue::Create(
      base::MakeRefCounted<CalculationColorChannelNode>(
          ConvertColorChannelKeyword(keyword)),
      Length::ValueRange::kAll);
}

// ResolveColorChannel() of style_color.cc.
StyleColor::Channel ConvertRelativeColorChannel(
    const CssValue& value,
    const CssToLengthConversionData& resolver) {
  if (const auto* literal = DynamicTo<CssNumericLiteralValue>(&value)) {
    PixelsAndPercent sum;
    if (literal->IsAngle()) {
      sum.pixels = ComputeDegrees(*literal, resolver);
      sum.has_explicit_pixels = true;
    } else if (literal->IsPercentage()) {
      sum.percent = literal->DoubleValue();
      sum.has_explicit_percent = true;
    } else {
      sum.pixels = literal->DoubleValue();
      sum.has_explicit_pixels = true;
    }
    return base::MakeRefCounted<CalculationValue>(sum,
                                                  Length::ValueRange::kAll);
  }
  if (const auto* keyword = DynamicTo<CssIdentifierValue>(&value)) {
    return keyword->value_id() == CssValueId::kNone
               ? nullptr
               : ColorChannelKeywordValue(keyword->value_id());
  }
  // A number there must not be zoomed as the pixels it counts as.
  return ConvertToCalculationValue(To<CssMathFunctionValue>(value),
                                   resolver.Unzoomed());
}

std::optional<StyleColor::Channel> ConvertRelativeAlpha(
    const CssValue* alpha,
    const CssToLengthConversionData& resolver) {
  return alpha
             ? std::make_optional(ConvertRelativeColorChannel(*alpha, resolver))
             : std::nullopt;
}

StyleColor ResolveRelativeColor(const CssRelativeColorValue& value,
                                const ColorContext& context) {
  const StyleColor origin_color =
      ResolveColorValueImpl(value.OriginColor(), context);
  const CssToLengthConversionData& resolver = context.length_resolver;
  const StyleColor color = StyleColor::RelativeColor(
      origin_color, value.ColorInterpolationSpace(),
      {ConvertRelativeColorChannel(*value.Channels()[0], resolver),
       ConvertRelativeColorChannel(*value.Channels()[1], resolver),
       ConvertRelativeColorChannel(*value.Channels()[2], resolver)},
      ConvertRelativeAlpha(value.Alpha(), resolver));
  // https://drafts.csswg.org/css-color-5/#resolving-rcs
  return origin_color.IsAbsoluteColor() ? StyleColor(color.Resolve(Color()))
                                        : color;
}

StyleColor ResolveAlphaColor(const CssAlphaColorValue& value,
                             const ColorContext& context) {
  const StyleColor origin_color =
      ResolveColorValueImpl(value.OriginColor(), context);
  const StyleColor color = StyleColor::AlphaColor(
      origin_color,
      ConvertRelativeAlpha(value.Alpha(), context.length_resolver));
  return origin_color.IsAbsoluteColor() ? StyleColor(color.Resolve(Color()))
                                        : color;
}

StyleColor ResolveContrastColor(const CssContrastColorValue& value,
                                const ColorContext& context) {
  const StyleColor inner_color =
      ResolveColorValueImpl(value.InnerColor(), context);
  const StyleColor color = StyleColor::ContrastColor(inner_color);
  return inner_color.IsAbsoluteColor() ? StyleColor(color.Resolve(Color()))
                                       : color;
}

// The channel of a color function without from, whose 100% is
// `percentage_base`.
double ResolveColorChannel(const CssPrimitiveValue& value,
                           double percentage_base,
                           const CssToLengthConversionData& resolver) {
  if (value.IsAngle()) {
    return ComputeDegrees(value, resolver);
  }
  const double number = ComputeNumber(value, resolver);
  return value.IsPercentage() ? number * percentage_base : number;
}

Color ResolveUnresolvedColor(const CssUnresolvedColorValue& value,
                             const CssToLengthConversionData& resolver) {
  const std::array<double, 3> percentages =
      ColorFunctionParser::ChannelPercentages(value.ColorSpace());
  std::array<std::optional<double>, 3> channels;
  for (size_t i = 0; i < channels.size(); ++i) {
    if (const auto& channel = value.Channels()[i]) {
      channels[i] = ResolveColorChannel(*channel, percentages[i], resolver);
    }
  }
  std::optional<double> alpha;
  if (value.Alpha()) {
    alpha = std::clamp(ResolveColorChannel(*value.Alpha(),
                                           /*percentage_base=*/1.0, resolver),
                       0.0, 1.0);
  }
  ColorFunctionParser::MakePerColorSpaceAdjustments(
      /*is_relative_color=*/false, /*is_legacy_syntax=*/false,
      value.ColorSpace(), channels, alpha);
  return Color::FromColorSpace(value.ColorSpace(), channels[0], channels[1],
                               channels[2], alpha);
}

StyleColor ResolveColorValueImpl(const CssValue& value,
                                 const ColorContext& context) {
  if (const auto* color_value = DynamicTo<CssColor>(&value)) {
    Color color = color_value->Value();
    color.ResolveNonFiniteValues();
    return StyleColor(color);
  }
  if (const auto* keyword = DynamicTo<CssIdentifierValue>(&value)) {
    return ResolveKeyword(keyword->value_id(), context);
  }
  if (const auto* mix = DynamicTo<CssColorMixValue>(&value)) {
    return ResolveColorMix(*mix, context);
  }
  if (const auto* relative_color = DynamicTo<CssRelativeColorValue>(&value)) {
    return ResolveRelativeColor(*relative_color, context);
  }
  if (const auto* contrast_color = DynamicTo<CssContrastColorValue>(&value)) {
    return ResolveContrastColor(*contrast_color, context);
  }
  if (const auto* alpha_color = DynamicTo<CssAlphaColorValue>(&value)) {
    return ResolveAlphaColor(*alpha_color, context);
  }
  if (const auto* unresolved_color =
          DynamicTo<CssUnresolvedColorValue>(&value)) {
    return StyleColor(
        ResolveUnresolvedColor(*unresolved_color, context.length_resolver));
  }
  return ResolveColorValueImpl(
      ResolveLightDarkPair(To<CssLightDarkValuePair>(value), context), context);
}

bool ShouldConvertLegacyColorSpaceToSrgb(const CssValue& value) {
  return value.type() == CssValue::Type::kRelativeColor ||
         value.type() == CssValue::Type::kAlphaColor ||
         value.type() == CssValue::Type::kColorMix;
}

}  // namespace

StyleColor ResolveColorValue(const CssValue& value,
                             const ColorContext& context) {
  // What a color converts to goes through light-dark().
  if (const auto* pair = DynamicTo<CssLightDarkValuePair>(&value)) {
    return ResolveColorValue(ResolveLightDarkPair(*pair, context), context);
  }
  StyleColor result = ResolveColorValueImpl(value, context);
  if (!ShouldConvertLegacyColorSpaceToSrgb(value) ||
      !result.IsAbsoluteColor()) {
    return result;
  }
  Color color = result.GetColor();
  if (!color.IsLegacy()) {
    return result;
  }
  // The components of rgb() that are missing are the same in color(srgb), but
  // not those of the other legacy functions.
  color.ConvertToColorSpace(
      Color::ColorSpace::kSRGB,
      /*resolve_missing_components=*/color.GetColorSpace() !=
          Color::ColorSpace::kSRGBLegacy);
  return StyleColor(color);
}

}  // namespace mitto
