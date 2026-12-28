// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What rules an element collects and in which order: Blink's own cases of
// nesting, with others for what the order goes by. Left out are its cases of
// visited links, of use counters and of what its developer tools ask for.
//
// Upstream: third_party/blink/renderer/core/css/element_rule_collector_test.cc

#include "mitto/dom/element_rule_collector.h"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "base/containers/span.h"
#include "base/memory/scoped_refptr.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/media_query_evaluator.h"
#include "mitto/css/media_values.h"
#include "mitto/css/style_sheet_rules.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/part_names.h"
#include "mitto/dom/selector_checker.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/style/cascade_layer.h"
#include "mitto/style/css_pseudo_id.h"
#include "mitto/style/match_result.h"
#include "mitto/style/rule_set.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/dom/dom_test_helpers.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

using StartingStyle = ElementRuleCollector::StartingStyle;

// The sheets of one tree, or of the user agent.
class Sheets {
 public:
  Sheets(std::initializer_list<std::u16string_view> texts,
         const Node* tree_root)
      : tree_root_(tree_root) {
    MediaValues values;
    values.media_type = "screen";
    const CssParserMode mode =
        tree_root && tree_root->GetDocument().InQuirksMode()
            ? CssParserMode::kHtmlQuirksMode
            : CssParserMode::kHtmlStandardMode;
    std::vector<const RuleSet*> pointers;
    for (const std::u16string_view text : texts) {
      const std::unique_ptr<StyleSheetRules> sheet =
          ParseStyleSheet(text, MakeTestParserContext(mode));
      rule_sets_.push_back(base::MakeRefCounted<RuleSet>(
          StyleSheetWithImports(sheet.get()), MediaQueryEvaluator(values)));
      pointers.push_back(rule_sets_.back().get());
    }
    layers_ = std::make_unique<CascadeLayerMap>(pointers);
  }

  MatchRequest Request() const {
    return {.rule_sets = rule_sets_,
            .tree_root = tree_root_,
            .layers = tree_root_ ? layers_.get() : nullptr};
  }

 private:
  std::vector<scoped_refptr<const RuleSet>> rule_sets_;
  std::unique_ptr<CascadeLayerMap> layers_;
  const cppgc::Persistent<const Node> tree_root_;
};

// The declarations that `result` has, weakest first, such as "--a: 1; | --b:
// 2;".
std::string Declarations(const MatchResult& result) {
  std::vector<std::string> texts;
  for (const MatchedProperties& matched : result.GetMatchedProperties()) {
    texts.push_back(base::UTF16ToUTF8(DeclarationsText(*matched.properties)));
  }
  return base::JoinString(texts, " | ");
}

// The same for the rules of the document's own sheets that are for `element`.
std::string Collect(const TestDocument& document,
                    const Element& element,
                    std::initializer_list<std::u16string_view> sheets,
                    StartingStyle starting_style = StartingStyle::kIgnored) {
  const Sheets rules(sheets, &*document);
  MatchResult result;
  const StyleTarget target = {.element = &element};
  ElementRuleCollector collector(target, starting_style, result);
  result.BeginAddingAuthorRulesForTreeScope(*document);
  collector.CollectMatchingRules(rules.Request());
  collector.SortAndTransferMatchedRules(CascadeOrigin::kAuthor);
  return Declarations(result);
}

TEST(ElementRuleCollectorTest, DirectNesting) {
  const TestDocument document(
      u"<!doctype html><div id=foo class=a><div id=bar class=b>"
      u"<div id=baz class=b></div></div></div>");
  constexpr std::u16string_view kSheet =
      u"#foo { --r: 1; &.a { --r: 2 } & > .b { --r: 3 } }";
  EXPECT_EQ(Collect(document, document.ById(u"foo"), {kSheet}),
            "--r: 1; | --r: 2;");
  EXPECT_EQ(Collect(document, document.ById(u"bar"), {kSheet}), "--r: 3;");
  EXPECT_EQ(Collect(document, document.ById(u"baz"), {kSheet}), "");
}

TEST(ElementRuleCollectorTest, RuleNotStartingWithAmpersand) {
  const TestDocument document(
      u"<!doctype html><div id=foo></div><div id=bar></div>");
  constexpr std::u16string_view kSheet = u"#foo { --r: 1; :not(&) { --r: 2 } }";
  EXPECT_EQ(Collect(document, document.ById(u"foo"), {kSheet}), "--r: 1;");
  EXPECT_EQ(Collect(document, document.ById(u"bar"), {kSheet}), "--r: 2;");
}

TEST(ElementRuleCollectorTest, NestingAtToplevelMatchesNothing) {
  const TestDocument document(u"<!doctype html><div id=foo></div>");
  EXPECT_EQ(Collect(document, document.ById(u"foo"), {u"& { --r: 1 }"}), "");
}

TEST(ElementRuleCollectorTest, NestedRulesInMediaQuery) {
  const TestDocument document(
      u"<!doctype html><div id=foo><div id=bar class=c></div></div>"
      u"<div id=baz></div>");
  constexpr std::u16string_view kSheet =
      u"#foo { --r: 1; @media screen { & .c { --r: 2 } } }";
  EXPECT_EQ(Collect(document, document.ById(u"foo"), {kSheet}), "--r: 1;");
  EXPECT_EQ(Collect(document, document.ById(u"bar"), {kSheet}), "--r: 2;");
  EXPECT_EQ(Collect(document, document.ById(u"baz"), {kSheet}), "");
}

TEST(ElementRuleCollectorTest, Order) {
  const TestDocument document(
      u"<!doctype html><input id=a class='b c b' type=Text title=t>");
  const Element& element = document.ById(u"a");
  // Each is kept apart from the others in the rule set.
  EXPECT_EQ(Collect(document, element,
                    {u"#a { --r: 1 } [title] { --r: 2 } .b { --r: 3 }"
                     u"input { --r: 4 } * { --r: 5 } .c { --r: 6 }"
                     u"input[type=text] { --r: 7 }"}),
            "--r: 5; | --r: 4; | --r: 2; | --r: 3; | --r: 6; | --r: 7; | "
            "--r: 1;");
  // Among sheets, a later one is stronger, but for a weaker selector.
  EXPECT_EQ(Collect(document, element,
                    {u".b { --r: 1 } input { --r: 2 }",
                     u"input { --r: 3 } .c { --r: 4 }"}),
            "--r: 2; | --r: 3; | --r: 1; | --r: 4;");
  // A selector list counts by what matches, and only once for each.
  EXPECT_EQ(Collect(document, element, {u"input, #z { --r: 1 } .b { --r: 2 }"}),
            "--r: 1; | --r: 2;");
}

TEST(ElementRuleCollectorTest, LayersGoBeforeSpecificity) {
  const TestDocument document(u"<!doctype html><div id=a class=b></div>");
  EXPECT_EQ(Collect(document, document.ById(u"a"),
                    {u"@layer x, y;"
                     u"div { --r: 1 }"
                     u"@layer y { .b { --r: 2 } }"
                     u"@layer x { #a { --r: 3 } @layer z { #a { --r: 4 } } }",
                     u"@layer y { div { --r: 5 } }"}),
            "--r: 4; | --r: 3; | --r: 5; | --r: 2; | --r: 1;");
}

TEST(ElementRuleCollectorTest, StartingStyle) {
  const TestDocument document(u"<!doctype html><div id=a></div>");
  constexpr std::u16string_view kSheet =
      u"@starting-style { div { --r: 1 } } div { --r: 2 }";
  EXPECT_EQ(Collect(document, document.ById(u"a"), {kSheet}), "--r: 2;");
  EXPECT_EQ(
      Collect(document, document.ById(u"a"), {kSheet}, StartingStyle::kApplied),
      "--r: 1; | --r: 2;");
}

// In quirks mode, classes and IDs are the same in any case.
TEST(ElementRuleCollectorTest, QuirksMode) {
  constexpr std::u16string_view kSheet =
      u"#FOO { --r: 1 } .bar { --r: 2 } .BAR { --r: 3 }";
  const TestDocument quirks(u"<div id=foo class=Bar></div>");
  ASSERT_TRUE(quirks->InQuirksMode());
  EXPECT_EQ(Collect(quirks, quirks.ById(u"foo"), {kSheet}),
            "--r: 2; | --r: 3; | --r: 1;");
  const TestDocument standard(u"<!doctype html><div id=foo class=Bar></div>");
  EXPECT_EQ(Collect(standard, standard.ById(u"foo"), {kSheet}), "");
}

// The parser puts the names of a sheet in lower case, and those of foreign
// elements keep theirs.
TEST(ElementRuleCollectorTest, NamesOfForeignElements) {
  const TestDocument document(
      u"<!doctype html><svg viewBox='0 0 1 1'><foreignObject id=a>"
      u"</foreignObject></svg>");
  EXPECT_EQ(Collect(document, document.ById(u"a"),
                    {u"foreignObject { --r: 1 } FOREIGNOBJECT { --r: 2 }"
                     u"svg > * { --r: 3 } foreign { --r: 4 }"}),
            "--r: 1; | --r: 2; | --r: 3;");
}

TEST(ElementRuleCollectorTest, TreesOfShadowHosts) {
  const TestDocument document(
      u"<!doctype html><div id=host><template shadowrootmode=open>"
      u"<p id=part part=x></p><slot></slot></template><i id=slotted></i>"
      u"</div>");
  const Node& shadow_root = *document.ById(u"host").GetShadowRoot();
  const Sheets inner({u":host { --r: 1 } ::slotted(i) { --r: 2 } p { --r: 3 }"
                      u"i, div { --r: 4 }"},
                     &shadow_root);
  const Sheets outer({u"div { --r: 5 } i { --r: 6 } ::part(x) { --r: 7 }"
                      u"p { --r: 8 }"},
                     &*document);
  {
    MatchResult result;
    const StyleTarget target = {.element = &document.ById(u"host")};
    ElementRuleCollector collector(target, StartingStyle::kIgnored, result);
    result.BeginAddingAuthorRulesForTreeScope(shadow_root);
    collector.CollectMatchingShadowHostRules(inner.Request());
    collector.SortAndTransferMatchedRules(CascadeOrigin::kAuthor);
    result.BeginAddingAuthorRulesForTreeScope(*document);
    collector.CollectMatchingRules(outer.Request());
    collector.SortAndTransferMatchedRules(CascadeOrigin::kAuthor);
    EXPECT_EQ(Declarations(result), "--r: 1; | --r: 5;");
    ASSERT_EQ(result.GetMatchedProperties().size(), 2u);
    EXPECT_EQ(result.TreeRootFromTreeOrder(
                  result.GetMatchedProperties()[0].tree_order),
              &shadow_root);
    EXPECT_EQ(result.TreeRootFromTreeOrder(
                  result.GetMatchedProperties()[1].tree_order),
              &*document);
  }
  {
    MatchResult result;
    const StyleTarget target = {.element = &document.ById(u"slotted")};
    ElementRuleCollector collector(target, StartingStyle::kIgnored, result);
    result.BeginAddingAuthorRulesForTreeScope(shadow_root);
    collector.CollectMatchingSlottedRules(inner.Request());
    collector.SortAndTransferMatchedRules(CascadeOrigin::kAuthor);
    EXPECT_EQ(Declarations(result), "--r: 2;");
  }
  {
    MatchResult result;
    const StyleTarget target = {.element = &document.ById(u"host", u"part")};
    ElementRuleCollector collector(target, StartingStyle::kIgnored, result);
    result.BeginAddingAuthorRulesForTreeScope(shadow_root);
    collector.CollectMatchingRules(inner.Request());
    collector.SortAndTransferMatchedRules(CascadeOrigin::kAuthor);
    result.BeginAddingAuthorRulesForTreeScope(*document);
    collector.CollectMatchingPartPseudoRules(outer.Request(), PartNames(u"x"));
    collector.SortAndTransferMatchedRules(CascadeOrigin::kAuthor);
    EXPECT_EQ(Declarations(result), "--r: 3; | --r: 7;");
  }
}

// What the style of an element keeps of the rules for its pseudo-elements.
TEST(ElementRuleCollectorTest, PseudoElementStyles) {
  const TestDocument document(u"<!doctype html><div id=a></div>");
  const auto has = [&](PseudoId pseudo_id, std::u16string_view sheet,
                       std::vector<PseudoId> pseudo_elements = {}) {
    const Sheets rules({sheet}, &*document);
    MatchResult result;
    const StyleTarget target = {.element = &document.ById(u"a"),
                                .pseudo_elements = pseudo_elements};
    ElementRuleCollector collector(target, StartingStyle::kIgnored, result);
    result.BeginAddingAuthorRulesForTreeScope(*document);
    collector.CollectMatchingRules(rules.Request());
    collector.SortAndTransferMatchedRules(CascadeOrigin::kAuthor);
    EXPECT_EQ(Declarations(result), "");
    return result.PseudoElementStyles().Has(pseudo_id);
  };
  EXPECT_TRUE(has(kPseudoIdMarker, u"div::marker { --r: 1 }"));
  EXPECT_FALSE(has(kPseudoIdMarker, u"div::marker {}"));
  EXPECT_FALSE(has(kPseudoIdMarker, u"p::marker { --r: 1 }"));
  // There is no ::before without its content.
  EXPECT_FALSE(has(kPseudoIdBefore, u"div::before { --r: 1 }"));
  EXPECT_TRUE(has(kPseudoIdBefore, u"div::before { content: var(--x) }"));
  // A pseudo-element can have some too.
  EXPECT_TRUE(has(kPseudoIdMarker, u"div::before::marker { --r: 1 }",
                  {kPseudoIdBefore}));
  EXPECT_FALSE(has(kPseudoIdMarker, u"div::after::marker { --r: 1 }",
                   {kPseudoIdBefore}));
}

// Nothing but the pseudo-element reaches into the user agent's shadow tree,
// whose elements the user agent's own sheets find as any other.
TEST(ElementRuleCollectorTest, ElementsOfUserAgentShadowTrees) {
  const TestDocument document(
      u"<!doctype html><input id=a><div id=b class=c></div>");
  constexpr std::u16string_view kSheet =
      u"div { --r: 1 } * { --r: 2 } .c { --r: 3 }"
      u"input::placeholder { --r: 4 }";
  const auto collect = [&](const Node* tree_root) {
    const Sheets rules({kSheet}, tree_root);
    MatchResult result;
    const StyleTarget target = {
        .element = &document.ById(u"b"),
        .shadow_host = &document.ById(u"a"),
        .shadow_pseudo_id = u"-webkit-input-placeholder"};
    ElementRuleCollector collector(target, StartingStyle::kIgnored, result);
    if (tree_root) {
      result.BeginAddingAuthorRulesForTreeScope(*tree_root);
    }
    collector.CollectMatchingRules(rules.Request());
    collector.SortAndTransferMatchedRules(
        tree_root ? CascadeOrigin::kAuthor : CascadeOrigin::kUserAgent);
    return Declarations(result);
  };
  EXPECT_EQ(collect(&*document), "--r: 4;");
  EXPECT_EQ(collect(nullptr), "--r: 2; | --r: 1; | --r: 4; | --r: 3;");
}

// The number of the rules changes with which rules match and with their order,
// also where they say the same or nothing, but not with rules for others or
// with what attributes stand for.
TEST(ElementRuleCollectorTest, RulesHash) {
  const TestDocument document(u"<!doctype html><div id=a class=b></div>");
  const StyleTarget target = {.element = &document.ById(u"a")};
  const auto hash_of = [&](const Sheets& sheets, bool has_attributes = false) {
    MatchResult result;
    ElementRuleCollector collector(target, StartingStyle::kIgnored, result);
    if (has_attributes) {
      collector.AddElementStyleProperties(
          ParseTestDeclarations(u"--r: 1"),
          CascadeOrigin::kAuthorPresentationalHint);
    }
    result.BeginAddingAuthorRulesForTreeScope(*document);
    collector.CollectMatchingRules(sheets.Request());
    collector.SortAndTransferMatchedRules(CascadeOrigin::kAuthor);
    if (has_attributes) {
      collector.AddElementStyleProperties(ParseTestDeclarations(u"--r: 2"),
                                          CascadeOrigin::kAuthor,
                                          /*is_inline_style=*/true);
    }
    return result.RulesHash();
  };
  const Sheets none({u"p { --r: 1 }"}, &*document);
  const Sheets one({u"#a { --r: 1 } p { --r: 1 }"}, &*document);
  const Sheets another({u"#a { --r: 1 } p { --r: 1 }"}, &*document);
  const Sheets empty({u"#a {}"}, &*document);
  EXPECT_EQ(hash_of(none), 0u);
  EXPECT_EQ(hash_of(none, /*has_attributes=*/true), 0u);
  EXPECT_NE(hash_of(one), 0u);
  EXPECT_EQ(hash_of(one), hash_of(one));
  EXPECT_EQ(hash_of(one), hash_of(one, /*has_attributes=*/true));
  EXPECT_NE(hash_of(one), hash_of(another));
  EXPECT_NE(hash_of(empty), 0u);
}

TEST(ElementRuleCollectorTest, StyleAttribute) {
  const TestDocument document(u"<!doctype html><div id=a></div>");
  MatchResult result;
  const StyleTarget target = {.element = &document.ById(u"a")};
  ElementRuleCollector collector(target, StartingStyle::kIgnored, result);
  collector.AddElementStyleProperties(ParseTestDeclarations(u"--r: 1"),
                                      CascadeOrigin::kAuthorPresentationalHint);
  collector.AddElementStyleProperties(nullptr, CascadeOrigin::kAuthor);
  result.BeginAddingAuthorRulesForTreeScope(*document);
  collector.AddElementStyleProperties(ParseTestDeclarations(u"--r: 2"),
                                      CascadeOrigin::kAuthor,
                                      /*is_inline_style=*/true);
  EXPECT_EQ(Declarations(result), "--r: 1; | --r: 2;");
  ASSERT_EQ(result.GetMatchedProperties().size(), 2u);
  EXPECT_FALSE(result.GetMatchedProperties()[0].is_inline_style);
  EXPECT_TRUE(result.GetMatchedProperties()[1].is_inline_style);
}

}  // namespace

}  // namespace mitto
