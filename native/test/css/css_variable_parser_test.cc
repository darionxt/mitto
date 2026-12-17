// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of CssVariableParser, which are Blink's of CSSVariableParser. Left
// out: those of CollectDashedFunctions(), which comes with the computed values
// it is for.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_variable_parser_test.cc

#include "mitto/css/css_variable_parser.h"

#include <optional>

#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_attr_type.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_token.h"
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

    // Not from Blink's test. Chrome 157 counts the whitespace as a value too:
    u"{ var(--x) } ",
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

constexpr const char16_t* kValidIfValues[] = {
    // clang-format off
    u"if(style(--prop: abc): true_val;)",
    u"if(  style(--prop: abc): true_val;)",
    u"if(style(--prop: abc): true_val;   )",
    u"if(   style(--prop: abc): true_val   )",
    u"if(   style(--prop: abc):   true_val   )",
    u"if(style(--prop: abc):)",
    u"if(   style(   --prop:   abc   ):   true_val   )",
    u"if(style(--prop: abc): true_val; else: false_val)",
    u"if(style(--prop: abc): true_val; else: false_val;)",
    u"if(style((--prop: abc) and (--prop: def)): true_val; else: false_val)",
    u"if(style(--prop1: abc): val1; else: val2)",
    u"if(style(((--prop1: abc) and (--prop2: def)) or (not (--prop3: ghi))): val1; else: val2)",
    u"if(style(not (--prop: abc)): true_val; else: false_val; style(not (--prop: def)): true_val)",
    u"if(style(not (--prop: abc)): true_val; style(not (--prop: def)): true_val)",
    u"if(style(--prop: abc): abc; else: if (style(--prop: def): def))",
    u"if(style(--prop: abc): abc; else: def; else: ghi)",
    u"if(style(--prop: abc): if(style(--prop1: def): x); else: if(style(--prop2: ghi): y))",
    u"if(style(--x): a; style(--y): b; style(--z): c;)",
    u"if(style(--x): a; style(--y): b; else: c;)",
    u"if(style(--prop: abc): )",
    u"if(style(--prop: abc): ;)",
    u"if(style(--prop: abc): abc; else:)",
    u"if(style(--prop: abc): ; else: )",
    u"if(style(--prop: abc) : true_val;)",
    u"if(style(--prop: abc): true_val; else : false_val;)",
    u"if(style(--prop: abc) : true_val; else : false_val)",
    u"if(media(screen): true_val; else: false_val;)",
    u"if(media((min-width : 500px)): true_val; else: false_val;)",
    u"if(media(media(screen and (color))): true_val; else: false_val;)",
    u"if(style(--x and --y): true_val)",
    u"if(style(--prop abc): true_val)",
    u"if(style(--x!): true_val)",
    u"if((invalid): true_val)",
    u"if(style(prop: abc): abc; else: cba)",
    u"if(not style(--prop: abc): true_val; else: false_val; (not style(--prop: def)): true_val)",
    u"if((style(--prop1: abc)): val1; else: val2)",
    u"if((style(--prop1: abc)): val1; else: val2)",
    u"if(style(--prop: abc) and style(--prop: def): true_val; else: false_val)",
    u"if(not style(--prop: abc): true_val; (not style(--prop: def)): true_val)",
    u"if(not style(--prop: abc): true_val; else: false_val; (not style(--prop: def)): true_val)",
    u"if(media(only (min-width : 500px)): true_val; else: false_val;)",
    u"if(supports(not (transform-origin: 10em 10em 10em)): true_val; else: false_val;)",
    u"if(supports((display: table-cell) and (display: list-item)): true_val; else: false_val;)",
    u"if(media(screen) and (supports(display: table-cell) or style(--x)): true_val; else: false_val;)",
    u"if(media(min-width : 500px): true_val; else: false_val;)",
    u"if(media((min-color: 1) and (height <= 999999px)): true_value)",
    // clang-format on
};

constexpr const char16_t* kInvalidIfValues[] = {
    // clang-format off
    u"if()",
    u"if(style(--prop: abc))",
    u"if(style(--prop: abc): true_val!)",
    u"if(!style(--prop: abc): true_val)",
    u"if(invalid: true_val)",
    u"if(style(--x) true_val)",
    u"if(style(--prop)): abc",
    u"if(media(invalid) or invalid: true_val)",
    u"if(invalid and supports(invalid): true_val')",
    u"if(style(--prop: abc) abc; else: cba)",
    u"if(style(--prop: abc): abc; else cba)",
    u"if(style(--prop1: abc): abc; style(--prop2: def) cba)",
    u"if(style(--prop: abc): if(style(--prop1: def): x); else: if(style(--prop2: ghi) y))",
    // clang-format on
};

bool HoldsReference(const char16_t* text, const CssParserContext& context) {
  CssTokenStream stream(text);
  bool important = false;
  return !!CssVariableParser::ConsumeUnparsedDeclaration(
      stream,
      {.must_contain_variable_reference = true, .restricted_value = true},
      important, context);
}

bool HoldsReference(const char16_t* text, CssParserMode mode) {
  return HoldsReference(text, *MakeTestParserContext(mode));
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

TEST(AttrTest, ArgumentGrammar) {
  const auto context =
      MakeTestParserContext(CssParserMode::kHtmlStandardMode,
                            /*disabled_features=*/{}, "CSSArgumentGrammar");
  for (const char16_t* text : kValidAttrValues) {
    SCOPED_TRACE(text);
    EXPECT_TRUE(HoldsReference(text, *context));
  }
  for (const char16_t* text : kArgumentGrammarAttrValues) {
    SCOPED_TRACE(text);
    EXPECT_TRUE(HoldsReference(text, *context));
  }
  for (const char16_t* text : kInvalidAttrValues) {
    SCOPED_TRACE(text);
    EXPECT_FALSE(HoldsReference(text, *context));
  }
}

// Not a test of Blink's.
TEST(AttrTest, Type) {
  const bindings::RuntimeFeatureSet features =
      bindings::RuntimeFeatureSet::Stable();
  const struct {
    const char16_t* text;
    CssUnit unit;
  } kCases[] = {
      {u"px", CssUnit::kPixels},
      {u"em", CssUnit::kEms},
      {u"REM", CssUnit::kRems},
      {u"vw", CssUnit::kViewportWidth},
      {u"cqw", CssUnit::kContainerWidth},
      {u"deg", CssUnit::kDegrees},
      {u"ms", CssUnit::kMilliseconds},
      {u"khz", CssUnit::kKilohertz},
      {u"fr", CssUnit::kFlex},
      {u"%", CssUnit::kPercentage},
      {u"number", CssUnit::kNumber},
      {u"dppx", CssUnit::kUnknown},
      {u"foo", CssUnit::kUnknown},
  };
  for (const auto& [text, unit] : kCases) {
    SCOPED_TRACE(text);
    CssTokenStream stream(text);
    const std::optional<CssAttrType> type =
        CssAttrType::Consume(stream, features);
    ASSERT_TRUE(type);
    EXPECT_EQ(unit, type->dimension_unit());
    EXPECT_TRUE(stream.AtEnd());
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

// Not a test of Blink's. Data made from a string knows only the units up to the
// end of the first block, where parsing the same value finds them all. With
// font-size: var(--x) and --x: calc(calc(1px) + 1em), a <length>, Chrome 157
// finds a cycle in a style sheet, but none where a CSSUnparsedValue gave --x.
TEST(ValidIfTest, ContainsValidIf) {
  for (const char16_t* text : kValidIfValues) {
    SCOPED_TRACE(text);
    EXPECT_TRUE(HoldsReference(text, CssParserMode::kHtmlStandardMode));
  }
}

TEST(InvalidIfTest, ContainsInvalidIf) {
  for (const char16_t* text : kInvalidIfValues) {
    SCOPED_TRACE(text);
    EXPECT_FALSE(HoldsReference(text, CssParserMode::kHtmlStandardMode));
  }
}

TEST(CssVariableDataTest, FeaturesOfString) {
  const struct {
    const char16_t* text;
    bool in_string;
  } kCases[] = {
      {u"1em", true},
      {u"calc(1em + calc(1px))", true},
      {u"calc(calc(1px) + 1em)", false},
      {u"calc(1px) 1em", false},
  };
  for (const auto& [text, in_string] : kCases) {
    SCOPED_TRACE(text);
    const scoped_refptr<const CssVariableData> data = CssVariableData::Create(
        text, /*is_animation_tainted=*/false, /*is_attr_tainted=*/false,
        /*has_references=*/false);
    EXPECT_EQ(in_string,
              data->features().Has(CssVariableData::Feature::kFontUnits));
    const scoped_refptr<const CssUnparsedDeclarationValue> value =
        CssVariableParser::ParseDeclarationValue(
            text, /*is_animation_tainted=*/false, *MakeTestParserContext());
    ASSERT_TRUE(value);
    EXPECT_TRUE(value->VariableData().features().Has(
        CssVariableData::Feature::kFontUnits));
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
