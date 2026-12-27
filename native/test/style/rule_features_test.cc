// How far each thing that a selector asks about reaches.

#include "mitto/style/rule_features.h"

#include <memory>
#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_selector.h"
#include "mitto/css/media_query_evaluator.h"
#include "mitto/css/media_values.h"
#include "mitto/css/style_sheet_rules.h"
#include "mitto/style/rule_set.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

// The features of a sheet of rules without declarations.
class Sheet {
 public:
  explicit Sheet(std::u16string_view text)
      : rules_(ParseStyleSheet(text, MakeTestParserContext())),
        rule_set_(
            base::MakeRefCounted<RuleSet>(StyleSheetWithImports(rules_.get()),
                                          MediaQueryEvaluator(media_))) {}

  const RuleFeatures* operator->() const { return &rule_set_->Features(); }
  const RuleFeatures& operator*() const { return rule_set_->Features(); }

 private:
  const MediaValues media_;
  const std::unique_ptr<const StyleSheetRules> rules_;
  const scoped_refptr<const RuleSet> rule_set_;
};

}  // namespace

TEST(RuleFeaturesTest, NothingNamed) {
  const Sheet sheet(u"div p { } .other { }");
  EXPECT_EQ(sheet->OfClass(u"a"), StyleReach::kNone);
  EXPECT_EQ(sheet->OfId(u"a"), StyleReach::kNone);
  EXPECT_EQ(sheet->OfAttribute(u"a"), StyleReach::kNone);
  EXPECT_FALSE(sheet->AskForSiblingsBefore());
  EXPECT_FALSE(sheet->AskForSiblingsAfter());
  EXPECT_FALSE(sheet->AskForRelatives());
}

TEST(RuleFeaturesTest, Combinators) {
  const Sheet sheet(
      u"#a.b { } .c .d > #e { } .f + .g { } .h ~ .i .j { } .k .l + .m { }");
  EXPECT_EQ(sheet->OfId(u"a"), StyleReach::kElement);
  EXPECT_EQ(sheet->OfClass(u"b"), StyleReach::kElement);
  EXPECT_EQ(sheet->OfClass(u"c"), StyleReach::kDescendants);
  EXPECT_EQ(sheet->OfClass(u"d"), StyleReach::kDescendants);
  EXPECT_EQ(sheet->OfId(u"e"), StyleReach::kElement);
  EXPECT_EQ(sheet->OfClass(u"f"), StyleReach::kSiblings);
  EXPECT_EQ(sheet->OfClass(u"g"), StyleReach::kElement);
  EXPECT_EQ(sheet->OfClass(u"h"), StyleReach::kSiblings);
  EXPECT_EQ(sheet->OfClass(u"i"), StyleReach::kDescendants);
  EXPECT_EQ(sheet->OfClass(u"j"), StyleReach::kElement);
  EXPECT_EQ(sheet->OfClass(u"k"), StyleReach::kSiblings);
  EXPECT_EQ(sheet->OfClass(u"l"), StyleReach::kSiblings);
  EXPECT_TRUE(sheet->AskForSiblingsBefore());
  EXPECT_FALSE(sheet->AskForSiblingsAfter());
}

TEST(RuleFeaturesTest, WidestOfAllSelectors) {
  const Sheet sheet(u".a { } .a .b { } .a { }");
  EXPECT_EQ(sheet->OfClass(u"a"), StyleReach::kDescendants);
}

TEST(RuleFeaturesTest, SelectorsInParentheses) {
  const Sheet sheet(
      u":is(.a, .b .c) .d { } :not(.e) { } :where(.f + .g) { } "
      u":nth-child(2n of .h) { } :nth-last-child(1 of .i) .j { }");
  EXPECT_EQ(sheet->OfClass(u"a"), StyleReach::kDescendants);
  EXPECT_EQ(sheet->OfClass(u"b"), StyleReach::kDescendants);
  EXPECT_EQ(sheet->OfClass(u"c"), StyleReach::kDescendants);
  EXPECT_EQ(sheet->OfClass(u"e"), StyleReach::kElement);
  EXPECT_EQ(sheet->OfClass(u"f"), StyleReach::kSiblings);
  EXPECT_EQ(sheet->OfClass(u"g"), StyleReach::kElement);
  EXPECT_EQ(sheet->OfClass(u"h"), StyleReach::kSiblings);
  EXPECT_EQ(sheet->OfClass(u"i"), StyleReach::kSiblings);
  EXPECT_TRUE(sheet->AskForSiblingsBefore());
  EXPECT_TRUE(sheet->AskForSiblingsAfter());
}

TEST(RuleFeaturesTest, Has) {
  const Sheet sheet(u".a:has(> .b, #c + [d]) .e { }");
  EXPECT_EQ(sheet->OfClass(u"a"), StyleReach::kDescendants);
  EXPECT_EQ(sheet->OfClass(u"b"), StyleReach::kDocument);
  EXPECT_EQ(sheet->OfId(u"c"), StyleReach::kDocument);
  EXPECT_EQ(sheet->OfAttribute(u"d"), StyleReach::kDocument);
  EXPECT_EQ(sheet->OfClass(u"e"), StyleReach::kElement);
  EXPECT_TRUE(sheet->AskForRelatives());
}

TEST(RuleFeaturesTest, NestedRules) {
  const Sheet sheet(u".a { .b & { } & + .c { } &.d { } }");
  EXPECT_EQ(sheet->OfClass(u"a"), StyleReach::kSiblings);
  EXPECT_EQ(sheet->OfClass(u"b"), StyleReach::kDescendants);
  EXPECT_EQ(sheet->OfClass(u"c"), StyleReach::kElement);
  EXPECT_EQ(sheet->OfClass(u"d"), StyleReach::kElement);
}

// What is in a shadow tree is in its host, and what a slot takes in the slot.
TEST(RuleFeaturesTest, ShadowTrees) {
  const Sheet sheet(
      u":host(.a) { } :host(.b) .c { } :host-context(.d) { } "
      u".e slot.f::slotted(.g) { } .h::part(i) { }");
  EXPECT_EQ(sheet->OfClass(u"a"), StyleReach::kElement);
  EXPECT_EQ(sheet->OfClass(u"b"), StyleReach::kDescendants);
  EXPECT_EQ(sheet->OfClass(u"d"), StyleReach::kDescendants);
  EXPECT_EQ(sheet->OfClass(u"e"), StyleReach::kDescendants);
  EXPECT_EQ(sheet->OfClass(u"f"), StyleReach::kDescendants);
  EXPECT_EQ(sheet->OfClass(u"g"), StyleReach::kElement);
  EXPECT_EQ(sheet->OfClass(u"h"), StyleReach::kDescendants);
}

TEST(RuleFeaturesTest, PseudoElements) {
  const Sheet sheet(u".a::before { } .b .c::selection { }");
  EXPECT_EQ(sheet->OfClass(u"a"), StyleReach::kElement);
  EXPECT_EQ(sheet->OfClass(u"b"), StyleReach::kDescendants);
  EXPECT_EQ(sheet->OfClass(u"c"), StyleReach::kElement);
}

TEST(RuleFeaturesTest, AttributesInAnyCase) {
  const Sheet sheet(u"[DATA-A] { } svg[viewBox] p { }");
  EXPECT_EQ(sheet->OfAttribute(u"data-a"), StyleReach::kElement);
  EXPECT_EQ(sheet->OfAttribute(u"viewBox"), StyleReach::kDescendants);
}

TEST(RuleFeaturesTest, PseudoClasses) {
  const Sheet sheet(u":empty + p { } :not(:defined) { } :state(a) p { }");
  EXPECT_EQ(sheet->OfPseudoClass(CssPseudoType::kEmpty), StyleReach::kSiblings);
  EXPECT_EQ(sheet->OfPseudoClass(CssPseudoType::kDefined),
            StyleReach::kElement);
  EXPECT_EQ(sheet->OfPseudoClass(CssPseudoType::kState),
            StyleReach::kDescendants);
  EXPECT_EQ(sheet->OfPseudoClass(CssPseudoType::kChecked), StyleReach::kNone);
}

TEST(RuleFeaturesTest, RulesInOtherRules) {
  const Sheet sheet(
      u"@scope (.a) to (.b) { .c { } } @container style(--x) { .d { } }");
  EXPECT_EQ(sheet->OfClass(u"a"), StyleReach::kDescendants);
  EXPECT_EQ(sheet->OfClass(u"b"), StyleReach::kDescendants);
  EXPECT_EQ(sheet->OfClass(u"c"), StyleReach::kElement);
  EXPECT_EQ(sheet->OfClass(u"d"), StyleReach::kElement);
}

TEST(RuleFeaturesTest, SharedListsOfNestedRules) {
  const Sheet sheet(u".a { .b & { } & + .c { } &.d { } }");
  EXPECT_EQ(sheet->OfClass(u"a"), StyleReach::kSiblings);
  EXPECT_EQ(sheet->OfClass(u"b"), StyleReach::kDescendants);
  EXPECT_EQ(sheet->OfClass(u"c"), StyleReach::kElement);
  EXPECT_EQ(sheet->OfClass(u"d"), StyleReach::kElement);

  // Each rule has the list of the one around it twice.
  std::u16string rules = u".a {";
  for (int i = 0; i < 60; ++i) {
    rules += u":where(&, & p) .b {";
  }
  EXPECT_EQ(Sheet(rules)->OfClass(u"a"), StyleReach::kDescendants);
}

// A list that one selector reads is read again for another with a wider reach.
TEST(RuleFeaturesTest, ListsReadAgainWider) {
  const Sheet sheet(u".a, .b { &.c { } & .d { } } .e { &.f { } }");
  EXPECT_EQ(sheet->OfClass(u"a"), StyleReach::kDescendants);
  EXPECT_EQ(sheet->OfClass(u"b"), StyleReach::kDescendants);
  EXPECT_EQ(sheet->OfClass(u"e"), StyleReach::kElement);
}

TEST(RuleFeaturesTest, Sum) {
  RuleFeatures sum;
  sum.Add(*Sheet(u".a { } .b { }"));
  sum.Add(*Sheet(u".a p { } :last-child { }"));
  EXPECT_EQ(sum.OfClass(u"a"), StyleReach::kDescendants);
  EXPECT_EQ(sum.OfClass(u"b"), StyleReach::kElement);
  EXPECT_TRUE(sum.AskForSiblingsAfter());
  EXPECT_FALSE(sum.AskForSiblingsBefore());

  sum.AddWithoutStructure(*Sheet(u".c + p { } :has(.a) { }"));
  EXPECT_EQ(sum.OfClass(u"a"), StyleReach::kDocument);
  EXPECT_EQ(sum.OfClass(u"c"), StyleReach::kSiblings);
  EXPECT_FALSE(sum.AskForSiblingsBefore());
  EXPECT_FALSE(sum.AskForRelatives());

  const Sheet asks_for_container(u"@container (width > 1px) { .d { } }");
  sum.AddWithoutStructure(*asks_for_container);
  EXPECT_EQ(sum.OfClass(u"d"), StyleReach::kElement);
  EXPECT_FALSE(sum.AskForContainers());
  sum.Add(*asks_for_container);
  EXPECT_TRUE(sum.AskForContainers());
}

}  // namespace mitto
