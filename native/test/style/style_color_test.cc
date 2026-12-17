// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of a style's colors, which are Blink's, but for those of how a
// color function that waits for currentcolor is written.
//
// Upstream: third_party/blink/renderer/core/css/style_color_test.cc

#include "mitto/style/style_color.h"

#include <array>
#include <optional>
#include <utility>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/color.h"
#include "mitto/css/css_value_id.h"
#include "mitto/style/calculation_expression_node.h"
#include "mitto/style/calculation_value.h"
#include "mitto/style/length.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

using Channel = StyleColor::Channel;
using Channels = std::array<Channel, 3>;
using ColorSpace = Color::ColorSpace;
using HueMethod = Color::HueInterpolationMethod;
using Node = scoped_refptr<const CalculationExpressionNode>;

Node KeywordNode(ColorChannelKeyword keyword) {
  return base::MakeRefCounted<CalculationColorChannelNode>(keyword);
}

Node NumberNode(float number) {
  return base::MakeRefCounted<CalculationNumberNode>(number);
}

Channel Calculation(Node node) {
  return CalculationValue::Create(std::move(node), Length::ValueRange::kAll);
}

Channel Keyword(ColorChannelKeyword keyword) {
  return Calculation(KeywordNode(keyword));
}

Channel Number(float number) {
  return Calculation(NumberNode(number));
}

Channel Percent(float percent) {
  return Length::Percent(percent).AsCalculationValue();
}

Channel Sum(ColorChannelKeyword a, ColorChannelKeyword b) {
  return Calculation(CalculationOperationNode::CreateSimplified(
      {KeywordNode(a), KeywordNode(b)}, CalculationOperator::kAdd));
}

StyleColor Relative(const StyleColor& origin,
                    const Channel& channel0,
                    const Channel& channel1,
                    const Channel& channel2,
                    std::optional<Channel> alpha = std::nullopt,
                    ColorSpace space = ColorSpace::kSRGB) {
  return StyleColor::RelativeColor(
      origin, space, Channels{channel0, channel1, channel2}, std::move(alpha));
}

StyleColor CurrentColor() {
  return StyleColor::CurrentColor();
}

StyleColor Red() {
  return StyleColor(Color(255, 0, 0));
}

StyleColor Blue() {
  return StyleColor(Color(0, 0, 255));
}

}  // namespace

TEST(StyleColorTest, ConstructionAndIsCurrentColor) {
  EXPECT_TRUE(StyleColor().IsCurrentColor());
  EXPECT_TRUE(StyleColor::CurrentColor().IsCurrentColor());
  EXPECT_FALSE(Red().IsCurrentColor());
  EXPECT_TRUE(Red().IsAbsoluteColor());

  const StyleColor mix = StyleColor::ColorMix(
      ColorSpace::kSRGB, HueMethod::kShorter, CurrentColor(), Red(), 0.5, 1.0);
  EXPECT_FALSE(mix.IsCurrentColor());
  EXPECT_TRUE(mix.DependsOnCurrentColor());
}

TEST(StyleColorTest, Equality) {
  EXPECT_TRUE(StyleColor() == StyleColor::CurrentColor());
  const StyleColor transparent(Color(0, 0, 0, 0));
  EXPECT_FALSE(CurrentColor() == transparent);

  EXPECT_TRUE(Red() == Red());
  EXPECT_FALSE(Red() == Blue());

  const StyleColor red_system_color(Color(255, 0, 0), CssValueId::kCanvastext);
  EXPECT_FALSE(red_system_color == Red());
  EXPECT_EQ(red_system_color.SystemColorKeyword(), CssValueId::kCanvastext);

  const StyleColor mix = StyleColor::ColorMix(
      ColorSpace::kSRGB, HueMethod::kShorter, CurrentColor(), Red(), 0.5, 1.0);
  const Channel r = Keyword(ColorChannelKeyword::kR);
  const Channel b = Keyword(ColorChannelKeyword::kB);
  const StyleColor relative1 = Relative(CurrentColor(), r, r, r);
  const StyleColor relative2 = Relative(CurrentColor(), b, b, b);
  EXPECT_FALSE(mix == relative1);
  EXPECT_FALSE(relative1 == relative2);
  EXPECT_FALSE(mix == Blue());
  EXPECT_FALSE(mix == transparent);
  EXPECT_FALSE(transparent == mix);
}

TEST(StyleColorTest, UnresolvedColorMix_Equality) {
  const auto mix = [](const StyleColor& color1, const StyleColor& color2,
                      double percentage = 0.25, double alpha_multiplier = 1.0,
                      ColorSpace space = ColorSpace::kSRGB,
                      HueMethod hue_method = HueMethod::kShorter) {
    return StyleColor::ColorMix(space, hue_method, color1, color2, percentage,
                                alpha_multiplier);
  };
  const StyleColor mix1 = mix(CurrentColor(), Red());
  EXPECT_TRUE(mix1 == mix(CurrentColor(), Red()));
  EXPECT_FALSE(mix1 == mix(CurrentColor(), Red(), 0.25, 1.0, ColorSpace::kHSL));
  EXPECT_FALSE(mix1 == mix(CurrentColor(), Red(), 0.25, 1.0, ColorSpace::kSRGB,
                           HueMethod::kLonger));
  EXPECT_FALSE(mix1 == mix(Red(), CurrentColor()));
  EXPECT_FALSE(mix1 == mix(CurrentColor(), Blue()));
  EXPECT_FALSE(mix1 == mix(CurrentColor(), Red(), 0.75));
  EXPECT_FALSE(mix1 == mix(CurrentColor(), Red(), 0.25, 0.5));
}

TEST(StyleColorTest, UnresolvedColorMix_Resolve) {
  const StyleColor mix = StyleColor::ColorMix(
      ColorSpace::kSRGB, HueMethod::kShorter, CurrentColor(), Red(), 0.5, 1.0);
  EXPECT_EQ(mix.Resolve(Color(0, 0, 255)).SerializeAsCssColor(),
            u"color(srgb 0.5 0 0.5)");
}

TEST(StyleColorTest, UnresolvedRelativeColor_Equality) {
  const StyleColor mix = StyleColor::ColorMix(
      ColorSpace::kSRGB, HueMethod::kShorter, CurrentColor(), Red(), 0.25, 1.0);
  const Channel r = Keyword(ColorChannelKeyword::kR);
  const Channel none = nullptr;
  const Channel number = Number(75);
  const Channel percent = Percent(25);
  const Channel calc1 = Sum(ColorChannelKeyword::kR, ColorChannelKeyword::kG);
  const Channel calc2 = Sum(ColorChannelKeyword::kG, ColorChannelKeyword::kB);

  const StyleColor relative1 = Relative(CurrentColor(), r, number, calc1);
  EXPECT_TRUE(relative1 ==
              Relative(CurrentColor(), Keyword(ColorChannelKeyword::kR),
                       Number(75),
                       Sum(ColorChannelKeyword::kR, ColorChannelKeyword::kG)));
  EXPECT_FALSE(relative1 == Relative(mix, r, number, calc1));
  EXPECT_FALSE(relative1 == Relative(CurrentColor(), r, number, calc1,
                                     std::nullopt, ColorSpace::kHSL));
  EXPECT_FALSE(relative1 == Relative(CurrentColor(), none, number, calc1));
  EXPECT_FALSE(relative1 == Relative(CurrentColor(), r, percent, calc1));
  EXPECT_FALSE(relative1 == Relative(CurrentColor(), r, number, calc2));

  const StyleColor relative8 =
      Relative(CurrentColor(), r, number, calc1, percent);
  EXPECT_FALSE(relative1 == relative8);
  EXPECT_TRUE(relative8 ==
              Relative(CurrentColor(), r, number, calc1, Percent(25)));
}

TEST(StyleColorTest, UnresolvedRelativeColor_Resolve) {
  // This test compares serializations to allow tolerance for floating-point
  // rounding error.
  const Color rebeccapurple(102, 51, 153);

  const StyleColor rgb = Relative(
      CurrentColor(), Sum(ColorChannelKeyword::kR, ColorChannelKeyword::kG),
      Number(0), nullptr);
  EXPECT_EQ(
      rgb.Resolve(rebeccapurple).SerializeAsCssColor(),
      Color::FromColorSpace(ColorSpace::kSRGB, 0.6f, 0, std::nullopt, 1.0f)
          .SerializeAsCssColor());

  const StyleColor hsl =
      Relative(CurrentColor(), Keyword(ColorChannelKeyword::kH), Percent(20),
               Keyword(ColorChannelKeyword::kL),
               Keyword(ColorChannelKeyword::kAlpha), ColorSpace::kHSL);
  EXPECT_EQ(hsl.Resolve(rebeccapurple).SerializeAsCssColor(),
            Color::FromColorSpace(ColorSpace::kSRGB, 0.4f, 0.32f, 0.48f, 1.0f)
                .SerializeAsCssColor());

  const StyleColor lch = Relative(
      CurrentColor(), Keyword(ColorChannelKeyword::kL),
      Keyword(ColorChannelKeyword::kC), Keyword(ColorChannelKeyword::kH),
      Keyword(ColorChannelKeyword::kAlpha), ColorSpace::kLch);
  EXPECT_EQ(
      lch.Resolve(Color::FromColorSpace(ColorSpace::kLch, 200, 300, 400, 5))
          .SerializeAsCssColor(),
      Color::FromColorSpace(ColorSpace::kLch, 100, 300, 40, 1)
          .SerializeAsCssColor());
}

TEST(StyleColorTest, UnresolvedContrastColor_Resolve) {
  const StyleColor light(Color(220, 220, 220));
  const StyleColor dark(Color(20, 20, 20));
  EXPECT_TRUE(StyleColor::ContrastColor(light).Resolve(Color::kBlack) ==
              Color::kBlack);
  EXPECT_TRUE(StyleColor::ContrastColor(dark).Resolve(Color::kBlack) ==
              Color::kWhite);
  EXPECT_TRUE(
      StyleColor::ContrastColor(CurrentColor()).Resolve(Color::kBlack) ==
      Color::kWhite);
}

TEST(StyleColorTest, UnresolvedAlphaColor_Equality) {
  const StyleColor alpha1 = StyleColor::AlphaColor(CurrentColor(), Number(0.5));
  EXPECT_TRUE(alpha1 == StyleColor::AlphaColor(CurrentColor(), Number(0.5)));
  EXPECT_FALSE(alpha1 == StyleColor::AlphaColor(Red(), Number(0.5)));
  EXPECT_FALSE(alpha1 == StyleColor::AlphaColor(CurrentColor(), Number(1)));
  EXPECT_FALSE(alpha1 == StyleColor::AlphaColor(CurrentColor(), Percent(50)));

  const StyleColor alpha6 =
      StyleColor::AlphaColor(CurrentColor(), std::nullopt);
  EXPECT_FALSE(alpha1 == alpha6);
  EXPECT_TRUE(alpha6 == StyleColor::AlphaColor(CurrentColor(), std::nullopt));

  EXPECT_FALSE(alpha1 == Red());
  EXPECT_FALSE(alpha1 == CurrentColor());
  EXPECT_FALSE(alpha1 == StyleColor::ColorMix(ColorSpace::kSRGB,
                                              HueMethod::kShorter,
                                              CurrentColor(), Red(), 0.5, 1.0));
}

TEST(StyleColorTest, UnresolvedAlphaColor_Resolve) {
  const Color red(255, 0, 0);
  const Color semi_transparent_blue =
      Color::FromColorSpace(ColorSpace::kSRGB, 0, 0, 1.0f, 0.5f);
  const auto resolve = [](const Color& color, std::optional<Channel> alpha) {
    return StyleColor::AlphaColor(StyleColor(color), std::move(alpha))
        .Resolve(Color::kBlack);
  };

  const Color half = resolve(red, Number(0.5));
  EXPECT_EQ(half.Alpha(), 0.5f);
  // The components are kept, which are from 0 to 255 in a legacy color.
  EXPECT_EQ(half.Param0(), red.Param0());
  EXPECT_EQ(half.Param1(), red.Param1());
  EXPECT_EQ(half.Param2(), red.Param2());
  EXPECT_EQ(resolve(red, Percent(50)).Alpha(), 0.5f);

  const Color none = resolve(red, Channel());
  EXPECT_TRUE(none.AlphaIsNone());
  // A color with a missing component is not of the legacy syntax, though its
  // color space is the same.
  EXPECT_EQ(none.GetColorSpace(), ColorSpace::kSRGBLegacy);
  EXPECT_FALSE(none.IsLegacy());
  EXPECT_EQ(none.Param0(), red.Param0());

  EXPECT_EQ(resolve(semi_transparent_blue, Keyword(ColorChannelKeyword::kAlpha))
                .Alpha(),
            0.5f);
  EXPECT_EQ(
      resolve(semi_transparent_blue,
              Calculation(CalculationOperationNode::CreateSimplified(
                  {KeywordNode(ColorChannelKeyword::kAlpha), NumberNode(0.5)},
                  CalculationOperator::kMultiply)))
          .Alpha(),
      0.25f);
  EXPECT_EQ(resolve(red, std::nullopt).Alpha(), 1.0f);
  EXPECT_EQ(resolve(red, Number(2)).Alpha(), 1.0f);
  EXPECT_EQ(resolve(red, Number(-0.5)).Alpha(), 0.0f);

  const Color current =
      StyleColor::AlphaColor(CurrentColor(), Number(0.5)).Resolve(red);
  EXPECT_EQ(current.Alpha(), 0.5f);
  EXPECT_EQ(current.Param0(), red.Param0());
}

}  // namespace mitto
