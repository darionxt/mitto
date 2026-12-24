// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of the lengths, colors and transforms that parse without a
// tokenizer where they stand alone, which are Blink's of CSSParserFastPaths,
// and of where their values are others than the same text has in a declaration.
// css_property_parser_test.cc has the tests of the keywords.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_parser_fast_paths_test.cc

#include "mitto/css/css_parser_fast_paths.h"

#include <string>
#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "base/strings/strcat.h"
#include "mitto/css/color.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_value.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

std::u16string FastPathText(
    CssPropertyId property,
    std::u16string_view text,
    CssParserMode mode = CssParserMode::kHtmlStandardMode) {
  const scoped_refptr<const CssValue> value =
      FastPathParseValue(property, text, *MakeTestParserContext(mode));
  return value ? value->CssText() : u"none";
}

std::u16string FastPathColorText(std::u16string_view text) {
  Color color;
  return FastPathParseColor(text, MakeTestParserContext()->features(),
                            CssParserMode::kHtmlStandardMode, color)
             ? color.SerializeAsCssColor()
             : u"none";
}

TEST(CssParserFastPathsTest, ParseSimpleLength) {
  const auto width = [](std::u16string_view text) {
    return FastPathText(CssPropertyId::kWidth, text);
  };
  EXPECT_EQ(u"234px", width(u"234px"));
  EXPECT_EQ(u"234.567px", width(u"234.567px"));
  EXPECT_EQ(u"0.567px", width(u".567px"));
  EXPECT_EQ(u"none", width(u"234.px"));
  EXPECT_EQ(u"none", width(u"234.e2px"));
  EXPECT_EQ(u"none", width(u"."));
  // This is legal, but the fast path doesn't support it.
  EXPECT_EQ(u"none", width(u"234e2px"));

  // Not tests of Blink's from here on.
  EXPECT_EQ(u"50%", width(u"50%"));
  EXPECT_EQ(u"5px", width(u" 5PX"));
  EXPECT_EQ(u"none", width(u"5px "));
  EXPECT_EQ(u"0px", width(u"0"));
  EXPECT_EQ(u"none", width(u"5"));
  EXPECT_EQ(u"none", width(u"-5px"));
  EXPECT_EQ(u"none", width(u"一"));
  EXPECT_EQ(u"-5px", FastPathText(CssPropertyId::kLeft, u"-5px"));
  EXPECT_EQ(u"none", FastPathText(CssPropertyId::kLeft, u"--5px"));
  EXPECT_EQ(u"none", FastPathText(CssPropertyId::kLeft, u"-"));
  EXPECT_EQ(u"none", FastPathText(CssPropertyId::kZIndex, u"0"));
  EXPECT_EQ(u"5", FastPathText(CssPropertyId::kX, u"5",
                               CssParserMode::kSvgAttributeMode));
}

// Mostly to stress-test the SIMD paths.
TEST(CssParserFastPathsTest, VariousNumberOfDecimalsInLength) {
  const struct {
    std::u16string_view text;
    double expected;
  } kTestCases[] = {
      {u"0.1px", 0.1},
      {u"0.12px", 0.12},
      {u"0.123px", 0.123},
      {u"0.1234px", 0.1234},
      {u"0.12345px", 0.12345},
      {u"0.123456px", 0.123456},
      {u"0.1234567px", 0.1234567},
      {u"0.12345678px", 0.1234567},   // NOTE: Max. seven digits.
      {u"0.123456789px", 0.1234567},  // NOTE: Max. seven digits.
  };
  for (const auto& test_case : kTestCases) {
    SCOPED_TRACE(test_case.text);
    const scoped_refptr<const CssValue> value = FastPathParseValue(
        CssPropertyId::kWidth, test_case.text, *MakeTestParserContext());
    const auto* literal = DynamicTo<CssNumericLiteralValue>(value);
    ASSERT_TRUE(literal);
    EXPECT_DOUBLE_EQ(test_case.expected, literal->DoubleValue());
  }
}

TEST(CssParserFastPathsTest, ParseTransform) {
  const auto transform = [](std::u16string_view text) {
    return FastPathText(CssPropertyId::kTransform, text);
  };
  EXPECT_EQ(u"translate(5.5px, 5px)", transform(u"translate(5.5px, 5px)"));
  EXPECT_EQ(u"translate3d(5px, 5px, 10.1px)",
            transform(u"translate3d(5px, 5px, 10.1px)"));
  // Random whitespace is on purpose.
  EXPECT_EQ(
      u"translateX(5px) translateZ(20.5px) translateY(10px) scale3d(0.5, 1, "
      u"0.7) matrix3d(1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16)",
      transform(u"translateX(5px) translateZ(20.5px)   translateY(10px) "
                u"scale3d(0.5, 1, 0.7)   matrix3d(1, 2, 3, 4, 5, 6, 7, 8, 9, "
                u"10, 11, 12, 13, 14, 15, 16)   "));
  // Not on the fast path.
  // As Chrome for Testing 157 takes it, though its slow path refuses it.
  EXPECT_EQ(u"rotate(0deg) translateX(1px)",
            transform(u"rotate() translateX(1px)"));
  EXPECT_EQ(u"rotateZ(0deg) rotate(45deg)",
            transform(u"rotateZ() rotate(45deg)"));
  EXPECT_EQ(u"none", transform(u"rotate()"));
  EXPECT_EQ(u"none", transform(u"rotate( ) rotate(45deg)"));
  EXPECT_EQ(u"none", transform(u"translateX() rotate(45deg)"));
  EXPECT_EQ(u"none", transform(u"rotateX(1deg)"));
  EXPECT_EQ(u"none", transform(u"translateZ(1px) rotateX(1deg)"));
  // Not a transform.
  EXPECT_EQ(u"none", transform(u"rotateX(1deg"));
  EXPECT_EQ(u"none", transform(u"translateZ(1px) (1px, 1px) rotateX(1deg"));
}

TEST(CssParserFastPathsTest, ParseColor) {
  EXPECT_EQ(u"rgb(0, 0, 0)", FastPathColorText(u"rgba(0,0,0,1893205797.13)"));

  EXPECT_EQ(u"rgb(0, 0, 0)", FastPathColorText(u"rgba(0 0 0)"));
  EXPECT_EQ(u"rgb(0, 0, 0)", FastPathColorText(u"rgba(0 0 0 / 1)"));
  EXPECT_EQ(u"rgb(0, 0, 0)", FastPathColorText(u"rgba(0, 0, 0, 1)"));
  EXPECT_EQ(u"none", FastPathColorText(u"rgba(0 0 0 0)"));
  EXPECT_EQ(u"none", FastPathColorText(u"rgba(0, 0 0 1)"));
  EXPECT_EQ(u"none", FastPathColorText(u"rgba(0, 0, 0 / 1)"));
  EXPECT_EQ(u"none", FastPathColorText(u"rgba(0 0 0, 1)"));

  EXPECT_EQ(u"rgb(0, 0, 0)", FastPathColorText(u"rgba(0.0, 0.0, 0.0, 1.0)"));
  EXPECT_EQ(u"rgb(0, 0, 0)", FastPathColorText(u"rgb(0.0, 0.0, 0.0)"));
  EXPECT_EQ(u"rgb(0, 0, 0)", FastPathColorText(u"rgb(0.0 , 0.0,0.0)"));
  EXPECT_EQ(u"rgb(255, 255, 255)",
            FastPathColorText(u"rgb(254.5, 254.5, 254.5)"));
}

// Blink's InternalColorsOnlyAllowedInUaMode, through MaybeParseValue(): a color
// keyword alone is that keyword, of a gap's rule too, and an internal one only
// in a user agent sheet.
TEST(CssParserFastPathsTest, ParseColorKeyword) {
  for (const CssParserMode mode :
       {CssParserMode::kHtmlStandardMode, CssParserMode::kHtmlQuirksMode,
        CssParserMode::kUaSheetMode}) {
    EXPECT_EQ(u"blue", FastPathText(CssPropertyId::kColor, u"blue", mode));
  }
  for (const std::u16string_view keyword :
       {u"-internal-spelling-error-color", u"-internal-grammar-error-color",
        u"-internal-search-color", u"-internal-search-text-color",
        u"-internal-current-search-color",
        u"-internal-current-search-text-color"}) {
    SCOPED_TRACE(keyword);
    EXPECT_EQ(u"none", FastPathText(CssPropertyId::kColor, keyword,
                                    CssParserMode::kHtmlStandardMode));
    EXPECT_EQ(u"none", FastPathText(CssPropertyId::kColor, keyword,
                                    CssParserMode::kHtmlQuirksMode));
    EXPECT_EQ(keyword, FastPathText(CssPropertyId::kColor, keyword,
                                    CssParserMode::kUaSheetMode));
  }
  EXPECT_EQ(u"currentcolor",
            FastPathText(CssPropertyId::kColumnRuleColor, u"currentcolor"));
  EXPECT_EQ(u"red", FastPathText(CssPropertyId::kRowRuleColor, u"red"));
  EXPECT_EQ(u"none", FastPathText(CssPropertyId::kColor, u"auto"));
  EXPECT_EQ(u"none", FastPathText(CssPropertyId::kWidth, u"red"));

  EXPECT_EQ(u"accentcolor",
            FastPathText(CssPropertyId::kColor, u"accentcolor"));
  const scoped_refptr<const CssValue> without_feature = FastPathParseValue(
      CssPropertyId::kColor, u"accentcolor",
      *MakeTestParserContext(CssParserMode::kHtmlStandardMode,
                             "CSSAccentColorKeyword"));
  EXPECT_FALSE(without_feature);
}

TEST(CssParserFastPathsTest, ParseHsl) {
  EXPECT_EQ(u"rgb(64, 96, 32)", FastPathColorText(u"hsl(90deg, 50%, 25%)"));
  // Implicit "deg" angle.
  EXPECT_EQ(u"rgb(64, 191, 191)", FastPathColorText(u"hsl(180, 50%, 50%)"));
  EXPECT_EQ(u"rgb(128, 159, 96)",
            FastPathColorText(u"hsl(0.25turn, 25%, 50%)"));
  EXPECT_EQ(u"rgb(191, 186, 64)", FastPathColorText(u"hsl(1.0rad, 50%, 50%)"));
  // Wraparound.
  EXPECT_EQ(u"rgb(128, 191, 64)", FastPathColorText(u"hsl(450deg, 50%, 50%)"));
  EXPECT_EQ(u"rgb(128, 191, 64)", FastPathColorText(u"hsl(4050deg, 50%, 50%)"));
  EXPECT_EQ(u"rgb(128, 191, 64)", FastPathColorText(u"hsl(-270deg, 50%, 50%)"));
  // Saturation and lightness clamping.
  EXPECT_EQ(u"rgb(255, 191, 0)", FastPathColorText(u"hsl(45deg, 150%, 50%)"));
  EXPECT_EQ(u"rgb(0, 0, 0)", FastPathColorText(u"hsl(45deg, 150%, -1000%)"));
  // hsla() without alpha.
  EXPECT_EQ(u"rgb(255, 191, 0)", FastPathColorText(u"hsla(45deg, 150%, 50%)"));
  // Stray period at the end.
  EXPECT_EQ(u"none", FastPathColorText(u"hsl(0.turn, 25%, 50%)"));
}

TEST(CssParserFastPathsTest, ParseHslWithAlpha) {
  EXPECT_EQ(u"rgba(192, 191, 191, 0.5)",
            FastPathColorText(u"hsl(30 , 1%,75%, 0.5)"));
  EXPECT_EQ(u"rgba(192, 191, 191, 0.5)",
            FastPathColorText(u"hsla(30 , 1%,75%, 0.5)"));
  EXPECT_EQ(u"rgba(192, 191, 191, 0.1)",
            FastPathColorText(u"hsla(30 1% 75% / 0.1)"));
  // Clamp alpha.
  EXPECT_EQ(u"rgb(192, 191, 191)", FastPathColorText(u"hsla(30 1% 75% / 1.2)"));
}

TEST(CssParserFastPathsTest, ParseHslInvalid) {
  // Invalid unit.
  EXPECT_EQ(u"none", FastPathColorText(u"hsl(20dag, 50%, 20%)"));
  // Mix of new and old space syntax.
  EXPECT_EQ(u"none", FastPathColorText(u"hsl(0.2, 50%, 20% 0.3)"));
  EXPECT_EQ(u"none", FastPathColorText(u"hsl(0.2, 50%, 20% / 0.3)"));
  EXPECT_EQ(u"none", FastPathColorText(u"hsl(0.2 50% 20%, 0.3)"));
  // Junk after percentage.
  EXPECT_EQ(u"none", FastPathColorText(u"hsl(0.2, 50% foo, 20% 0.3)"));
  // Stopping right before an expected %.
  EXPECT_EQ(u"none", FastPathColorText(u"hsl(9,0.6"));
}

// Not a test of Blink's. The texts are those that Chrome 157 gives once each
// value has been set alone, as by style.width = "...", and in a declaration, as
// in a style attribute: the lengths in standard mode, the colors in quirks
// mode.
TEST(CssParserFastPathsTest, ValuesAloneAndInDeclarations) {
  const struct {
    CssPropertyId property;
    std::u16string_view text;
    std::u16string_view alone;
    std::u16string_view in_declaration;
  } kTestCases[] = {
      {CssPropertyId::kWidth, u"0.00000001px", u"0px", u"1e-08px"},
      {CssPropertyId::kWidth, u"0.00000001", u"0px", u"none"},
      {CssPropertyId::kWidth, u"0.0000001", u"none", u"none"},
      {CssPropertyId::kWidth, u"1.123456789px", u"1.12346px", u"1.12346px"},
      {CssPropertyId::kWidth, u"1e3px", u"1000px", u"1000px"},
      {CssPropertyId::kWidth, u"5.px", u"none", u"none"},
      {CssPropertyId::kColor, u"123456", u"rgb(18, 52, 86)",
       u"rgb(18, 52, 86)"},
      {CssPropertyId::kColor, u"123", u"rgb(17, 34, 51)", u"rgb(0, 1, 35)"},
      {CssPropertyId::kColor, u"1e3", u"rgb(17, 238, 51)", u"none"},
      {CssPropertyId::kColor, u"1e31e3", u"rgb(30, 49, 227)", u"none"},
      {CssPropertyId::kColor, u"00", u"rgb(0, 0, 0)", u"rgb(0, 0, 0)"},
      {CssPropertyId::kColor, u"+12345", u"rgb(1, 35, 69)", u"rgb(1, 35, 69)"},
      {CssPropertyId::kColor, u"  123456", u"rgb(18, 52, 86)",
       u"rgb(18, 52, 86)"},
      {CssPropertyId::kColor, u"12px56", u"none", u"none"},
  };
  for (const auto& test_case : kTestCases) {
    SCOPED_TRACE(test_case.text);
    const bool is_color = test_case.property == CssPropertyId::kColor;
    const std::u16string_view name = is_color ? u"color" : u"width";
    const CssParserMode mode = is_color ? CssParserMode::kHtmlQuirksMode
                                        : CssParserMode::kHtmlStandardMode;
    const scoped_refptr<const CssValue> value = ParseTestValue(
        test_case.property, test_case.text, *MakeTestParserContext(mode));
    EXPECT_EQ(test_case.alone, value ? value->CssText() : u"none");
    const std::u16string declaration = DeclarationsText(*ParseTestDeclarations(
        base::StrCat({name, u":", test_case.text}), mode));
    EXPECT_EQ(test_case.in_declaration == u"none"
                  ? u""
                  : base::StrCat({name, u": ", test_case.in_declaration, u";"}),
              declaration);
  }
}

}  // namespace

}  // namespace mitto
