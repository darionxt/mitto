// Tests of what the CSSOM parses, with what Chrome 157 gives for the same text
// in insertRule(), selectorText, keyText and appendRule().

#include "mitto/css/cssom_parser.h"

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_namespaces.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_value.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/css/style_sheet_text.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

std::u16string TextOrNone(const scoped_refptr<const StyleRuleBase>& rule) {
  return rule ? StyleRuleText(*rule) : u"(none)";
}

CssNestingContext NestedIn(std::u16string_view selectors) {
  return CssNestingContext(
      CssNestingType::kNesting,
      ParseCssRuleSelectors(selectors, *MakeTestParserContext(),
                            /*namespaces=*/nullptr, CssNestingContext()));
}

std::u16string ParseRuleText(std::u16string_view text,
                             const CssNestingContext& nesting = {}) {
  return TextOrNone(ParseCssRule(text, MakeTestParserContext(),
                                 /*namespaces=*/nullptr, nesting));
}

TEST(CssomParserTest, OneRule) {
  EXPECT_EQ(u"a { float: left; }", ParseRuleText(u" a { float: left } "));
  EXPECT_EQ(u"@media print { a { } }",
            ParseRuleText(u"@media print { a { } }"));
  EXPECT_EQ(u"a { }", ParseRuleText(u"a {"));
  EXPECT_EQ(u"(none)", ParseRuleText(u""));
  EXPECT_EQ(u"(none)", ParseRuleText(u"  "));
  EXPECT_EQ(u"(none)", ParseRuleText(u"a { } b { }"));
  EXPECT_EQ(u"(none)", ParseRuleText(u"a { };"));
  EXPECT_EQ(u"(none)", ParseRuleText(u"a"));
  EXPECT_EQ(u"(none)", ParseRuleText(u"a:nope { }"));
  EXPECT_EQ(u"(none)", ParseRuleText(u"float: left"));
  EXPECT_EQ(u"(none)", ParseRuleText(u"@charset \"utf-8\";"));
  EXPECT_EQ(u"(none)", ParseRuleText(u"@top-left { }"));
  EXPECT_EQ(u"(none)", ParseRuleText(u"@nope { }"));
  EXPECT_EQ(u"(none)", ParseRuleText(u"<!-- a { } -->"));
}

TEST(CssomParserTest, NestedRule) {
  const CssNestingContext nesting = NestedIn(u"a");
  EXPECT_EQ(u"& b { }", ParseRuleText(u"b { }", nesting));
  EXPECT_EQ(u"& > b { }", ParseRuleText(u"> b { }", nesting));
  EXPECT_EQ(u"@media print { { float: left; } }",
            ParseRuleText(u"@media print { float: left }", nesting));
  // What nests in no rule parses all the same, and is for the caller to refuse.
  EXPECT_EQ(u"@page { }", ParseRuleText(u"@page { }", nesting));
}

TEST(CssomParserTest, RuleInScope) {
  const CssNestingContext nesting(CssNestingType::kScope, /*parent=*/nullptr);
  EXPECT_EQ(u"b { }", ParseRuleText(u"b { }", nesting));
  EXPECT_EQ(u"> b { }", ParseRuleText(u"> b { }", nesting));
  EXPECT_EQ(u"& b { }", ParseRuleText(u"& b { }", nesting));
  EXPECT_EQ(u"@media print { > b { } }",
            ParseRuleText(u"@media print { > b { } float: left }", nesting));
  EXPECT_EQ(u"{ float: left; }", ParseRuleText(u"float: left", nesting));
  EXPECT_EQ(u"(none)", ParseRuleText(u"float: left; b { }", nesting));
}

TEST(CssomParserTest, DeclarationsWhereRulesNest) {
  const CssNestingContext nesting = NestedIn(u"a");
  EXPECT_EQ(u"{ float: left; }", ParseRuleText(u"float: left", nesting));
  EXPECT_EQ(u"{ float: left; clear: both; }",
            ParseRuleText(u" float: left; nope: x; clear: both; ", nesting));
  EXPECT_EQ(u"(none)", ParseRuleText(u"", nesting));
  EXPECT_EQ(u"(none)", ParseRuleText(u"nope: x", nesting));
  // Declarations and a rule are two rules.
  EXPECT_EQ(u"(none)", ParseRuleText(u"float: left; b { }", nesting));
}

TEST(CssomParserTest, Namespaces) {
  CssNamespaces namespaces;
  namespaces.Add(u"x", u"urn:x");
  EXPECT_EQ(u"x|a { }",
            TextOrNone(ParseCssRule(u"x|a { }", MakeTestParserContext(),
                                    &namespaces, CssNestingContext())));
  EXPECT_EQ(u"(none)", ParseRuleText(u"x|a { }"));
}

TEST(CssomParserTest, PageMarginRule) {
  const auto parse = [](std::u16string_view text) {
    return TextOrNone(ParseCssPageMarginRule(text, MakeTestParserContext()));
  };
  EXPECT_EQ(u"@top-left { }", parse(u"@top-left { }"));
  EXPECT_EQ(u"(none)", parse(u"a { }"));
  EXPECT_EQ(u"(none)", parse(u"@media print { }"));
}

TEST(CssomParserTest, KeyframeRule) {
  const auto keys = [](std::u16string_view text) -> size_t {
    const scoped_refptr<const StyleRuleKeyframe> rule =
        ParseCssKeyframeRule(text, MakeTestParserContext());
    return rule ? rule->Keys().size() : 0;
  };
  EXPECT_EQ(1u, keys(u"from { float: left }"));
  EXPECT_EQ(3u, keys(u"0%, 50%, to { }"));
  EXPECT_EQ(0u, keys(u"101% { }"));
  EXPECT_EQ(0u, keys(u"from { } to { }"));
  EXPECT_EQ(0u, keys(u"@media print { }"));
}

TEST(CssomParserTest, KeyframeKeyList) {
  const auto parse = [](std::u16string_view text) {
    return ParseCssKeyframeKeyList(text, MakeTestParserContext());
  };
  const std::vector<CssKeyframeOffset> expected = {{.fraction = 0},
                                                   {.fraction = 0.5}};
  EXPECT_TRUE(parse(u" from , 50% ") == expected);
  EXPECT_TRUE(parse(u"").empty());
  EXPECT_TRUE(parse(u"50").empty());
  EXPECT_TRUE(parse(u"50% 60%").empty());
  EXPECT_TRUE(parse(u"50%,").empty());
}

TEST(CssomParserTest, PageSelector) {
  const std::optional<CssPageSelector> named = ParseCssPageSelector(u"a:FIRST");
  ASSERT_TRUE(named.has_value());
  EXPECT_EQ(u"a", named->page_type.value_or(u""));
  EXPECT_EQ(CssPseudoType::kFirstPage, named->pseudo_type);
  const std::optional<CssPageSelector> any = ParseCssPageSelector(u" ");
  ASSERT_TRUE(any.has_value());
  EXPECT_FALSE(any->page_type.has_value());
  EXPECT_FALSE(ParseCssPageSelector(u"a b").has_value());
  EXPECT_FALSE(ParseCssPageSelector(u":nope").has_value());
  EXPECT_FALSE(ParseCssPageSelector(u"a, b").has_value());
}

TEST(CssomParserTest, CounterStyleName) {
  const auto parse = [](std::u16string_view text) {
    return ParseCssCounterStyleName(text, *MakeTestParserContext())
        .value_or(u"none");
  };
  EXPECT_EQ(u"a", parse(u"a"));
  EXPECT_EQ(u"a", parse(u"a "));
  // As in Blink, white space may follow the name alone.
  EXPECT_EQ(u"none", parse(u" a"));
  EXPECT_EQ(u"none", parse(u"a b"));
  EXPECT_EQ(u"none", parse(u"decimal"));
  EXPECT_EQ(u"none", parse(u"'a'"));
  EXPECT_EQ(u"none", parse(u""));
  // The name of a style that Chrome has is lower case in any case.
  EXPECT_EQ(u"upper-roman", parse(u"Upper-Roman"));
}

TEST(CssomParserTest, CounterStyleDescriptor) {
  const auto parse = [](CssPropertyId id, std::u16string_view text) {
    const scoped_refptr<const CssValue> value =
        ParseCssCounterStyleDescriptor(id, text, *MakeTestParserContext());
    return value ? value->CssText() : std::u16string(u"none");
  };
  EXPECT_EQ(u"fixed 1", parse(CssPropertyId::kSystem, u" fixed "));
  EXPECT_EQ(u"2 \"0\"", parse(CssPropertyId::kPad, u"'0' 2"));
  EXPECT_EQ(u"none", parse(CssPropertyId::kPad, u"'0' 2 3"));
  EXPECT_EQ(u"none", parse(CssPropertyId::kSuffix, u""));
  EXPECT_EQ(u"none", parse(CssPropertyId::kSuffix, u"initial"));
}

// The styles from before the change are made then.
TEST(CssomParserTest, DeclarationsStayUntilTheFirstAnimationIsHeardOf) {
  const auto declarations = base::MakeRefCounted<MutableCssPropertyValueSet>(
      CssParserMode::kHtmlStandardMode);
  ParseCssDeclarationList(*declarations, u"clear: both",
                          *MakeTestParserContext());
  std::u16string text_at_use;
  CssParserContext::Options options;
  options.animation_use = base::MakeRefCounted<CssAnimationUse>(base::BindOnce(
      [](const MutableCssPropertyValueSet* declarations, std::u16string* text) {
        *text = DeclarationsText(*declarations);
      },
      base::RetainedRef(declarations), base::Unretained(&text_at_use)));
  ParseCssDeclarationList(
      *declarations, u"animation-name: a",
      *base::MakeRefCounted<CssParserContext>(std::move(options)));
  EXPECT_EQ(u"clear: both;", text_at_use);
  EXPECT_EQ(u"animation-name: a;", DeclarationsText(*declarations));
}

TEST(CssomParserTest, DeclarationList) {
  const auto parse = [](std::u16string_view text,
                        CssParserMode mode = CssParserMode::kHtmlStandardMode) {
    const scoped_refptr<MutableCssPropertyValueSet> declarations =
        base::MakeRefCounted<MutableCssPropertyValueSet>(mode);
    ParseCssDeclarationList(*declarations, u"display: none",
                            *MakeTestParserContext());
    ParseCssDeclarationList(*declarations, text, *MakeTestParserContext());
    return DeclarationsText(*declarations);
  };
  EXPECT_EQ(u"", parse(u""));
  EXPECT_EQ(u"", parse(u"nope"));
  EXPECT_EQ(u"float: left; clear: both;", parse(u"float: left; clear: both"));
  EXPECT_EQ(u"clear: both;", parse(u"float: nope; clear: both; nope: 1"));
  EXPECT_EQ(u"float: right;", parse(u"float: left; float: right"));
  // Two declarations too have the important one at the end, though those of a
  // rule in a sheet or of a `style` attribute keep their order.
  EXPECT_EQ(u"clear: both; float: left !important;",
            parse(u"float: left !important; clear: both"));
  // A rule is none of them, and one that is no at-rule goes to the next
  // semicolon.
  EXPECT_EQ(u"clear: both;", parse(u"@media print { } clear: both"));
  EXPECT_EQ(u"float: right;",
            parse(u"a { float: left } clear: both; float: right"));
  // The mode says whose declarations they are: those of a descriptor stand in
  // its own rule alone, where a style rule's do not.
  constexpr std::u16string_view kFontFace =
      u"font-display: swap; unicode-range: U+26; color: red";
  EXPECT_EQ(u"font-display: swap; unicode-range: U+26;",
            parse(kFontFace, CssParserMode::kCssFontFaceRuleMode));
  EXPECT_EQ(u"color: red;", parse(kFontFace));
  constexpr std::u16string_view kProperty =
      u"syntax: \"*\"; inherits: false; color: red";
  EXPECT_EQ(u"syntax: \"*\"; inherits: false;",
            parse(kProperty, CssParserMode::kCssPropertyRuleMode));
  EXPECT_EQ(u"color: red;", parse(kProperty));
}

}  // namespace

}  // namespace mitto
