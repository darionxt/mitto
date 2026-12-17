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
}

TEST(ColorResolutionTest, Keywords) {
  EXPECT_TRUE(Resolve(u"currentcolor").IsCurrentColor());
  EXPECT_EQ(Text(Resolve(u"rebeccapurple")), u"rgb(102, 51, 153)");
  EXPECT_EQ(Text(Resolve(u"light-dark(red, lime)")), u"rgb(255, 0, 0)");
  EXPECT_EQ(Text(Resolve(u"light-dark(red, lime)", /*is_dark=*/true)),
            u"rgb(0, 255, 0)");
}

// Those of Windows with no contrast theme, whatever the Host is.
// What Chrome 157.0.8103.39 gave on Windows 11 26H2.
TEST(ColorResolutionTest, SystemColors) {
  static constexpr struct {
    std::u16string_view keyword;
    std::u16string_view light;
    std::u16string_view dark;
  } kCases[] = {
      {u"accentcolor", u"rgb(0, 117, 255)", u"rgb(0, 117, 255)"},
      {u"accentcolortext", u"rgb(255, 255, 255)", u"rgb(255, 255, 255)"},
      {u"activetext", u"rgb(0, 102, 204)", u"rgb(255, 0, 0)"},
      {u"buttonborder", u"rgb(0, 0, 0)", u"rgb(255, 255, 255)"},
      {u"buttonface", u"rgb(240, 240, 240)", u"rgb(107, 107, 107)"},
      {u"buttontext", u"rgb(0, 0, 0)", u"rgb(255, 255, 255)"},
      {u"canvas", u"rgb(255, 255, 255)", u"rgb(18, 18, 18)"},
      {u"canvastext", u"rgb(0, 0, 0)", u"rgb(255, 255, 255)"},
      {u"field", u"rgb(255, 255, 255)", u"rgb(59, 59, 59)"},
      {u"fieldtext", u"rgb(0, 0, 0)", u"rgb(255, 255, 255)"},
      {u"graytext", u"rgb(109, 109, 109)", u"rgb(128, 128, 128)"},
      {u"highlight", u"rgb(0, 120, 212)", u"rgb(25, 103, 210)"},
      {u"highlighttext", u"rgb(255, 255, 255)", u"rgb(255, 255, 255)"},
      {u"linktext", u"rgb(0, 102, 204)", u"rgb(158, 158, 255)"},
      {u"mark", u"rgb(255, 255, 0)", u"rgb(255, 255, 0)"},
      {u"marktext", u"rgb(0, 0, 0)", u"rgb(0, 0, 0)"},
      {u"selecteditem", u"rgb(25, 103, 210)", u"rgb(153, 200, 255)"},
      {u"selecteditemtext", u"rgb(255, 255, 255)", u"rgb(59, 59, 59)"},
      {u"visitedtext", u"rgb(0, 102, 204)", u"rgb(208, 173, 240)"},
      {u"activeborder", u"rgb(0, 0, 0)", u"rgb(255, 255, 255)"},
      {u"activecaption", u"rgb(255, 255, 255)", u"rgb(18, 18, 18)"},
      {u"appworkspace", u"rgb(255, 255, 255)", u"rgb(18, 18, 18)"},
      {u"background", u"rgb(255, 255, 255)", u"rgb(18, 18, 18)"},
      {u"buttonhighlight", u"rgb(240, 240, 240)", u"rgb(107, 107, 107)"},
      {u"buttonshadow", u"rgb(240, 240, 240)", u"rgb(107, 107, 107)"},
      {u"captiontext", u"rgb(0, 0, 0)", u"rgb(255, 255, 255)"},
      {u"inactiveborder", u"rgb(0, 0, 0)", u"rgb(255, 255, 255)"},
      {u"inactivecaption", u"rgb(255, 255, 255)", u"rgb(18, 18, 18)"},
      {u"inactivecaptiontext", u"rgb(128, 128, 128)", u"rgb(128, 128, 128)"},
      {u"infobackground", u"rgb(255, 255, 255)", u"rgb(18, 18, 18)"},
      {u"infotext", u"rgb(0, 0, 0)", u"rgb(255, 255, 255)"},
      {u"menu", u"rgb(255, 255, 255)", u"rgb(18, 18, 18)"},
      {u"menutext", u"rgb(0, 0, 0)", u"rgb(255, 255, 255)"},
      {u"scrollbar", u"rgb(255, 255, 255)", u"rgb(18, 18, 18)"},
      {u"threeddarkshadow", u"rgb(0, 0, 0)", u"rgb(255, 255, 255)"},
      {u"threedface", u"rgb(240, 240, 240)", u"rgb(107, 107, 107)"},
      {u"threedhighlight", u"rgb(0, 0, 0)", u"rgb(255, 255, 255)"},
      {u"threedlightshadow", u"rgb(0, 0, 0)", u"rgb(255, 255, 255)"},
      {u"threedshadow", u"rgb(0, 0, 0)", u"rgb(255, 255, 255)"},
      {u"window", u"rgb(255, 255, 255)", u"rgb(18, 18, 18)"},
      {u"windowframe", u"rgb(0, 0, 0)", u"rgb(255, 255, 255)"},
      {u"windowtext", u"rgb(0, 0, 0)", u"rgb(255, 255, 255)"},
      {u"-webkit-link", u"rgb(0, 0, 238)", u"rgb(158, 158, 255)"},
      {u"-webkit-activelink", u"rgb(255, 0, 0)", u"rgb(255, 158, 158)"},
  };
  for (const auto& test : kCases) {
    SCOPED_TRACE(std::string(test.keyword.begin(), test.keyword.end()));
    EXPECT_EQ(Text(Resolve(test.keyword)), test.light);
    EXPECT_EQ(Text(Resolve(test.keyword, /*is_dark=*/true)), test.dark);
  }
  EXPECT_FALSE(Resolve(u"canvas").SystemColorKeyword() == CssValueId::kInvalid);
  EXPECT_FALSE(Resolve(u"background").SystemColorKeyword() ==
               CssValueId::kInvalid);
}

TEST(ColorResolutionTest, SystemThemes) {
  const auto color = [](CssValueId keyword, std::string_view theme,
                        bool is_dark = true) {
    return SystemColor(keyword, is_dark, ContrastThemeNamed(theme).value())
        .SerializeAsCssColor();
  };
  // Both color schemes have the theme's.
  EXPECT_EQ(color(CssValueId::kCanvas, "desert"), u"rgb(255, 250, 239)");
  EXPECT_EQ(color(CssValueId::kCanvas, "desert", /*is_dark=*/false),
            u"rgb(255, 250, 239)");
  EXPECT_EQ(color(CssValueId::kLinktext, "aquatic"), u"rgb(117, 233, 252)");
  EXPECT_EQ(color(CssValueId::kButtonborder, "dusk"), u"rgb(182, 246, 240)");
  EXPECT_EQ(color(CssValueId::kHighlight, "night-sky"), u"rgb(214, 180, 253)");
  // What Chrome has no color of Windows for is its own.
  EXPECT_EQ(color(CssValueId::kMark, "dusk"), u"rgb(255, 255, 0)");
  EXPECT_EQ(color(CssValueId::kCanvastext, "high-contrast-1"),
            u"rgb(255, 255, 0)");
  EXPECT_EQ(color(CssValueId::kCanvastext, "high-contrast-2"),
            u"rgb(0, 255, 0)");
  EXPECT_EQ(color(CssValueId::kHighlight, "high-contrast-black"),
            u"rgb(26, 235, 255)");
  EXPECT_EQ(color(CssValueId::kGraytext, "high-contrast-white"),
            u"rgb(96, 0, 0)");
  EXPECT_FALSE(ContrastThemeNamed("none"));

  // Windows 10's own differ from 11's in one, and only in the light color
  // scheme, as the dark one has Chrome's.
  const auto highlight = [](SystemTheme theme, bool is_dark) {
    return SystemColor(CssValueId::kHighlight, is_dark, theme)
        .SerializeAsCssColor();
  };
  EXPECT_EQ(highlight(SystemTheme::kWindows11, /*is_dark=*/false),
            u"rgb(0, 120, 212)");
  EXPECT_EQ(highlight(SystemTheme::kWindows10, /*is_dark=*/false),
            u"rgb(0, 120, 215)");
  EXPECT_EQ(highlight(SystemTheme::kWindows10, /*is_dark=*/true),
            u"rgb(25, 103, 210)");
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
