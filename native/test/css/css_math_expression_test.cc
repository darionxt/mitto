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
// The tests of how calc() and the other math functions are parsed and
// simplified, which are Blink's of the nodes of their expressions. Those of how
// a style resolves them come with the styles.
//
// Upstream: third_party/blink/renderer/core/css/css_math_expression_node_test.cc

#include "mitto/css/css_math_expression.h"

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "base/strings/strcat.h"
#include "mitto/css/css_animation_values.h"
#include "mitto/css/css_image_values.h"
#include "mitto/css/css_math_type.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_shape_values.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

// Where Blink's tests parse what is within a calc(), these give all of it.
std::optional<CssMathFunction> ParseCalc(
    std::u16string_view expression,
    const CssColorChannelMap* color_channels = nullptr) {
  const std::u16string text = base::StrCat({u"calc(", expression, u")"});
  CssTokenStream stream(text);
  CssParserLocalContext local_context(CssPropertyName(CssPropertyId::kHeight),
                                      CssPropertyId::kInvalid);
  std::optional<CssMathFunction> result = CssMathFunction::Consume(
      stream, *MakeTestParserContext(), local_context, CssValueRange::kAll,
      {.allow_percent = true, .color_channels = color_channels});
  if (result) {
    EXPECT_TRUE(stream.AtEnd());
  }
  return result;
}

// Whether a declaration of `property` takes `expression` in a calc().
bool CssSupports(std::u16string_view property, std::u16string_view expression) {
  return !ParseTestDeclarations(
              base::StrCat({property, u": calc(", expression, u")"}))
              ->empty();
}

std::u16string CalcText(std::u16string_view expression) {
  const std::optional<CssMathFunction> function = ParseCalc(expression);
  return function ? function->CssText() : u"does not parse";
}

TEST(CssMathExpressionTest, ParseDeeplyNestedExpression) {
  // As kMaxExpressionDepth in Blink.
  constexpr int kMaxDepth = 100;
  // https://crbug.com/1211283: calc(1px + calc(1px + calc(1px))), and so on.
  for (const std::u16string_view function :
       {u"calc(1px", u"min(1px, 1px", u"max(1px, 1px",
        u"clamp(1px, 1px, 1px"}) {
    for (const int depth : {1, 10, kMaxDepth - 1, kMaxDepth, kMaxDepth + 1}) {
      std::u16string text;
      for (int i = 0; i < depth; ++i) {
        base::StrAppend(&text, {i > 0 ? u" + " : u"", function});
      }
      text += std::u16string(depth, u')');
      SCOPED_TRACE(text);
      const std::optional<CssMathFunction> result = ParseCalc(text);
      EXPECT_EQ(depth < kMaxDepth, result.has_value());
      if (result) {
        EXPECT_FALSE(result->HasPercentage());
      }
    }
  }
}

TEST(CssMathExpressionTest, Values) {
  struct {
    std::u16string_view text;
    double value;
  } tests[] = {
      {u"round(10, 10)", 10},
      {u"calc(round(up, 101, 10))", 110},
      {u"calc(round(down, 106, 10))", 100},
      {u"mod(18,5)", 3},
      {u"rem(18,5)", 3},
      {u"round(to-zero, 19, 10)", 10},
      {u"hypot(3, 4)", 5},
      {u"log(100, 10)", 2},
      {u"sqrt(144)", 12},
      {u"exp(0)", 1},
      {u"pow(2, 2)", 4},
      {u"progress(1px, 0px, 4px)", 0.25},
      {u"progress(10deg, 0deg, 10deg)", 1},
      {u"progress(progress(10%, 0%, 40%) * 1px, 0.5px, 1px)", 0},
  };
  for (const auto& test : tests) {
    SCOPED_TRACE(test.text);
    const std::optional<CssMathFunction> function = ParseCalc(test.text);
    ASSERT_TRUE(function);
    EXPECT_FALSE(function->HasPercentage());
    const std::optional<double> value = function->GetValueIfKnown();
    ASSERT_TRUE(value);
    EXPECT_DOUBLE_EQ(test.value, *value);
  }
}

// The texts that Chrome for Testing 157 gave for each as a value of `zoom`:
// NaN makes NaN of what it goes into, but for the functions that C gives a
// number for.
TEST(CssMathExpressionTest, NotANumber) {
  struct {
    std::u16string_view text;
    std::u16string_view expected;
  } tests[] = {
      {u"pow(NaN, 0)", u"calc(1)"},
      {u"pow(1, NaN)", u"calc(1)"},
      {u"pow(NaN, 1)", u"calc(NaN)"},
      {u"calc(1 * pow(NaN, 0))", u"calc(1)"},
      {u"hypot(infinity, NaN)", u"calc(infinity)"},
      {u"hypot(1, NaN)", u"calc(NaN)"},
      {u"round(NaN, infinity)", u"calc(0)"},
      {u"round(infinity, NaN)", u"calc(infinity)"},
      {u"round(NaN)", u"calc(NaN)"},
      {u"mod(NaN, infinity)", u"calc(NaN)"},
      {u"min(NaN, 1)", u"calc(NaN)"},
      {u"max(1, NaN)", u"calc(NaN)"},
      {u"clamp(0, NaN, 1)", u"calc(NaN)"},
      {u"calc(NaN * 0)", u"calc(NaN)"},
      {u"sign(NaN)", u"calc(NaN)"},
      {u"progress(NaN, 0, 1)", u"calc(NaN)"},
      {u"progress(1, 0, 0)", u"calc(1)"},
  };
  for (const auto& test : tests) {
    SCOPED_TRACE(test.text);
    const std::optional<CssMathFunction> function = ParseCalc(test.text);
    ASSERT_TRUE(function);
    EXPECT_EQ(test.expected, function->CssText());
  }
}

TEST(CssMathExpressionTest, FunctionsKeepTheirText) {
  for (const std::u16string_view text :
       {u"round(10%, 10%)", u"round(up, 10%, 10%)", u"round(down, 10%, 10%)",
        u"round(to-zero, 10%, 10%)", u"mod(10%, 10%)", u"rem(10%, 10%)",
        u"hypot(3em, 4rem)", u"hypot(3%, 4%)", u"hypot(hypot(3%, 4%), 5em)",
        // The subtraction keeps the sign of its zero.
        u"sign(0% - 0px)"}) {
    EXPECT_EQ(text, CalcText(text));
  }
}

TEST(CssMathExpressionTest, ExponentialFunctionsHavePercentages) {
  EXPECT_FALSE(ParseCalc(u"hypot(3em, 4rem)")->HasPercentage());
  EXPECT_TRUE(ParseCalc(u"hypot(3%, 4%)")->HasPercentage());
  EXPECT_TRUE(ParseCalc(u"hypot(hypot(3%, 4%), 5em)")->HasPercentage());
}

TEST(CssMathExpressionTest, ProgressNotation) {
  EXPECT_TRUE(ParseCalc(u"progress(abs(5%), hypot(3%, 4%), 10%)"));
  EXPECT_FALSE(ParseCalc(u"progress(1px from 0px to 4px)"));
  EXPECT_FALSE(ParseCalc(u"progress(1%, 0px, 4px)"));
  EXPECT_FALSE(ParseCalc(u"progress(10deg from 0 to 10deg)"));
}

TEST(CssMathExpressionTest, FunctionsWithNumberReturn) {
  struct {
    std::u16string_view text;
    std::u16string_view serialized;
    CssCalcCategory category;
  } tests[] = {
      {u"10 * sign(10%)", u"calc(10 * sign(10%))", CssCalcCategory::kNumber},
      {u"10px * sign(10%)", u"calc(10px * sign(10%))",
       CssCalcCategory::kLength},
      {u"10 + 2 * (1 + sign(10%))", u"calc(10 + (2 * (1 + sign(10%))))",
       CssCalcCategory::kNumber},
  };
  for (const auto& test : tests) {
    const std::optional<CssMathFunction> function = ParseCalc(test.text);
    ASSERT_TRUE(function);
    EXPECT_EQ(test.serialized, function->CssText());
    EXPECT_EQ(test.category, function->Category());
  }
}

TEST(CssMathExpressionTest, ColorChannels) {
  const CssColorChannelMap known = {
      {CssValueId::kH, 240},
      {CssValueId::kS, 50},
      {CssValueId::kL, 75},
      {CssValueId::kAlpha, 1},
  };
  const std::optional<CssMathFunction> half = ParseCalc(u"h / 2", &known);
  ASSERT_TRUE(half);
  EXPECT_EQ(CssCalcCategory::kNumber, half->Category());
  EXPECT_EQ(120, half->GetValueIfKnown());
  EXPECT_FALSE(ParseCalc(u"r / 2", &known));
  EXPECT_FALSE(ParseCalc(u"h / 2"));

  const CssColorChannelMap unknown = {
      {CssValueId::kH, std::nullopt},
      {CssValueId::kS, std::nullopt},
      {CssValueId::kL, std::nullopt},
      {CssValueId::kAlpha, std::nullopt},
  };
  const std::optional<CssMathFunction> angle =
      ParseCalc(u"(h / 360) * 360deg", &unknown);
  ASSERT_TRUE(angle);
  EXPECT_EQ(CssCalcCategory::kAngle, angle->Category());
  EXPECT_EQ(u"calc(1deg * h)", angle->CssText());
}

TEST(CssMathExpressionTest, InvalidRandomFunction) {
  for (const std::u16string_view text : {
           u"random(1px)",
           u"random(1px, 3px,)",
           u"random(1px, 3deg)",
           u"random(1px,, 3px)",
           u"random(1px, 3px, 9)",
           u"random(1px, 3px, 9px,)",
           u"random(1px 3px, 9px)",
           u"random(1px, 3px 9px)",
           u"random(, 1, 2, 3)",
           u"random(ident element-scoped, 1, 2, 3)",
           u"random(--ident element-scoped --ident, 1, 2, 3)",
           u"random(--ident element-scoped 0, 1, 2, 3)",
           u"random(ident property-scoped, 1, 2, 3)",
           u"random(--ident property-scoped property-index-scoped, 1, 2, 3)",
           u"random(--ident property-index-scoped property-scoped, 1, 2, 3)",
           u"random(--ident 0, 1, 2, 3)",
           u"random(element-shared --ident 0, 1, 2, 3)",
           u"random(ident, 1, 2)",
           u"random(--ident 1, 2)",
           u"random(--ident,, 1, 2)",
           u"random(--ident element-shared 1, 2)",
           u"random(fixed, 1, 2)",
           u"random(fixed 3, 1, 2)",
           u"random(fixed 3px, 1, 2)",
           u"random(fixed 0.1 element-shared, 1, 2)",
           u"random(calc(1 + 1), calc(3px + 3px))",
           // No other function takes random()'s first argument.
           u"round(fixed 0 0px, 100px)",
       }) {
    SCOPED_TRACE(text);
    EXPECT_FALSE(ParseCalc(text));
  }
}

TEST(CssMathExpressionTest, ValidRandomFunction) {
  struct {
    std::u16string_view text;
    std::u16string_view serialized;
  } tests[] = {
      {u"random(1, 3)", u"random(element-scoped ua-height-1, 1, 3)"},
      {u"random(1px, 3%)", u"random(element-scoped ua-height-1, 1px, 3%)"},
      {u"random(1px, 3px, 9px)",
       u"random(element-scoped ua-height-1, 1px, 3px, 9px)"},
      {u"random(element-scoped, 1, 2, 3)", u"random(element-scoped, 1, 2, 3)"},
      {u"random(element-scoped --ident, 1, 2, 3)",
       u"random(--ident element-scoped, 1, 2, 3)"},
      {u"random(calc(1 + 1), calc(3 + 3), round(10, 10))",
       u"random(element-scoped ua-height-1, 2, 6, 10)"},
      {u"random(--ident element-scoped, 1, 2, 3)",
       u"random(--ident element-scoped, 1, 2, 3)"},
      {u"random(--ident property-scoped, 1, 2, 3)",
       u"random(--ident ua-height, 1, 2, 3)"},
      {u"random(--ident property-index-scoped, 1, 2, 3)",
       u"random(--ident ua-height-1, 1, 2, 3)"},
      {u"random(--ident element-scoped property-index-scoped, 1, 2, 3)",
       u"random(--ident element-scoped ua-height-1, 1, 2, 3)"},
      {u"random(--ident property-scoped element-scoped, 1, 2, 3)",
       u"random(--ident element-scoped ua-height, 1, 2, 3)"},
      {u"random(--ident, 1, 2)", u"random(--ident, 1, 2)"},
      {u"random(--ident, 1, 2, 3)", u"random(--ident, 1, 2, 3)"},
      {u"random(auto, 1px, 2%)",
       u"random(element-scoped ua-height-1, 1px, 2%)"},
      {u"random(auto, 1, 2, 3)",
       u"random(element-scoped ua-height-1, 1, 2, 3)"},
      {u"random(fixed 0.1, 1px, 3px)", u"random(fixed 0.1, 1px, 3px)"},
      {u"random(fixed .3, 0deg, 90deg)", u"random(fixed 0.3, 0deg, 90deg)"},
      {u"random(fixed calc(2 / 4), 0px, 100px)",
       u"random(fixed calc(0.5), 0px, 100px)"},
      // What Chrome for Testing 157 wrote: the one inside has the same key.
      {u"random(random(1px, 2px), 3px)",
       u"random(element-scoped ua-height-1, random(element-scoped ua-height-1, "
       u"1px, 2px), 3px)"},
  };
  for (const auto& test : tests) {
    EXPECT_EQ(test.serialized, CalcText(test.text));
  }
}

// A random() of a fixed value is known at once within another function. What
// Chrome for Testing 157 wrote.
TEST(CssMathExpressionTest, FixedRandomFunctionInOtherFunctions) {
  struct {
    std::u16string_view text;
    std::u16string_view serialized;
  } tests[] = {
      {u"abs(random(fixed .5, 1px * (2px / 1px), 4px))", u"calc(3px)"},
      {u"hypot(random(fixed .5, 1px * (2px / 1px), 4px), 1px)",
       u"calc(3.16228px)"},
      {u"mod(random(fixed .5, 1px * (2px / 1px), 4px), 3px)", u"calc(0px)"},
      {u"abs(random(fixed .5, 1px, 1in))", u"calc(48.5px)"},
      {u"abs(random(fixed .5, 1em, 2em))", u"abs(random(fixed 0.5, 1em, 2em))"},
      // Of two integers it stays an integer, as it is written, but not in
      // what is calculated from it.
      {u"abs(random(fixed .5, 1, 4))", u"calc(2)"},
      {u"abs(random(fixed .5, 1, 4)) * 2", u"calc(5)"},
      {u"min(random(fixed .5, 1, 4), 5)", u"calc(2.5)"},
      {u"abs(random(fixed .5, 1.5, 4.5))", u"calc(3)"},
      // An integer and another number have no unit in common, and only an
      // integer up to 255 is one.
      {u"abs(random(fixed .5, 1, 4.5))", u"does not parse"},
      {u"abs(random(fixed .5, 1, 1000))", u"does not parse"},
      {u"min(random(fixed .5, 1, 4.5), 5)", u"does not parse"},
      {u"min(5, random(fixed .5, 1, 4.5))", u"calc(2.75)"},
      {u"sign(random(fixed .5, 1, 4.5))", u"calc(1)"},
      {u"pow(random(fixed .5, 1, 4.5), 2)", u"calc(7.5625)"},
  };
  for (const auto& test : tests) {
    SCOPED_TRACE(test.text);
    EXPECT_EQ(test.serialized, CalcText(test.text));
  }
}

// As in Blink, the innermost function that a percentage is in says whether it
// is of a size that only layout knows, and outside of any the property does.
TEST(CssMathExpressionTest, PercentagesAskTheInnermostFunction) {
  CssParserLocalContext width(CssPropertyName(CssPropertyId::kWidth),
                              CssPropertyId::kInvalid);
  EXPECT_TRUE(width.PercentagesDependOnUsedValue());
  {
    const CssParserLocalContext::FunctionLocalContext mix(CssValueId::kColorMix,
                                                          width);
    EXPECT_FALSE(width.PercentagesDependOnUsedValue());
    {
      const CssParserLocalContext::FunctionLocalContext translate(
          CssValueId::kTranslate, width);
      EXPECT_TRUE(width.PercentagesDependOnUsedValue());
    }
    EXPECT_FALSE(width.PercentagesDependOnUsedValue());
  }
  EXPECT_TRUE(width.PercentagesDependOnUsedValue());

  CssParserLocalContext timeline(
      CssPropertyName(CssPropertyId::kAnimationTimeline),
      CssPropertyId::kInvalid);
  EXPECT_FALSE(timeline.PercentagesDependOnUsedValue());
  {
    const CssParserLocalContext::FunctionLocalContext view(CssValueId::kView,
                                                           timeline);
    EXPECT_TRUE(timeline.PercentagesDependOnUsedValue());
  }

  // Without a property, as for a descriptor, no function counts.
  CssParserLocalContext descriptor = CssParserLocalContext::WithoutProperty();
  const CssParserLocalContext::FunctionLocalContext view(CssValueId::kView,
                                                         descriptor);
  EXPECT_FALSE(descriptor.PercentagesDependOnUsedValue());
}

// The one math function in the values that the cases below parse to.
const CssMathFunction* FindMathFunction(const CssValue* value) {
  if (!value) {
    return nullptr;
  }
  if (const auto* math = DynamicTo<CssMathFunctionValue>(value)) {
    return &math->function();
  }
  std::vector<const CssValue*> parts;
  if (const auto* list = DynamicTo<CssValueList>(value)) {
    for (size_t i = 0; i < list->size(); ++i) {
      parts.push_back(&list->Item(i));
    }
  } else if (const auto* pair = DynamicTo<CssValuePair>(value)) {
    parts = {&pair->First(), &pair->Second()};
  } else if (const auto* view = DynamicTo<CssViewValue>(value)) {
    parts = {view->Axis(), view->Inset()};
  } else if (const auto* circle = DynamicTo<CssCircleValue>(value)) {
    parts = {circle->Radius(), circle->Center().x.get(),
             circle->Center().y.get()};
  } else if (const auto* gradient = DynamicTo<CssRadialGradientValue>(value)) {
    parts = {gradient->Center().x.get(), gradient->Center().y.get()};
  }
  for (const CssValue* part : parts) {
    if (const CssMathFunction* math = FindMathFunction(part)) {
      return math;
    }
  }
  return nullptr;
}

// A random() of percentages stays one for layout where the function it is in
// says so, whatever the property says: the case of view() is the one that
// Chrome for Testing 157 keeps unreduced in a computed animation-timeline.
TEST(CssMathExpressionTest, RandomPercentagesInFunctions) {
  struct {
    CssPropertyId property;
    std::u16string_view text;
    bool unresolvable;
  } tests[] = {
      {CssPropertyId::kAnimationTimeline, u"view(random(fixed 0.5, 0%, 100%))",
       true},
      {CssPropertyId::kAnimationTimeline,
       u"view(random(fixed 0.5, 0px, 100px))", false},
      {CssPropertyId::kTransform, u"translate(random(fixed 0.5, 0%, 100%))",
       true},
      {CssPropertyId::kClipPath, u"circle(random(fixed 0.5, 0%, 100%))", true},
      {CssPropertyId::kBackgroundImage,
       u"radial-gradient(at random(fixed 0.5, 0%, 100%) 50%, red, blue)", true},
      {CssPropertyId::kWidth, u"random(fixed 0.5, 0%, 100%)", true},
  };
  const scoped_refptr<const CssParserContext> context = MakeTestParserContext();
  for (const auto& test : tests) {
    SCOPED_TRACE(test.text);
    const scoped_refptr<const CssValue> value =
        ParseTestValue(test.property, test.text, *context);
    const CssMathFunction* random = FindMathFunction(value.get());
    ASSERT_TRUE(random);
    EXPECT_EQ(test.unresolvable, random->HasUnresolvablePercentages());
  }
}

TEST(CssMathExpressionTest, CalcSizePassesOverTheRest) {
  EXPECT_EQ(u"width: calc-size(auto, size);",
            DeclarationsText(
                *ParseTestDeclarations(u"width: calc-size(auto, size, 3)")));
}

// The category of a quotient by a quotient is that of no value, but sign()
// goes by its type. What Chrome for Testing 157 wrote.
TEST(CssMathExpressionTest, SignOfQuotients) {
  for (const std::u16string_view text :
       {u"sign(1 / (2 / 1px))", u"calc(2 * sign(1 / (2 / 1em)))"}) {
    EXPECT_EQ(text, CalcText(text));
  }
  EXPECT_EQ(u"sign((1px * 1px) / 1px)", CalcText(u"sign(1px * 1px / 1px)"));
  EXPECT_EQ(u"calc(1)", CalcText(u"sign(1 / (1 / 1px))"));
  EXPECT_FALSE(ParseCalc(u"sign(1px * 1px)"));
}

// abs() gives a value of its argument's category, so none of such a quotient.
// Chrome for Testing 157 refuses the first, and its renderer ends at the
// others.
TEST(CssMathExpressionTest, AbsOfQuotients) {
  for (const std::u16string_view text :
       {u"abs(1 / (2 / 1px))", u"abs(1 / (2 / 1px)) + 1px",
        u"abs(1 / (2 / 1em)) + 1px", u"1px - abs(1 / (2 / 1em))"}) {
    EXPECT_FALSE(ParseCalc(text));
  }
  EXPECT_EQ(u"abs((1px * 1px) / 1px)", CalcText(u"abs(1px * 1px / 1px)"));
}

// What Chrome for Testing 157 wrote: a comparison of one sum is that sum, which
// has lost its parentheses, so what is subtracted is only its first part.
TEST(CssMathExpressionTest, SubtractedComparisonOfOneSum) {
  for (const std::u16string_view text :
       {u"100px - min(1em + 2rem)", u"100px - max(1em + 2rem)",
        u"100px - clamp(none, 1em + 2rem, none)",
        u"100px - clamp(none, (1em + 2rem), none)"}) {
    EXPECT_EQ(u"calc(-1em + 100px + 2rem)", CalcText(text));
  }
  EXPECT_EQ(u"calc(-1em + 100px - 2rem)", CalcText(u"100px - (1em + 2rem)"));
}

// The power of a unit is a byte, as in Chrome for Testing 157, which takes the
// last of these: 256 is 0.
TEST(CssMathExpressionTest, PowersOfUnitsWrap) {
  std::u16string factors = u"(1em";
  for (int i = 1; i < 64; ++i) {
    factors += u" * 1em";
  }
  factors += u")";
  const std::u16string two = base::StrCat({factors, u" * ", factors});
  EXPECT_FALSE(CssSupports(u"width", base::StrCat({factors, u" * 1em"})));
  EXPECT_FALSE(CssSupports(u"width", base::StrCat({two, u" * 1em"})));
  EXPECT_TRUE(
      CssSupports(u"width", base::StrCat({two, u" * ", two, u" * 1em"})));
}

// The time for this would double with each level if a node asked for the unit
// of a part of it more than once.
TEST(CssMathExpressionTest, UnitOfDeeplyNestedOperands) {
  constexpr int kDepth = 60;
  std::u16string bound;
  for (int i = 0; i < kDepth; ++i) {
    bound += u"abs(";
  }
  bound += u"1px * (2px / 1px)" + std::u16string(kDepth, u')');
  EXPECT_EQ(
      u"calc(3px)",
      CalcText(base::StrCat({u"abs(random(fixed .5, ", bound, u", 4px))"})));
}

// The fallback of anchor() starts anew with the depth, as in Chrome, which
// takes thousands of them. This test program's stack may have 1 MiB, so the
// depth here is only past what one calc() takes.
TEST(CssMathExpressionTest, DeeplyNestedAnchorFallbacks) {
  constexpr int kDepth = 150;
  std::u16string text;
  for (int i = 0; i < kDepth; ++i) {
    text += u"anchor(left, ";
  }
  text += u"1px" + std::u16string(kDepth, u')');
  EXPECT_EQ(text, DeclarationsText(*ParseTestDeclarations(u"left:" + text))
                      .substr(6, text.size()));
}

// SimplifyCalculationTree(), which Blink tests through the Typed OM: the tree
// that the Typed OM makes of 0rad + 0deg becomes one value, which stays in a
// calc(), and one of terms that no unit joins stays a sum.
TEST(CssMathExpressionTest, SimplifyCalculationTree) {
  const std::shared_ptr<const CssMathNode> angle =
      SimplifyCalculationTree(CreateMathOperation(
          CssMathOperator::kAdd, {CreateMathLiteral(0, CssUnit::kRadians),
                                  CreateMathLiteral(0, CssUnit::kDegrees)}));
  ASSERT_TRUE(angle);
  EXPECT_EQ(CssMathNode::Kind::kLiteral, angle->kind);
  EXPECT_EQ(CssUnit::kDegrees, angle->unit);
  EXPECT_EQ(0, angle->value);
  EXPECT_TRUE(angle->is_nested_calc);
  EXPECT_EQ(u"calc(0deg)",
            CssMathFunction(angle, CssValueRange::kAll).CssText());

  const CssMathFunction length(
      CreateMathOperation(CssMathOperator::kAdd,
                          {CreateMathLiteral(1, CssUnit::kPixels),
                           CreateMathLiteral(2, CssUnit::kEms)}),
      CssValueRange::kAll);
  const CssMathFunction simplified = length.Simplified();
  EXPECT_EQ(CssMathNode::Kind::kOperation, simplified.root().kind);
  EXPECT_EQ(length.CssText(), simplified.CssText());

  const std::shared_ptr<const CssMathNode> literal =
      CreateMathLiteral(1, CssUnit::kPixels);
  EXPECT_EQ(literal, SimplifyCalculationTree(literal));
}

// The tree that the Typed OM makes of a CSSMathSum is as deep as the sum has
// operands, or as the sums that a page nests in a loop: the simplification
// walks it, and the release frees it, with stacks of their own, and not the
// thread's.
TEST(CssMathExpressionTest, SimplifyCalculationTreeOfManyOperands) {
  constexpr int kOperands = 100000;
  std::shared_ptr<CssMathNode> sum = CreateMathLiteral(1, CssUnit::kDegrees);
  for (int i = 1; i < kOperands; ++i) {
    sum = CreateMathOperation(
        CssMathOperator::kAdd,
        {std::move(sum), CreateMathLiteral(1, CssUnit::kDegrees)});
  }
  const std::shared_ptr<const CssMathNode> simplified =
      SimplifyCalculationTree(sum);
  ASSERT_TRUE(simplified);
  EXPECT_EQ(CssMathNode::Kind::kLiteral, simplified->kind);
  EXPECT_EQ(CssUnit::kDegrees, simplified->unit);
  EXPECT_EQ(kOperands, simplified->value);
}

// A node that another holds keeps its operands while the tree above it goes.
TEST(CssMathExpressionTest, ReleaseOfADeepTree) {
  constexpr int kDepth = 100000;
  const std::shared_ptr<CssMathNode> shared =
      CreateMathLiteral(1, CssUnit::kPixels);
  std::shared_ptr<CssMathNode> tree = shared;
  std::shared_ptr<CssMathNode> kept;
  for (int i = 1; i < kDepth; ++i) {
    tree =
        CreateMathOperation(CssMathOperator::kAdd, {std::move(tree), shared});
    if (i == kDepth / 2) {
      kept = tree;
    }
  }
  tree.reset();
  // This one, the innermost operand and each kept operation's right operand.
  EXPECT_EQ(kDepth / 2 + 2, shared.use_count());
  int depth = 1;
  for (const CssMathNode* node = kept.get();
       node->kind == CssMathNode::Kind::kOperation;
       node = node->operands.front().get()) {
    ASSERT_EQ(2u, node->operands.size());
    EXPECT_EQ(shared.get(), node->operands.back().get());
    ++depth;
  }
  EXPECT_EQ(kDepth / 2 + 1, depth);
}

constexpr auto kNumber = CssCalcCategory::kNumber;
constexpr auto kLength = CssCalcCategory::kLength;
constexpr auto kPercent = CssCalcCategory::kPercent;
constexpr auto kAngle = CssCalcCategory::kAngle;
constexpr auto kPercentAngle = CssCalcCategory::kPercentAngle;
constexpr auto kIntermediate = CssCalcCategory::kIntermediate;

// The category of the sum of both, whichever comes first.
CssCalcCategory SumOf(CssCalcCategory a, CssCalcCategory b) {
  const CssMathType sum = CssMathType(a) + CssMathType(b);
  const CssMathType reversed = CssMathType(b) + CssMathType(a);
  EXPECT_EQ(sum.Category(), reversed.Category());
  EXPECT_EQ(sum.IsValid(), reversed.IsValid());
  EXPECT_EQ(sum.IsValid(), sum.Category() != CssCalcCategory::kOther);
  return sum.Category();
}

TEST(CssMathTypeTest, Sum) {
  EXPECT_EQ(CssCalcCategory::kOther, SumOf(kNumber, kLength));
  EXPECT_EQ(CssCalcCategory::kOther, SumOf(kNumber, kPercent));
  EXPECT_EQ(CssCalcCategory::kLengthFunction, SumOf(kPercent, kLength));
  EXPECT_EQ(kNumber, SumOf(kNumber, kNumber));
  EXPECT_EQ(kLength, SumOf(kLength, kLength));
  EXPECT_EQ(kPercent, SumOf(kPercent, kPercent));
}

TEST(CssMathTypeTest, Product) {
  const CssMathType number(kNumber);
  const CssMathType length(kLength);
  const CssMathType percent(kPercent);
  EXPECT_EQ(kNumber, (number * number).Category());
  EXPECT_EQ(kNumber, (number * number / number).Category());
  EXPECT_EQ(kLength, (number * length).Category());
  EXPECT_EQ(kLength, (length / number).Category());
  EXPECT_EQ(kNumber, (length / length).Category());
  EXPECT_EQ(kLength, (length / length * length).Category());
  EXPECT_EQ(kLength, (length * length / length).Category());
  EXPECT_EQ(kNumber, (length * length / length / length).Category());
  EXPECT_EQ(kNumber, (length * length / (length * length)).Category());
  EXPECT_EQ(kLength, (length * (length / length) * number).Category());

  EXPECT_EQ(kIntermediate, (length * length).Category());
  EXPECT_EQ(kIntermediate, (percent * length).Category());
  EXPECT_EQ(kIntermediate, (percent * percent).Category());
  EXPECT_EQ(kIntermediate, (number / length).Category());

  EXPECT_EQ(kNumber, ((length + length) / length).Category());
  EXPECT_EQ(kLength, ((length + length) * (number + number)).Category());
}

TEST(CssMathTypeTest, PercentAngle) {
  EXPECT_EQ(kPercentAngle, SumOf(kPercent, kAngle));
  EXPECT_EQ(kPercentAngle, SumOf(kPercentAngle, kPercent));
  EXPECT_EQ(kPercentAngle, SumOf(kPercentAngle, kAngle));
  EXPECT_EQ(kPercentAngle, SumOf(kPercentAngle, kPercentAngle));
  EXPECT_EQ(CssCalcCategory::kOther, SumOf(kPercentAngle, kLength));
  EXPECT_EQ(CssCalcCategory::kOther, SumOf(kPercentAngle, kNumber));

  const CssMathType percent_angle(kPercentAngle);
  EXPECT_EQ(kPercentAngle, (percent_angle * CssMathType(kNumber)).Category());
  EXPECT_EQ(kPercentAngle, (percent_angle / CssMathType(kNumber)).Category());
  EXPECT_EQ(kNumber, (percent_angle / CssMathType(kAngle)).Category());
  EXPECT_EQ(kIntermediate, (percent_angle * CssMathType(kAngle)).Category());
}

}  // namespace

}  // namespace mitto
