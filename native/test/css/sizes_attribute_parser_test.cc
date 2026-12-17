// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of SizesAttributeParser and of the math functions and the media
// conditions in it, which are Blink's. Left out: those of an img element that
// is laid out, of which the tests of the Page have what a Page without layout
// gives.
//
// Upstream: third_party/blink/renderer/core/css/parser/sizes_attribute_parser_test.cc
// Upstream: third_party/blink/renderer/core/css/parser/sizes_math_function_parser_test.cc
// Upstream: third_party/blink/renderer/core/css/parser/media_condition_test.cc

#include "mitto/css/sizes_attribute_parser.h"

#include <math.h>

#include <memory>
#include <string>
#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "base/strings/strcat.h"
#include "mitto/css/css_length_resolver.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_value.h"
#include "mitto/css/media_query.h"
#include "mitto/css/media_query_parser.h"
#include "mitto/css/media_values.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

MediaValues TestMediaValues(double viewport_width, double viewport_height) {
  MediaValues values;
  values.viewport_width = viewport_width;
  values.viewport_height = viewport_height;
  values.device_width = 500;
  values.device_height = 500;
  values.device_pixel_ratio = 2.0;
  values.primary_pointer_type = kPointerTypeFine;
  values.three_d_enabled = true;
  values.media_type = "screen";
  return values;
}

float SizeOf(std::u16string_view sizes, const MediaValues& values) {
  return SizesAttributeParser(values, MediaQueryFeatures(), sizes).Size();
}

TEST(SizesAttributeParserTest, Basic) {
  const MediaValues values = TestMediaValues(500, 600);
  // A width that is no whole number gives sizes that are none either.
  const MediaValues float_values = TestMediaValues(500.5, 600);
  const struct {
    std::u16string_view sizes;
    float size;
    float float_size;
  } kTestCases[] = {
      {u"screen", 500, 500.5f},
      {u"(min-width:500px)", 500, 500.5f},
      {u"(min-width:500px) 200px", 200, 200},
      {u"(min-width:500px) 50vw", 250, 250.25f},
      {u"(min-width:500px) 200px, 400px", 200, 200},
      {u"400px, (min-width:500px) 200px", 400, 400},
      {u"40vw, (min-width:500px) 201px", 200, 200.2f},
      {u"(min-width:500px) 201px, 40vw", 201, 201},
      {u"(min-width:5000px) 40vw, 201px", 201, 201},
      {u"(min-width:500px) calc(201px), calc(40vw)", 201, 201},
      {u"(min-width:5000px) calc(40vw), calc(201px)", 201, 201},
      {u"(min-width:5000px) 200px, 400px", 400, 400},
      {u"(blalbadfsdf) 200px, 400px", 400, 400},
      {u"0", 0, 0},
      {u"-0", 0, 0},
      {u"1", 500, 500.5f},
      {u"300px, 400px", 300, 300},
      {u"(min-width:5000px) 200px, (min-width:500px) 400px", 400, 400},
      {u"", 500, 500.5f},
      {u"  ", 500, 500.5f},
      {u" /**/ ", 500, 500.5f},
      {u" /**/ 300px", 300, 300},
      {u"300px /**/ ", 300, 300},
      {u" /**/ (min-width:500px) /**/ 300px", 300, 300},
      {u"-100px, 200px", 200, 200},
      {u"-50vw, 20vw", 100, 100.1f},
      {u"50asdf, 200px", 200, 200},
      {u"asdf, 200px", 200, 200},
      {u"(max-width: 3000px) 200w, 400w", 500, 500.5f},
      {u",, , /**/ ,200px", 200, 200},
      {u"50vw", 250, 250.25f},
      {u"50vh", 300, 300},
      {u"50vmin", 250, 250.25f},
      {u"50vmax", 300, 300},
      {u"5em", 80, 80},
      {u"5rem", 80, 80},
      {u"calc(40vw*2)", 400, 400.4f},
      {u"(min-width:5000px) calc(5000px/10), (min-width:500px) calc(1200px/3)",
       400, 400},
      {u"(min-width:500px) calc(1200/3)", 500, 500.5f},
      {u"(min-width:500px) calc(1200px/(0px*14))", 500, 500.5f},
      {u"(max-width: 3000px) 200px, 400px", 200, 200},
      {u"(max-width: 3000px) 20em, 40em", 320, 320},
      {u"(max-width: 3000px) 0, 40em", 0, 0},
      {u"(max-width: 3000px) 0px, 40em", 0, 0},
      {u"(max-width: 3000px) 50vw, 40em", 250, 250.25f},
      {u"(max-width: 3000px) 50px, 40vw", 50, 50},
      {u"((),1px", 500, 500.5f},
      {u"{{},1px", 500, 500.5f},
      {u"[[],1px", 500, 500.5f},
      {u"x(x(),1px", 500, 500.5f},
      {u"(max-width: 3000px) 50.5px, 40vw", 50.5f, 50.5f},
      {u"not (blabla) 50px, 40vw", 200, 200.2f},
      {u"not (max-width: 100px) 50px, 40vw", 50, 50},
  };
  for (const auto& test : kTestCases) {
    SCOPED_TRACE(test.sizes);
    EXPECT_EQ(test.size, SizeOf(test.sizes, values));
    EXPECT_EQ(test.float_size, SizeOf(test.sizes, float_values));
  }
}

TEST(SizesAttributeParserTest, Auto) {
  const MediaValues values = TestMediaValues(500, 600);
  const struct {
    std::u16string_view sizes;
    bool is_auto;
    float size;
  } kTestCases[] = {
      {u"-10px", false, 500}, {u"0px", false, 0},   {u"27px", false, 27},
      {u"", false, 500},      {u"auto", true, 500},
  };
  for (const auto& test : kTestCases) {
    SCOPED_TRACE(test.sizes);
    const SizesAttributeParser parser(values, MediaQueryFeatures(), test.sizes);
    EXPECT_EQ(test.is_auto, parser.IsAuto());
    EXPECT_EQ(test.size, parser.Size());
  }
}

// The widths that a layout would have given an img, which Blink's tests lay
// out.
TEST(SizesAttributeParserTest, AutoOfAnImage) {
  const MediaValues values = TestMediaValues(500, 600);
  const struct {
    std::u16string_view sizes;
    SizesAutoContext context;
    float size;
  } kTestCases[] = {
      {u"auto", {.allows_auto_sizes = false, .rendered_width = 5}, 500},
      {u"auto", {.allows_auto_sizes = true, .rendered_width = 300}, 300},
      {u"auto", {.allows_auto_sizes = true, .rendered_width = 0}, 0},
      {u"auto", {.allows_auto_sizes = true, .rendered_width = 5}, 5},
      {u"auto", {.allows_auto_sizes = true, .rendered_width = 531}, 531},
      {u"auto, 123px", {.allows_auto_sizes = true, .rendered_width = 531}, 531},
      {u"auto, 123px", {.allows_auto_sizes = true}, 123},
      {u"auto, 123px",
       {.allows_auto_sizes = true, .last_auto_sizes_width = 531},
       531},
  };
  for (const auto& test : kTestCases) {
    SCOPED_TRACE(test.sizes);
    const SizesAttributeParser parser(values, MediaQueryFeatures(), test.sizes,
                                      test.context);
    EXPECT_TRUE(parser.IsAuto());
    EXPECT_EQ(test.size, parser.Size());
  }
}

// A function that is no length gives way to the source size after it.
TEST(SizesMathFunctionParserTest, Basic) {
  const MediaValues values = TestMediaValues(500, 643);
  const auto context = MakeTestParserContext();
  constexpr float kNoLength = 12345;
  const struct {
    std::u16string_view function;
    float size;
  } kTestCases[] = {
      {u"calc(500px + 10em)", 660},
      {u"calc(500px / 8)", 62.5f},
      {u"calc(500px + 2 * 10em)", 820},
      {u"calc(500px + 2*10em)", 820},
      {u"calc(500px + 0.5*10em)", 580},
      {u"calc(500px + (0.5*10em + 13px))", 593},
      {u"calc(100vw + (0.5*10em + 13px))", 593},
      {u"calc(100vh + (0.5*10em + 13px))", 736},
      {u"calc(100vh + calc(0.5*10em + 13px))", 736},
      {u"calc(100vh + (50%*10em + 13px))", kNoLength},
      {u"calc(50em+13px)", kNoLength},
      {u"calc(50em-13px)", kNoLength},
      {u"calc(500px + 10)", kNoLength},
      {u"calc(500 + 10)", kNoLength},
      {u"calc(500px + 10s)", kNoLength},
      {u"calc(500px + 1cm)", 537.795276f},
      {u"calc(500px - 10s)", kNoLength},
      {u"calc(500px - 1cm)", 462.204724f},
      {u"calc(500px - 1vw)", 495},
      {u"calc(50px*10)", 500},
      {u"calc(50px*10px)", kNoLength},
      {u"calc(50px/10px)", kNoLength},
      {u"calc(500px/10)", 50},
      {u"calc(500/10)", kNoLength},
      {u"calc(500px/0.5)", 1000},
      {u"calc(500px/.5)", 1000},
      {u"calc(500/0)", kNoLength},
      {u"calc(-500px/10)", 0},
      {u"calc(((4) * ((10px))))", 40},
      {u"calc(50px / (10 + 10))", 2.5f},
      {u"calc(50px / (10 * 10))", 0.5f},
      {u"calc(50px / (10 / 10))", 50},
      {u"calc(200px*)", kNoLength},
      {u"calc(+ +200px)", kNoLength},
      {u"calc()", kNoLength},
      {u"calc(100px + + +100px)", kNoLength},
      {u"calc(200px 200px)", kNoLength},
      {u"calc(100px * * 2)", kNoLength},
      {u"calc(100px @ 2)", kNoLength},
      {u"calc(1 flim 2)", kNoLength},
      {u"calc(100px @ 2)", kNoLength},
      {u"calc(1 flim 2)", kNoLength},
      {u"calc(1 flim (2))", kNoLength},
      {u"calc((100vw - 2 * 40px - 2 * 30px) / 3)", 120},
      {u"calc((100vw - 40px - 60px - 40px) / 3)", 120},
      {u"calc((50vw + 40px + 30px + 40px) / 3)", 120},
      {u"calc((100vw - 2 / 2 * 40px - 2 * 30px) / 4)", 100},
      {u"calc((100vw - 2 * 2 / 2 * 40px - 2 * 30px) / 3)", 120},
      {u"calc((100vw - 2 * 2 / 2 * 40px - 2 * 30px) / 3)", 120},
      {u"calc((100vw - 2 * 2 * 20px - 2 * 30px) / 3)", 120},
      {u"calc((100vw - 320px / 2 / 2 - 2 * 30px) / 3)", 120},
      {u"min()", kNoLength},
      {u"min(100px)", 100},
      {u"min(200px, 100px, 300px, 40px, 1000px)", 40},
      {u"min( 100px , 200px )", 100},
      {u"min(100, 200, 300)", kNoLength},
      {u"min(100, 200px, 300px)", kNoLength},
      {u"min(100px 200px)", kNoLength},
      {u"min(100px, , 200px)", kNoLength},
      {u"min(100px, 200px,)", kNoLength},
      {u"min(, 100px, 200px)", kNoLength},
      {u"max()", kNoLength},
      {u"max(100px)", 100},
      {u"max(200px, 100px, 300px, 40px, 1000px)", 1000},
      {u"max( 100px , 200px )", 200},
      {u"max(100, 200, 300)", kNoLength},
      {u"max(100, 200px, 300px)", kNoLength},
      {u"max(100px 200px)", kNoLength},
      {u"max(100px, , 200px)", kNoLength},
      {u"max(100px, 200px,)", kNoLength},
      {u"max(, 100px, 200px)", kNoLength},
      {u"calc(min(100px, 200px) + max(300px, 400px))", 500},
      {u"calc(max(300px, 400px) - min(100px, 200px))", 300},
      {u"calc(min(100px, 200px) * max(3, 4, 5))", 500},
      {u"calc(min(100px, 200px) / max(3, 4, 5))", 20},
      {u"max(10px, min(20px, 1em))", 16},
      {u"min(20px, max(10px, 1em))", 16},
      {u"clamp(10px, 20px, 30px)", 20},
      {u"clamp(10px, 5px, 30px)", 10},
      {u"clamp(10px, 35px, 30px)", 30},
      {u"clamp(30px, 20px, 10px)", 30},
      {u"clamp(10px, 20px, clamp(20px, 30px, 40px))", 20},
      {u"clamp()", kNoLength},
      {u"clamp( )", kNoLength},
      {u"clamp(,)", kNoLength},
      {u"clamp(1px, )", kNoLength},
      {u"clamp(, 1px)", kNoLength},
      {u"clamp(1px, 1px)", kNoLength},
      {u"clamp(1px, , 1px)", kNoLength},
      {u"clamp(, 1px, 1px)", kNoLength},
      {u"clamp(1px, 1px, )", kNoLength},
      {u"clamp(1px, 1px, 1px, )", kNoLength},
      {u"clamp(1px 1px 1px)", kNoLength},
      {u"calc(1px + 2px) )", kNoLength},
  };
  for (const auto& test : kTestCases) {
    SCOPED_TRACE(test.function);
    const float size =
        SizeOf(base::StrCat({test.function, u", 12345px"}), values);
    EXPECT_TRUE(fabsf(size - test.size) <= test.size * 1e-6f);

    // A property takes the same functions and computes the same lengths, but
    // keeps one below zero, which no source size is.
    const scoped_refptr<const CssValue> value =
        ParseTestValue(CssPropertyId::kLeft, test.function, *context);
    EXPECT_EQ(test.size != kNoLength, value != nullptr);
    if (value) {
      const double expected =
          test.function == u"calc(-500px/10)" ? -50 : test.size;
      const double length =
          To<CssPrimitiveValue>(*value).ComputeValueInCanonicalUnit(
              CssFixedLengthResolver(values.LengthSizes()));
      EXPECT_TRUE(fabs(length - expected) <= fabs(expected) * 1e-6);
    }
  }
}

TEST(MediaConditionParserTest, Basic) {
  const struct {
    std::u16string_view condition;
    // The same if it is empty.
    std::u16string_view text;
  } kTestCases[] = {
      {u"screen", u"not all"},
      {u"screen and (color)", u"not all"},
      {u"all and (min-width:500px)", u"not all"},
      {u"(min-width:500px)", u"(min-width: 500px)"},
      {u"(min-width : -100px)", u"(min-width: -100px)"},
      {u"(min-width: 100px) and print", u"not all"},
      {u"(min-width: 100px) and (max-width: 900px)", {}},
      {u"(min-width: [100px) and (max-width: 900px)", u"not all"},
      {u"not (min-width: 900px)", {}},
      {u"not ( blabla)", {}},
      {u"", {}},
      {u" ", u""},
      {u",(min-width: 500px)", u"not all"},
      {u"(min-width: 500px),", u"not all"},
      {u"(width: 1px) and (width: 2px), (width: 3px)", u"not all"},
      {u"(width: 1px) and (width: 2px), screen", u"not all"},
      {u"(min-width: 500px), (min-width: 500px)", u"not all"},
      {u"not (min-width: 500px), not (min-width: 500px)", u"not all"},
      {u"(width: 1px), screen", u"not all"},
      {u"screen, (width: 1px)", u"not all"},
      {u"screen, (width: 1px), print", u"not all"},
  };
  for (const auto& test : kTestCases) {
    SCOPED_TRACE(test.condition);
    CssTokenStream stream(test.condition);
    const std::unique_ptr<MediaQuerySet> queries =
        ParseMediaCondition(stream, MediaQueryFeatures());
    EXPECT_EQ(test.text.empty() && test.condition != u" "
                  ? std::u16string(test.condition)
                  : std::u16string(test.text),
              stream.AtEnd() ? queries->MediaText() : u"not all");
  }
}

}  // namespace

}  // namespace mitto
