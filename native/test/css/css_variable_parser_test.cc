// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of CssVariableParser, which are Blink's of CSSVariableParser. Left
// out: those of if(), which nothing parses yet, and of
// CollectDashedFunctions(), which comes with the custom functions it is for.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_variable_parser_test.cc

#include "mitto/css/css_variable_parser.h"

#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_unparsed_declaration_value.h"
#include "mitto/css/css_variable_data.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

constexpr const char16_t* kValidVariableReferenceValues[] = {
    // clang-format off
    u"var(--x)",
    u"A var(--x)",
    u"var(--x) A",

    // {} as the whole value:
    u"{ var(--x) }",
    u"{ A var(--x) }",
    u"{ var(--x) A }",
    u"{ var(--x) A",
    u"{ var(--x)",
    u"{ var(--x) []",

    // {} inside another block:
    u"var(--x) [{}]",
    u"[{}] var(--x)",
    u"foo({}) var(--x)",
    u"var(--x) foo({})",
    // clang-format on
};

constexpr const char16_t* kInvalidVariableReferenceValues[] = {
    // clang-format off
    u"var(--x) {}",
    u"{} var(--x)",
    u"A { var(--x) }",
    u"{ var(--x) } A",
    u"[] { var(--x) }",
    u"{ var(--x) } []",
    u"{}{ var(--x) }",
    u"{ var(--x) }{}",
    // clang-format on
};

constexpr const char16_t* kValidAttrValues[] = {
    // clang-format off
    u"attr(p)",
    u"attr(p,)",
    u"attr(p type(<string>))",
    u"attr(p type(<color>))",
    u"attr(p, type(color))",
    u"attr(p type(<color>),)",
    u"attr(p type(<color> | ident), color)",
    u"attr(p type(<number>+))",
    u"attr(p type(<color>#), red)",
    u"attr(p px)",
    u"attr(p raw-string)",
    u"attr(p number)",
    u"attr(p type(<color>))",
    u"attr(p type(<color> ))",
    u"attr(p type( <color>))",
    u"attr(p type(  <color> ))",
    u"attr(p type(<color>) )",
    u"attr(p type(<color>), red, red)",
    u"attr(p string)",
    u"attr(p, p, p)",
    u"attr(a/**/)",
    u"attr(a/**/, )",
    u"attr(a/**/, a)",
    u"attr(a/* foo */, a)",
    // clang-format on
};

// Blink's test has these among the valid ones, as its tests turn on features
// that Chrome 157 leaves off: with CSSArgumentGrammar an attr() is checked only
// once its attribute is known.
constexpr const char16_t* kArgumentGrammarAttrValues[] = {
    // clang-format off
    u"attr(var(--x), attr(data-foo))",
    u"attr(attr(data-foo))",
    u"attr(attr(data-foo),)",
    u"attr(p type(< length>))",
    u"attr(p type(<angle> !))",
    u"attr(p type(<number >))",
    u"attr(p type(<number> +))",
    u"attr(p type(<transform-list>+))",
    u"attr(p type(!))",
    u"attr(p <px>)",
    u"attr(p <string>)",
    u"attr(p type(<color>) red)",
    u"attr(p type(<url>))",
    // clang-format on
};

constexpr const char16_t* kInvalidAttrValues[] = {
    // clang-format off
    u"attr(!)",
    u"attr(p !)",
    u"attr(, p)",
    u"attr(p;, p)",
    u"attr()",
    u"attr(/**/)",
    u"attr(/* foo */)",
    u"attr(/**/, a)",
    u"attr(/* foo */, a)",
    // clang-format on
};

constexpr const char16_t* kValidAutoBaseValues[] = {
    // clang-format off
    u"-internal-auto-base(foo, bar)",
    u"-internal-auto-base(inherit, auto)",
    u"-internal-auto-base( 100px ,  200px)",
    u"-internal-auto-base(100px,)",
    u"-internal-auto-base(,100px)",
    // clang-format on
};

constexpr const char16_t* kInvalidAutoBaseValues[] = {
    // clang-format off
    u"-internal-auto-base()",
    u"-internal-auto-base(100px)",
    u"-internal-auto-base(100px;200px)",
    u"-internal-auto-base(foo, bar,)",
    u"-internal-auto-base(foo, bar, baz)",
    // clang-format on
};

bool HoldsReference(const char16_t* text, CssParserMode mode) {
  CssTokenStream stream(text);
  bool important = false;
  return !!CssVariableParser::ConsumeUnparsedDeclaration(
      stream,
      {.must_contain_variable_reference = true, .restricted_value = true},
      important, *MakeTestParserContext(mode));
}

TEST(ValidVariableReferenceTest, ConsumeUnparsedDeclaration) {
  for (const char16_t* text : kValidVariableReferenceValues) {
    SCOPED_TRACE(text);
    EXPECT_TRUE(HoldsReference(text, CssParserMode::kHtmlStandardMode));
  }
}

TEST(ValidVariableReferenceTest, ParseUniversalSyntaxValue) {
  for (const char16_t* text : kValidVariableReferenceValues) {
    SCOPED_TRACE(text);
    EXPECT_TRUE(CssVariableParser::ParseUniversalSyntaxValue(
        text, *MakeTestParserContext(), /*is_animation_tainted=*/false));
  }
}

TEST(InvalidVariableReferenceTest, ConsumeUnparsedDeclaration) {
  for (const char16_t* text : kInvalidVariableReferenceValues) {
    SCOPED_TRACE(text);
    EXPECT_FALSE(HoldsReference(text, CssParserMode::kHtmlStandardMode));
  }
}

TEST(InvalidVariableReferenceTest, ParseUniversalSyntaxValue) {
  for (const char16_t* text : kInvalidVariableReferenceValues) {
    SCOPED_TRACE(text);
    EXPECT_TRUE(CssVariableParser::ParseUniversalSyntaxValue(
        text, *MakeTestParserContext(), /*is_animation_tainted=*/false));
  }
}

TEST(CustomPropertyDeclarationTest, ParseDeclarationValue) {
  for (const char16_t* text : kInvalidVariableReferenceValues) {
    SCOPED_TRACE(text);
    EXPECT_TRUE(CssVariableParser::ParseDeclarationValue(
        text, /*is_animation_tainted=*/false, *MakeTestParserContext()));
  }
}

TEST(ValidAttrTest, ContainsValidAttr) {
  for (const char16_t* text : kValidAttrValues) {
    SCOPED_TRACE(text);
    EXPECT_TRUE(HoldsReference(text, CssParserMode::kHtmlStandardMode));
  }
}

TEST(InvalidAttrTest, ContainsAttrOfArgumentGrammar) {
  for (const char16_t* text : kArgumentGrammarAttrValues) {
    SCOPED_TRACE(text);
    EXPECT_FALSE(HoldsReference(text, CssParserMode::kHtmlStandardMode));
  }
}

TEST(InvalidAttrTest, ContainsInvalidAttr) {
  for (const char16_t* text : kInvalidAttrValues) {
    SCOPED_TRACE(text);
    EXPECT_FALSE(HoldsReference(text, CssParserMode::kHtmlStandardMode));
  }
}

TEST(ValidAutoBaseTest, ContainsValidFunction) {
  for (const char16_t* text : kValidAutoBaseValues) {
    SCOPED_TRACE(text);
    EXPECT_TRUE(HoldsReference(text, CssParserMode::kUaSheetMode));
  }
}

TEST(InvalidAutoBaseTest, ContainsInvalidFunction) {
  for (const char16_t* text : kInvalidAutoBaseValues) {
    SCOPED_TRACE(text);
    EXPECT_FALSE(HoldsReference(text, CssParserMode::kUaSheetMode));
  }
}

TEST(CssVariableParserTest, ParseDeclarationValueWithDashedFunctions) {
  const scoped_refptr<const CssUnparsedDeclarationValue> value =
      CssVariableParser::ParseDeclarationValue(
          u"--foo()", /*is_animation_tainted=*/false, *MakeTestParserContext());
  ASSERT_TRUE(value);
  EXPECT_TRUE(value->VariableData().features().Has(
      CssVariableData::Feature::kDashedFunctions));
}

TEST(CssVariableParserTest, ParseDeclarationValueWithoutDashedFunctions) {
  const scoped_refptr<const CssUnparsedDeclarationValue> value =
      CssVariableParser::ParseDeclarationValue(
          u"--foo", /*is_animation_tainted=*/false, *MakeTestParserContext());
  ASSERT_TRUE(value);
  EXPECT_FALSE(value->VariableData().features().Has(
      CssVariableData::Feature::kDashedFunctions));
}

}  // namespace

}  // namespace mitto
