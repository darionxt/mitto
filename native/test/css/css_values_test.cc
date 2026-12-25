// Copyright 2016 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of the values in native/css that are not any one property's, which
// are Blink's of its own classes. Left out: those that a value is one of a
// shared pool, as each is made anew here.
//
// Upstream: third_party/blink/renderer/core/css/css_uri_value_test.cc
// Upstream: third_party/blink/renderer/core/css/css_invalid_variable_value_test.cc
// Upstream: third_party/blink/renderer/core/css/css_revert_value_test.cc
// Upstream: third_party/blink/renderer/core/css/css_revert_layer_value_test.cc
// Upstream: third_party/blink/renderer/core/css/css_revert_rule_value_test.cc
// Upstream: third_party/blink/renderer/core/css/css_primitive_value_test.cc
// Upstream: third_party/blink/renderer/core/css/white_space_test.cc

#include <cmath>
#include <limits>
#include <string>
#include <string_view>
#include <utility>

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_invalid_variable_value.h"
#include "mitto/css/css_length_resolver.h"
#include "mitto/css/css_math_expression.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_uri_value.h"
#include "mitto/css/css_url_data.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_wide_keyword_value.h"
#include "mitto/css/white_space.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/unit_test.h"
#include "url/gurl.h"

namespace mitto {

namespace {

CssUrlData UrlData(std::u16string_view unresolved_url, GURL resolved_url) {
  return CssUrlData(std::u16string(unresolved_url), std::move(resolved_url),
                    /*referrer=*/nullptr,
                    /*is_from_origin_clean_style_sheet=*/true,
                    CssUrlRequestModifiers());
}

// What a URL's computed value at http://bar.com is.
std::u16string ComputedText(std::u16string_view unresolved_url,
                            std::string_view resolved_url) {
  return base::MakeRefCounted<CssUriValue>(
             UrlData(unresolved_url, GURL(resolved_url)))
      ->ComputedCssValue(GURL("http://bar.com"), /*encoding=*/"")
      ->CssText();
}

// `text` as the value of `property`, which takes a number of some kind or a
// list of them.
scoped_refptr<const CssPrimitiveValue> ParsePrimitive(
    CssPropertyId property,
    std::u16string_view text) {
  scoped_refptr<const CssValue> value =
      ParseTestValue(property, text, *MakeTestParserContext());
  if (const auto* list = DynamicTo<CssValueList>(value.get())) {
    EXPECT_EQ(1u, list->size());
    value = base::WrapRefCounted(&list->Item(0));
  }
  return base::WrapRefCounted(DynamicTo<CssPrimitiveValue>(value.get()));
}

double ComputedValue(CssPropertyId property, std::u16string_view text) {
  const scoped_refptr<const CssPrimitiveValue> value =
      ParsePrimitive(property, text);
  EXPECT_TRUE(value);
  return value ? value->ComputeValueInCanonicalUnit(
                     CssFixedLengthResolver(CssFixedLengthResolver::Sizes()))
               : -1;
}

TEST(CssPrimitiveValueTest, TimeAndResolution) {
  const struct {
    CssUnit unit;
    bool is_time;
    bool is_resolution;
  } kTestCases[] = {
      {CssUnit::kNumber, false, false},
      {CssUnit::kDegrees, false, false},
      {CssUnit::kSeconds, true, false},
      {CssUnit::kMilliseconds, true, false},
      {CssUnit::kDotsPerPixel, false, true},
      {CssUnit::kX, false, true},
      {CssUnit::kDotsPerInch, false, true},
      {CssUnit::kDotsPerCentimeter, false, true},
  };
  for (const auto& test : kTestCases) {
    const scoped_refptr<const CssNumericLiteralValue> value =
        CssNumericLiteralValue::Create(5.0, test.unit);
    SCOPED_TRACE(value->CssText());
    EXPECT_EQ(test.is_time, value->IsTime());
    EXPECT_EQ(test.is_resolution, value->IsResolution());
  }
  const scoped_refptr<const CssPrimitiveValue> time =
      ParsePrimitive(CssPropertyId::kAnimationDelay, u"calc(1s + 1000ms)");
  ASSERT_TRUE(time);
  EXPECT_TRUE(time->IsTime());
  const scoped_refptr<const CssPrimitiveValue> length =
      ParsePrimitive(CssPropertyId::kLeft, u"calc(1px + 1%)");
  ASSERT_TRUE(length);
  EXPECT_FALSE(length->IsTime());
}

TEST(CssPrimitiveValueTest, ClampToNonNegative) {
  EXPECT_EQ(0.0, ComputedValue(CssPropertyId::kAnimationDuration,
                               u"calc(4926ms - 5s)"));
  EXPECT_EQ(0.0, ComputedValue(CssPropertyId::kWidth, u"calc(1px - 2px)"));
}

// The values that a number of CSS has no text for.
TEST(CssPrimitiveValueTest, InfinityAndNaN) {
  constexpr double kMax = std::numeric_limits<double>::max();
  constexpr double kInfinity = std::numeric_limits<double>::infinity();
  EXPECT_EQ(0.0, ComputedValue(CssPropertyId::kLeft, u"calc(NaN * 1px + 1px)"));

  const auto literal = [](double value) {
    return CssNumericLiteralValue::Create(value, CssUnit::kPixels);
  };
  EXPECT_EQ(kInfinity, literal(kInfinity)->DoubleValue());
  EXPECT_EQ(-kInfinity, literal(-kInfinity)->DoubleValue());
  EXPECT_EQ(kMax, literal(kInfinity)->ClampedDoubleValue());
  EXPECT_EQ(-kMax, literal(-kInfinity)->ClampedDoubleValue());
  const double nan = std::numeric_limits<double>::quiet_NaN();
  EXPECT_TRUE(std::isnan(literal(nan)->DoubleValue()));
  EXPECT_EQ(0.0, literal(nan)->ClampedDoubleValue());
}

TEST(CssPrimitiveValueTest, ComputeMethodsWithLengthResolver) {
  const scoped_refptr<const CssPrimitiveValue> value = ParsePrimitive(
      CssPropertyId::kOffsetRotate, u"calc(sign(12px - 1em) * 10deg)");
  ASSERT_TRUE(value);
  CssFixedLengthResolver::Sizes sizes;
  sizes.em = 10;
  EXPECT_EQ(10.0,
            value->ComputeValueInCanonicalUnit(CssFixedLengthResolver(sizes)));
  EXPECT_EQ(u"calc(10deg * sign(-1em + 12px))", value->CssText());
}

TEST(WhiteSpaceTest, KeywordsStandForBothLonghands) {
  const struct {
    CssValueId keyword;
    WhiteSpaceLonghands longhands;
  } kTestCases[] = {
      {CssValueId::kNormal, {CssValueId::kCollapse, CssValueId::kWrap}},
      {CssValueId::kNowrap, {CssValueId::kCollapse, CssValueId::kNowrap}},
      {CssValueId::kPre, {CssValueId::kPreserve, CssValueId::kNowrap}},
      {CssValueId::kPreLine, {CssValueId::kPreserveBreaks, CssValueId::kWrap}},
      {CssValueId::kPreWrap, {CssValueId::kPreserve, CssValueId::kWrap}},
      {CssValueId::kBreakSpaces, {CssValueId::kBreakSpaces, CssValueId::kWrap}},
  };
  for (const auto& test : kTestCases) {
    SCOPED_TRACE(CssValueName(test.keyword));
    EXPECT_TRUE(WhiteSpaceLonghandsOf(test.keyword) == test.longhands);
    EXPECT_TRUE(WhiteSpaceKeywordOf(test.longhands) == test.keyword);
  }
}

TEST(CssUriValueTest, DanglingMarkupFlagPreservedInCssUrlData) {
  const GURL dangling_url("ht\ntps://example.com/exfil?<secret");
  ASSERT_TRUE(dangling_url.parsed_for_possibly_invalid_spec()
                  .potentially_dangling_markup);
  const CssUrlData url_data = UrlData(u"exfil?<secret", dangling_url);
  EXPECT_TRUE(url_data.IsPotentiallyDanglingMarkup());

  const GURL reconstructed(url_data.ResolvedUrl().spec());
  EXPECT_FALSE(reconstructed.parsed_for_possibly_invalid_spec()
                   .potentially_dangling_markup);
}

// Not a test of Blink's.
TEST(CssUriValueTest, DanglingMarkupFlagKeptByMakeResolved) {
  const CssUrlData url_data =
      UrlData(u"exfil?<secret", GURL("ht\ntps://example.com/exfil?<secret"));
  const CssUrlData resolved =
      url_data.MakeResolved(GURL("https://example.com/"), /*encoding=*/"");
  EXPECT_FALSE(resolved.ResolvedUrl()
                   .parsed_for_possibly_invalid_spec()
                   .potentially_dangling_markup);
  EXPECT_TRUE(resolved.IsPotentiallyDanglingMarkup());
  EXPECT_EQ(u"url(\"exfil?<secret\")", resolved.CssText());
}

// Not a test of Blink's. A URL that does not resolve keeps its encoding.
TEST(CssUriValueTest, InvalidUrlInEncoding) {
  const GURL url =
      ResolveCssUrl(GURL("https://example.com/"), u"http://a:99999/?\u00e9",
                    /*encoding=*/"windows-1252");
  EXPECT_FALSE(url.is_valid());
  EXPECT_TRUE(url.possibly_invalid_spec().ends_with("?%E9"));
}

TEST(CssUriValueTest, NoDanglingMarkupFlag) {
  EXPECT_FALSE(UrlData(u"font.woff", GURL("https://example.com/font.woff"))
                   .IsPotentiallyDanglingMarkup());
}

TEST(CssUriValueTest, ComputedCssValue) {
  EXPECT_EQ(u"url(\"http://bar.com/a\")",
            ComputedText(u"a", "http://foo.com/a"));
}

TEST(CssUriValueTest, AlreadyComputedCssValue) {
  EXPECT_EQ(u"url(\"http://baz.com/a\")",
            ComputedText(u"http://baz.com/a", "http://baz.com/a"));
}

TEST(CssUriValueTest, LocalComputedCssValue) {
  EXPECT_EQ(u"url(\"#a\")", ComputedText(u"#a", "http://baz.com/a"));
}

TEST(CssUriValueTest, EmptyComputedCssValue) {
  EXPECT_EQ(u"url(\"\")", ComputedText(u"", ""));
}

// Not a test of Blink's. A declaration's url() goes with the referrer of its
// sheet, and what is made of it for a script does not.
TEST(CssUriValueTest, Referrer) {
  CssParserContext::Options options;
  options.base_url = GURL("https://example.com/a.css");
  options.referrer = base::MakeRefCounted<CssReferrer>(
      "https://example.com/a.css", FetchReferrerPolicy());
  const auto context = base::MakeRefCounted<CssParserContext>(options);
  const scoped_refptr<const CssValue> value = ParseTestValue(
      CssPropertyId::kBackgroundImage, u"url(b.png)", *context);
  ASSERT_TRUE(value);
  const CssUrlData& data =
      To<CssUriValue>(To<CssValueList>(*value).Item(0)).UrlData();
  EXPECT_TRUE(data.Referrer() == options.referrer.get());

  const CssUrlData bare = data.MakeWithoutReferrer();
  EXPECT_FALSE(bare.Referrer());
  EXPECT_TRUE(bare == data);
  EXPECT_FALSE(data.MakeResolved(options.base_url, /*encoding=*/"").Referrer());
  EXPECT_FALSE(data.MakeComputed().Referrer());

  // Two contexts are one where their referrers say the same.
  CssParserContext::Options same = options;
  same.referrer = base::MakeRefCounted<CssReferrer>("https://example.com/a.css",
                                                    FetchReferrerPolicy());
  EXPECT_TRUE(options == same);
  same.referrer = nullptr;
  EXPECT_FALSE(options == same);
}

TEST(CssUriValueTest, ConsumedFromTheStartOfAStream) {
  // Nothing has looked at the stream's first token yet.
  CssTokenStream stream(u"url(a) b");
  const scoped_refptr<const CssUriValue> url =
      css_parsing_utils::ConsumeUrl(stream, *MakeTestParserContext());
  ASSERT_TRUE(url);
  EXPECT_EQ(u"url(\"a\")", url->CssText());
  EXPECT_EQ(CssTokenType::kIdent, stream.Peek().type);
}

TEST(CssInvalidVariableValueTest, Equals) {
  const auto value1 = base::MakeRefCounted<CssInvalidVariableValue>();
  const auto value2 = base::MakeRefCounted<CssInvalidVariableValue>();
  EXPECT_TRUE(*value1 == *value2);
  EXPECT_FALSE(*value1 == *base::MakeRefCounted<CssInvalidVariableValue>(
                              CssInvalidVariableValue::Reason::kCyclic));
}

TEST(CssInvalidVariableValueTest, CustomCssText) {
  EXPECT_EQ(u"", base::MakeRefCounted<CssInvalidVariableValue>()->CssText());
}

TEST(CssWideKeywordValueTest, RevertKeywords) {
  const struct {
    CssValueId id;
    std::u16string_view text;
  } keywords[] = {{CssValueId::kRevert, u"revert"},
                  {CssValueId::kRevertLayer, u"revert-layer"},
                  {CssValueId::kRevertRule, u"revert-rule"}};
  const auto initial =
      base::MakeRefCounted<CssWideKeywordValue>(CssValueId::kInitial);
  for (const auto& keyword : keywords) {
    SCOPED_TRACE(keyword.text);
    const auto value = base::MakeRefCounted<CssWideKeywordValue>(keyword.id);
    EXPECT_TRUE(value->IsCssWideKeyword());
    EXPECT_EQ(keyword.text, value->CssText());
    EXPECT_TRUE(*value ==
                *base::MakeRefCounted<CssWideKeywordValue>(keyword.id));
    EXPECT_FALSE(*value == *initial);
  }
}

}  // namespace

}  // namespace mitto
