// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Blink's own tests of the computed values of colors, and the system colors.
//
// Upstream: third_party/blink/renderer/core/css/resolver/style_builder_converter_test.cc

#include "mitto/style/color_resolution.h"

#include <string>
#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/color.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/style_color.h"
#include "mitto/style/system_colors.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/style/test_cascade.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

StyleColor Resolve(std::u16string_view text,
                   bool is_dark = false,
                   const TextLinkColors& text_link_colors = {}) {
  const scoped_refptr<const CssValue> value =
      ParseTestValue(CssPropertyId::kColor, text, *MakeTestParserContext());
  if (!value) {
    EXPECT_EQ(text, u"a color that parses");
    return StyleColor();
  }
  TestCascade cascade;
  return ResolveColorValue(
      *value, {.length_resolver = cascade.state().LengthConversionData(),
               .text_link_colors = text_link_colors,
               .is_dark = is_dark});
}

std::u16string Text(const StyleColor& color) {
  return color.Resolve(Color::FromRGBA(10, 20, 30, 204)).SerializeAsCssColor();
}

}  // namespace

TEST(ColorResolutionTest, SimplifyColorMixSubexpression) {
  EXPECT_TRUE(
      Resolve(u"color-mix(in srgb, color-mix(in srgb, red 50%, blue 50%) 50%, "
              u"currentcolor 50%)") ==
      StyleColor::ColorMix(
          Color::ColorSpace::kSRGB, Color::HueInterpolationMethod::kShorter,
          StyleColor(Color::FromColorSpace(Color::ColorSpace::kSRGB, 0.5f, 0.0f,
                                           0.5f, 1.0f)),
          StyleColor(), 0.5, 1));
}

TEST(ColorResolutionTest, SimplifyRelativeColorSubexpression) {
  EXPECT_TRUE(Resolve(u"color-mix(in srgb, color(from red srgb r r r) 50%, "
                      u"currentcolor 50%)") ==
              StyleColor::ColorMix(
                  Color::ColorSpace::kSRGB,
                  Color::HueInterpolationMethod::kShorter,
                  StyleColor(Color::FromColorSpace(Color::ColorSpace::kSRGB,
                                                   1.0f, 1.0f, 1.0f, 1.0f)),
                  StyleColor(), 0.5, 1));
}

TEST(ColorResolutionTest, AlphaColors) {
  const StyleColor red = Resolve(u"alpha(from red / 0.5)");
  EXPECT_TRUE(red.IsAbsoluteColor());
  EXPECT_EQ(Text(red), u"color(srgb 1 0 0 / 0.5)");
  const StyleColor current = Resolve(u"alpha(from currentcolor / 0.5)");
  EXPECT_TRUE(current.IsUnresolvedColorFunction());
  EXPECT_EQ(Text(current), u"color(srgb 0.0392157 0.0784314 0.117647 / 0.5)");
  EXPECT_EQ(Text(Resolve(u"alpha(from currentcolor)")),
            u"color(srgb 0.0392157 0.0784314 0.117647 / 0.8)");
}

TEST(ColorResolutionTest, Keywords) {
  EXPECT_TRUE(Resolve(u"currentcolor").IsCurrentColor());
  EXPECT_EQ(Text(Resolve(u"rebeccapurple")), u"rgb(102, 51, 153)");
  EXPECT_EQ(Text(Resolve(u"light-dark(red, lime)")), u"rgb(255, 0, 0)");
  EXPECT_EQ(Text(Resolve(u"light-dark(red, lime)", /*is_dark=*/true)),
            u"rgb(0, 255, 0)");
}

// Those of Windows with no contrast theme, whatever the Host is.
TEST(ColorResolutionTest, SystemColors) {
  static constexpr struct {
    std::u16string_view keyword;
    std::u16string_view light;
    std::u16string_view dark;
  } kCases[] = {
      {u"canvas", u"rgb(255, 255, 255)", u"rgb(18, 18, 18)"},
      {u"canvastext", u"rgb(0, 0, 0)", u"rgb(255, 255, 255)"},
      {u"buttonface", u"rgb(240, 240, 240)", u"rgb(107, 107, 107)"},
      // Deprecated ones are other system colors.
      {u"threedface", u"rgb(240, 240, 240)", u"rgb(107, 107, 107)"},
      {u"background", u"rgb(255, 255, 255)", u"rgb(18, 18, 18)"},
  };
  for (const auto& test : kCases) {
    const StyleColor light = Resolve(test.keyword);
    EXPECT_EQ(Text(light), test.light);
    EXPECT_FALSE(light.SystemColorKeyword() == CssValueId::kInvalid);
    EXPECT_EQ(Text(Resolve(test.keyword, /*is_dark=*/true)), test.dark);
  }
}

TEST(ColorResolutionTest, TextAndLinkColors) {
  const TextLinkColors colors{.text = Color::FromRGB(1, 2, 3),
                              .link = Color::FromRGB(4, 5, 6),
                              .active_link = Color::FromRGB(7, 8, 9)};
  EXPECT_TRUE(colors.TextColor(/*is_dark=*/false) == Color::FromRGB(1, 2, 3));
  EXPECT_TRUE(colors.LinkColor(/*is_dark=*/true) == Color::FromRGB(4, 5, 6));
  EXPECT_TRUE(colors.ActiveLinkColor(/*is_dark=*/false) ==
              Color::FromRGB(7, 8, 9));
  const TextLinkColors defaults;
  EXPECT_TRUE(defaults.TextColor(/*is_dark=*/false) == Color::kBlack);
  EXPECT_TRUE(defaults.TextColor(/*is_dark=*/true) == Color::kWhite);
  EXPECT_EQ(defaults.LinkColor(/*is_dark=*/false).SerializeAsCssColor(),
            u"rgb(0, 0, 238)");
  EXPECT_EQ(defaults.ActiveLinkColor(/*is_dark=*/false).SerializeAsCssColor(),
            u"rgb(255, 0, 0)");
}

}  // namespace mitto
