// Copyright 2016 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Copyright 2026 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/css_color.cc
// Upstream: third_party/blink/renderer/core/css/css_unresolved_color_value.cc
// Upstream: third_party/blink/renderer/core/css/css_relative_color_value.cc
// Upstream: third_party/blink/renderer/core/css/css_alpha_color_value.cc
// Upstream: third_party/blink/renderer/core/css/css_color_mix_value.cc
// Upstream: third_party/blink/renderer/core/css/css_contrast_color_value.cc
// Upstream: third_party/blink/renderer/core/css/css_light_dark_value_pair.cc

#include "mitto/css/css_color_values.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string_view>
#include <utility>

#include "base/check.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/css/css_serialization.h"

namespace mitto {

namespace {

// What 100% of a channel stands for.
constexpr double kLabABBase = 125.0;
constexpr double kOklabABBase = 0.4;
constexpr double kLchChromaBase = 150.0;
constexpr double kOklchChromaBase = 0.4;
constexpr double kRGBBase = 255.0;

constexpr double kLightnessMax = 100.0;
constexpr double kOkLightnessMax = 1.0;

// A literal channel's value as it is written: held to the channel's range, and
// a percentage as the number it stands for. A lightness of oklab() and oklch()
// is held to 1 before its percentage counts, as Blink has it.
double ProcessChannelValue(double value,
                           bool is_percentage,
                           Color::ColorSpace color_space,
                           int channel_index) {
  const auto scaled = [is_percentage](double channel, double base) {
    return is_percentage ? channel * base / 100.0 : channel;
  };
  switch (color_space) {
    case Color::ColorSpace::kHSL:
      return channel_index == 1 ? std::max(0.0, value) : value;
    case Color::ColorSpace::kLab:
      return channel_index == 0 ? std::clamp(value, 0.0, kLightnessMax)
                                : scaled(value, kLabABBase);
    case Color::ColorSpace::kOklab:
      return channel_index == 0
                 ? scaled(std::clamp(value, 0.0, kOkLightnessMax), 1.0)
                 : scaled(value, kOklabABBase);
    case Color::ColorSpace::kLch:
      switch (channel_index) {
        case 0:
          return std::clamp(value, 0.0, kLightnessMax);
        case 1:
          return scaled(std::max(0.0, value), kLchChromaBase);
        default:
          return value;
      }
    case Color::ColorSpace::kOklch:
      switch (channel_index) {
        case 0:
          return scaled(std::clamp(value, 0.0, kOkLightnessMax), 1.0);
        case 1:
          return scaled(std::max(0.0, value), kOklchChromaBase);
        default:
          return value;
      }
    case Color::ColorSpace::kSRGB:
    case Color::ColorSpace::kSRGBLegacy:
      return std::clamp(scaled(value, kRGBBase), 0.0, kRGBBase);
    default:
      return value;
  }
}

// The value of calc() around a literal, whatever its unit:
// https://drafts.csswg.org/css-color-4/#resolving-sRGB-values
// "For historical reasons, when calc() in sRGB colors resolves to a single
// value, the declared value serialises without the "calc(" ")" wrapper."
std::optional<double> LiteralOfSrgbCalc(const CssPrimitiveValue& value,
                                        Color::ColorSpace color_space) {
  const auto* math = DynamicTo<CssMathFunctionValue>(&value);
  if (!math || color_space != Color::ColorSpace::kSRGBLegacy) {
    return std::nullopt;
  }
  const CssMathNode& root = math->function().root();
  return root.kind == CssMathNode::Kind::kLiteral
             ? std::optional<double>(root.value)
             : std::nullopt;
}

std::u16string ChannelText(const CssPrimitiveValue* value,
                           Color::ColorSpace color_space,
                           int channel_index) {
  if (!value) {
    return u"none";
  }
  if (const auto* literal = DynamicTo<CssNumericLiteralValue>(value)) {
    return SixDigitNumberText(ProcessChannelValue(literal->DoubleValue(),
                                                  value->IsPercentage(),
                                                  color_space, channel_index));
  }
  if (const std::optional<double> number =
          LiteralOfSrgbCalc(*value, color_space)) {
    return SixDigitNumberText(std::clamp(*number, 0.0, kRGBBase));
  }
  return value->CssText();
}

// What follows the channels, which is nothing for an alpha that is known to be
// 1 or more.
std::u16string AlphaText(const CssPrimitiveValue* value,
                         Color::ColorSpace color_space) {
  if (!value) {
    return u" / none";
  }
  std::optional<double> alpha;
  if (const auto* literal = DynamicTo<CssNumericLiteralValue>(value)) {
    alpha = literal->ClampedDoubleValue();
  } else {
    alpha = LiteralOfSrgbCalc(*value, color_space);
  }
  if (!alpha) {
    return u" / " + value->CssText();
  }
  if (value->IsPercentage()) {
    *alpha /= 100.0;
  }
  if (std::isfinite(*alpha) && *alpha >= 1.0) {
    return std::u16string();
  }
  return u" / " + SixDigitNumberText(std::clamp(*alpha, 0.0, 1.0));
}

// "color(srgb " or "oklab(", with `from` after the parenthesis.
std::u16string FunctionStart(Color::ColorSpace color_space,
                             std::u16string_view from = {}) {
  const std::u16string space =
      base::ASCIIToUTF16(Color::ColorSpaceToString(color_space));
  return Color::IsPredefinedColorSpace(color_space)
             ? base::StrCat({u"color(", from, space, u" "})
             : base::StrCat({space, u"(", from});
}

bool IsIndependentOrNull(const CssValue* value) {
  return !value || value->IsComputationallyIndependent();
}

// The percentages that color-mix() writes: both of 50% are left out, and a
// literal one without the other gets what is missing to 100%.
using Percentages = std::pair<scoped_refptr<const CssPrimitiveValue>,
                              scoped_refptr<const CssPrimitiveValue>>;
Percentages PercentagesForSerialization(
    const scoped_refptr<const CssPrimitiveValue>& first,
    const scoped_refptr<const CssPrimitiveValue>& second) {
  const auto literal_percentage =
      [](const scoped_refptr<const CssPrimitiveValue>& value) {
        const auto* literal = DynamicTo<CssNumericLiteralValue>(value.get());
        return literal ? std::optional<double>(literal->DoubleValue())
                       : std::nullopt;
      };
  const auto rest_of = [](double percentage) {
    return base::MakeRefCounted<CssNumericLiteralValue>(100.0 - percentage,
                                                        CssUnit::kPercentage);
  };
  const std::optional<double> p1 = literal_percentage(first);
  const std::optional<double> p2 = literal_percentage(second);
  if ((p1 == 50.0 || !first) && (p2 == 50.0 || !second)) {
    return {nullptr, nullptr};
  }
  if (p1 && p1 != 50.0 && !second) {
    return {first, rest_of(*p1)};
  }
  if (!first && p2) {
    return {rest_of(*p2), second};
  }
  return {first, second};
}

}  // namespace

CssColor::CssColor(const Color& value)
    : CssValue(Type::kColor), value_(value) {}

CssColor::~CssColor() = default;

std::u16string CssColor::CssText() const {
  return value_.SerializeAsCssColor();
}

bool CssColor::EqualsSameType(const CssValue& other) const {
  return value_ == To<CssColor>(other).value_;
}

CssUnresolvedColorValue::CssUnresolvedColorValue(
    Color::ColorSpace color_space,
    std::array<Channel, 3> channels,
    Channel alpha)
    : CssValue(Type::kUnresolvedColor),
      color_space_(color_space),
      channels_(std::move(channels)),
      alpha_(std::move(alpha)) {}

CssUnresolvedColorValue::~CssUnresolvedColorValue() = default;

std::u16string CssUnresolvedColorValue::CssText() const {
  return base::StrCat({FunctionStart(color_space_),
                       ChannelText(channels_[0].get(), color_space_, 0), u" ",
                       ChannelText(channels_[1].get(), color_space_, 1), u" ",
                       ChannelText(channels_[2].get(), color_space_, 2),
                       AlphaText(alpha_.get(), color_space_), u")"});
}

bool CssUnresolvedColorValue::IsComputationallyIndependent() const {
  return std::ranges::all_of(channels_,
                             [](const Channel& channel) {
                               return IsIndependentOrNull(channel.get());
                             }) &&
         IsIndependentOrNull(alpha_.get());
}

bool CssUnresolvedColorValue::EqualsSameType(const CssValue& other) const {
  const auto& color = To<CssUnresolvedColorValue>(other);
  return color_space_ == color.color_space_ &&
         std::ranges::equal(channels_, color.channels_,
                            [](const Channel& a, const Channel& b) {
                              return CssValuesEquivalent(a.get(), b.get());
                            }) &&
         CssValuesEquivalent(alpha_.get(), color.alpha_.get());
}

CssRelativeColorValue::CssRelativeColorValue(
    scoped_refptr<const CssValue> origin_color,
    Color::ColorSpace color_interpolation_space,
    std::array<Channel, 3> channels,
    Channel alpha)
    : CssValue(Type::kRelativeColor),
      origin_color_(std::move(origin_color)),
      color_interpolation_space_(color_interpolation_space),
      channels_(std::move(channels)),
      alpha_(std::move(alpha)) {
  DCHECK(origin_color_);
}

CssRelativeColorValue::~CssRelativeColorValue() = default;

std::u16string CssRelativeColorValue::CssText() const {
  // https://drafts.csswg.org/css-color-5/#serial-relative-color
  const std::u16string from =
      base::StrCat({u"from ", origin_color_->CssText(), u" "});
  return base::StrCat(
      {FunctionStart(color_interpolation_space_, from), channels_[0]->CssText(),
       u" ", channels_[1]->CssText(), u" ", channels_[2]->CssText(),
       alpha_ ? u" / " + alpha_->CssText() : std::u16string(), u")"});
}

bool CssRelativeColorValue::IsComputationallyIndependent() const {
  return origin_color_->IsComputationallyIndependent() &&
         std::ranges::all_of(channels_,
                             [](const Channel& channel) {
                               return channel->IsComputationallyIndependent();
                             }) &&
         IsIndependentOrNull(alpha_.get());
}

bool CssRelativeColorValue::EqualsSameType(const CssValue& other) const {
  const auto& color = To<CssRelativeColorValue>(other);
  return *origin_color_ == *color.origin_color_ &&
         color_interpolation_space_ == color.color_interpolation_space_ &&
         std::ranges::equal(channels_, color.channels_,
                            [](const Channel& a, const Channel& b) {
                              return CssValuesEquivalent(a.get(), b.get());
                            }) &&
         CssValuesEquivalent(alpha_.get(), color.alpha_.get());
}

CssAlphaColorValue::CssAlphaColorValue(
    scoped_refptr<const CssValue> origin_color,
    scoped_refptr<const CssValue> alpha)
    : CssValue(Type::kAlphaColor),
      origin_color_(std::move(origin_color)),
      alpha_(std::move(alpha)) {
  DCHECK(origin_color_);
}

CssAlphaColorValue::~CssAlphaColorValue() = default;

std::u16string CssAlphaColorValue::CssText() const {
  std::u16string text = u"alpha(from " + origin_color_->CssText();
  if (alpha_) {
    base::StrAppend(&text, {u" / ", alpha_->CssText()});
  }
  return text + u")";
}

bool CssAlphaColorValue::IsComputationallyIndependent() const {
  return origin_color_->IsComputationallyIndependent() &&
         (!alpha_ || alpha_->IsComputationallyIndependent());
}

bool CssAlphaColorValue::EqualsSameType(const CssValue& other) const {
  const auto& color = To<CssAlphaColorValue>(other);
  return *origin_color_ == *color.origin_color_ &&
         CssValuesEquivalent(alpha_.get(), color.alpha_.get());
}

CssColorMixValue::CssColorMixValue(
    Part first,
    Part second,
    Color::ColorSpace color_interpolation_space,
    Color::HueInterpolationMethod hue_interpolation_method)
    : CssValue(Type::kColorMix),
      first_(std::move(first)),
      second_(std::move(second)),
      color_interpolation_space_(color_interpolation_space),
      hue_interpolation_method_(hue_interpolation_method) {
  DCHECK(first_.color);
  DCHECK(second_.color);
}

CssColorMixValue::~CssColorMixValue() = default;

std::u16string CssColorMixValue::CssText() const {
  // The default interpolation space is oklab with shorter hue, and is left out:
  // https://drafts.csswg.org/css-color-5/#color-mix-space
  std::u16string result = u"color-mix(";
  if (color_interpolation_space_ != Color::ColorSpace::kOklab ||
      hue_interpolation_method_ != Color::HueInterpolationMethod::kShorter) {
    result += base::StrCat(
        {u"in ",
         base::ASCIIToUTF16(Color::SerializeInterpolationSpace(
             color_interpolation_space_, hue_interpolation_method_)),
         u", "});
  }
  const auto [percentage1, percentage2] =
      PercentagesForSerialization(first_.percentage, second_.percentage);
  result += first_.color->CssText();
  if (percentage1) {
    result += u" " + percentage1->CssText();
  }
  result += u", " + second_.color->CssText();
  if (percentage2) {
    result += u" " + percentage2->CssText();
  }
  return result + u")";
}

bool CssColorMixValue::IsComputationallyIndependent() const {
  return first_.color->IsComputationallyIndependent() &&
         second_.color->IsComputationallyIndependent() &&
         IsIndependentOrNull(first_.percentage.get()) &&
         IsIndependentOrNull(second_.percentage.get());
}

bool CssColorMixValue::EqualsSameType(const CssValue& other) const {
  const auto& mix = To<CssColorMixValue>(other);
  const auto equal = [](const Part& a, const Part& b) {
    return *a.color == *b.color &&
           CssValuesEquivalent(a.percentage.get(), b.percentage.get());
  };
  return equal(first_, mix.first_) && equal(second_, mix.second_) &&
         color_interpolation_space_ == mix.color_interpolation_space_ &&
         hue_interpolation_method_ == mix.hue_interpolation_method_;
}

CssContrastColorValue::CssContrastColorValue(
    scoped_refptr<const CssValue> color)
    : CssValue(Type::kContrastColor), color_(std::move(color)) {
  DCHECK(color_);
}

CssContrastColorValue::~CssContrastColorValue() = default;

std::u16string CssContrastColorValue::CssText() const {
  return base::StrCat({u"contrast-color(", color_->CssText(), u")"});
}

bool CssContrastColorValue::EqualsSameType(const CssValue& other) const {
  return *color_ == *To<CssContrastColorValue>(other).color_;
}

CssLightDarkValuePair::CssLightDarkValuePair(
    scoped_refptr<const CssValue> light,
    scoped_refptr<const CssValue> dark)
    : CssValue(Type::kLightDarkPair),
      light_(std::move(light)),
      dark_(std::move(dark)) {
  DCHECK(light_);
  DCHECK(dark_);
}

CssLightDarkValuePair::~CssLightDarkValuePair() = default;

std::u16string CssLightDarkValuePair::CssText() const {
  return base::StrCat(
      {u"light-dark(", light_->CssText(), u", ", dark_->CssText(), u")"});
}

bool CssLightDarkValuePair::EqualsSameType(const CssValue& other) const {
  const auto& pair = To<CssLightDarkValuePair>(other);
  return *light_ == *pair.light_ && *dark_ == *pair.dark_;
}

}  // namespace mitto
