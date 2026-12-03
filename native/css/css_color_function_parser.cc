// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.
//
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.
//
// Copyright 2024 The Chromium Authors Use of this source code is governed by a
// BSD-style license that can be found in the LICENSE file.
//
// Upstream: third_party/blink/renderer/core/css/properties/css_color_function_parser.cc
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.cc
// Upstream: third_party/blink/renderer/core/css/color_function.h

#include "mitto/css/css_color_function_parser.h"

#include <math.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <string_view>

#include "base/check.h"
#include "base/notreached.h"
#include "base/strings/string_util.h"
#include "mitto/css/css_math_expression.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_token_stream.h"

namespace mitto {

namespace {

using ChannelType = ColorFunctionParser::ChannelType;

// ColorFunction::Metadata's channel_percentage: the number that equals 100%
// for each positional channel of a color space.
constexpr double kPercentNotApplicable =
    std::numeric_limits<double>::quiet_NaN();

std::array<double, 3> ChannelPercentages(Color::ColorSpace color_space) {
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

// IsValidColorFunction() and ColorSpaceFromFunctionName(): the color space of
// a color function's name, kSRGB for color(), whose argument names it, and
// kNone for any other function.
std::optional<Color::ColorSpace> ColorSpaceFromFunctionName(
    std::u16string_view name) {
  const std::u16string lower = base::ToLowerASCII(name);
  if (lower == u"rgb" || lower == u"rgba") {
    return Color::ColorSpace::kSRGBLegacy;
  }
  if (lower == u"hsl" || lower == u"hsla") {
    return Color::ColorSpace::kHSL;
  }
  if (lower == u"hwb") {
    return Color::ColorSpace::kHWB;
  }
  if (lower == u"lab") {
    return Color::ColorSpace::kLab;
  }
  if (lower == u"oklab") {
    return Color::ColorSpace::kOklab;
  }
  if (lower == u"lch") {
    return Color::ColorSpace::kLch;
  }
  if (lower == u"oklch") {
    return Color::ColorSpace::kOklch;
  }
  if (lower == u"color") {
    return Color::ColorSpace::kNone;
  }
  return std::nullopt;
}

// https://www.w3.org/TR/css-color-4/#color-function
Color::ColorSpace ColorSpaceFromColorSpaceArgument(std::u16string_view name) {
  const std::u16string lower = base::ToLowerASCII(name);
  if (lower == u"srgb") {
    return Color::ColorSpace::kSRGB;
  }
  if (lower == u"rec2020") {
    return Color::ColorSpace::kRec2020;
  }
  // rec2100-linear is behind ColorSpaceRec2100Linear, which is experimental.
  if (lower == u"srgb-linear") {
    return Color::ColorSpace::kSRGBLinear;
  }
  if (lower == u"display-p3") {
    return Color::ColorSpace::kDisplayP3;
  }
  // ColorSpaceDisplayP3Linear is on in stable.
  if (lower == u"display-p3-linear") {
    return Color::ColorSpace::kDisplayP3Linear;
  }
  if (lower == u"a98-rgb") {
    return Color::ColorSpace::kA98RGB;
  }
  if (lower == u"prophoto-rgb") {
    return Color::ColorSpace::kProPhotoRGB;
  }
  if (lower == u"xyz-d50") {
    return Color::ColorSpace::kXYZD50;
  }
  if (lower == u"xyz" || lower == u"xyz-d65") {
    return Color::ColorSpace::kXYZD65;
  }
  return Color::ColorSpace::kNone;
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

// css_parsing_utils::ConsumeIdent<id>(): the ident `name`, in any case, with
// the whitespace after it.
bool ConsumeIdent(CssTokenStream& stream, std::u16string_view name) {
  const CssToken& token = stream.Peek();
  if (token.type != CssTokenType::kIdent ||
      !base::EqualsCaseInsensitiveASCII(token.value, name)) {
    return false;
  }
  stream.ConsumeIncludingWhitespace();
  return true;
}

bool ConsumeCommaIncludingWhitespace(CssTokenStream& stream) {
  if (stream.Peek().type != CssTokenType::kComma) {
    return false;
  }
  stream.ConsumeIncludingWhitespace();
  return true;
}

bool ConsumeSlashIncludingWhitespace(CssTokenStream& stream) {
  const CssToken& token = stream.Peek();
  if (token.type != CssTokenType::kDelimiter || token.delimiter != '/') {
    return false;
  }
  stream.ConsumeIncludingWhitespace();
  return true;
}

// The value of a math function at the next token whose result is of
// `category`, which it consumes with the whitespace after it, or nullopt,
// consuming nothing, as css_parsing_utils' MathFunctionParser takes one.
std::optional<double> ConsumeMathFunction(CssTokenStream& stream,
                                          CssCalcCategory category) {
  if (stream.Peek().type != CssTokenType::kFunction) {
    return std::nullopt;
  }
  const CssTokenStream::State state = stream.Save();
  std::optional<CssMathFunction> function = CssMathFunction::Consume(
      stream, /*integer=*/false, /*non_negative=*/false);
  if (!function || function->Category() != category) {
    stream.Restore(state);
    return std::nullopt;
  }
  if (!function->GetValueIfKnown()) {
    stream.Restore(state);
    return std::nullopt;
  }
  stream.ConsumeWhitespace();
  // The folded literal's own value, infinite as it may be, which
  // MakePerColorSpaceAdjustments() reads, where GetValueIfKnown() holds it
  // to finite values as a media query does.
  return function->ComputeValueInCanonicalUnit(CssLengthResolver());
}

// css_parsing_utils::ConsumeNumber() with ValueRange::kAll.
bool ConsumeNumber(CssTokenStream& stream, double& value, bool& is_math) {
  const CssToken& token = stream.Peek();
  if (token.type == CssTokenType::kNumber) {
    value = token.numeric_value;
    is_math = false;
    stream.ConsumeIncludingWhitespace();
    return true;
  }
  if (std::optional<double> math =
          ConsumeMathFunction(stream, CssCalcCategory::kNumber)) {
    value = *math;
    is_math = true;
    return true;
  }
  return false;
}

// css_parsing_utils::ConsumePercent() with ValueRange::kAll. Known Gap: no
// math function, which css_math_expression.h has no percentages for.
bool ConsumePercent(CssTokenStream& stream, double& value, bool& is_math) {
  const CssToken& token = stream.Peek();
  if (token.type != CssTokenType::kPercentage) {
    return false;
  }
  value = token.numeric_value;
  is_math = false;
  stream.ConsumeIncludingWhitespace();
  return true;
}

// css_parsing_utils::ConsumeAngle() with no unitless zero, in degrees, as
// CSSPrimitiveValue::ComputeDegrees() gives them.
bool ConsumeAngle(CssTokenStream& stream, double& degrees, bool& is_math) {
  const CssToken& token = stream.Peek();
  if (token.type == CssTokenType::kDimension &&
      CssUnitCategoryOf(token.unit) == CssUnitCategory::kAngle) {
    degrees = token.numeric_value * ConversionToCanonicalUnits(token.unit);
    is_math = false;
    stream.ConsumeIncludingWhitespace();
    return true;
  }
  if (std::optional<double> math =
          ConsumeMathFunction(stream, CssCalcCategory::kAngle)) {
    degrees = *math;
    is_math = true;
    return true;
  }
  return false;
}

// CSSNumericLiteralValue::ClampedDoubleValue(): finite as a float is.
double Clamped(double value) {
  return std::clamp(value,
                    static_cast<double>(std::numeric_limits<float>::lowest()),
                    static_cast<double>(std::numeric_limits<float>::max()));
}

double ResolveColorChannelForNumericLiteral(double value,
                                            ChannelType channel_type,
                                            double percentage_base) {
  switch (channel_type) {
    case ChannelType::kNumber:
      return value;
    case ChannelType::kPercentage:
      return (Clamped(value) / 100.0) * percentage_base;
    case ChannelType::kRelative:
    case ChannelType::kNone:
      NOTREACHED();
  }
}

double ResolveAlphaForNumericLiteral(double value, ChannelType channel_type) {
  switch (channel_type) {
    case ChannelType::kNumber:
      return std::clamp(Clamped(value), 0.0, 1.0);
    case ChannelType::kPercentage:
      return std::clamp(Clamped(value) / 100.0, 0.0, 1.0);
    case ChannelType::kRelative:
    case ChannelType::kNone:
      NOTREACHED();
  }
}

}  // namespace

bool ColorFunctionParser::ConsumeChannel(CssTokenStream& stream, int i) {
  Channel& channel = channels_[i];
  if (ConsumeIdent(stream, u"none")) {
    channel.type = ChannelType::kNone;
    has_none_ = true;
    return true;
  }

  if (ColorChannelIsHue(color_space_, i)) {
    if (ConsumeAngle(stream, channel.value, channel.is_math_function) ||
        ConsumeNumber(stream, channel.value, channel.is_math_function)) {
      channel.type = ChannelType::kNumber;
      return true;
    }
    return false;
  }

  if (ConsumeNumber(stream, channel.value, channel.is_math_function)) {
    channel.type = ChannelType::kNumber;
    return true;
  }

  if (ConsumePercent(stream, channel.value, channel.is_math_function)) {
    channel.type = ChannelType::kPercentage;
    return true;
  }

  // Missing components should not parse.
  return false;
}

bool ColorFunctionParser::ConsumeAlpha(CssTokenStream& stream) {
  Channel alpha;
  if (ConsumeNumber(stream, alpha.value, alpha.is_math_function)) {
    alpha.type = ChannelType::kNumber;
  } else if (ConsumePercent(stream, alpha.value, alpha.is_math_function)) {
    alpha.type = ChannelType::kPercentage;
  } else if (ConsumeIdent(stream, u"none")) {
    has_none_ = true;
    alpha.type = ChannelType::kNone;
  } else {
    return false;
  }
  alpha_ = alpha;
  return true;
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

bool ColorFunctionParser::AllChannelsAreResolvable() const {
  // Lab/OkLab/Lch/OkLch preserve calc(); a calc() of the other spaces
  // resolves when it is known, as one of a single value is in Blink.
  const bool preserves_calc = color_space_ == Color::ColorSpace::kLab ||
                              color_space_ == Color::ColorSpace::kOklab ||
                              color_space_ == Color::ColorSpace::kLch ||
                              color_space_ == Color::ColorSpace::kOklch;
  if (!preserves_calc) {
    return true;
  }
  for (const Channel& channel : channels_) {
    if (channel.type != ChannelType::kNone && channel.is_math_function) {
      return false;
    }
  }
  return !(alpha_ && alpha_->type != ChannelType::kNone &&
           alpha_->is_math_function);
}

std::optional<Color> ColorFunctionParser::ConsumeFunctionalSyntaxColor(
    CssTokenStream& stream) {
  const CssToken& function = stream.Peek();
  if (function.type != CssTokenType::kFunction) {
    return std::nullopt;
  }
  const std::optional<Color::ColorSpace> function_space =
      ColorSpaceFromFunctionName(function.value);
  if (!function_space) {
    return std::nullopt;
  }

  bool has_alpha = false;
  bool is_legacy_syntax = false;
  {
    CssTokenStream::RestoringBlockGuard guard(stream);
    stream.ConsumeWhitespace();

    // [from <color>]? A relative color resolves only with a style.
    if (ConsumeIdent(stream, u"from")) {
      return std::nullopt;
    }

    // Get the color space. This will either be the name of the function, or
    // it will be the first argument of the "color" function.
    if (*function_space == Color::ColorSpace::kNone) {
      // <predefined-rgb> | <xyz-space>
      if (stream.Peek().type != CssTokenType::kIdent) {
        return std::nullopt;
      }
      color_space_ = ColorSpaceFromColorSpaceArgument(
          stream.ConsumeIncludingWhitespace().value);
      if (color_space_ == Color::ColorSpace::kNone) {
        return std::nullopt;
      }
    } else {
      color_space_ = *function_space;
    }

    // Parse the three color channel params.
    std::array<bool, 2> separator_is_comma{};
    for (int i = 0; i < 3; i++) {
      if (!ConsumeChannel(stream, i)) {
        return std::nullopt;
      }
      // Potentially expect a separator after the first and second channel. The
      // separator for a potential alpha channel is handled below.
      if (i < 2) {
        separator_is_comma[i] = ConsumeCommaIncludingWhitespace(stream);
      }
    }

    // Validate that separators are consistent.
    if (separator_is_comma[0] != separator_is_comma[1]) {
      return std::nullopt;
    }
    // Legacy colors have commas separating their channels. This syntax is
    // incompatible with CSSColor4 features like "none" or alpha with a slash.
    is_legacy_syntax = separator_is_comma[0];

    // Parse alpha.
    if (is_legacy_syntax) {
      // rgb(), rgba(), hsl() and hsla() allow legacy syntax.
      if (color_space_ != Color::ColorSpace::kSRGBLegacy &&
          color_space_ != Color::ColorSpace::kHSL) {
        return std::nullopt;
      }
      // , <alpha-value>?
      if (ConsumeCommaIncludingWhitespace(stream)) {
        has_alpha = true;
      }
    } else {
      // / <alpha-value>?
      if (ConsumeSlashIncludingWhitespace(stream)) {
        has_alpha = true;
      }
    }
    if (has_alpha) {
      if (!ConsumeAlpha(stream)) {
        return std::nullopt;
      }
    }

    if (!stream.AtEnd()) {
      return std::nullopt;
    }

    if (is_legacy_syntax) {
      // "None" is not a part of the legacy syntax.
      if (has_none_) {
        return std::nullopt;
      }
      // Legacy rgb() syntax needs percentage consistency. Percentages need to
      // be mapped from the range [0, 1] to the [0, 255] that the color space
      // uses. Percentages and bare numbers CAN be mixed in relative colors.
      if (color_space_ == Color::ColorSpace::kSRGBLegacy) {
        bool uses_percentage = false;
        bool uses_bare_numbers = false;
        for (int i = 0; i < 3; i++) {
          if (channels_[i].type == ChannelType::kPercentage) {
            if (uses_bare_numbers) {
              return std::nullopt;
            }
            uses_percentage = true;
          } else if (channels_[i].type == ChannelType::kNumber) {
            if (uses_percentage) {
              return std::nullopt;
            }
            uses_bare_numbers = true;
          } else {
            NOTREACHED();
          }
        }
      } else if (color_space_ == Color::ColorSpace::kHSL) {
        // Legacy hsl() syntax needs percentages for S and L.
        for (int i : {1, 2}) {
          if (channels_[i].type == ChannelType::kNumber) {
            return std::nullopt;
          }
        }
      } else {
        NOTREACHED();
      }
    }

    // For non-relative colors, resolve channel values at parse time; the
    // others stay unresolved until a style computes them.
    if (!AllChannelsAreResolvable()) {
      return std::nullopt;
    }

    // The parsing was successful, so we need to consume the input.
    CHECK(guard.Release());
  }
  stream.ConsumeWhitespace();

  // Resolve channel values.
  const std::array<double, 3> percentages = ChannelPercentages(color_space_);
  std::array<std::optional<double>, 3> channels;
  for (int i = 0; i < 3; i++) {
    if (channels_[i].type != ChannelType::kNone) {
      channels[i] = ResolveColorChannelForNumericLiteral(
          channels_[i].value, channels_[i].type, percentages[i]);
    }
  }

  std::optional<double> alpha = 1.0;
  if (has_alpha) {
    if (alpha_->type != ChannelType::kNone) {
      alpha = ResolveAlphaForNumericLiteral(alpha_->value, alpha_->type);
    } else {
      alpha.reset();
    }
  }

  MakePerColorSpaceAdjustments(/*is_relative_color=*/false, is_legacy_syntax,
                               color_space_, channels, alpha);

  return Color::FromColorSpace(color_space_, channels[0], channels[1],
                               channels[2], alpha);
}

}  // namespace mitto
