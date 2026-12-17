// Copyright (c) 2013, Google Inc. All rights reserved.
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
//
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What CSS values compute to, as Blink's own tests have it.
//
// Upstream: third_party/blink/renderer/core/css/css_math_expression_node_test.cc
// Upstream: third_party/blink/renderer/core/css/css_primitive_value_test.cc

#include "mitto/style/css_length_conversion.h"

#include <stdint.h>

#include <limits>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "base/strings/strcat.h"
#include "mitto/css/css_length_resolver.h"
#include "mitto/css/css_math_expression.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/style/calculation_expression_node.h"
#include "mitto/style/calculation_value.h"
#include "mitto/style/length.h"
#include "mitto/style/length_functions.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

constexpr double kInfinity = std::numeric_limits<double>::infinity();
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
constexpr float kMaxFloat = std::numeric_limits<float>::max();

// 10 pixels to the em, in a viewport of 800 by 600, the third of seven
// siblings.
class TestResolver : public CssLengthResolver {
 public:
  explicit TestResolver(float zoom = 1) : CssLengthResolver(zoom) {}

  std::optional<double> SiblingIndex() const override { return 3; }
  std::optional<double> SiblingCount() const override { return 7; }
  std::optional<double> RandomBaseValue(
      const CssRandomKey& key) const override {
    return 0.5;
  }

 private:
  double FontRelativeSize(CssUnit unit) const override { return 10 * zoom(); }
  double ViewportWidth(Viewport viewport) const override { return 800; }
  double ViewportHeight(Viewport viewport) const override { return 600; }
  double ContainerWidth() const override { return 800; }
  double ContainerHeight() const override { return 600; }
  bool IsHorizontalWritingMode() const override { return true; }
};

scoped_refptr<const CssPrimitiveValue> Literal(double value, CssUnit unit) {
  return CssNumericLiteralValue::Create(value, unit);
}

// The math function that `text` is, of a property whose percentages wait for
// layout, as height's do, or don't, as letter-spacing's.
scoped_refptr<const CssPrimitiveValue> Math(
    std::u16string_view text,
    CssPropertyId property = CssPropertyId::kHeight,
    CssMathOptions options = {.allow_percent = true},
    CssValueRange range = CssValueRange::kAll) {
  CssTokenStream stream(text);
  CssParserLocalContext local_context(CssPropertyName(property),
                                      CssPropertyId::kInvalid);
  std::optional<CssMathFunction> function = CssMathFunction::Consume(
      stream, *MakeTestParserContext(), local_context, range, options);
  if (!function || !stream.AtEnd()) {
    EXPECT_EQ(text, u"a math function");
    return Literal(0, CssUnit::kPixels);
  }
  return base::MakeRefCounted<const CssMathFunctionValue>(*std::move(function));
}

// The pixels that `text` has in a box of 200 pixels.
float Evaluate(std::u16string_view text, const CssLengthResolver& resolver) {
  return FloatValueForLength(ConvertToLength(*Math(text), resolver), 200);
}

TEST(CssLengthConversionTest, AccumulatePixelsAndPercent) {
  const TestResolver resolver(/*zoom=*/5);
  EXPECT_EQ(ConvertToLength(*Literal(10, CssUnit::kPixels), resolver).Pixels(),
            50.0f);
  EXPECT_EQ(ConvertToLength(*Math(u"calc(10px + 20px)"), resolver).Pixels(),
            150.0f);
  EXPECT_EQ(ConvertToLength(*Math(u"calc(1in * 2)"), resolver).Pixels(),
            960.0f);
  const PixelsAndPercent sum =
      ConvertToLength(*Math(u"calc(50px * 0.25 - (20px - 40%))"), resolver)
          .GetPixelsAndPercent();
  EXPECT_EQ(sum.pixels, -37.5f);
  EXPECT_EQ(sum.percent, 40.0f);
}

// https://crbug.com/999875
TEST(CssLengthConversionTest, Zooming) {
  const Length length =
      ConvertToLength(*Math(u"calc(100px + 10%)"), TestResolver(0.5));
  EXPECT_TRUE(length.IsCalculated());
  EXPECT_EQ(length.GetPixelsAndPercent().pixels, 50.0f);
  EXPECT_EQ(length.GetPixelsAndPercent().percent, 10.0f);
}

TEST(CssLengthConversionTest, LengthAndPercentage) {
  const TestResolver resolver;
  EXPECT_TRUE(ConvertToLength(*Literal(2, CssUnit::kEms), resolver) ==
              Length::Fixed(20));
  EXPECT_TRUE(ConvertToLength(*Literal(25, CssUnit::kPercentage), resolver) ==
              Length::Percent(25));
  EXPECT_TRUE(ConvertToLength(*Math(u"calc(2em + 1vw)"), resolver) ==
              Length::Fixed(28));
  EXPECT_TRUE(ConvertToLength(*Math(u"calc(10% + 15%)"), resolver) ==
              Length::Percent(25));
  EXPECT_TRUE(ConvertToLength(*Math(u"min(10%, 15%)"), resolver) ==
              Length::Percent(10));
  // A percentage that depends on how another compares with a length is taken
  // before layout, with the other's number for pixels.
  EXPECT_TRUE(ConvertToLength(*Math(u"calc(50% * sign(20% - 10px))"),
                              resolver) == Length::Percent(50));
  EXPECT_TRUE(ConvertToLength(*Math(u"calc(50% * sign(10% - 20px))"),
                              resolver) == Length::Percent(-50));
  // background-position keeps even a lone percentage as a calculation.
  const Length position =
      ConvertToLength(*base::MakeRefCounted<CssMathFunctionValue>(
                          Math(u"min(12.5%, 25%)")->function(),
                          CssMathFunctionValue::PercentageBase::kAny),
                      resolver);
  EXPECT_TRUE(position.IsCalculated());
  EXPECT_EQ(position.GetCalculationValue().Evaluate(200), 25.0f);
  EXPECT_EQ(position.GetCalculationValue().Evaluate(-200), -50.0f);
}

TEST(CssLengthConversionTest, Expressions) {
  const TestResolver resolver;
  constexpr struct {
    std::u16string_view text;
    float pixels;
  } kCases[] = {
      {u"min(10px, 50%)", 10},
      {u"max(1em, 50%)", 100},
      {u"clamp(10px, 50%, 4em)", 40},
      {u"clamp(none, 50%, 4em)", 40},
      {u"calc(10px + min(5%, 3em) * 2)", 30},
      {u"calc(1px * (2 + sign(10%)))", 3},
      {u"round(up, 12%, 10px)", 30},
      {u"mod(12%, 10px)", 4},
      {u"hypot(15%, 40px)", 50},
      {u"abs(10px - 50%)", 90},
      {u"calc(100px * progress(abs(50%), 0%, 100%))", 50},
      {u"calc(1% * pow(2, 3) + 1px)", 17},
      {u"calc(1px + 1% * sqrt(16))", 9},
      {u"calc(10% + 1px * sibling-index())", 23},
      {u"calc(10% + 1px * sibling-count())", 27},
      {u"random(0px, 50%)", 50},
      {u"random(fixed 0.25, 0%, 50%)", 25},
      {u"random(fixed 0.25, 0px, 50%, 20px)", 20},
  };
  for (const auto& each : kCases) {
    SCOPED_TRACE(each.text);
    EXPECT_EQ(Evaluate(each.text, resolver), each.pixels);
  }
}

TEST(CssLengthConversionTest, NonNegativeRange) {
  const Length length = ConvertToLength(
      *Math(u"calc(10% - 50px)", CssPropertyId::kHeight,
            {.allow_percent = true}, CssValueRange::kNonNegative),
      TestResolver());
  EXPECT_EQ(FloatValueForLength(length, 200), 0.0f);
  EXPECT_EQ(FloatValueForLength(length, 1000), 50.0f);
}

TEST(CssLengthConversionTest, CalcSize) {
  const TestResolver resolver;
  const CssMathOptions options = {
      .allow_percent = true,
      .calc_size = CssCalcSizeKeywords::kWithAutoAndContent};
  const Length keyword =
      ConvertToLength(*Math(u"calc-size(min-content, size * 2)",
                            CssPropertyId::kHeight, options),
                      resolver);
  ASSERT_TRUE(keyword.IsCalculated());
  EXPECT_TRUE(keyword.HasMinContent());
  EXPECT_FALSE(keyword.HasPercent());
  const Length percentage = ConvertToLength(
      *Math(u"calc-size(50%, size + 1em)", CssPropertyId::kHeight, options),
      resolver);
  ASSERT_TRUE(percentage.IsCalculated());
  EXPECT_TRUE(percentage.HasPercent());
  EXPECT_EQ(FloatValueForLength(percentage, 200), 110.0f);
}

// A random percentage of what layout knows waits for it.
TEST(CssLengthConversionTest, RandomPercentage) {
  const TestResolver resolver;
  EXPECT_TRUE(
      ConvertToLength(*Math(u"random(0%, 50%)", CssPropertyId::kLetterSpacing),
                      resolver) == Length::Percent(25));
  const Length height = ConvertToLength(*Math(u"random(0%, 50%)"), resolver);
  EXPECT_TRUE(height.IsCalculated());
  EXPECT_EQ(FloatValueForLength(height, 200), 50.0f);
}

TEST(CssLengthConversionTest, TypedArithmeticCancelsTimeAndPercent) {
  EXPECT_EQ(Evaluate(u"calc(10px * 1% * 1s / 1% / 1s)", TestResolver()), 10.0f);
}

TEST(CssLengthConversionTest, TypedArithmeticMixedUnits) {
  constexpr struct {
    std::u16string_view text;
    float pixels;
  } kCases[] = {
      {u"calc((1px + 1%) * 2s / 1ms)", 6000},
      {u"calc(((1px + 1%) / 2s) * 1ms)", 0.0015f},
      {u"calc((1px + 1%) * 5kHz / 10kHz)", 1.5f},
      {u"calc(((1px + 1%) / 5kHz) * 10kHz)", 6},
      {u"calc((1px + 1%) * 10dpi / 2dpi)", 15},
      {u"calc(((1px + 1%) / 10dpi) * 2dpi)", 0.6f},
      {u"calc(max(1px, 1%) * 5s / 1s)", 10},
      {u"calc((max(1px, 1%) / 5s) * 1s)", 0.4f},
      {u"calc(max(1px, 1%) * 1kHz / 10kHz)", 0.2f},
      {u"calc((max(1px, 1%) / 1kHz) * 10kHz)", 20},
      {u"calc(max(1px, 1%) * 3dpi / 2dpi)", 3},
      {u"calc((max(1px, 1%) / 2dpi) * 3dpi)", 3},
  };
  for (const auto& each : kCases) {
    SCOPED_TRACE(each.text);
    const float pixels = Evaluate(each.text, TestResolver());
    EXPECT_TRUE(pixels > each.pixels * 0.9999f);
    EXPECT_TRUE(pixels < each.pixels * 1.0001f);
  }
}

TEST(CssLengthConversionTest, ColorChannels) {
  const CssColorChannelMap known = {{CssValueId::kH, 240.0}};
  const CssMathOptions with_known = {.allow_percent = true,
                                     .color_channels = &known};
  const TestResolver resolver;
  const scoped_refptr<const CssPrimitiveValue> half =
      Math(u"calc(h / 2)", CssPropertyId::kHeight, with_known);
  EXPECT_TRUE(half->IsNumber());
  EXPECT_EQ(ComputeNumber(*half, resolver), 120.0);

  // (h / 360) * 360deg is h times a number without the unit while h is not
  // known.
  const CssColorChannelMap unknown = {{CssValueId::kH, std::nullopt}};
  const CssMathOptions with_unknown = {.allow_percent = true,
                                       .color_channels = &unknown};
  const scoped_refptr<const CssPrimitiveValue> hue =
      Math(u"calc((h / 360) * 360deg)", CssPropertyId::kHeight, with_unknown);
  EXPECT_TRUE(hue->IsAngle());
  const Length length = ConvertToLength(*hue, resolver);
  const auto* product = DynamicTo<CalculationOperationNode>(
      *length.GetCalculationValue().GetOrCreateExpression());
  ASSERT_TRUE(product);
  EXPECT_EQ(product->op(), CalculationOperator::kMultiply);
  ASSERT_EQ(product->operands().size(), 2u);
  const auto* channel =
      DynamicTo<CalculationColorChannelNode>(*product->operands()[0]);
  ASSERT_TRUE(channel);
  EXPECT_EQ(channel->channel(), ColorChannelKeyword::kH);
  const auto* unit =
      DynamicTo<CalculationPixelsAndPercentNode>(*product->operands()[1]);
  ASSERT_TRUE(unit);
  EXPECT_EQ(unit->value().pixels, 1.0f);
}

TEST(CssLengthConversionTest, InfinityAndNaN) {
  const TestResolver resolver;
  constexpr double kMax = std::numeric_limits<double>::max();
  EXPECT_EQ(
      ComputeLength<double>(*Math(u"calc(1px * infinity + 1px)"), resolver),
      kMax);
  EXPECT_EQ(
      ComputeLength<double>(*Math(u"calc(1px * -infinity + 1px)"), resolver),
      -kMax);
  EXPECT_EQ(ComputeLength<double>(*Math(u"calc(1px * NaN + 1px)"), resolver),
            0.0);
  EXPECT_EQ(ConvertToLength(*Literal(kInfinity, CssUnit::kPercentage), resolver)
                .Percent(),
            kMaxFloat);
  EXPECT_EQ(
      ConvertToLength(*Literal(-kInfinity, CssUnit::kPercentage), resolver)
          .Percent(),
      -kMaxFloat);
  EXPECT_EQ(
      ConvertToLength(*Literal(kNaN, CssUnit::kPercentage), resolver).Percent(),
      0.0f);

  // What a LayoutUnit can hold.
  EXPECT_EQ(
      ComputeLength<Length>(*Literal(kInfinity, CssUnit::kPixels), resolver)
          .Pixels(),
      33554428.0f);
  EXPECT_EQ(
      ComputeLength<Length>(*Literal(-kInfinity, CssUnit::kPixels), resolver)
          .Pixels(),
      -33554430.0f);

  using PercentageBase = CssMathFunctionValue::PercentageBase;
  const auto sum_of = [&](std::u16string_view text, PercentageBase base) {
    return ConvertToLength(*base::MakeRefCounted<CssMathFunctionValue>(
                               Math(text)->function(), base),
                           resolver)
        .GetPixelsAndPercent();
  };
  PixelsAndPercent sum =
      sum_of(u"calc(1px * infinity + 10%)", PercentageBase::kNonNegative);
  EXPECT_EQ(sum.pixels, kMaxFloat);
  EXPECT_EQ(sum.percent, 10.0f);
  sum = sum_of(u"calc(1px * infinity - 1% * infinity)",
               PercentageBase::kNonNegative);
  EXPECT_EQ(sum.pixels, 0.0f);
  EXPECT_EQ(sum.percent, 0.0f);
  sum = sum_of(u"calc(1px + 1% * infinity)", PercentageBase::kNonNegative);
  EXPECT_EQ(sum.pixels, 1.0f);
  EXPECT_EQ(sum.percent, kMaxFloat);
  sum = sum_of(u"calc(1px + 1% * infinity)", PercentageBase::kAny);
  EXPECT_EQ(sum.pixels, 0.0f);
  EXPECT_EQ(sum.percent, 0.0f);
}

TEST(CssLengthConversionTest, ComputeLengthAsInteger) {
  const TestResolver resolver;
  // Units convert with an error, which an integer does not show.
  EXPECT_EQ(ComputeLength<int>(*Literal(44.995, CssUnit::kPixels), resolver),
            45);
  EXPECT_EQ(ComputeLength<int>(*Literal(44.9, CssUnit::kPixels), resolver), 44);
  EXPECT_EQ(ComputeLength<int>(*Literal(-44.995, CssUnit::kPixels), resolver),
            -45);
  EXPECT_EQ(ComputeLength<int>(*Literal(1e10, CssUnit::kPixels), resolver), 0);
  EXPECT_EQ(ComputeLength<unsigned>(*Literal(-1, CssUnit::kPixels), resolver),
            0u);
  EXPECT_EQ(ComputeLength<int16_t>(*Literal(40000, CssUnit::kPixels), resolver),
            0);
  EXPECT_EQ(
      ComputeLength<uint16_t>(*Literal(40000, CssUnit::kPixels), resolver),
      40000);
  EXPECT_EQ(ComputeLength<uint8_t>(*Literal(256, CssUnit::kPixels), resolver),
            0);
  EXPECT_EQ(ComputeLength<float>(*Literal(1, CssUnit::kInches), resolver),
            96.0f);
}

TEST(CssLengthConversionTest, OtherTypes) {
  const TestResolver resolver;
  EXPECT_EQ(ComputeInteger(*Literal(12, CssUnit::kInteger), resolver), 12);
  EXPECT_EQ(ComputeInteger(*Literal(1e300, CssUnit::kNumber), resolver),
            std::numeric_limits<int>::max());
  EXPECT_EQ(
      ComputeInteger(*Math(u"calc(1.5 * sibling-index())",
                           CssPropertyId::kZIndex, {}, CssValueRange::kInteger),
                     resolver),
      5);
  EXPECT_EQ(ComputeNumber(*Literal(0.5, CssUnit::kNumber), resolver), 0.5);
  EXPECT_EQ(ComputeNumber(*Literal(50, CssUnit::kPercentage), resolver), 0.5);
  EXPECT_EQ(ComputeNumber(*Math(u"calc(20% + 30%)"), resolver), 0.5);
  EXPECT_EQ(ComputePercentage(*Math(u"calc(20% + 30%)"), resolver), 50.0);
  EXPECT_EQ(ComputeDegrees(*Literal(1, CssUnit::kTurns), resolver), 360.0);
  EXPECT_EQ(ComputeDegrees(*Literal(kInfinity, CssUnit::kDegrees), resolver),
            2867080569122160.0);
  EXPECT_EQ(ComputeDegrees(*Math(u"calc(10deg * sign(12px - 1em))"), resolver),
            10.0);
  EXPECT_EQ(ComputeSeconds(*Literal(250, CssUnit::kMilliseconds), resolver),
            0.25);
  EXPECT_EQ(ComputeDotsPerPixel(*Literal(96, CssUnit::kDotsPerInch), resolver),
            1.0);
}

// Blink adds its hundredth before it looks at the range, so the greatest
// integer of a type does not fit it.
TEST(CssLengthConversionTest, IntegersAtTheEndOfTheRange) {
  const TestResolver resolver;
  EXPECT_EQ(ComputeLength<uint8_t>(*Literal(254, CssUnit::kPixels), resolver),
            254);
  EXPECT_EQ(ComputeLength<uint8_t>(*Literal(255, CssUnit::kPixels), resolver),
            0);
  const auto not_a_number =
      Literal(std::numeric_limits<double>::quiet_NaN(), CssUnit::kPixels);
  EXPECT_EQ(ComputeLength<int>(*not_a_number, resolver), 0);
  EXPECT_EQ(ComputeLength<uint8_t>(*not_a_number, resolver), 0);
}

// A value that waits for layout has none yet, in a fallback too.
TEST(CssLengthConversionTest, AnchorFallbackWithPercentage) {
  const TestResolver resolver;
  const auto anchor = Math(
      u"anchor(left, calc(50% + 1px))", CssPropertyId::kLeft,
      {.allow_percent = true, .anchor_queries = CssAnchorQueryTypes::kAll});
  EXPECT_FALSE(
      ComputeValueInCanonicalUnit(
          To<CssMathFunctionValue>(*anchor).function().root(), resolver)
          .has_value());
  EXPECT_EQ(anchor->ComputeValueInCanonicalUnit(resolver), 51.0);
}

// The fallback is a value of its own, so it turns a NaN into 0 first.
TEST(CssLengthConversionTest, AnchorFallbackIsClamped) {
  const TestResolver resolver;
  const auto compute = [&](std::u16string_view text) {
    return Math(text, CssPropertyId::kLeft,
                {.allow_percent = true,
                 .anchor_queries = CssAnchorQueryTypes::kAll})
        ->ComputeValueInCanonicalUnit(resolver);
  };
  EXPECT_EQ(compute(u"calc(anchor(left, calc(NaN * 1px)) + 10px)"), 10.0);
  // Infinity times 0 would be no number.
  EXPECT_EQ(compute(u"calc(anchor(left, calc(infinity * 1px)) * 0 + 10px)"),
            10.0);
}

TEST(CssLengthConversionTest, ComputeValueInCanonicalUnit) {
  const TestResolver resolver;
  EXPECT_EQ(Math(u"calc(20px - 2em)")->ComputeValueInCanonicalUnit(resolver),
            0.0);
  EXPECT_EQ(
      Literal(10, CssUnit::kPercentage)->ComputeValueInCanonicalUnit(resolver),
      10.0);
}

}  // namespace

}  // namespace mitto
