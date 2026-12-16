// Copyright 2017 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of how images are parsed, which are Blink's of image-set(),
// light-dark() and paint() as images and of whether two gradients are equal.
// css_paint_properties_test.cc has the texts of every kind of image.
//
// Upstream: third_party/blink/renderer/core/css/css_gradient_value_test.cc
// Upstream: third_party/blink/renderer/core/css/parser/css_property_parser_test.cc

#include "mitto/css/css_image_parsing.h"

#include <string>
#include <string_view>
#include <utility>

#include "base/check_op.h"
#include "base/memory/scoped_refptr.h"
#include "base/strings/strcat.h"
#include "mitto/css/css_image_values.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_list.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

scoped_refptr<const CssValue> BackgroundImage(
    std::u16string_view text,
    const CssParserContext& context = *MakeTestParserContext()) {
  return ParseTestValue(CssPropertyId::kBackgroundImage, text, context);
}

// The text of the image-set() that is the only layer of `text`.
std::u16string ImageSetText(std::u16string_view text) {
  const scoped_refptr<const CssValue> value = BackgroundImage(text);
  if (!value) {
    return u"none";
  }
  const auto& layers = To<CssValueList>(*value);
  CHECK_EQ(layers.size(), 1u);
  return To<CssImageSetValue>(layers.Item(0)).CssText();
}

TEST(CssPropertyParserTest, ImageSetDefaultResolution) {
  EXPECT_EQ(u"image-set(url(\"foo\") 1x)",
            ImageSetText(u"image-set(url(foo))"));
}

TEST(CssPropertyParserTest, ImageSetResolutionUnitX) {
  EXPECT_EQ(u"image-set(url(\"foo\") 3x)",
            ImageSetText(u"image-set(url(foo) 3x)"));
}

TEST(CssPropertyParserTest, ImageSetResolutionUnitDppx) {
  EXPECT_EQ(u"image-set(url(\"foo\") 3dppx)",
            ImageSetText(u"image-set(url(foo) 3dppx)"));
}

TEST(CssPropertyParserTest, ImageSetResolutionUnitDpi) {
  EXPECT_EQ(u"image-set(url(\"foo\") 96dpi)",
            ImageSetText(u"image-set(url(foo) 96dpi)"));
}

TEST(CssPropertyParserTest, ImageSetResolutionUnitDpcm) {
  EXPECT_EQ(u"image-set(url(\"foo\") 37dpcm)",
            ImageSetText(u"image-set(url(foo) 37dpcm)"));
}

TEST(CssPropertyParserTest, ImageSetZeroResolution) {
  EXPECT_EQ(u"image-set(url(\"foo\") 0x)",
            ImageSetText(u"image-set(url(foo) 0x)"));
}

TEST(CssPropertyParserTest, ImageSetCalcResolutionUnitX) {
  EXPECT_EQ(u"image-set(url(\"foo\") calc(1dppx))",
            ImageSetText(u"image-set(url(foo) calc(1x))"));
}

TEST(CssPropertyParserTest, ImageSetCalcNegativerResolution) {
  EXPECT_EQ(u"image-set(url(\"foo\") calc(-1dppx))",
            ImageSetText(u"image-set(url(foo) calc(-1x))"));
}

TEST(CssPropertyParserTest, ImageSetAddCalcResolutionUnitX) {
  EXPECT_EQ(u"image-set(url(\"foo\") calc(5dppx))",
            ImageSetText(u"image-set(url(foo) calc(2x + 3x))"));
}

TEST(CssPropertyParserTest, ImageSetSubCalcResolutionUnitX) {
  EXPECT_EQ(u"image-set(url(\"foo\") calc(1dppx))",
            ImageSetText(u"image-set(url(foo) calc(2x - 1x))"));
}

TEST(CssPropertyParserTest, ImageSetMultCalcResolutionUnitX) {
  EXPECT_EQ(u"image-set(url(\"foo\") calc(6dppx))",
            ImageSetText(u"image-set(url(foo) calc(2x * 3))"));
}

TEST(CssPropertyParserTest, ImageSetMultCalcNegativeResolution) {
  EXPECT_EQ(u"image-set(url(\"foo\") calc(-1dppx))",
            ImageSetText(u"image-set(url(foo) calc(1 * -1x))"));
}

TEST(CssPropertyParserTest, ImageSetMultCalcNegativeNumberResolution) {
  EXPECT_EQ(u"image-set(url(\"foo\") calc(-1dppx))",
            ImageSetText(u"image-set(url(foo) calc(-1 * 1x))"));
}

TEST(CssPropertyParserTest, ImageSetDivCalcResolutionUnitX) {
  EXPECT_EQ(u"image-set(url(\"foo\") calc(2dppx))",
            ImageSetText(u"image-set(url(foo) calc(6x / 3))"));
}

TEST(CssPropertyParserTest, ImageSetAddCalcResolutionUnitDpiWithX) {
  EXPECT_EQ(u"image-set(url(\"foo\") calc(3dppx))",
            ImageSetText(u"image-set(url(foo) calc(96dpi + 2x))"));
}

TEST(CssPropertyParserTest, ImageSetAddCalcResolutionUnitDpiWithDpi) {
  EXPECT_EQ(u"image-set(url(\"foo\") calc(2dppx))",
            ImageSetText(u"image-set(url(foo) calc(96dpi + 96dpi))"));
}

TEST(CssPropertyParserTest, ImageSetSubCalcResolutionUnitDpiFromX) {
  EXPECT_EQ(u"image-set(url(\"foo\") calc(1dppx))",
            ImageSetText(u"image-set(url(foo) calc(2x - 96dpi))"));
}

TEST(CssPropertyParserTest, ImageSetCalcResolutionUnitDppx) {
  EXPECT_EQ(u"image-set(url(\"foo\") calc(6dppx))",
            ImageSetText(u"image-set(url(foo) calc(2dppx * 3))"));
}

TEST(CssPropertyParserTest, ImageSetCalcResolutionUnitDpi) {
  EXPECT_EQ(u"image-set(url(\"foo\") calc(1dppx))",
            ImageSetText(u"image-set(url(foo) calc(32dpi * 3))"));
}

TEST(CssPropertyParserTest, ImageSetCalcResolutionUnitDpcm) {
  EXPECT_EQ(u"image-set(url(\"foo\") calc(1dppx))",
            ImageSetText(u"image-set(url(foo) calc(1dpcm * 37.79532))"));
}

TEST(CssPropertyParserTest, ImageSetCalcMaxInf) {
  EXPECT_EQ(
      u"image-set(url(\"foo\") calc(infinity * 1dppx))",
      ImageSetText(u"image-set(url(foo) calc(1 * max(INFinity * 3x, 0dpcm)))"));
}

TEST(CssPropertyParserTest, ImageSetCalcMinInf) {
  EXPECT_EQ(
      u"image-set(url(\"foo\") calc(0dppx))",
      ImageSetText(u"image-set(url(foo) calc(1 * min(inFInity * 4x, 0dpi)))"));
}

TEST(CssPropertyParserTest, ImageSetCalcMinMaxNan) {
  EXPECT_EQ(
      u"image-set(url(\"foo\") calc(NaN * 1dppx))",
      ImageSetText(u"image-set(url(foo) calc(1dppx * max(0, min(10, NaN))))"));
}

TEST(CssPropertyParserTest, ImageSetCalcClamp) {
  EXPECT_EQ(
      u"image-set(url(\"foo\") calc(0dppx))",
      ImageSetText(
          u"image-set(url(foo) calc(1dppx * clamp(-Infinity, 0, infinity)))"));
}

TEST(CssPropertyParserTest, ImageSetCalcClampLeft) {
  EXPECT_EQ(
      u"image-set(url(\"foo\") calc(0dppx))",
      ImageSetText(
          u"image-set(url(foo) calc(1dppx * clamp(0, -Infinity, infinity)))"));
}

TEST(CssPropertyParserTest, ImageSetCalcClampRight) {
  EXPECT_EQ(
      u"image-set(url(\"foo\") calc(0dppx))",
      ImageSetText(
          u"image-set(url(foo) calc(1dppx * clamp(-Infinity, infinity, 0)))"));
}

TEST(CssPropertyParserTest, ImageSetCalcClampNan) {
  EXPECT_EQ(u"image-set(url(\"foo\") calc(NaN * 1dppx))",
            ImageSetText(u"image-set(url(foo) calc(1 * clamp(-INFINITY*0dppx, "
                         u"0dppx, infiniTY*0dppx)))"));
}

TEST(CssPropertyParserTest, ImageSetUrlFunction) {
  EXPECT_EQ(u"image-set(url(\"foo\") 1x)",
            ImageSetText(u"image-set(url('foo') 1x)"));
}

TEST(CssPropertyParserTest, ImageSetUrlFunctionEmptyStrUrl) {
  EXPECT_EQ(u"image-set(url(\"\") 1x)", ImageSetText(u"image-set(url('') 1x)"));
}

TEST(CssPropertyParserTest, ImageSetUrlFunctionNoQuotationMarks) {
  EXPECT_EQ(u"image-set(url(\"foo\") 1x)",
            ImageSetText(u"image-set(url(foo) 1x)"));
}

TEST(CssPropertyParserTest, ImageSetNoUrlFunction) {
  EXPECT_EQ(u"image-set(url(\"foo\") 1x)",
            ImageSetText(u"image-set('foo' 1x)"));
}

TEST(CssPropertyParserTest, ImageSetEmptyStrUrl) {
  EXPECT_EQ(u"image-set(url(\"\") 1x)", ImageSetText(u"image-set('' 1x)"));
}

TEST(CssPropertyParserTest, ImageSetLinearGradient) {
  EXPECT_EQ(u"image-set(linear-gradient(red, blue) 1x)",
            ImageSetText(u"image-set(linear-gradient(red, blue) 1x)"));
}

TEST(CssPropertyParserTest, ImageSetRepeatingLinearGradient) {
  EXPECT_EQ(
      u"image-set(repeating-linear-gradient(red, blue 25%) 1x)",
      ImageSetText(u"image-set(repeating-linear-gradient(red, blue 25%) 1x)"));
}

TEST(CssPropertyParserTest, ImageSetRadialGradient) {
  EXPECT_EQ(u"image-set(radial-gradient(red, blue) 1x)",
            ImageSetText(u"image-set(radial-gradient(red, blue) 1x)"));
}

TEST(CssPropertyParserTest, ImageSetRepeatingRadialGradient) {
  EXPECT_EQ(
      u"image-set(repeating-radial-gradient(red, blue 25%) 1x)",
      ImageSetText(u"image-set(repeating-radial-gradient(red, blue 25%) 1x)"));
}

TEST(CssPropertyParserTest, ImageSetConicGradient) {
  EXPECT_EQ(u"image-set(conic-gradient(red, blue) 1x)",
            ImageSetText(u"image-set(conic-gradient(red, blue) 1x)"));
}

TEST(CssPropertyParserTest, ImageSetRepeatingConicGradient) {
  EXPECT_EQ(
      u"image-set(repeating-conic-gradient(red, blue 25%) 1x)",
      ImageSetText(u"image-set(repeating-conic-gradient(red, blue 25%) 1x)"));
}

TEST(CssPropertyParserTest, ImageSetType) {
  EXPECT_EQ(u"image-set(url(\"foo\") 1x type(\"image/png\"))",
            ImageSetText(u"image-set(url('foo') 1x type('image/png'))"));
}

TEST(CssPropertyParserTest, ImageSetEmpty) {
  EXPECT_EQ(u"none", ImageSetText(u"image-set()"));
}

TEST(CssPropertyParserTest, ImageSetMissingUrl) {
  EXPECT_EQ(u"none", ImageSetText(u"image-set(1x)"));
}

TEST(CssPropertyParserTest, ImageSetNegativeResolution) {
  EXPECT_EQ(u"none", ImageSetText(u"image-set(url(foo) -1x)"));
}

TEST(CssPropertyParserTest, ImageSetOnlyOneGradientColor) {
  EXPECT_EQ(u"image-set(linear-gradient(red) 1x)",
            ImageSetText(u"image-set(linear-gradient(red) 1x)"));
}

TEST(CssPropertyParserTest, ImageSetAddCalcMissingUnit1) {
  EXPECT_EQ(u"none", ImageSetText(u"image-set(url(foo) calc(2 + 3x))"));
}

TEST(CssPropertyParserTest, ImageSetAddCalcMissingUnit2) {
  EXPECT_EQ(u"none", ImageSetText(u"image-set(url(foo) calc(2x + 3))"));
}

TEST(CssPropertyParserTest, ImageSetSubCalcMissingUnit1) {
  EXPECT_EQ(u"none", ImageSetText(u"image-set(url(foo) calc(2 - 1x))"));
}

TEST(CssPropertyParserTest, ImageSetSubCalcMissingUnit2) {
  EXPECT_EQ(u"none", ImageSetText(u"image-set(url(foo) calc(2x - 1))"));
}

TEST(CssPropertyParserTest, ImageSetMultCalcDoubleX) {
  EXPECT_EQ(u"none", ImageSetText(u"image-set(url(foo) calc(2x * 3x))"));
}

TEST(CssPropertyParserTest, ImageSetDivCalcDoubleX) {
  EXPECT_EQ(u"none", ImageSetText(u"image-set(url(foo) calc(6x / 3x))"));
}

// Paint worklets run in a secure context alone. Chrome leaves the arguments of
// paint() off.
TEST(CssPropertyParserTest, PaintFunction) {
  CssParserContext::Options options;
  options.is_secure_context = true;
  const auto secure =
      base::MakeRefCounted<CssParserContext>(std::move(options));
  const scoped_refptr<const CssValue> value =
      BackgroundImage(u"paint(foo)", *secure);
  ASSERT_TRUE(value);
  EXPECT_TRUE(DynamicTo<CssValueList>(value));
  EXPECT_EQ(u"paint(foo)", value->CssText());
  EXPECT_FALSE(BackgroundImage(u"paint(foo bar)", *secure));
  EXPECT_FALSE(BackgroundImage(u"paint(bar, 10px, red,)", *secure));
  EXPECT_FALSE(BackgroundImage(u"paint(bar, 10px, red)", *secure));
  EXPECT_FALSE(BackgroundImage(u"paint(foo)"));
}

constexpr struct {
  std::u16string_view value;
  bool valid;
} kLightDarkImages[] = {
    {u"light-dark()", false},
    {u"light-dark(url(light.png))", false},
    {u"light-dark(url(light.png) url(dark.png))", false},
    {u"light-dark(url(light.png),,url(dark.png))", false},
    {u"light-dark(url(light.png), url(dark.png))", true},
    {u"light-dark(url(light.png), none)", true},
    {u"light-dark(none, -webkit-image-set(url(dark.png) 1x))", true},
    {u"light-dark(none, image-set(url(dark.png) 1x))", true},
    {u"light-dark(  none  ,  none   )", true},
    {u"light-dark(  url(light.png)  ,  url(dark.png)   )", true},
};

TEST(CssPropertyParserTest, LightDarkAuthor) {
  const scoped_refptr<const CssParserContext> context = MakeTestParserContext(
      CssParserMode::kHtmlStandardMode, "CSSLightDarkImage");
  EXPECT_TRUE(ParseTestValue(CssPropertyId::kColor,
                             u"light-dark(#000000, #ffffff)", *context));
  EXPECT_TRUE(ParseTestValue(CssPropertyId::kColor, u"light-dark(red, green)",
                             *context));
  EXPECT_FALSE(
      BackgroundImage(u"light-dark(url(light.png), url(dark.png))", *context));
}

TEST(CssPropertyParserTest, LightDarkImageAuthor) {
  for (const auto& test : kLightDarkImages) {
    SCOPED_TRACE(test.value);
    EXPECT_EQ(test.valid, BackgroundImage(test.value) != nullptr);
  }
}

TEST(CssPropertyParserTest, UaLightDarkBackgroundImage) {
  const scoped_refptr<const CssParserContext> context =
      MakeTestParserContext(CssParserMode::kUaSheetMode);
  for (const auto& test : kLightDarkImages) {
    SCOPED_TRACE(test.value);
    EXPECT_EQ(test.valid, BackgroundImage(test.value, *context) != nullptr);
  }
}

TEST(CssPropertyParserTest, UaLightDarkBackgroundShorthand) {
  for (const auto& test : kLightDarkImages) {
    SCOPED_TRACE(test.value);
    const scoped_refptr<const CssPropertyValueSet> set =
        ParseTestDeclarations(base::StrCat({u"background: ", test.value}),
                              CssParserMode::kUaSheetMode);
    EXPECT_EQ(test.valid, set->HasProperty(CssPropertyId::kBackgroundImage));
  }
}

TEST(CssGradientValueTest, RadialGradientEquals) {
  const auto equal = [](std::u16string_view first, std::u16string_view second) {
    return *BackgroundImage(first) == *BackgroundImage(second);
  };
  EXPECT_TRUE(equal(
      u"radial-gradient(circle closest-corner at 100px 60px, blue, red)",
      u"radial-gradient(circle closest-corner at 100px 60px, blue, red)"));
  EXPECT_TRUE(equal(u"radial-gradient(100px 150px at 100px 60px, blue, red)",
                    u"radial-gradient(100px 150px at 100px 60px, blue, red)"));
  EXPECT_TRUE(
      equal(u"radial-gradient(100px 150px at 100px 60px, blue, red)",
            u"radial-gradient(ellipse 100px 150px at 100px 60px, blue, red)"));
  EXPECT_TRUE(equal(u"radial-gradient(100px at 100px 60px, blue, red)",
                    u"radial-gradient(circle 100px at 100px 60px, blue, red)"));
  EXPECT_TRUE(equal(
      u"radial-gradient(closest-corner at 100px 60px, blue, red)",
      u"radial-gradient(ellipse closest-corner at 100px 60px, blue, red)"));
  EXPECT_TRUE(equal(
      u"radial-gradient(ellipse at 100px 60px, blue, red)",
      u"radial-gradient(ellipse farthest-corner at 100px 60px, blue, red)"));
  EXPECT_FALSE(equal(
      u"radial-gradient(circle closest-corner at 100px 60px, blue, red)",
      u"radial-gradient(circle farthest-side  at 100px 60px, blue, red)"));
  EXPECT_FALSE(equal(
      u"radial-gradient(circle at 100px 60px, blue, red)",
      u"radial-gradient(circle farthest-side  at 100px 60px, blue, red)"));
  EXPECT_FALSE(equal(
      u"radial-gradient(100px 150px at 100px 60px, blue, red)",
      u"radial-gradient(circle farthest-side  at 100px 60px, blue, red)"));
  EXPECT_FALSE(equal(u"radial-gradient(100px 150px at 100px 60px, blue, red)",
                     u"radial-gradient(100px at 100px 60px, blue, red)"));
}

// Only those of a linear gradient look at the prefix.
TEST(CssGradientValueTest, PrefixedGradientEquals) {
  EXPECT_TRUE(*BackgroundImage(u"radial-gradient(red, blue)") ==
              *BackgroundImage(u"-webkit-radial-gradient(red, blue)"));
  EXPECT_FALSE(*BackgroundImage(u"radial-gradient(red, blue)") ==
               *BackgroundImage(u"-webkit-gradient(radial, 0 0, 0, 0 0, 0, "
                                u"from(red), to(blue))"));
  EXPECT_FALSE(*BackgroundImage(u"linear-gradient(red, blue)") ==
               *BackgroundImage(u"-webkit-linear-gradient(red, blue)"));
}

}  // namespace

}  // namespace mitto
