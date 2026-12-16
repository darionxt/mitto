// Copyright 2016 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Copyright 2025 The Chromium Authors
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

#include <string>
#include <string_view>
#include <utility>

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_invalid_variable_value.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_uri_value.h"
#include "mitto/css/css_url_data.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_wide_keyword_value.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/unit_test.h"
#include "url/gurl.h"

namespace mitto {

namespace {

CssUrlData UrlData(std::u16string_view unresolved_url, GURL resolved_url) {
  return CssUrlData(std::u16string(unresolved_url), std::move(resolved_url),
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
