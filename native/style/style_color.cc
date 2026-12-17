// Copyright 2015 The Chromium Authors
// Copyright 2012 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2013 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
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

#include "mitto/style/style_color.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include "base/check.h"
#include "base/memory/values_equivalent.h"
#include "base/notreached.h"
#include "mitto/css/css_color_function_parser.h"
#include "mitto/css/css_color_values.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_value.h"
#include "mitto/style/css_length_value.h"

namespace mitto {

namespace {

using Channel = StyleColor::Channel;

std::optional<float> OptionalComponent(float value, bool is_none) {
  return is_none ? std::nullopt : std::make_optional(value);
}

// The channel's number, or nullopt for none. `percentage` is the number that
// equals 100%, or NaN for a hue.
std::optional<double> ToChannelValue(const Channel& channel,
                                     const EvaluationInput& input,
                                     double percentage) {
  if (!channel) {
    return std::nullopt;
  }
  if (channel->IsExpression()) {
    // A keyword alone also stands for a channel that is missing.
    const scoped_refptr<const CalculationExpressionNode> expression =
        channel->GetOrCreateExpression();
    if (const auto* keyword =
            DynamicTo<CalculationColorChannelNode>(*expression)) {
      const auto value = input.color_channels.find(keyword->channel());
      CHECK(value != input.color_channels.end());
      return value->second;
    }
  }
  return channel->Evaluate(std::isnan(percentage)
                               ? std::numeric_limits<float>::max()
                               : static_cast<float>(percentage),
                           input);
}

// The alpha of the function, which is the origin color's if none is written.
std::optional<double> ToAlphaValue(const std::optional<Channel>& alpha,
                                   const EvaluationInput& input) {
  if (!alpha) {
    return input.color_channels.at(ColorChannelKeyword::kAlpha);
  }
  return ToChannelValue(*alpha, input, 1);
}

bool ChannelsEqual(const std::optional<Channel>& a,
                   const std::optional<Channel>& b) {
  return a.has_value() == b.has_value() &&
         (!a || base::ValuesEquivalent(*a, *b));
}

// Null for an alpha that is not written.
scoped_refptr<const CssValue> CssValueOfAlpha(
    const std::optional<Channel>& alpha) {
  return alpha ? CssValueOfColorChannel(alpha->get()) : nullptr;
}

std::optional<float> ToFloat(std::optional<double> value) {
  return value ? std::make_optional(static_cast<float>(*value)) : std::nullopt;
}

// color_utils::GetRelativeLuminance().
float RelativeLuminance(RGBA32 color) {
  auto linearize = [](int channel) {
    const float component = channel * (1 / 255.0f);
    return component <= 0.04045f
               ? component / 12.92f
               : std::pow((component + 0.055f) / 1.055f, 2.4f);
  };
  return 0.2126f * linearize(color >> 16 & 0xFF) +
         0.7152f * linearize(color >> 8 & 0xFF) +
         0.0722f * linearize(color & 0xFF);
}

// color_utils::GetContrastRatio().
float ContrastRatio(RGBA32 a, RGBA32 b) {
  const float luminance_a = RelativeLuminance(a) + 0.05f;
  const float luminance_b = RelativeLuminance(b) + 0.05f;
  return luminance_a > luminance_b ? luminance_a / luminance_b
                                   : luminance_b / luminance_a;
}

}  // namespace

// A color function that depends on currentcolor.
class StyleColor::ColorFunction : public base::RefCounted<ColorFunction> {
 public:
  enum class Type { kColorMix, kRelativeColor, kAlphaColor, kContrastColor };

  ColorFunction(const ColorFunction&) = delete;
  ColorFunction& operator=(const ColorFunction&) = delete;

  bool operator==(const ColorFunction& other) const {
    return type_ == other.type_ && EqualsSameType(other);
  }

  Type type() const { return type_; }
  virtual Color Resolve(const Color& current_color) const = 0;
  virtual scoped_refptr<const CssValue> ToCssValue() const = 0;

 protected:
  friend class base::RefCounted<ColorFunction>;

  explicit ColorFunction(Type type) : type_(type) {}
  virtual ~ColorFunction() = default;

  virtual bool EqualsSameType(const ColorFunction& other) const = 0;

 private:
  const Type type_;
};

class StyleColor::ColorMixFunction final : public ColorFunction {
 public:
  ColorMixFunction(Color::ColorSpace color_interpolation_space,
                   Color::HueInterpolationMethod hue_interpolation_method,
                   StyleColor color1,
                   StyleColor color2,
                   double percentage,
                   double alpha_multiplier)
      : ColorFunction(Type::kColorMix),
        color_interpolation_space_(color_interpolation_space),
        hue_interpolation_method_(hue_interpolation_method),
        color1_(std::move(color1)),
        color2_(std::move(color2)),
        percentage_(percentage),
        alpha_multiplier_(alpha_multiplier) {}

  Color Resolve(const Color& current_color) const override {
    return Color::FromColorMix(
        color_interpolation_space_, hue_interpolation_method_,
        color1_.ResolveOperand(current_color),
        color2_.ResolveOperand(current_color), percentage_, alpha_multiplier_);
  }

  scoped_refptr<const CssValue> ToCssValue() const override {
    return base::MakeRefCounted<CssColorMixValue>(
        CssColorMixValue::Part{color1_.ToCssValue(),
                               CssNumericLiteralValue::Create(
                                   100 * (1 - percentage_) * alpha_multiplier_,
                                   CssUnit::kPercentage)},
        CssColorMixValue::Part{
            color2_.ToCssValue(),
            CssNumericLiteralValue::Create(
                100 * percentage_ * alpha_multiplier_, CssUnit::kPercentage)},
        color_interpolation_space_, hue_interpolation_method_);
  }

 private:
  ~ColorMixFunction() override = default;

  bool EqualsSameType(const ColorFunction& other) const override {
    const auto& mix = static_cast<const ColorMixFunction&>(other);
    return color_interpolation_space_ == mix.color_interpolation_space_ &&
           hue_interpolation_method_ == mix.hue_interpolation_method_ &&
           color1_ == mix.color1_ && color2_ == mix.color2_ &&
           percentage_ == mix.percentage_ &&
           alpha_multiplier_ == mix.alpha_multiplier_;
  }

  const Color::ColorSpace color_interpolation_space_;
  const Color::HueInterpolationMethod hue_interpolation_method_;
  const StyleColor color1_;
  const StyleColor color2_;
  const double percentage_;
  const double alpha_multiplier_;
};

class StyleColor::RelativeColorFunction final : public ColorFunction {
 public:
  RelativeColorFunction(StyleColor origin_color,
                        Color::ColorSpace color_interpolation_space,
                        std::array<Channel, 3> channels,
                        std::optional<Channel> alpha)
      : ColorFunction(Type::kRelativeColor),
        origin_color_(std::move(origin_color)),
        color_interpolation_space_(color_interpolation_space),
        channels_(std::move(channels)),
        alpha_(std::move(alpha)) {}

  Color Resolve(const Color& current_color) const override {
    Color origin = origin_color_.ResolveOperand(current_color);
    origin.ConvertToColorSpaceForInterpolation(color_interpolation_space_);

    std::array<std::optional<float>, 3> origin_channels = {
        OptionalComponent(origin.Param0(), origin.Param0IsNone()),
        OptionalComponent(origin.Param1(), origin.Param1IsNone()),
        OptionalComponent(origin.Param2(), origin.Param2IsNone())};
    // The channels of hsl() and hwb() are from 0 to 100.
    if (color_interpolation_space_ == Color::ColorSpace::kHSL ||
        color_interpolation_space_ == Color::ColorSpace::kHWB) {
      for (int i : {1, 2}) {
        if (origin_channels[i]) {
          *origin_channels[i] *= 100;
        }
      }
    }

    const std::array<CssValueId, 3> names =
        ColorFunctionParser::ChannelNames(color_interpolation_space_);
    const std::array<double, 3> percentages =
        ColorFunctionParser::ChannelPercentages(color_interpolation_space_);
    EvaluationInput input;
    for (size_t i = 0; i < 3; ++i) {
      input.color_channels[ConvertColorChannelKeyword(names[i])] =
          origin_channels[i];
    }
    input.color_channels[ColorChannelKeyword::kAlpha] =
        OptionalComponent(origin.Alpha(), origin.AlphaIsNone());

    std::array<std::optional<double>, 3> params;
    for (size_t i = 0; i < 3; ++i) {
      params[i] = ToChannelValue(channels_[i], input, percentages[i]);
    }
    std::optional<double> alpha = ToAlphaValue(alpha_, input);
    ColorFunctionParser::MakePerColorSpaceAdjustments(
        /*is_relative_color=*/true, /*is_legacy_syntax=*/false,
        color_interpolation_space_, params, alpha);
    return Color::FromColorSpace(color_interpolation_space_, ToFloat(params[0]),
                                 ToFloat(params[1]), ToFloat(params[2]),
                                 ToFloat(alpha));
  }

  scoped_refptr<const CssValue> ToCssValue() const override {
    return base::MakeRefCounted<CssRelativeColorValue>(
        origin_color_.ToCssValue(), color_interpolation_space_,
        std::array<scoped_refptr<const CssValue>, 3>{
            CssValueOfColorChannel(channels_[0].get()),
            CssValueOfColorChannel(channels_[1].get()),
            CssValueOfColorChannel(channels_[2].get())},
        CssValueOfAlpha(alpha_));
  }

 private:
  ~RelativeColorFunction() override = default;

  bool EqualsSameType(const ColorFunction& other) const override {
    const auto& relative = static_cast<const RelativeColorFunction&>(other);
    return origin_color_ == relative.origin_color_ &&
           color_interpolation_space_ == relative.color_interpolation_space_ &&
           std::ranges::equal(channels_, relative.channels_,
                              [](const Channel& a, const Channel& b) {
                                return base::ValuesEquivalent(a, b);
                              }) &&
           ChannelsEqual(alpha_, relative.alpha_);
  }

  const StyleColor origin_color_;
  const Color::ColorSpace color_interpolation_space_;
  const std::array<Channel, 3> channels_;
  const std::optional<Channel> alpha_;
};

class StyleColor::AlphaColorFunction final : public ColorFunction {
 public:
  AlphaColorFunction(StyleColor origin_color, std::optional<Channel> alpha)
      : ColorFunction(Type::kAlphaColor),
        origin_color_(std::move(origin_color)),
        alpha_(std::move(alpha)) {}

  Color Resolve(const Color& current_color) const override {
    const Color origin = origin_color_.ResolveOperand(current_color);
    EvaluationInput input;
    input.color_channels[ColorChannelKeyword::kAlpha] =
        OptionalComponent(origin.Alpha(), origin.AlphaIsNone());
    return Color::FromColorSpace(
        origin.GetColorSpace(),
        OptionalComponent(origin.Param0(), origin.Param0IsNone()),
        OptionalComponent(origin.Param1(), origin.Param1IsNone()),
        OptionalComponent(origin.Param2(), origin.Param2IsNone()),
        ToFloat(ToAlphaValue(alpha_, input)));
  }

  scoped_refptr<const CssValue> ToCssValue() const override {
    return base::MakeRefCounted<CssAlphaColorValue>(origin_color_.ToCssValue(),
                                                    CssValueOfAlpha(alpha_));
  }

 private:
  ~AlphaColorFunction() override = default;

  bool EqualsSameType(const ColorFunction& other) const override {
    const auto& alpha_color = static_cast<const AlphaColorFunction&>(other);
    return origin_color_ == alpha_color.origin_color_ &&
           ChannelsEqual(alpha_, alpha_color.alpha_);
  }

  const StyleColor origin_color_;
  const std::optional<Channel> alpha_;
};

class StyleColor::ContrastColorFunction final : public ColorFunction {
 public:
  explicit ContrastColorFunction(StyleColor color)
      : ColorFunction(Type::kContrastColor), color_(std::move(color)) {}

  Color Resolve(const Color& current_color) const override {
    const RGBA32 color = color_.ResolveOperand(current_color).Rgb();
    return ContrastRatio(Color::kBlack.Rgb(), color) >
                   ContrastRatio(Color::kWhite.Rgb(), color)
               ? Color::kBlack
               : Color::kWhite;
  }

  scoped_refptr<const CssValue> ToCssValue() const override {
    return base::MakeRefCounted<CssContrastColorValue>(color_.ToCssValue());
  }

 private:
  ~ContrastColorFunction() override = default;

  bool EqualsSameType(const ColorFunction& other) const override {
    return color_ == static_cast<const ContrastColorFunction&>(other).color_;
  }

  const StyleColor color_;
};

StyleColor::StyleColor() = default;

StyleColor::StyleColor(const Color& color)
    : StyleColor(color, CssValueId::kInvalid) {}

StyleColor::StyleColor(const Color& color, CssValueId keyword)
    : keyword_(keyword), color_(color) {}

StyleColor::StyleColor(scoped_refptr<const ColorFunction> function)
    : keyword_(CssValueId::kInvalid), function_(std::move(function)) {}

StyleColor::StyleColor(const StyleColor& other) = default;
StyleColor::StyleColor(StyleColor&& other) = default;
StyleColor& StyleColor::operator=(const StyleColor& other) = default;
StyleColor& StyleColor::operator=(StyleColor&& other) = default;
StyleColor::~StyleColor() = default;

// static
StyleColor StyleColor::ColorMix(
    Color::ColorSpace color_interpolation_space,
    Color::HueInterpolationMethod hue_interpolation_method,
    const StyleColor& color1,
    const StyleColor& color2,
    double percentage,
    double alpha_multiplier) {
  return StyleColor(base::MakeRefCounted<const ColorMixFunction>(
      color_interpolation_space, hue_interpolation_method, color1.AsOperand(),
      color2.AsOperand(), percentage, alpha_multiplier));
}

// static
StyleColor StyleColor::RelativeColor(
    const StyleColor& origin_color,
    Color::ColorSpace color_interpolation_space,
    std::array<Channel, 3> channels,
    std::optional<Channel> alpha) {
  return StyleColor(base::MakeRefCounted<const RelativeColorFunction>(
      origin_color.AsOperand(), color_interpolation_space, std::move(channels),
      std::move(alpha)));
}

// static
StyleColor StyleColor::AlphaColor(const StyleColor& origin_color,
                                  std::optional<Channel> alpha) {
  return StyleColor(base::MakeRefCounted<const AlphaColorFunction>(
      origin_color.AsOperand(), std::move(alpha)));
}

// static
StyleColor StyleColor::ContrastColor(const StyleColor& color) {
  return StyleColor(
      base::MakeRefCounted<const ContrastColorFunction>(color.AsOperand()));
}

bool StyleColor::operator==(const StyleColor& other) const {
  return keyword_ == other.keyword_ && color_ == other.color_ &&
         base::ValuesEquivalent(function_, other.function_);
}

const Color& StyleColor::GetColor() const {
  DCHECK(IsAbsoluteColor());
  return color_;
}

Color StyleColor::Resolve(const Color& current_color) const {
  Color result = ResolveOperand(current_color);
  if (function_ && function_->type() != ColorFunction::Type::kContrastColor &&
      result.IsLegacy()) {
    result.ConvertToColorSpace(Color::ColorSpace::kSRGB);
  }
  return result;
}

scoped_refptr<const CssValue> StyleColor::ToCssValue() const {
  if (function_) {
    return function_->ToCssValue();
  }
  if (IsCurrentColor()) {
    return base::MakeRefCounted<CssIdentifierValue>(keyword_);
  }
  return base::MakeRefCounted<CssColor>(color_);
}

StyleColor StyleColor::AsOperand() const {
  return IsAbsoluteColor() ? StyleColor(color_) : *this;
}

Color StyleColor::ResolveOperand(const Color& current_color) const {
  if (function_) {
    return function_->Resolve(current_color);
  }
  return IsCurrentColor() ? current_color : color_;
}

}  // namespace mitto
