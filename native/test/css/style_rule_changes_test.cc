#include "mitto/css/style_rule_changes.h"

#include <string>
#include <string_view>
#include <utility>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/cssom_parser.h"
#include "mitto/css/media_query_parser.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/css/style_sheet_text.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

scoped_refptr<const StyleRuleBase> Parse(std::u16string_view text) {
  return ParseCssRule(text, MakeTestParserContext(), /*namespaces=*/nullptr,
                      CssNestingContext());
}

scoped_refptr<const StyleRule> WithSelectorText(
    const scoped_refptr<const StyleRuleBase>& rule,
    std::u16string_view selectors) {
  return WithSelectors(
      To<StyleRule>(*rule),
      ParseCssRuleSelectors(selectors, *MakeTestParserContext(),
                            /*namespaces=*/nullptr, CssNestingContext()));
}

// The selectors that the & of `rule`'s first compound means, as text.
std::u16string ParentOf(const StyleRuleBase& rule) {
  return To<StyleRule>(rule)
      .Selectors()
      ->complexes.front()
      .compounds.front()
      .simples.front()
      .selector_list->SelectorsText();
}

TEST(StyleRuleChangesTest, ChildRules) {
  for (const char16_t* const text :
       {u"a { float: left; }", u"@media print { }", u"@supports (--a:b) { }",
        u"@starting-style { }", u"@layer b.c { }",
        u"@container b (width > 1px), c { }", u"@scope (b) to (c) { }",
        u"@scope { }",
        u"@function --b(--c <length>: 1px) returns <length> { }"}) {
    SCOPED_TRACE(std::u16string_view(text));
    const scoped_refptr<const StyleRuleBase> rule = Parse(text);
    ASSERT_TRUE(rule);
    const scoped_refptr<const StyleRuleBase> changed =
        WithChildRules(*rule, {Parse(u"b { }")});
    std::u16string expected = StyleRuleText(*rule);
    expected.insert(expected.size() - 1, u"b { } ");
    EXPECT_EQ(expected, StyleRuleText(*changed));
    // The first one stays as it was.
    EXPECT_TRUE(ChildRulesOf(*rule).empty());
  }
  const scoped_refptr<const StyleRuleBase> page = Parse(u"@page a:first { }");
  EXPECT_EQ(1u, ChildRulesOf(
                    *WithChildRules(
                        *page, {ParseCssPageMarginRule(
                                   u"@top-left { }", MakeTestParserContext())}))
                    .size());
}

TEST(StyleRuleChangesTest, RuleWithoutChildRules) {
  const scoped_refptr<const StyleRuleBase> rule = Parse(u"@font-face { }");
  EXPECT_TRUE(ChildRulesOf(*rule).empty());
  EXPECT_TRUE(WithChildRules(*rule, {Parse(u"b { }")}) == rule);
}

TEST(StyleRuleChangesTest, SelectorsOfNestedRules) {
  const scoped_refptr<const StyleRuleBase> rule = Parse(
      u"a { b { & c { } } @media print { d { } float: left } clear: both }");
  const scoped_refptr<const StyleRule> changed =
      WithSelectorText(rule, u"x, y");
  EXPECT_EQ(
      u"x, y { & b { & c { } } @media print { & d { } { float: left; } } { "
      u"clear: both; } }",
      StyleRuleText(*changed));

  const StyleRuleList& children = changed->ChildRules();
  EXPECT_EQ(u"x, y", ParentOf(*children[0]));
  // The innermost rule is nested in another one now, whose text is the same.
  const auto& nested = To<StyleRule>(*children[0]);
  const auto& innermost = To<StyleRule>(*nested.ChildRules()[0]);
  EXPECT_TRUE(innermost.Selectors()
                  ->complexes[0]
                  .compounds[0]
                  .simples[0]
                  .selector_list == nested.Selectors());
  EXPECT_EQ(u"x, y", ParentOf(*ChildRulesOf(*children[1])[0]));
  // Declarations have the selectors themselves.
  EXPECT_EQ(u"x, y", To<StyleRuleNestedDeclarations>(*children[2])
                         .InnerStyleRule()
                         .Selectors()
                         ->SelectorsText());
  // The first rule's still mean what they did.
  EXPECT_EQ(u"a", ParentOf(*ChildRulesOf(*rule)[0]));
}

TEST(StyleRuleChangesTest, SelectorsInParentheses) {
  const scoped_refptr<const StyleRuleBase> rule =
      Parse(u"a { :is(b, &) { } :is(:not(& c)) { } }");
  const scoped_refptr<const StyleRule> changed = WithSelectorText(rule, u"x");
  const auto list_in = [](const CssSelectorList& selectors, size_t complex) {
    return selectors.complexes[complex]
        .compounds.front()
        .simples.front()
        .selector_list;
  };
  const auto& is = To<StyleRule>(*changed->ChildRules()[0]);
  EXPECT_EQ(u"x", list_in(*list_in(*is.Selectors(), 0), 1)->SelectorsText());
  const auto& is_not = To<StyleRule>(*changed->ChildRules()[1]);
  EXPECT_EQ(u"x", list_in(*list_in(*list_in(*is_not.Selectors(), 0), 0), 0)
                      ->SelectorsText());
}

// StyleScope::Clone(): only what the scope starts with can mean the style rule
// around it.
TEST(StyleRuleChangesTest, SelectorsOfScopes) {
  const scoped_refptr<const StyleRuleBase> rule = Parse(
      u"a { @scope (& b) to (& c) { & d { } float: left } "
      u"@scope (b) { } @scope { @scope (b) { } } "
      u"@container (width > 1px) { @scope (&) { } } }");
  const scoped_refptr<const StyleRule> changed = WithSelectorText(rule, u"x");
  const StyleRuleList& old_children = ChildRulesOf(*rule);
  const StyleRuleList& children = changed->ChildRules();
  ASSERT_EQ(4u, children.size());
  const auto parent_of_start = [](const StyleRuleBase& scope) {
    return To<StyleRuleScope>(scope)
        .Start()
        ->complexes.front()
        .compounds.front()
        .simples.front()
        .selector_list->SelectorsText();
  };
  EXPECT_EQ(u"x", parent_of_start(*children[0]));
  EXPECT_EQ(u"a", parent_of_start(*old_children[0]));
  const auto& old_scope = To<StyleRuleScope>(*old_children[0]);
  const auto& scope = To<StyleRuleScope>(*children[0]);
  EXPECT_EQ(old_scope.Limit(), scope.Limit());
  EXPECT_TRUE(old_scope.ChildRules() == scope.ChildRules());

  // "& b" for short.
  EXPECT_EQ(u"x", parent_of_start(*children[1]));
  EXPECT_TRUE(old_children[2] == children[2]);
  EXPECT_EQ(u"x", parent_of_start(*ChildRulesOf(*children[3])[0]));
}

TEST(StyleRuleChangesTest, MediaQueries) {
  const auto print = [] {
    return ParseMediaQuerySet(u"print", MediaQueryFeatures());
  };
  const scoped_refptr<const StyleRuleBase> media =
      Parse(u"@media screen { a { } }");
  EXPECT_EQ(
      u"@media print { a { } }",
      StyleRuleText(*WithMediaQueries(To<StyleRuleMedia>(*media), print())));
  const scoped_refptr<const StyleRuleBase> import =
      Parse(u"@import \"a\" layer(b.c) supports(--d:e) screen;");
  EXPECT_EQ(u"print", WithMediaQueries(To<StyleRuleImport>(*import), print())
                          ->MediaQueries()
                          .MediaText());
  EXPECT_EQ(u"a",
            WithMediaQueries(To<StyleRuleImport>(*import), print())->Href());
}

TEST(StyleRuleChangesTest, Keyframes) {
  const scoped_refptr<const StyleRuleBase> rule =
      Parse(u"@keyframes a { from { } to { } }");
  const auto& keyframes = To<StyleRuleKeyframes>(*rule);
  EXPECT_EQ(u"b", WithName(keyframes, u"b")->Name());
  EXPECT_EQ(2u, WithName(keyframes, u"b")->Keyframes().size());
  EXPECT_EQ(1u, WithKeyframes(keyframes, {keyframes.Keyframes().front()})
                    ->Keyframes()
                    .size());
  EXPECT_EQ(0.5, WithKeys(*keyframes.Keyframes().front(), {{.fraction = 0.5}})
                     ->Keys()
                     .front()
                     .fraction);
}

TEST(StyleRuleChangesTest, PageSelector) {
  const scoped_refptr<const StyleRuleBase> rule =
      Parse(u"@page a { @top-left { } }");
  const scoped_refptr<const StyleRulePage> changed =
      WithSelector(To<StyleRulePage>(*rule), *ParseCssPageSelector(u"b:left"));
  EXPECT_EQ(u"b", changed->Selector().page_type.value_or(u""));
  EXPECT_EQ(1u, changed->ChildRules().size());
}

TEST(StyleRuleChangesTest, Declarations) {
  for (const char16_t* const text :
       {u"a { float: left; }", u"@page { float: left; }"}) {
    SCOPED_TRACE(std::u16string_view(text));
    const scoped_refptr<const StyleRuleBase> rule = Parse(text);
    ASSERT_TRUE(rule);
    const scoped_refptr<const StyleRuleBase> changed =
        WithDeclarations(*rule, ParseTestDeclarations(u"clear: both"));
    EXPECT_EQ(u"clear: both;", DeclarationsText(DeclarationsOf(*changed)));
    EXPECT_EQ(u"float: left;", DeclarationsText(DeclarationsOf(*rule)));
  }
}

TEST(StyleRuleChangesTest, DeclarationsKeepTheRest) {
  const scoped_refptr<const StyleRuleBase> style =
      Parse(u"a, b { float: left; c { } }");
  EXPECT_EQ(u"a, b { clear: both; & c { } }",
            StyleRuleText(*WithDeclarations(
                *style, ParseTestDeclarations(u"clear: both"))));

  const scoped_refptr<const StyleRuleBase> page =
      Parse(u"@page a { float: left; @top-left { clear: both } }");
  const scoped_refptr<const StyleRuleBase> changed_page =
      WithDeclarations(*page, ParseTestDeclarations(u""));
  EXPECT_EQ(
      u"a",
      To<StyleRulePage>(*changed_page).Selector().page_type.value_or(u""));
  ASSERT_EQ(1u, ChildRulesOf(*changed_page).size());
  EXPECT_EQ(
      u"clear: both;",
      DeclarationsText(DeclarationsOf(*ChildRulesOf(*changed_page).front())));

  const scoped_refptr<const StyleRuleBase> keyframes =
      Parse(u"@keyframes a { 50% { float: left } }");
  const scoped_refptr<const StyleRuleBase> changed_keyframe =
      WithDeclarations(*To<StyleRuleKeyframes>(*keyframes).Keyframes().front(),
                       ParseTestDeclarations(u"clear: both"));
  EXPECT_EQ(0.5,
            To<StyleRuleKeyframe>(*changed_keyframe).Keys().front().fraction);
  EXPECT_EQ(u"clear: both;",
            DeclarationsText(DeclarationsOf(*changed_keyframe)));
}

}  // namespace

}  // namespace mitto
