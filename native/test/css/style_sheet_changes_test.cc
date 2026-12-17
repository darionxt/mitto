#include "mitto/css/style_sheet_changes.h"

#include <memory>
#include <string>
#include <string_view>

#include "mitto/css/cssom_parser.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/css/style_sheet_text.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

std::unique_ptr<StyleSheetRules> Sheet(std::u16string_view text) {
  return ParseStyleSheet(text, MakeTestParserContext());
}

bool Insert(StyleSheetRules& rules, size_t index, std::u16string_view text) {
  return InsertRule(rules, index,
                    ParseCssRule(text, MakeTestParserContext(),
                                 &rules.namespaces, CssNestingContext()));
}

TEST(StyleSheetChangesTest, RulesInOrder) {
  const std::unique_ptr<StyleSheetRules> rules =
      Sheet(u"@layer a; @import \"b\"; @namespace \"c\"; d { } @layer e;");
  EXPECT_EQ(5u, RuleCount(*rules));
  EXPECT_TRUE(StyleRuleLayerStatement::Is(*RuleAt(*rules, 0)));
  EXPECT_TRUE(StyleRuleImport::Is(*RuleAt(*rules, 1)));
  EXPECT_TRUE(StyleRuleNamespace::Is(*RuleAt(*rules, 2)));
  EXPECT_TRUE(StyleRule::Is(*RuleAt(*rules, 3)));
  EXPECT_TRUE(StyleRuleLayerStatement::Is(*RuleAt(*rules, 4)));
  EXPECT_EQ(0u, ImportIndexAt(*rules, 1).value_or(9));
  EXPECT_FALSE(ImportIndexAt(*rules, 0).has_value());
  EXPECT_FALSE(ImportIndexAt(*rules, 4).has_value());
}

TEST(StyleSheetChangesTest, InsertWhereTheOrderLets) {
  struct Case {
    const char16_t* sheet;
    size_t index;
    const char16_t* rule;
    bool inserted;
  };
  constexpr Case kCases[] = {
      {u"", 0, u"a { }", true},
      {u"a { } b { }", 1, u"c { }", true},
      {u"a { }", 0, u"@import \"b\";", true},
      {u"a { }", 1, u"@import \"b\";", false},
      {u"@import \"b\";", 0, u"a { }", false},
      {u"@import \"b\";", 1, u"a { }", true},
      {u"@import \"b\";", 0, u"@layer a;", true},
      {u"@import \"b\"; @import \"c\";", 1, u"@layer a;", false},
      {u"@import \"b\";", 0, u"@namespace \"a\";", false},
      {u"@import \"b\";", 1, u"@namespace \"a\";", true},
      {u"a { }", 0, u"@namespace \"a\";", false},
      {u"@namespace \"a\";", 0, u"b { }", false},
      {u"@namespace \"a\";", 0, u"@import \"b\";", true},
      {u"@namespace \"a\"; b { }", 1, u"@namespace c \"d\";", false},
      {u"@namespace \"a\"; b { }", 2, u"@namespace c \"d\";", false},
      // @layer statements before no @import are rules like any other.
      {u"@layer a;", 0, u"b { }", true},
      {u"@layer a; @import \"b\";", 0, u"c { }", false},
      {u"@layer a; @import \"b\";", 1, u"c { }", false},
      {u"@layer a;", 1, u"@import \"b\";", false},
      {u"@layer a;", 0, u"@import \"b\";", true},
  };
  for (const Case& test : kCases) {
    SCOPED_TRACE(std::u16string(test.sheet) + u" <- " + test.rule);
    const std::unique_ptr<StyleSheetRules> rules = Sheet(test.sheet);
    const size_t count = RuleCount(*rules);
    EXPECT_EQ(test.inserted, Insert(*rules, test.index, test.rule));
    EXPECT_EQ(count + (test.inserted ? 1 : 0), RuleCount(*rules));
  }
}

TEST(StyleSheetChangesTest, InsertedNamespaceCounts) {
  const std::unique_ptr<StyleSheetRules> rules =
      Sheet(u"@namespace x \"a\"; @namespace y \"b\";");
  EXPECT_TRUE(Insert(*rules, 0, u"@namespace x \"c\";"));
  EXPECT_EQ(u"c", rules->namespaces.UriFromPrefix(u"x")->data);
  // What a deleted rule declared stays.
  EXPECT_TRUE(DeleteRule(*rules, 0));
  EXPECT_EQ(u"c", rules->namespaces.UriFromPrefix(u"x")->data);
}

TEST(StyleSheetChangesTest, Delete) {
  const std::unique_ptr<StyleSheetRules> rules =
      Sheet(u"@layer a; @import \"b\"; @namespace \"c\"; d { }");
  EXPECT_FALSE(DeleteRule(*rules, 2));
  EXPECT_TRUE(DeleteRule(*rules, 3));
  EXPECT_TRUE(DeleteRule(*rules, 2));
  EXPECT_TRUE(DeleteRule(*rules, 1));
  EXPECT_TRUE(DeleteRule(*rules, 0));
  EXPECT_EQ(0u, RuleCount(*rules));
}

TEST(StyleSheetChangesTest, Replace) {
  const std::unique_ptr<StyleSheetRules> rules =
      Sheet(u"@import \"a\"; b { } c { }");
  const auto replace = [&rules](size_t index, std::u16string_view text) {
    ReplaceRule(*rules, *RuleAt(*rules, index),
                ParseCssRule(text, MakeTestParserContext(),
                             /*namespaces=*/nullptr, CssNestingContext()));
  };
  replace(0, u"@import \"d\";");
  replace(2, u"e { }");
  EXPECT_EQ(u"@import url(\"d\"); b { } e { }", StyleSheetText(*rules));
}

}  // namespace

}  // namespace mitto
