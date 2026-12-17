// Copyright 2024 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Copyright 2026 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of how a color is parsed, which are Blink's of its color functions
// and of the values they give, with more texts of colors that Chrome for
// Testing 157 gave.
//
// Upstream: third_party/blink/renderer/core/css/properties/css_color_function_parser_test.cc
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils_test.cc
// Upstream: third_party/blink/renderer/core/css/parser/css_property_parser_test.cc
// Upstream: third_party/blink/renderer/core/css/css_relative_color_value_test.cc
// Upstream: third_party/blink/renderer/core/css/css_alpha_color_value_test.cc
// Upstream: third_party/blink/renderer/core/css/css_light_dark_value_pair_test.cc

#include "mitto/css/css_color_parsing.h"

#include <string>
#include <string_view>

#include "base/check_op.h"
#include "base/memory/scoped_refptr.h"
#include "base/strings/strcat.h"
#include "mitto/css/color.h"
#include "mitto/css/css_color_values.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_parser.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

scoped_refptr<const CssValue> ParseColor(
    std::u16string_view text,
    CssParserMode mode = CssParserMode::kHtmlStandardMode) {
  return ParseTestValue(CssPropertyId::kColor, text,
                        *MakeTestParserContext(mode));
}

std::u16string ColorText(std::u16string_view text) {
  const scoped_refptr<const CssValue> value = ParseColor(text);
  return value ? value->CssText() : u"does not parse";
}

// Whether each color keeps the text it was parsed from.
template <typename Value, size_t N>
void ExpectKeepsText(const std::u16string_view (&texts)[N]) {
  for (const std::u16string_view text : texts) {
    SCOPED_TRACE(text);
    const scoped_refptr<const CssValue> value = ParseColor(text);
    ASSERT_TRUE(value);
    EXPECT_TRUE(Value::Is(*value));
    EXPECT_EQ(text, value->CssText());
  }
}

bool IsKeyword(const CssValue* value, CssValueId id) {
  const auto* keyword = DynamicTo<CssIdentifierValue>(value);
  return keyword && keyword->value_id() == id;
}

TEST(CssColorParsingTest, KeywordsAndHexColors) {
  EXPECT_TRUE(IsKeyword(ParseColor(u"blue").get(), CssValueId::kBlue));
  EXPECT_TRUE(IsKeyword(ParseColor(u"Canvas").get(), CssValueId::kCanvas));
  EXPECT_TRUE(
      IsKeyword(ParseColor(u"currentcolor").get(), CssValueId::kCurrentcolor));
  EXPECT_TRUE(
      IsKeyword(ParseColor(u"ActiveBorder").get(), CssValueId::kActiveborder));
  EXPECT_EQ(u"rgb(170, 187, 204)", ColorText(u"#abc"));
  EXPECT_EQ(u"rgba(170, 187, 204, 0.867)", ColorText(u"#abcd"));
  EXPECT_FALSE(ParseColor(u"#abcde"));
  EXPECT_FALSE(ParseColor(u"blu"));
}

TEST(CssColorParsingTest, HexColorsWithAlphaDisabled) {
  const scoped_refptr<const CssParserContext> context = MakeTestParserContext(
      CssParserMode::kHtmlStandardMode, "CSSHexAlphaColor");
  for (const std::u16string_view text : {u"#abc", u"#aabbcc"}) {
    EXPECT_TRUE(ParseTestValue(CssPropertyId::kColor, text, *context));
  }
  for (const std::u16string_view text : {u"#abcd", u"#aabbccdd"}) {
    EXPECT_FALSE(ParseTestValue(CssPropertyId::kColor, text, *context));
  }
}

TEST(CssColorParsingTest, ColorFunction) {
  const scoped_refptr<const CssValue> value = ParseColor(u"rgba(0, 0, 0, 1)");
  ASSERT_TRUE(value);
  EXPECT_TRUE(Color::kBlack == To<CssColor>(*value).Value());
  EXPECT_FALSE(ParseColor(u"rgba(123 45"));
}

TEST(CssColorParsingTest, InternalColorsOnlyAllowedInUaMode) {
  for (const std::u16string_view text :
       {u"-internal-spelling-error-color", u"-internal-grammar-error-color",
        u"-internal-search-color", u"-internal-search-text-color",
        u"-internal-current-search-color",
        u"-internal-current-search-text-color"}) {
    SCOPED_TRACE(text);
    EXPECT_FALSE(ParseColor(text));
    EXPECT_FALSE(ParseColor(text, CssParserMode::kHtmlQuirksMode));
    EXPECT_TRUE(ParseColor(text, CssParserMode::kUaSheetMode));
  }
}

// A color that does not parse leaves the stream where it was.
TEST(CssColorParsingTest, ConsumeColorRangePreservation) {
  for (const std::u16string_view text :
       {u"color-mix(42deg)", u"contrast-color(42deg)", u"rgb(1 2)"}) {
    SCOPED_TRACE(text);
    CssTokenStream stream(text);
    CssParserLocalContext local_context(CssPropertyName(CssPropertyId::kColor),
                                        CssPropertyId::kInvalid);
    EXPECT_FALSE(css_parsing_utils::ConsumeColor(
        stream, *MakeTestParserContext(), local_context));
    EXPECT_EQ(0u, stream.Offset());
  }
}

TEST(CssColorParsingTest, RelativeColorWithKeywordBase) {
  const scoped_refptr<const CssValue> value =
      ParseColor(u"rgb(from red r g b)");
  ASSERT_TRUE(value);
  const auto& color = To<CssRelativeColorValue>(*value);
  EXPECT_TRUE(IsKeyword(&color.OriginColor(), CssValueId::kRed));
  EXPECT_TRUE(Color::ColorSpace::kSRGBLegacy ==
              color.ColorInterpolationSpace());
  EXPECT_TRUE(IsKeyword(color.Channels()[0].get(), CssValueId::kR));
  EXPECT_TRUE(IsKeyword(color.Channels()[1].get(), CssValueId::kG));
  EXPECT_TRUE(IsKeyword(color.Channels()[2].get(), CssValueId::kB));
  EXPECT_FALSE(color.Alpha());

  EXPECT_FALSE(ParseColor(u"rgb(from red h s l)"));
}

TEST(CssColorParsingTest, RelativeColorWithCurrentcolorBase) {
  const scoped_refptr<const CssValue> value =
      ParseColor(u"rgb(from currentcolor 1 calc(g) b / calc(alpha / 2))");
  ASSERT_TRUE(value);
  const auto& color = To<CssRelativeColorValue>(*value);
  EXPECT_TRUE(IsKeyword(&color.OriginColor(), CssValueId::kCurrentcolor));
  EXPECT_TRUE(CssNumericLiteralValue::Is(*color.Channels()[0]));
  EXPECT_EQ(u"1", color.Channels()[0]->CssText());
  EXPECT_TRUE(CssMathFunctionValue::Is(*color.Channels()[1]));
  EXPECT_EQ(u"calc(g)", color.Channels()[1]->CssText());
  EXPECT_TRUE(IsKeyword(color.Channels()[2].get(), CssValueId::kB));
  ASSERT_TRUE(color.Alpha());
  EXPECT_EQ(u"calc(0.5 * alpha)", color.Alpha()->CssText());
}

TEST(CssColorParsingTest, RelativeColorWithNone) {
  const scoped_refptr<const CssValue> value =
      ParseColor(u"rgb(from currentcolor none none none / none)");
  ASSERT_TRUE(value);
  const auto& color = To<CssRelativeColorValue>(*value);
  for (const CssRelativeColorValue::Channel& channel : color.Channels()) {
    EXPECT_TRUE(IsKeyword(channel.get(), CssValueId::kNone));
  }
  EXPECT_TRUE(IsKeyword(color.Alpha(), CssValueId::kNone));
}

TEST(CssColorParsingTest, RelativeColorWithColorMixBase) {
  const scoped_refptr<const CssValue> value = ParseColor(
      u"rgb(from color-mix(in srgb, currentColor 50%, green) r g b)");
  ASSERT_TRUE(value);
  const auto& origin =
      To<CssColorMixValue>(To<CssRelativeColorValue>(*value).OriginColor());
  EXPECT_TRUE(IsKeyword(origin.First().color.get(), CssValueId::kCurrentcolor));
  EXPECT_TRUE(IsKeyword(origin.Second().color.get(), CssValueId::kGreen));
}

TEST(CssColorParsingTest, RelativeColorKeepsItsText) {
  ExpectKeepsText<CssRelativeColorValue>({
      u"rgb(from currentcolor r g b)",
      u"hsl(from currentcolor h s l / 0.5)",
      u"hwb(from currentcolor h w b)",
      u"lab(from currentcolor l a b)",
      u"oklab(from currentcolor l a b)",
      u"lch(from currentcolor l c h)",
      u"oklch(from currentcolor l c h)",
      u"color(from currentcolor srgb r g b)",
      u"rgb(from currentcolor none none none)",
      u"rgb(from currentcolor b g r / none)",
  });

  const scoped_refptr<const CssValue> color =
      ParseColor(u"rgb(from currentcolor 1 calc(g) b)");
  ASSERT_TRUE(color);
  EXPECT_TRUE(*color == *ParseColor(u"rgb(from currentcolor 1 calc(g) b)"));
  EXPECT_FALSE(*color == *ParseColor(u"rgb(from currentcolor 1 g b)"));
}

TEST(CssColorParsingTest, ResolvedColors) {
  struct {
    std::u16string_view text;
    std::u16string_view serialized;
  } tests[] = {
      // A negative saturation, lightness, whiteness or blackness is 0.
      {u"hsl(120 -50% 50%)", u"rgb(128, 128, 128)"},
      {u"hsl(120 -50% 50% / 0.5)", u"rgba(128, 128, 128, 0.5)"},
      {u"hsl(120 50% -20%)", u"rgb(0, 0, 0)"},
      {u"hwb(120 -30% 50%)", u"rgb(0, 128, 0)"},
      {u"hwb(120 30% -50%)", u"rgb(77, 255, 77)"},
      {u"hwb(120 -30% -50% / 0.5)", u"rgba(0, 255, 0, 0.5)"},
      {u"lab(50% 100% -100%)", u"lab(50 125 -125)"},
      {u"lab(50% 50% -50%)", u"lab(50 62.5 -62.5)"},
      {u"lab(150 50 50)", u"lab(100 50 50)"},
      {u"lab(-50 50 50)", u"lab(0 50 50)"},
      {u"lab(150% 0 0)", u"lab(100 0 0)"},
      {u"lab(50% 100% -100% / 0.5)", u"lab(50 125 -125 / 0.5)"},
      {u"oklab(100% 100% -100%)", u"oklab(1 0.4 -0.4)"},
      {u"oklab(50% 50% -50%)", u"oklab(0.5 0.2 -0.2)"},
      {u"oklab(1.5 0.2 0.2)", u"oklab(1 0.2 0.2)"},
      {u"oklab(-0.5 0.2 0.2)", u"oklab(0 0.2 0.2)"},
      {u"oklab(150% 0 0)", u"oklab(1 0 0)"},
      {u"oklab(100% 100% -100% / 0.5)", u"oklab(1 0.4 -0.4 / 0.5)"},
      {u"lch(50% 100% 180)", u"lch(50 150 180)"},
      {u"lch(50% 50% 90)", u"lch(50 75 90)"},
      {u"lch(150 100 90)", u"lch(100 100 90)"},
      {u"lch(-50 100 90)", u"lch(0 100 90)"},
      {u"lch(50 -100 90)", u"lch(50 0 90)"},
      {u"lch(150% 0 0)", u"lch(100 0 0)"},
      {u"lch(50% 100% 180 / 0.5)", u"lch(50 150 180 / 0.5)"},
      {u"oklch(100% 100% 180)", u"oklch(1 0.4 180)"},
      {u"oklch(50% 50% 90)", u"oklch(0.5 0.2 90)"},
      {u"oklch(1.5 0.3 90)", u"oklch(1 0.3 90)"},
      {u"oklch(-0.5 0.3 90)", u"oklch(0 0.3 90)"},
      {u"oklch(0.5 -0.3 90)", u"oklch(0.5 0 90)"},
      {u"oklch(150% 0 0)", u"oklch(1 0 0)"},
      {u"oklch(100% 100% 180 / 0.5)", u"oklch(1 0.4 180 / 0.5)"},
      {u"rgb(300 128 -50)", u"rgb(255, 128, 0)"},
      {u"rgb(300 128 -50 / 0.5)", u"rgba(255, 128, 0, 0.5)"},
      {u"rgb(150% 50% -10%)", u"rgb(255, 128, 0)"},
      {u"rgb(120% 50% -10% / 0.5)", u"rgba(255, 128, 0, 0.5)"},
  };
  for (const auto& test : tests) {
    SCOPED_TRACE(test.text);
    EXPECT_EQ(test.serialized, ColorText(test.text));
  }
}

TEST(CssColorParsingTest, CalcPreservationInLabColorSpaces) {
  for (const std::u16string_view text :
       {u"lab(calc(50) calc(25) calc(-25))",
        u"oklab(calc(0.5) calc(0.2) calc(-0.2))",
        u"lch(calc(50) calc(75) calc(180))",
        u"oklch(calc(0.5) calc(0.2) calc(180))",
        u"lab(calc(50) 25 -25 / calc(0.5))", u"lab(50 calc(25) -25)"}) {
    EXPECT_EQ(text, ColorText(text));
  }
}

// In a declaration, only a function with commas rounds its alpha to a multiple
// of 1/255. One that stands alone (css_parser_fast_paths.h) always does, and
// rgb() then rounds its channels too, as with Chrome 157's
// style.color = "rgb(1.4 2 3 / 0.5)".
TEST(CssColorParsingTest, RgbLegacyAlphaQuantization) {
  const auto alone = [](std::u16string_view text) {
    return To<CssColor>(*ParseColor(text)).Value();
  };
  const auto in_declaration = [](std::u16string_view text) {
    const scoped_refptr<const CssPropertyValueSet> set =
        ParseTestDeclarations(base::StrCat({u"color: ", text}));
    CHECK_EQ(1u, set->size());
    return To<CssColor>(set->Properties().front().Value()).Value();
  };
  EXPECT_EQ(128.0f / 255, in_declaration(u"rgba(1, 2, 3, 0.5)").Alpha());
  EXPECT_EQ(0.5f, in_declaration(u"rgb(1 2 3 / 0.5)").Alpha());

  EXPECT_EQ(128.0f / 255, alone(u"rgba(1, 2, 3, 0.5)").Alpha());
  EXPECT_EQ(128.0f / 255, alone(u"rgb(1 2 3 / 0.5)").Alpha());
  EXPECT_EQ(0.5f, alone(u"rgb(1 2 3 / 50%)").Alpha());
  EXPECT_EQ(Color::FromRGB(1, 2, 3), alone(u"rgb(1.4 2 3)"));
  EXPECT_FALSE(Color::FromRGB(1, 2, 3) == in_declaration(u"rgb(1.4 2 3)"));
}

TEST(CssColorParsingTest, ColorMix) {
  struct {
    std::u16string_view text;
    std::u16string_view serialized;
  } tests[] = {
      {u"color-mix(in srgb, red, blue)", u"color-mix(in srgb, red, blue)"},
      {u"color-mix(in hsl longer hue, red 30%, blue)",
       u"color-mix(in hsl longer hue, red 30%, blue 70%)"},
      {u"color-mix(red, blue)", u"color-mix(red, blue)"},
      {u"color-mix(in srgb, red 0%, blue 0%)",
       u"color-mix(in srgb, red 0%, blue 0%)"},
      {u"color-mix(in srgb, 30% red, blue)",
       u"color-mix(in srgb, red 30%, blue 70%)"},
      {u"color-mix(in oklab, red, blue)", u"color-mix(red, blue)"},
      {u"color-mix(in srgb, red 101%, blue)", u"does not parse"},
      {u"color-mix(in srgb longer hue, red, blue)", u"does not parse"},
      {u"color-mix(in srgb, red)", u"does not parse"},
  };
  for (const auto& test : tests) {
    SCOPED_TRACE(test.text);
    EXPECT_EQ(test.serialized, ColorText(test.text));
  }
}

TEST(CssColorParsingTest, LightDark) {
  EXPECT_TRUE(ParseColor(u"light-dark(#000000, #ffffff)"));
  const scoped_refptr<const CssValue> keywords =
      ParseColor(u"light-dark(red, green)");
  ASSERT_TRUE(keywords);
  EXPECT_TRUE(CssLightDarkValuePair::Is(*keywords));
  EXPECT_TRUE(*keywords == *ParseColor(u"light-dark(red, green)"));
  EXPECT_FALSE(*keywords == *ParseColor(u"light-dark(red, red)"));
  EXPECT_TRUE(*ParseColor(u"light-dark(#000, #fff)") ==
              *ParseColor(u"light-dark(rgb(0, 0, 0), rgb(255, 255, 255))"));
  EXPECT_FALSE(ParseColor(u"light-dark(red)"));
}

TEST(CssColorParsingTest, AlphaFunction) {
  ExpectKeepsText<CssAlphaColorValue>({
      u"alpha(from red / 0.5)",
      u"alpha(from currentcolor / 0.5)",
      u"alpha(from currentcolor / 1)",
      u"alpha(from currentcolor / alpha)",
      u"alpha(from currentcolor / none)",
      u"alpha(from currentcolor / 50%)",
  });
  EXPECT_TRUE(ParseColor(u"alpha(from currentcolor / calc(alpha * 0.5))"));
  for (const std::u16string_view text :
       {u"alpha(from red)", u"alpha(from alpha(from currentcolor) / 0.5)",
        u"alpha(red / 0.5)", u"alpha(from / 0.5)",
        u"alpha(from red / 0.5 0.5)"}) {
    SCOPED_TRACE(text);
    EXPECT_FALSE(ParseColor(text));
  }
  EXPECT_FALSE(*ParseColor(u"alpha(from currentcolor / 0.5)") ==
               *ParseColor(u"alpha(from currentcolor / 0.8)"));
}

TEST(CssColorParsingTest, AlphaFunctionDisabled) {
  EXPECT_FALSE(
      ParseTestValue(CssPropertyId::kColor, u"alpha(from currentcolor / 0.5)",
                     *MakeTestParserContext(CssParserMode::kHtmlStandardMode,
                                            "CSSAlphaColorFunction")));
}

TEST(CssColorParsingTest, AlphaFunctionWithoutAlpha) {
  const scoped_refptr<const CssValue> value = ParseTestValue(
      CssPropertyId::kColor, u"alpha(from currentcolor)",
      *MakeTestParserContext(CssParserMode::kHtmlStandardMode,
                             "CSSAlphaColorFunctionRequiresAlpha"));
  ASSERT_TRUE(value);
  EXPECT_EQ(u"alpha(from currentcolor)", value->CssText());
  EXPECT_FALSE(*value == *ParseColor(u"alpha(from currentcolor / 1)"));
}

// A color input's value is parsed with the features of its Page.
TEST(CssColorParsingTest, ColorInputWithoutFeature) {
  constexpr std::u16string_view kText = u"color(display-p3-linear 1 0 0)";
  Color color;
  EXPECT_TRUE(
      mitto::ParseColor(color, kText, MakeTestParserContext()->features()));
  EXPECT_FALSE(
      mitto::ParseColor(color, kText,
                        MakeTestParserContext(CssParserMode::kHtmlStandardMode,
                                              "ColorSpaceDisplayP3Linear")
                            ->features()));
}

}  // namespace

}  // namespace mitto
