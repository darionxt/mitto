// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of math functions as the values of media features, and Blink's of
// a feature and its values without a query around them. media_query_test has
// Blink's of media queries.
//
// Upstream: third_party/blink/renderer/core/css/media_query_exp_test.cc

#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/strings/strcat.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_token.h"
#include "mitto/css/media_query.h"
#include "mitto/css/media_query_evaluator.h"
#include "mitto/css/media_query_parser.h"
#include "mitto/css/media_values.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

bool Matches(std::u16string_view query, const MediaQueryFeatures& features) {
  MediaValues values;
  values.viewport_width = 200;
  values.viewport_height = 100;
  return MediaQueryEvaluator(values).Eval(*ParseMediaQuerySet(query, features));
}

TEST(MediaQueryValuesTest, FeaturesOfThePage) {
  const std::u16string_view query =
      u"(min-width: calc(100px * progress(1, 0, 2)))";
  bindings::RuntimeFeatureSet features = bindings::RuntimeFeatureSet::Stable();
  EXPECT_TRUE(Matches(query, MediaQueryFeatures::From(features)));
  EXPECT_FALSE(features.Disable("CSSProgressNotation"));
  EXPECT_FALSE(Matches(query, MediaQueryFeatures::From(features)));
}

double SizeOfFont(std::vector<CssUnit>* asked, CssUnit unit) {
  asked->push_back(unit);
  return 5;
}

// em and rem need no font, and only a length that needs one asks for its size.
TEST(MediaQueryValuesTest, UnitsOfTheInitialFont) {
  MediaValues values;
  values.viewport_width = 160;
  values.viewport_height = 100;
  std::vector<CssUnit> asked;
  values.of_initial_font =
      base::BindRepeating(&SizeOfFont, base::Unretained(&asked));
  const auto matches = [&](std::u16string_view query) {
    return MediaQueryEvaluator(values).Eval(
        *ParseMediaQuerySet(query, MediaQueryFeatures()));
  };
  EXPECT_TRUE(matches(u"(width: 10em) and (width: 10rem)"));
  EXPECT_TRUE(asked.empty());
  for (const std::u16string_view unit :
       {u"ex", u"ch", u"ic", u"cap", u"lh", u"rex", u"rch", u"ric", u"rcap",
        u"rlh"}) {
    SCOPED_TRACE(unit);
    asked.clear();
    EXPECT_TRUE(matches(base::StrCat({u"(width: 32", unit, u")"})));
    EXPECT_FALSE(asked.empty());
  }

  // Blink's sizes for a document without a font.
  values.of_initial_font.Reset();
  EXPECT_TRUE(matches(u"(width: 20ex) and (width: 20ch) and (width: 10ic)"));
}

// There is no element whose siblings it could count.
TEST(MediaQueryValuesTest, RatioOfSiblings) {
  for (const std::u16string_view query :
       {u"(min-aspect-ratio: 1 / sibling-count())",
        u"(max-aspect-ratio: 1 / sibling-count())",
        u"(min-aspect-ratio: sibling-index() / 1)",
        u"(max-aspect-ratio: sibling-index() / 1)"}) {
    SCOPED_TRACE(query);
    EXPECT_FALSE(Matches(query, MediaQueryFeatures()));
  }
  EXPECT_TRUE(Matches(u"(min-aspect-ratio: 1 / 1)", MediaQueryFeatures()));
}

// What the evaluator says of the features that it asked, and of their values.
TEST(MediaQueryValuesTest, WhatGoesByTheViewport) {
  MediaValues values;
  values.viewport_width = 200;
  values.viewport_height = 100;
  values.device_width = 1920;
  values.device_height = 1080;
  values.media_type = "screen";
  const auto flags_of = [&](std::u16string_view query) {
    MediaQueryResultFlags flags;
    MediaQueryEvaluator(values, &flags)
        .Eval(*ParseMediaQuerySet(
            query,
            MediaQueryFeatures::From(bindings::RuntimeFeatureSet::Stable())));
    return flags;
  };
  for (const std::u16string_view query :
       {u"(min-width: 100px)", u"(orientation: landscape)",
        u"(aspect-ratio > 1/2)", u"print, (width)"}) {
    EXPECT_TRUE(flags_of(query).is_viewport_dependent);
    EXPECT_FALSE(flags_of(query).has_viewport_units);
    EXPECT_TRUE(flags_of(query).GoesByViewport());
  }
  for (const std::u16string_view query :
       {u"(min-device-width: 1000vw)", u"(10svh < device-height)",
        u"(device-height < calc(1px + 1dvmin))",
        u"(max-device-width: min(100px, 1cqw))"}) {
    EXPECT_FALSE(flags_of(query).is_viewport_dependent);
    EXPECT_TRUE(flags_of(query).has_viewport_units);
    EXPECT_TRUE(flags_of(query).GoesByViewport());
  }
  for (const std::u16string_view query :
       {u"screen", u"(min-device-width: 10em)", u"(min-resolution: 1dppx)",
        u"print and (min-width: 100px)"}) {
    EXPECT_FALSE(flags_of(query).GoesByViewport());
  }
}

// It is a feature of container queries alone. Blink takes it in a media query
// too, and its evaluator then stops the renderer.
TEST(MediaQueryValuesTest, FallbackIsUnknown) {
  for (const std::u16string_view query :
       {u"(fallback: none)", u"not (fallback: none)",
        u"(width) and (fallback: none)"}) {
    SCOPED_TRACE(query);
    EXPECT_FALSE(Matches(query, MediaQueryFeatures()));
  }
  EXPECT_TRUE(Matches(u"(width) or (fallback: none)", MediaQueryFeatures()));
}

MediaQueryExpValue Value(double value, CssUnit unit = CssUnit::kPixels) {
  return MediaQueryExpValue(CssNumericLiteralValue::Create(value, unit));
}

MediaQueryExp Exp(std::u16string_view feature,
                  MediaQueryExpComparison left,
                  MediaQueryExpComparison right) {
  return MediaQueryExp(std::u16string(feature),
                       MediaQueryExpBounds(std::move(left), std::move(right)));
}

TEST(MediaQueryExpTest, Serialize) {
  const MediaQueryExpComparison none;
  EXPECT_EQ(u"color", Exp(u"color", none, none).Serialize());
  EXPECT_EQ(
      u"width: 10px",
      Exp(u"width", none, MediaQueryExpComparison(Value(10))).Serialize());
  const struct {
    MediaQueryOperator op;
    std::u16string_view right;
    std::u16string_view left;
  } kTestCases[] = {
      {MediaQueryOperator::kEq, u"width = 10px", u"10px = width"},
      {MediaQueryOperator::kLt, u"width < 10px", u"10px < width"},
      {MediaQueryOperator::kLe, u"width <= 10px", u"10px <= width"},
      {MediaQueryOperator::kGt, u"width > 10px", u"10px > width"},
      {MediaQueryOperator::kGe, u"width >= 10px", u"10px >= width"},
  };
  for (const auto& test : kTestCases) {
    const MediaQueryExpComparison comparison(Value(10), test.op);
    EXPECT_EQ(test.right, Exp(u"width", none, comparison).Serialize());
    EXPECT_EQ(test.left, Exp(u"width", comparison, none).Serialize());
  }
  EXPECT_EQ(
      u"20px > width >= 10px",
      Exp(u"width", MediaQueryExpComparison(Value(20), MediaQueryOperator::kGt),
          MediaQueryExpComparison(Value(10), MediaQueryOperator::kGe))
          .Serialize());
}

TEST(MediaQueryExpTest, SerializeNode) {
  const MediaQueryExpComparison none;
  // width < 10px
  const auto width_feature = [&] {
    return ConditionalExpNode::Feature(
        Exp(u"width", none,
            MediaQueryExpComparison(Value(10), MediaQueryOperator::kLt)));
  };
  const auto width = [&] {
    return ConditionalExpNode::Nested(width_feature());
  };
  const auto thing = [&] {
    return ConditionalExpNode::Nested(ConditionalExpNode::Feature(Exp(
        u"thing", MediaQueryExpComparison(Value(11), MediaQueryOperator::kGe),
        none)));
  };
  const auto height = [&] {
    return ConditionalExpNode::Nested(ConditionalExpNode::Feature(
        Exp(u"height", none,
            MediaQueryExpComparison(Value(12), MediaQueryOperator::kEq))));
  };
  EXPECT_EQ(u"width < 10px", width_feature()->Serialize());
  EXPECT_EQ(u"(width < 10px)", width()->Serialize());
  EXPECT_EQ(u"(width < 10px) and (11px >= thing) and (height = 12px)",
            ConditionalExpNode::And(width(),
                                    ConditionalExpNode::And(thing(), height()))
                ->Serialize());
  EXPECT_EQ(
      u"(width < 10px) or (11px >= thing) or (height = 12px)",
      ConditionalExpNode::Or(width(), ConditionalExpNode::Or(thing(), height()))
          ->Serialize());
  EXPECT_EQ(u"not (width < 10px)",
            ConditionalExpNode::Not(width())->Serialize());
  EXPECT_EQ(u"((width < 10px))",
            ConditionalExpNode::Nested(width())->Serialize());
  EXPECT_EQ(u"(((width < 10px)))",
            ConditionalExpNode::Nested(ConditionalExpNode::Nested(width()))
                ->Serialize());
  EXPECT_EQ(
      u"not ((11px >= thing) and (height = 12px))",
      ConditionalExpNode::Not(ConditionalExpNode::Nested(
                                  ConditionalExpNode::And(thing(), height())))
          ->Serialize());
  EXPECT_EQ(
      u"special(width < 10px)",
      ConditionalExpNode::Function(width_feature(), u"special")->Serialize());
  EXPECT_EQ(u"special((width < 10px))",
            ConditionalExpNode::Function(width(), u"special")->Serialize());
  EXPECT_EQ(u"special((11px >= thing) and (height = 12px))",
            ConditionalExpNode::Function(
                ConditionalExpNode::And(thing(), height()), u"special")
                ->Serialize());
}

TEST(MediaQueryExpTest, NodesOfNull) {
  const auto feature = [] {
    return ConditionalExpNode::Feature(
        Exp(u"width", MediaQueryExpComparison(), MediaQueryExpComparison()));
  };
  EXPECT_FALSE(ConditionalExpNode::Nested(nullptr));
  EXPECT_FALSE(ConditionalExpNode::Function(nullptr, u"test"));
  EXPECT_FALSE(ConditionalExpNode::Not(nullptr));
  EXPECT_FALSE(ConditionalExpNode::And(nullptr, feature()));
  EXPECT_FALSE(ConditionalExpNode::And(feature(), nullptr));
  EXPECT_FALSE(ConditionalExpNode::Or(nullptr, feature()));
  EXPECT_FALSE(ConditionalExpNode::Or(feature(), nullptr));
}

TEST(MediaQueryExpTest, TypesOfValues) {
  EXPECT_TRUE(MediaQueryExpValue(u"top").IsId());
  EXPECT_TRUE(Value(10).IsValue());
  const auto number = [](double value) {
    return CssNumericLiteralValue::Create(value, CssUnit::kNumber);
  };
  const MediaQueryExpValue ratio(number(3), number(5));
  EXPECT_TRUE(ratio.IsRatio());
  EXPECT_TRUE(Value(3, CssUnit::kDotsPerPixel).IsResolution());
  EXPECT_FALSE(MediaQueryExpValue().IsResolution());
  EXPECT_FALSE(Value(10).IsResolution());
  EXPECT_FALSE(ratio.IsResolution());
}

}  // namespace

}  // namespace mitto
