// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of CssSupportsParser, which are Blink's of CSSSupportsParser. Left
// out: the tests of how two results combine, which the conditions below go
// through.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_supports_parser_test.cc

#include "mitto/css/css_supports_parser.h"

#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "mitto/css/css_parser.h"
#include "mitto/css/css_parser_impl.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/unit_test.h"

namespace mitto {

using Result = CssSupportsParser::Result;

// Calls the parser's private parts, each on a string of its own.
class CssSupportsParserTest {
 public:
  using Part = bool (CssSupportsParser::*)(CssTokenStream&);

  static Result Condition(std::u16string_view string) {
    CssParserImpl impl(MakeTestParserContext());
    CssTokenStream stream(string);
    return CssSupportsParser(impl).ConsumeSupportsCondition(stream);
  }
  static Result InParens(std::u16string_view string) {
    CssParserImpl impl(MakeTestParserContext());
    CssTokenStream stream(string);
    return CssSupportsParser(impl).ConsumeSupportsInParens(stream);
  }
  static bool Feature(std::u16string_view string) {
    return Run(&CssSupportsParser::ConsumeSupportsFeature, string);
  }
  static bool SelectorFn(std::u16string_view string) {
    return Run(&CssSupportsParser::ConsumeSupportsSelectorFn, string);
  }
  static bool Decl(std::u16string_view string) {
    return Run(&CssSupportsParser::ConsumeSupportsDecl, string);
  }
  static bool GeneralEnclosed(std::u16string_view string) {
    return Run(&CssSupportsParser::ConsumeGeneralEnclosed, string);
  }

 private:
  static bool Run(Part part, std::u16string_view string) {
    CssParserImpl impl(MakeTestParserContext());
    CssTokenStream stream(string);
    CssSupportsParser parser(impl);
    return (parser.*part)(stream);
  }
};

namespace {

Result AtSupports(std::u16string_view string) {
  CssParserImpl impl(MakeTestParserContext());
  CssTokenStream stream(string);
  const Result result =
      CssSupportsParser::ConsumeSupportsCondition(stream, impl);
  return stream.AtEnd() ? result : Result::kParseFailure;
}

Result WindowCssSupports(std::u16string_view string) {
  return AtSupports(base::StrCat({u"(", string, u")"}));
}

Result ConsumeSupportsCondition(std::u16string_view string) {
  return CssSupportsParserTest::Condition(string);
}

Result ConsumeSupportsInParens(std::u16string_view string) {
  return CssSupportsParserTest::InParens(string);
}

bool ConsumeSupportsFeature(std::u16string_view string) {
  return CssSupportsParserTest::Feature(string);
}

bool ConsumeSupportsSelectorFn(std::u16string_view string) {
  return CssSupportsParserTest::SelectorFn(string);
}

bool ConsumeSupportsDecl(std::u16string_view string) {
  return CssSupportsParserTest::Decl(string);
}

bool ConsumeGeneralEnclosed(std::u16string_view string) {
  return CssSupportsParserTest::GeneralEnclosed(string);
}

TEST(CssSupportsParserTest, ConsumeSupportsCondition) {
  // not <supports-in-parens>
  EXPECT_EQ(Result::kSupported, ConsumeSupportsCondition(u"not (asdf:red)"));
  EXPECT_EQ(Result::kUnsupported,
            ConsumeSupportsCondition(u"(not (color:red))"));
  EXPECT_EQ(Result::kParseFailure,
            ConsumeSupportsCondition(u"nay (color:red)"));

  // <supports-in-parens> [ and <supports-in-parens> ]*
  EXPECT_EQ(Result::kSupported,
            ConsumeSupportsCondition(u"(color:red) and (color:green)"));
  EXPECT_EQ(Result::kUnsupported,
            ConsumeSupportsCondition(u"(color:red) and (asdf:green)"));
  EXPECT_EQ(Result::kUnsupported,
            ConsumeSupportsCondition(u"(asdf:red) and (asdf:green)"));
  EXPECT_EQ(Result::kUnsupported,
            ConsumeSupportsCondition(
                u"(color:red) and (color:green) and (asdf:color)"));
  EXPECT_EQ(Result::kSupported,
            ConsumeSupportsCondition(
                u"(color:red) and (color:green) and (not (asdf:color))"));

  // <supports-in-parens> [ or <supports-in-parens> ]*
  EXPECT_EQ(Result::kSupported,
            ConsumeSupportsCondition(u"(color:red) or (color:asdf)"));
  EXPECT_EQ(Result::kSupported,
            ConsumeSupportsCondition(u"(color:asdf) or (color:green)"));
  EXPECT_EQ(Result::kUnsupported,
            ConsumeSupportsCondition(u"(asdf:red) or (asdf:green)"));
  EXPECT_EQ(Result::kSupported,
            ConsumeSupportsCondition(
                u"(color:red) or (color:green) or (asdf:color)"));
  EXPECT_EQ(Result::kUnsupported,
            ConsumeSupportsCondition(
                u"(color:asdf1) or (color:asdf2) or (asdf:asdf2)"));
  EXPECT_EQ(Result::kSupported,
            ConsumeSupportsCondition(
                u"(color:asdf) or (color:ghjk) or (not (asdf:color))"));

  // <supports-feature>
  EXPECT_EQ(Result::kSupported, ConsumeSupportsCondition(u"(color:red)"));
  EXPECT_EQ(Result::kUnsupported, ConsumeSupportsCondition(u"(color:asdf)"));

  // <general-enclosed>
  EXPECT_EQ(Result::kUnsupported, ConsumeSupportsCondition(u"asdf(1)"));
  EXPECT_EQ(Result::kUnsupported, ConsumeSupportsCondition(u"asdf()"));
}

TEST(CssSupportsParserTest, ConsumeSupportsInParens) {
  // ( <supports-condition> )
  EXPECT_EQ(Result::kSupported, ConsumeSupportsInParens(u"(not (asdf:red))"));
  EXPECT_EQ(Result::kUnsupported,
            ConsumeSupportsInParens(u"(not (color:red))"));
  EXPECT_EQ(Result::kParseFailure,
            ConsumeSupportsInParens(u"(not (color:red)])"));

  EXPECT_EQ(Result::kUnsupported,
            ConsumeSupportsInParens(u"(not ( (color:gjhk) or (color:red) ))"));
  EXPECT_EQ(
      Result::kUnsupported,
      ConsumeSupportsInParens(u"(not ( ((color:gjhk)) or (color:blue) ))"));
  EXPECT_EQ(Result::kSupported,
            ConsumeSupportsInParens(u"(( (color:gjhk) or (color:red) ))"));
  EXPECT_EQ(Result::kSupported,
            ConsumeSupportsInParens(u"(( ((color:gjhk)) or (color:blue) ))"));

  // <supports-feature>
  EXPECT_EQ(Result::kSupported, ConsumeSupportsInParens(u"(color:red)"));
  EXPECT_EQ(Result::kUnsupported, ConsumeSupportsInParens(u"(color:asdf)"));
  EXPECT_EQ(Result::kParseFailure, ConsumeSupportsInParens(u"(color]asdf)"));

  // <general-enclosed>
  EXPECT_EQ(Result::kUnsupported, ConsumeSupportsInParens(u"asdf(1)"));
  EXPECT_EQ(Result::kUnsupported, ConsumeSupportsInParens(u"asdf()"));

  EXPECT_EQ(Result::kSupported,
            ConsumeSupportsInParens(u"(color:red)and (color:green)"));
  EXPECT_EQ(Result::kSupported,
            ConsumeSupportsInParens(u"(color:red)or (color:green)"));
  EXPECT_EQ(Result::kSupported,
            ConsumeSupportsInParens(u"selector(div)or (color:green)"));
  EXPECT_EQ(Result::kSupported,
            ConsumeSupportsInParens(u"selector(div)and (color:green)"));

  // Invalid <supports-selector-fn> formerly handled by
  // ConsumeSupportsSelectorFn()
  EXPECT_EQ(Result::kParseFailure, ConsumeSupportsInParens(u"#test"));
  EXPECT_EQ(Result::kParseFailure, ConsumeSupportsInParens(u"test"));

  // Invalid <supports-selector-fn> but valid <general-enclosed>
  EXPECT_EQ(Result::kUnsupported, ConsumeSupportsInParens(u"test(1)"));

  // Invalid <supports-decl> formerly handled by ConsumeSupportsDecl()
  EXPECT_EQ(Result::kParseFailure, ConsumeSupportsInParens(u""));
  EXPECT_EQ(Result::kParseFailure, ConsumeSupportsInParens(u")"));
  EXPECT_EQ(Result::kParseFailure, ConsumeSupportsInParens(u"color:red)"));
  EXPECT_EQ(Result::kParseFailure, ConsumeSupportsInParens(u"color:red"));

  // Invalid <general-enclosed> formerly handled by ConsumeGeneralEnclosed()
  EXPECT_EQ(Result::kParseFailure, ConsumeSupportsInParens(u""));
  EXPECT_EQ(Result::kParseFailure, ConsumeSupportsInParens(u")"));
  EXPECT_EQ(Result::kParseFailure, ConsumeSupportsInParens(u"color:red"));
  EXPECT_EQ(Result::kParseFailure, ConsumeSupportsInParens(u"asdf"));
}

TEST(CssSupportsParserTest, ConsumeSupportsSelectorFn) {
  EXPECT_TRUE(ConsumeSupportsSelectorFn(u"selector(*)"));
  EXPECT_TRUE(ConsumeSupportsSelectorFn(u"selector(*:hover)"));
  EXPECT_TRUE(ConsumeSupportsSelectorFn(u"selector(:hover)"));
  EXPECT_TRUE(ConsumeSupportsSelectorFn(u"selector(::before)"));
  EXPECT_TRUE(ConsumeSupportsSelectorFn(u"selector(div)"));
  EXPECT_TRUE(ConsumeSupportsSelectorFn(u"selector(div"));
  EXPECT_TRUE(ConsumeSupportsSelectorFn(u"selector(.a)"));
  EXPECT_TRUE(ConsumeSupportsSelectorFn(u"selector(#a)"));
  EXPECT_TRUE(ConsumeSupportsSelectorFn(u"selector(div.a)"));
  EXPECT_TRUE(ConsumeSupportsSelectorFn(u"selector(div a)"));
  EXPECT_TRUE(ConsumeSupportsSelectorFn(u"selector(a > div)"));
  EXPECT_TRUE(ConsumeSupportsSelectorFn(u"selector(a ~ div)"));
  EXPECT_TRUE(ConsumeSupportsSelectorFn(u"selector(a + div)"));
  EXPECT_TRUE(ConsumeSupportsSelectorFn(u"selector(*|a)"));
  EXPECT_TRUE(ConsumeSupportsSelectorFn(u"selector(a + div#test)"));
  EXPECT_TRUE(ConsumeSupportsSelectorFn(u"selector(a + div#test::before)"));
  EXPECT_TRUE(ConsumeSupportsSelectorFn(u"selector(a.cls:hover)"));
  EXPECT_TRUE(ConsumeSupportsSelectorFn(u"selector(a.cls::before)"));
  EXPECT_TRUE(ConsumeSupportsSelectorFn(u"selector(:is(.a))"));
  EXPECT_TRUE(ConsumeSupportsSelectorFn(u"selector(:where(.a))"));
  EXPECT_TRUE(ConsumeSupportsSelectorFn(u"selector(:has(.a))"));

  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(div::-webkit-asdf)"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(a + div::-webkit-asdf)"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(div.cls::-webkit-asdf)"));

  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(div.~cls)"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(div. ~cls)"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(div .~ cls)"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(div$ cls)"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(div $cls)"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(div $ cls)"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(unknown|a)"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(a::asdf)"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(a:asdf)"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(a, body)"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(*:asdf)"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(*::asdf)"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(:asdf)"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(::asdf)"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(:is())"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(:where())"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(:not())"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(:is(:foo))"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(:is(:has(:foo)))"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(:where(:foo))"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(:where(:has(:foo)))"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(:has(:foo))"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(:has(:is(:foo)))"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(:has(.a, :is(:foo)))"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(:has(.a, .b, :is(:foo)))"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(:is(.a, :foo))"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(:where(.a, :foo))"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(:has(.a, :foo))"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(:has(.a, .b, :foo))"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(:has(:has(.a)))"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(:has(:is(:has(.a))))"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(:has(:is(:has(.a), .b)))"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(:has(.a, :has(.b)))"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(:has(.a, .b, :has(.c)))"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(:host(:is(:foo)))"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(:host(:has(.a)))"));
  EXPECT_FALSE(ConsumeSupportsSelectorFn(u"selector(::part(foo):has(.a)))"));
}

TEST(CssSupportsParserTest, ConsumeSupportsDecl) {
  EXPECT_TRUE(ConsumeSupportsDecl(u"(color:red)"));
  EXPECT_TRUE(ConsumeSupportsDecl(u"(color:    red)"));
  EXPECT_TRUE(ConsumeSupportsDecl(u"(color   : red)"));
  EXPECT_TRUE(ConsumeSupportsDecl(u"(color   :red)"));
  EXPECT_TRUE(ConsumeSupportsDecl(u"( color:red )"));
  EXPECT_TRUE(ConsumeSupportsDecl(u"(--x:red)"));
  EXPECT_TRUE(ConsumeSupportsDecl(u"(--x:\tred) "));
  EXPECT_TRUE(ConsumeSupportsDecl(u"(--x:\tred) \t "));
  EXPECT_TRUE(ConsumeSupportsDecl(u"(color:green !important)"));
  // For some reason EOF is allowed in place of ')' (everywhere in Blink).
  // Seems to be the case in Firefox too.
  EXPECT_TRUE(ConsumeSupportsDecl(u"(color:red"));

  EXPECT_FALSE(ConsumeSupportsDecl(u"(color:asdf)"));
  EXPECT_FALSE(ConsumeSupportsDecl(u"(asdf)"));
  EXPECT_FALSE(ConsumeSupportsDecl(u"(color)"));
  EXPECT_FALSE(ConsumeSupportsDecl(u"(color:)"));

  EXPECT_FALSE(ConsumeSupportsDecl(u"("));
  EXPECT_FALSE(ConsumeSupportsDecl(u"()"));
}

TEST(CssSupportsParserTest, ConsumeSupportsFeature) {
  EXPECT_TRUE(ConsumeSupportsFeature(u"(color:red)"));
  EXPECT_FALSE(ConsumeSupportsFeature(u"asdf(1)"));
}

TEST(CssSupportsParserTest, ConsumeGeneralEnclosed) {
  EXPECT_TRUE(ConsumeGeneralEnclosed(u"(asdf)"));
  EXPECT_TRUE(ConsumeGeneralEnclosed(u"( asdf )"));
  EXPECT_TRUE(ConsumeGeneralEnclosed(u"(3)"));
  EXPECT_TRUE(ConsumeGeneralEnclosed(u"max(1, 2)"));
  EXPECT_TRUE(ConsumeGeneralEnclosed(u"asdf(1, 2)"));
  EXPECT_TRUE(ConsumeGeneralEnclosed(u"asdf(1, 2)\t"));
  EXPECT_TRUE(ConsumeGeneralEnclosed(u"("));
  EXPECT_TRUE(ConsumeGeneralEnclosed(u"()"));
  EXPECT_TRUE(ConsumeGeneralEnclosed(u"( )"));

  // Invalid <any-value>:
  EXPECT_FALSE(ConsumeGeneralEnclosed(u"(asdf})"));
  EXPECT_FALSE(ConsumeGeneralEnclosed(u"(asd]f)"));
  EXPECT_FALSE(ConsumeGeneralEnclosed(u"(\"as\ndf\")"));
  EXPECT_FALSE(ConsumeGeneralEnclosed(u"(url(as'df))"));

  // Valid <any-value>
  EXPECT_TRUE(ConsumeGeneralEnclosed(u"(as;df)"));
  EXPECT_TRUE(ConsumeGeneralEnclosed(u"(as ! df)"));
}

TEST(CssSupportsParserTest, AtSupportsCondition) {
  EXPECT_EQ(Result::kSupported, AtSupports(u"(--x:red)"));
  EXPECT_EQ(Result::kSupported, AtSupports(u"(--x:red) and (color:green)"));
  EXPECT_EQ(Result::kSupported, AtSupports(u"(--x:red) or (color:asdf)"));
  EXPECT_EQ(Result::kSupported,
            AtSupports(u"not ((color:gjhk) or (color:asdf))"));
  EXPECT_EQ(Result::kSupported,
            AtSupports(u"(display: none) and ( (display: none) )"));

  EXPECT_EQ(Result::kUnsupported, AtSupports(u"(color:ghjk) or (color:asdf)"));
  EXPECT_EQ(Result::kUnsupported, AtSupports(u"(color:ghjk) or asdf(1)"));
  EXPECT_EQ(Result::kParseFailure, AtSupports(u"color:red"));
  EXPECT_EQ(
      Result::kParseFailure,
      AtSupports(u"(display: none) and (display: block) or (display: inline)"));
  EXPECT_EQ(Result::kParseFailure,
            AtSupports(u"not (display: deadbeef) and (display: block)"));
  EXPECT_EQ(Result::kParseFailure,
            AtSupports(u"(margin: 0) and (display: inline) or (width:1em)"));

  // "and("/"or(" are function tokens, hence not allowed here.
  EXPECT_EQ(Result::kParseFailure, AtSupports(u"(left:0) and(top:0)"));
  EXPECT_EQ(Result::kParseFailure, AtSupports(u"(left:0) or(top:0)"));
}

// Only a sheet of the user agent may ask for Blink's features.
TEST(CssSupportsParserTest, BlinkFeature) {
  const auto supports = [](std::u16string_view condition, CssParserMode mode) {
    return ParseCssSupportsCondition(condition, *MakeTestParserContext(mode));
  };
  const auto in_ua_sheet = [&](std::u16string_view condition) {
    return supports(condition, CssParserMode::kUaSheetMode);
  };
  EXPECT_TRUE(in_ua_sheet(u"blink-feature(OverlayProperty)"));
  EXPECT_TRUE(in_ua_sheet(u"blink-feature( OverlayProperty )"));
  EXPECT_FALSE(in_ua_sheet(u"not blink-feature(OverlayProperty)"));
  EXPECT_FALSE(in_ua_sheet(u"blink-feature(AppearanceBase)"));
  EXPECT_TRUE(in_ua_sheet(u"not blink-feature(AppearanceBase)"));
  EXPECT_FALSE(in_ua_sheet(u"blink-feature(NoSuchFeature)"));
  EXPECT_FALSE(in_ua_sheet(u"blink-feature(overlayproperty)"));
  EXPECT_FALSE(in_ua_sheet(u"blink-feature(OverlayProperty a)"));
  EXPECT_FALSE(in_ua_sheet(u"blink-feature()"));
  EXPECT_FALSE(in_ua_sheet(u"blink-feature(1)"));
  EXPECT_FALSE(supports(u"blink-feature(OverlayProperty)",
                        CssParserMode::kHtmlStandardMode));
  EXPECT_TRUE(supports(u"not blink-feature(OverlayProperty)",
                       CssParserMode::kHtmlStandardMode));
}

TEST(CssSupportsParserTest, WindowCssSupportsCondition) {
  EXPECT_EQ(Result::kSupported, WindowCssSupports(u"(--x:red)"));
  EXPECT_EQ(Result::kSupported, WindowCssSupports(u"( --x:red )"));
  EXPECT_EQ(Result::kSupported,
            WindowCssSupports(u"(--x:red) and (color:green)"));
  EXPECT_EQ(Result::kSupported,
            WindowCssSupports(u"(--x:red) or (color:asdf)"));
  EXPECT_EQ(Result::kSupported,
            WindowCssSupports(u"not ((color:gjhk) or (color:asdf))"));

  EXPECT_EQ(Result::kUnsupported,
            WindowCssSupports(u"(color:ghjk) or (color:asdf)"));
  EXPECT_EQ(Result::kUnsupported,
            WindowCssSupports(u"(color:ghjk) or asdf(1)"));
  EXPECT_EQ(Result::kSupported, WindowCssSupports(u"color:red"));
}

// What CSS.supports() gives with one argument.
TEST(CssSupportsParserTest, ParseCssSupportsCondition) {
  const scoped_refptr<const CssParserContext> context = MakeTestParserContext();
  EXPECT_TRUE(ParseCssSupportsCondition(u"color:red", *context));
  EXPECT_TRUE(ParseCssSupportsCondition(u"(color:red)", *context));
  EXPECT_TRUE(ParseCssSupportsCondition(u"not (color:up)", *context));
  EXPECT_TRUE(ParseCssSupportsCondition(u"font-tech(color-COLRv1)", *context));
  EXPECT_TRUE(ParseCssSupportsCondition(u"font-format(woff2)", *context));
  EXPECT_TRUE(ParseCssSupportsCondition(u"at-rule(@media)", *context));
  EXPECT_FALSE(ParseCssSupportsCondition(u"", *context));
  EXPECT_FALSE(ParseCssSupportsCondition(u"color:up", *context));
  EXPECT_FALSE(ParseCssSupportsCondition(u"color:red)", *context));
  EXPECT_FALSE(ParseCssSupportsCondition(u"color:red) and (a:b", *context));
  EXPECT_FALSE(ParseCssSupportsCondition(u"font-tech(nothing)", *context));
  EXPECT_FALSE(ParseCssSupportsCondition(u"font-format(nothing)", *context));
  EXPECT_FALSE(ParseCssSupportsCondition(u"at-rule(@nothing)", *context));
  EXPECT_TRUE(ParseCssSupportsCondition(u"not at-rule(@nothing)", *context));
  EXPECT_FALSE(ParseCssSupportsCondition(u"at-rule(@charset)", *context));
  EXPECT_FALSE(ParseCssSupportsCondition(u"not at-rule(@charset)", *context));
  EXPECT_FALSE(ParseCssSupportsCondition(u"at-rule(media)", *context));
}

}  // namespace

}  // namespace mitto
