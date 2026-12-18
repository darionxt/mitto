// Copyright 2023 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/properties/css_color_function_parser.cc
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.cc
// Upstream: third_party/blink/renderer/core/css/color_function.h

#include "mitto/css/css_color_function_parser.h"

#include <math.h>

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <limits>
#include <utility>

#include "base/notreached.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/css/css_color_parsing.h"
#include "mitto/css/css_color_values.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_token_stream.h"

namespace mitto {

using css_parsing_utils::AllowedColors;
using css_parsing_utils::ConsumeColor;
using css_parsing_utils::ConsumeCommaIncludingWhitespace;
using css_parsing_utils::ConsumeIdent;
using css_parsing_utils::ConsumeSlashIncludingWhitespace;

namespace {

using ChannelType = ColorFunctionParser::ChannelType;

// ColorFunction::Metadata's channel_percentage of a hue.
constexpr double kPercentNotApplicable =
    std::numeric_limits<double>::quiet_NaN();

// https://www.w3.org/TR/css-color-4/#typedef-color-function
bool IsValidColorFunction(CssValueId id) {
  switch (id) {
    case CssValueId::kRgb:
    case CssValueId::kRgba:
    case CssValueId::kHsl:
    case CssValueId::kHsla:
    case CssValueId::kHwb:
    case CssValueId::kLab:
    case CssValueId::kLch:
    case CssValueId::kOklab:
    case CssValueId::kOklch:
    case CssValueId::kColor:
      return true;
    default:
      return false;
  }
}

Color::ColorSpace ColorSpaceFromFunctionName(CssValueId id) {
  switch (id) {
    case CssValueId::kRgb:
    case CssValueId::kRgba:
      return Color::ColorSpace::kSRGBLegacy;
    case CssValueId::kHsl:
    case CssValueId::kHsla:
      return Color::ColorSpace::kHSL;
    case CssValueId::kHwb:
      return Color::ColorSpace::kHWB;
    case CssValueId::kLab:
      return Color::ColorSpace::kLab;
    case CssValueId::kOklab:
      return Color::ColorSpace::kOklab;
    case CssValueId::kLch:
      return Color::ColorSpace::kLch;
    case CssValueId::kOklch:
      return Color::ColorSpace::kOklch;
    default:
      return Color::ColorSpace::kNone;
  }
}

// https://www.w3.org/TR/css-color-4/#color-function
Color::ColorSpace ColorSpaceFromColorSpaceArgument(
    CssValueId id,
    const bindings::RuntimeFeatureSet& features) {
  switch (id) {
    case CssValueId::kSRGB:
      return Color::ColorSpace::kSRGB;
    case CssValueId::kRec2020:
      return Color::ColorSpace::kRec2020;
    case CssValueId::kRec2100Linear:
      return features.IsEnabled(
                 bindings::RuntimeFeature::kColorSpaceRec2100Linear)
                 ? Color::ColorSpace::kRec2100Linear
                 : Color::ColorSpace::kNone;
    case CssValueId::kSRGBLinear:
      return Color::ColorSpace::kSRGBLinear;
    case CssValueId::kDisplayP3:
      return Color::ColorSpace::kDisplayP3;
    case CssValueId::kDisplayP3Linear:
      return features.IsEnabled(
                 bindings::RuntimeFeature::kColorSpaceDisplayP3Linear)
                 ? Color::ColorSpace::kDisplayP3Linear
                 : Color::ColorSpace::kNone;
    case CssValueId::kA98Rgb:
      return Color::ColorSpace::kA98RGB;
    case CssValueId::kProphotoRgb:
      return Color::ColorSpace::kProPhotoRGB;
    case CssValueId::kXyzD50:
      return Color::ColorSpace::kXYZD50;
    case CssValueId::kXyz:
    case CssValueId::kXyzD65:
      return Color::ColorSpace::kXYZD65;
    default:
      return Color::ColorSpace::kNone;
  }
}

bool ColorChannelIsHue(Color::ColorSpace color_space, int channel) {
  if (color_space == Color::ColorSpace::kHSL ||
      color_space == Color::ColorSpace::kHWB) {
    if (channel == 0) {
      return true;
    }
  }
  if (color_space == Color::ColorSpace::kLch ||
      color_space == Color::ColorSpace::kOklch) {
    if (channel == 2) {
      return true;
    }
  }
  return false;
}

// A channel of a relative color, as the name of one of the origin color's or a
// math function with them, such as the calc() of
// "color(from magenta srgb calc(r / 2) 0 0)".
scoped_refptr<const CssValue> ConsumeRelativeColorChannel(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    const CssColorChannelMap& channel_names,
    std::initializer_list<CssCalcCategory> expected_categories) {
  if (stream.Peek().type == CssTokenType::kFunction) {
    const CssTokenStream::State savepoint = stream.Save();
    std::optional<CssMathFunction> math = CssMathFunction::Consume(
        stream, context, local_context, CssValueRange::kAll,
        {.allow_percent = true, .color_channels = &channel_names});
    if (!math ||
        !std::ranges::contains(expected_categories, math->Category())) {
      stream.Restore(savepoint);
      return nullptr;
    }
    return base::MakeRefCounted<CssMathFunctionValue>(*std::move(math));
  }
  return channel_names.contains(stream.Peek().Id()) ? ConsumeIdent(stream)
                                                    : nullptr;
}

// A channel's number, which may be the only thing in a calc().
struct Literal {
  double value;
  CssUnit unit;

  // Finite, as a computed value is.
  double Clamped() const {
    return isnan(value)
               ? 0
               : std::clamp(value, std::numeric_limits<double>::lowest(),
                            std::numeric_limits<double>::max());
  }
};

std::optional<Literal> LiteralOf(const CssValue& value) {
  if (const auto* literal = DynamicTo<CssNumericLiteralValue>(&value)) {
    return Literal(literal->DoubleValue(), literal->unit());
  }
  const auto* math = DynamicTo<CssMathFunctionValue>(&value);
  if (math && math->function().root().kind == CssMathNode::Kind::kLiteral) {
    const CssMathNode& root = math->function().root();
    return Literal(root.value, root.unit);
  }
  return std::nullopt;
}

bool ChannelIsResolvable(const CssValue& channel,
                         Color::ColorSpace color_space) {
  if (IsA<CssIdentifierValue>(channel) ||
      IsA<CssNumericLiteralValue>(channel)) {
    return true;
  }
  // Lab/OkLab/Lch/OkLch preserve calc().
  if (Color::IsLightnessFirstComponent(color_space)) {
    return false;
  }
  return LiteralOf(channel).has_value();
}

double ResolveColorChannelForNumericLiteral(const Literal& literal,
                                            ChannelType channel_type,
                                            double percentage_base) {
  switch (channel_type) {
    case ChannelType::kNumber:
      return literal.value * ConversionToCanonicalUnits(literal.unit);
    case ChannelType::kPercentage:
      return (literal.Clamped() / 100.0) * percentage_base;
    case ChannelType::kRelative:
    case ChannelType::kNone:
      NOTREACHED();
  }
}

double ResolveAlphaForNumericLiteral(const Literal& literal,
                                     ChannelType channel_type) {
  switch (channel_type) {
    case ChannelType::kNumber:
      return std::clamp(literal.Clamped(), 0.0, 1.0);
    case ChannelType::kPercentage:
      return std::clamp(literal.Clamped() / 100.0, 0.0, 1.0);
    case ChannelType::kRelative:
    case ChannelType::kNone:
      NOTREACHED();
  }
}

// A channel as the color holds it, infinite where a float cannot hold it.
std::optional<float> ToFloat(const std::optional<double>& channel) {
  return channel ? std::optional<float>(base::saturated_cast<float>(*channel))
                 : std::nullopt;
}

// The value of a channel of an unresolved color, null for none.
scoped_refptr<const CssPrimitiveValue> PrimitiveOrNull(
    const scoped_refptr<const CssValue>& value) {
  return DynamicTo<CssPrimitiveValue>(value);
}

}  // namespace

ColorFunctionParser::ColorFunctionParser(const CssParserContext& context,
                                         CssParserLocalContext& local_context,
                                         AllowedColors allowed_colors)
    : context_(context),
      local_context_(local_context),
      allowed_colors_(allowed_colors) {}

ColorFunctionParser::~ColorFunctionParser() = default;

bool ColorFunctionParser::ConsumeColorSpaceAndOriginColor(
    CssTokenStream& stream,
    CssValueId function_id) {
  // [from <color>]?
  if (ConsumeIdent<CssValueId::kFrom>(stream)) {
    origin_color_ =
        ConsumeColor(stream, context_, local_context_, allowed_colors_);
    if (!origin_color_) {
      return false;
    }
  }

  // Get the color space. This will either be the name of the function, or it
  // will be the first argument of the "color" function.
  if (function_id == CssValueId::kColor) {
    // <predefined-rgb> | <xyz-space>
    if (stream.Peek().type != CssTokenType::kIdent) {
      return false;
    }
    color_space_ = ColorSpaceFromColorSpaceArgument(
        stream.ConsumeIncludingWhitespace().Id(), context_.features());
    if (color_space_ == Color::ColorSpace::kNone) {
      return false;
    }
  } else {
    color_space_ = ColorSpaceFromFunctionName(function_id);
  }

  if (IsRelativeColor()) {
    // The valid channel names, which the parser of the rest needs.
    for (const CssValueId name :
         ColorFunctionParser::ChannelNames(color_space_)) {
      channel_names_.emplace(name, std::nullopt);
    }
    channel_names_.emplace(CssValueId::kAlpha, std::nullopt);
  }
  return true;
}

bool ColorFunctionParser::ConsumeChannel(CssTokenStream& stream, int index) {
  Channel& channel = channels_[index];
  if ((channel.value = ConsumeIdent<CssValueId::kNone>(stream))) {
    channel.type = ChannelType::kNone;
    return true;
  }

  if (ColorChannelIsHue(color_space_, index)) {
    if ((channel.value = css_parsing_utils::ConsumeAngle(stream, context_,
                                                         local_context_)) ||
        (channel.value = css_parsing_utils::ConsumeNumber(
             stream, context_, local_context_, CssValueRange::kAll))) {
      channel.type = ChannelType::kNumber;
    } else if (IsRelativeColor() &&
               (channel.value = ConsumeRelativeColorChannel(
                    stream, context_, local_context_, channel_names_,
                    {CssCalcCategory::kNumber, CssCalcCategory::kAngle}))) {
      channel.type = ChannelType::kRelative;
    }
  } else if ((channel.value = css_parsing_utils::ConsumeNumber(
                  stream, context_, local_context_, CssValueRange::kAll))) {
    channel.type = ChannelType::kNumber;
  } else if ((channel.value = css_parsing_utils::ConsumePercent(
                  stream, context_, local_context_, CssValueRange::kAll))) {
    channel.type = ChannelType::kPercentage;
  } else if (IsRelativeColor() &&
             (channel.value = ConsumeRelativeColorChannel(
                  stream, context_, local_context_, channel_names_,
                  {CssCalcCategory::kNumber, CssCalcCategory::kPercent}))) {
    channel.type = ChannelType::kRelative;
  }
  // Missing components should not parse.
  return channel.value && css_parsing_utils::IsAllowedColorValue(
                              channel.value.get(), allowed_colors_);
}

bool ColorFunctionParser::ConsumeAlpha(CssTokenStream& stream) {
  Channel alpha;
  if ((alpha.value = css_parsing_utils::ConsumeNumber(
           stream, context_, local_context_, CssValueRange::kAll))) {
    alpha.type = ChannelType::kNumber;
  } else if ((alpha.value = css_parsing_utils::ConsumePercent(
                  stream, context_, local_context_, CssValueRange::kAll))) {
    alpha.type = ChannelType::kPercentage;
  } else if ((alpha.value = ConsumeIdent<CssValueId::kNone>(stream))) {
    alpha.type = ChannelType::kNone;
  } else if (IsRelativeColor() &&
             (alpha.value = ConsumeRelativeColorChannel(
                  stream, context_, local_context_, channel_names_,
                  {CssCalcCategory::kNumber, CssCalcCategory::kPercent}))) {
    alpha.type = ChannelType::kRelative;
  } else {
    return false;
  }
  alpha_ = std::move(alpha);
  return css_parsing_utils::IsAllowedColorValue(alpha_->value.get(),
                                                allowed_colors_);
}

// static
std::array<double, 3> ColorFunctionParser::ChannelPercentages(
    Color::ColorSpace color_space) {
  switch (color_space) {
    // rgb(); percentage mapping: r,g,b=255
    case Color::ColorSpace::kSRGBLegacy:
      return {255, 255, 255};
    // color(... <predefined-rgb-params> ...); percentage mapping: r,g,b=1
    case Color::ColorSpace::kSRGB:
    case Color::ColorSpace::kSRGBLinear:
    case Color::ColorSpace::kDisplayP3:
    case Color::ColorSpace::kDisplayP3Linear:
    case Color::ColorSpace::kA98RGB:
    case Color::ColorSpace::kProPhotoRGB:
    case Color::ColorSpace::kRec2020:
    case Color::ColorSpace::kRec2100Linear:
    // color(... <xyz-params> ...); percentage mapping: x,y,z=1
    case Color::ColorSpace::kXYZD50:
    case Color::ColorSpace::kXYZD65:
      return {1, 1, 1};
    // lab(); percentage mapping: l=100 a,b=125
    case Color::ColorSpace::kLab:
      return {100, 125, 125};
    // oklab(); percentage mapping: l=1 a,b=0.4
    case Color::ColorSpace::kOklab:
      return {1, 0.4, 0.4};
    // lch(); percentage mapping: l=100 c=150 h=n/a
    case Color::ColorSpace::kLch:
      return {100, 150, kPercentNotApplicable};
    // oklch(); percentage mapping: l=1 c=0.4 h=n/a
    case Color::ColorSpace::kOklch:
      return {1, 0.4, kPercentNotApplicable};
    // hsl(); percentage mapping: h=n/a s,l=100
    case Color::ColorSpace::kHSL:
    // hwb(); percentage mapping: h=n/a w,b=100
    case Color::ColorSpace::kHWB:
      return {kPercentNotApplicable, 100, 100};
    case Color::ColorSpace::kNone:
      NOTREACHED();
  }
}

// static
std::array<CssValueId, 3> ColorFunctionParser::ChannelNames(
    Color::ColorSpace color_space) {
  switch (color_space) {
    case Color::ColorSpace::kSRGBLegacy:
    case Color::ColorSpace::kSRGB:
    case Color::ColorSpace::kSRGBLinear:
    case Color::ColorSpace::kDisplayP3:
    case Color::ColorSpace::kDisplayP3Linear:
    case Color::ColorSpace::kA98RGB:
    case Color::ColorSpace::kProPhotoRGB:
    case Color::ColorSpace::kRec2020:
    case Color::ColorSpace::kRec2100Linear:
      return {CssValueId::kR, CssValueId::kG, CssValueId::kB};
    case Color::ColorSpace::kXYZD50:
    case Color::ColorSpace::kXYZD65:
      return {CssValueId::kX, CssValueId::kY, CssValueId::kZ};
    case Color::ColorSpace::kLab:
    case Color::ColorSpace::kOklab:
      return {CssValueId::kL, CssValueId::kA, CssValueId::kB};
    case Color::ColorSpace::kLch:
    case Color::ColorSpace::kOklch:
      return {CssValueId::kL, CssValueId::kC, CssValueId::kH};
    case Color::ColorSpace::kHSL:
      return {CssValueId::kH, CssValueId::kS, CssValueId::kL};
    case Color::ColorSpace::kHWB:
      return {CssValueId::kH, CssValueId::kW, CssValueId::kB};
    case Color::ColorSpace::kNone:
      NOTREACHED();
  }
}

void ColorFunctionParser::MakePerColorSpaceAdjustments(
    bool is_relative_color,
    bool is_legacy_syntax,
    Color::ColorSpace color_space,
    std::array<std::optional<double>, 3>& channels,
    std::optional<double>& alpha) {
  for (int i = 0; i < 3; i++) {
    if (channels[i].has_value() && ColorChannelIsHue(color_space, i)) {
      // Non-finite values should be clamped to the range [0, 360].
      // Since 0 = 360 in this case, they can all simply become zero.
      if (!isfinite(channels[i].value())) {
        channels[i] = 0.0;
      }

      // Wrap hue to be in the range [0, 360].
      channels[i].value() =
          fmod(fmod(channels[i].value(), 360.0) + 360.0, 360.0);
    }
  }

  if (color_space == Color::ColorSpace::kSRGBLegacy) {
    for (int i = 0; i < 3; i++) {
      if (!channels[i].has_value()) {
        continue;
      }
      if (!isfinite(channels[i].value())) {
        channels[i].value() = channels[i].value() > 0 ? 255.0 : 0;
      } else if (!is_relative_color) {
        // Clamp to [0, 1] range, but allow out-of-gamut relative colors.
        channels[i].value() = std::clamp(channels[i].value(), 0.0, 255.0);
      }
    }
    // TODO(crbug.com/1399566): There are many code paths that still compress
    // alpha to be an 8-bit integer. If it is not explicitly compressed here,
    // tests will fail due to some paths doing this compression and others not.
    // See compositing/background-color/background-color-alpha.html for example.
    // Ideally we would allow alpha to be any float value, but we have to clean
    // up all spots where this compression happens before this is possible.
    if (is_legacy_syntax && alpha.has_value()) {
      alpha = round(alpha.value() * 255.0) / 255.0;
    }
  }

  if (color_space == Color::ColorSpace::kHSL ||
      color_space == Color::ColorSpace::kHWB) {
    for (int i : {1, 2}) {
      // Raw numbers are interpreted as percentages in these color spaces.
      if (channels[i].has_value()) {
        double val = channels[i].value() / 100.0;

        if (is_legacy_syntax) {
          val = std::clamp(val, 0.0, 1.0);
        } else if (!is_relative_color) {
          // In absolute colors, S/L/W/B are non-negative.
          val = std::max(0.0, val);
        }
        // Relative colors preserve out-of-gamut values for use in calculations.

        channels[i] = val;
      }
    }
  }
}

bool ColorFunctionParser::LegacyChannelTypesAreValid() const {
  const auto is_none = [](const Channel& channel) {
    return channel.type == ChannelType::kNone;
  };
  // "None" is not a part of the legacy syntax.
  if (std::ranges::any_of(channels_, is_none) || (alpha_ && is_none(*alpha_))) {
    return false;
  }
  switch (color_space_) {
    case Color::ColorSpace::kSRGBLegacy:
      // Legacy rgb() syntax needs percentage consistency.
      return channels_[0].type == channels_[1].type &&
             channels_[1].type == channels_[2].type;
    case Color::ColorSpace::kHSL:
      // Legacy hsl() syntax needs percentages for S and L.
      return channels_[1].type == ChannelType::kPercentage &&
             channels_[2].type == ChannelType::kPercentage;
    default:
      return false;
  }
}

bool ColorFunctionParser::AllChannelsAreResolvable() const {
  return std::ranges::all_of(channels_,
                             [this](const Channel& channel) {
                               return ChannelIsResolvable(*channel.value,
                                                          color_space_);
                             }) &&
         (!alpha_ || ChannelIsResolvable(*alpha_->value, color_space_));
}

Color ColorFunctionParser::ResolveColor(bool is_legacy_syntax) const {
  const std::array<double, 3> percentages =
      ColorFunctionParser::ChannelPercentages(color_space_);
  std::array<std::optional<double>, 3> channels;
  for (int i = 0; i < 3; i++) {
    if (channels_[i].type != ChannelType::kNone) {
      channels[i] = ResolveColorChannelForNumericLiteral(
          *LiteralOf(*channels_[i].value), channels_[i].type, percentages[i]);
    }
  }
  std::optional<double> alpha = 1.0;
  if (alpha_) {
    alpha = alpha_->type == ChannelType::kNone
                ? std::nullopt
                : std::optional<double>(ResolveAlphaForNumericLiteral(
                      *LiteralOf(*alpha_->value), alpha_->type));
  }
  MakePerColorSpaceAdjustments(/*is_relative_color=*/false, is_legacy_syntax,
                               color_space_, channels, alpha);
  return Color::FromColorSpace(color_space_, ToFloat(channels[0]),
                               ToFloat(channels[1]), ToFloat(channels[2]),
                               ToFloat(alpha));
}

scoped_refptr<const CssValue> ColorFunctionParser::ConsumeFunctionalSyntaxColor(
    CssTokenStream& stream) {
  const CssValueId function_id = stream.Peek().FunctionId();
  if (!IsValidColorFunction(function_id)) {
    return nullptr;
  }
  CssParserLocalContext::FunctionLocalContext function_context(function_id,
                                                               local_context_);

  bool is_legacy_syntax = false;
  {
    CssTokenStream::RestoringBlockGuard guard(stream);
    stream.ConsumeWhitespace();
    if (!ConsumeColorSpaceAndOriginColor(stream, function_id)) {
      return nullptr;
    }

    // Parse the three color channel params.
    std::array<bool, 2> separator_is_comma{};
    for (int i = 0; i < 3; i++) {
      if (!ConsumeChannel(stream, i)) {
        return nullptr;
      }
      // Potentially expect a separator after the first and second channel. The
      // separator for a potential alpha channel is handled below.
      if (i < 2) {
        separator_is_comma[i] = ConsumeCommaIncludingWhitespace(stream);
      }
    }

    // Validate that separators are consistent.
    if (separator_is_comma[0] != separator_is_comma[1]) {
      return nullptr;
    }
    // Legacy colors have commas separating their channels. This syntax is
    // incompatible with CSSColor4 features like "none" or alpha with a slash,
    // and relative colors can't use it.
    is_legacy_syntax = separator_is_comma[0];
    if (is_legacy_syntax && IsRelativeColor()) {
      return nullptr;
    }

    // [, <alpha-value>]? or [/ <alpha-value>]?
    const bool has_alpha = is_legacy_syntax
                               ? ConsumeCommaIncludingWhitespace(stream)
                               : ConsumeSlashIncludingWhitespace(stream);
    if (has_alpha && !ConsumeAlpha(stream)) {
      return nullptr;
    }
    if (!stream.AtEnd() ||
        (is_legacy_syntax && !LegacyChannelTypesAreValid()) ||
        !guard.Release()) {
      return nullptr;
    }
  }
  stream.ConsumeWhitespace();

  // For non-relative colors, resolve channel values at parse time.
  // For relative colors, always defer resolution until used-value time.
  if (IsRelativeColor()) {
    return base::MakeRefCounted<CssRelativeColorValue>(
        origin_color_, color_space_,
        std::array<CssRelativeColorValue::Channel, 3>{
            channels_[0].value, channels_[1].value, channels_[2].value},
        alpha_ ? alpha_->value : nullptr);
  }
  if (AllChannelsAreResolvable()) {
    return base::MakeRefCounted<CssColor>(ResolveColor(is_legacy_syntax));
  }
  return base::MakeRefCounted<CssUnresolvedColorValue>(
      color_space_,
      std::array<CssUnresolvedColorValue::Channel, 3>{
          PrimitiveOrNull(channels_[0].value),
          PrimitiveOrNull(channels_[1].value),
          PrimitiveOrNull(channels_[2].value)},
      alpha_ ? PrimitiveOrNull(alpha_->value)
             : CssNumericLiteralValue::Create(1.0, CssUnit::kNumber));
}

scoped_refptr<const CssValue> ColorFunctionParser::ConsumeRelativeAlphaFunction(
    CssTokenStream& stream) {
  CssParserLocalContext::FunctionLocalContext function_context(
      CssValueId::kAlpha, local_context_);
  CssTokenStream::RestoringBlockGuard guard(stream);
  stream.ConsumeWhitespace();
  if (!ConsumeIdent<CssValueId::kFrom>(stream)) {
    return nullptr;
  }
  origin_color_ =
      ConsumeColor(stream, context_, local_context_, allowed_colors_);
  if (!origin_color_) {
    return nullptr;
  }
  if (ConsumeSlashIncludingWhitespace(stream)) {
    channel_names_ = {{CssValueId::kAlpha, std::nullopt}};
    if (!ConsumeAlpha(stream)) {
      return nullptr;
    }
  } else if (context_.features().IsEnabled(
                 bindings::RuntimeFeature::
                     kCSSAlphaColorFunctionRequiresAlpha)) {
    // An explicit alpha is required, even when it is 1.
    return nullptr;
  }
  if (!stream.AtEnd() || !guard.Release()) {
    return nullptr;
  }
  stream.ConsumeWhitespace();
  return base::MakeRefCounted<CssAlphaColorValue>(
      origin_color_, alpha_ ? alpha_->value : nullptr);
}

}  // namespace mitto
