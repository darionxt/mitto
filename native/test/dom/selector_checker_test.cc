// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What applies to a pseudo-element and to an element of the user agent's
// shadow trees: Blink's own cases, with others for the pseudo-elements that
// have arguments. Those of :is() with a pseudo-element are left out, which
// Chrome has off.
//
// Upstream: third_party/blink/renderer/core/css/selector_checker_test.cc

#include "mitto/dom/selector_checker.h"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_selector.h"
#include "mitto/css/style_rule.h"
#include "mitto/css/style_sheet_rules.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/part_names.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/style/css_pseudo_id.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/dom/dom_test_helpers.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

// Whether a rule with `selector` gives a style to `target` itself, and to no
// pseudo-element of it, in a sheet of the tree of `tree_root`, or of the user
// agent for null.
bool Applies(std::u16string_view selector,
             const StyleTarget& target,
             const Node* tree_root,
             const PartNames* part_names = nullptr) {
  const std::unique_ptr<StyleSheetRules> sheet = ParseStyleSheet(
      base::StrCat({selector, u" {}"}),
      MakeTestParserContext(tree_root ? CssParserMode::kHtmlStandardMode
                                      : CssParserMode::kUaSheetMode));
  if (!EXPECT_EQ(sheet->child_rules.size(), 1u)) {
    return false;
  }
  const auto& rule = static_cast<const StyleRule&>(*sheet->child_rules[0]);
  SelectorChecker::StyleMatch match;
  return SelectorChecker::ForStyle(tree_root, part_names)
             .MatchesForStyle(rule.Selectors()->complexes[0], target, match) &&
         match.dynamic_pseudo == kPseudoIdNone;
}

TEST(SelectorCheckerTest, PseudoElements) {
  const struct {
    std::vector<PseudoId> pseudo_elements;
    std::u16string_view selector;
    bool applies;
  } kCases[] = {
      {{kPseudoIdBefore}, u"div::before", true},
      {{kPseudoIdAfter}, u"div::after", true},
      {{kPseudoIdMarker}, u"div::marker", true},
      {{kPseudoIdBefore, kPseudoIdMarker}, u"div::before::marker", true},
      {{kPseudoIdBefore, kPseudoIdMarker}, u"::before::marker", true},
      {{kPseudoIdBefore, kPseudoIdMarker}, u"*::before::marker", true},
      {{}, u"div", true},
      {{}, u"body > *", true},

      // Nothing in the selector is for the pseudo-element.
      {{kPseudoIdBefore}, u"*", false},
      {{kPseudoIdBefore}, u"div", false},
      {{kPseudoIdBefore}, u"#a", false},
      {{kPseudoIdBefore}, u".b", false},
      {{kPseudoIdBefore}, u"[id]", false},
      // Or the other way round.
      {{}, u"div::before", false},
      {{kPseudoIdBefore}, u"div::before::marker", false},
      // It is for another one, also on the way there.
      {{kPseudoIdAfter}, u"div::before", false},
      {{kPseudoIdMarker}, u"div::before::marker", false},
      {{kPseudoIdAfter, kPseudoIdMarker}, u"div::before::marker", false},
      {{kPseudoIdBefore, kPseudoIdMarker}, u"div::before", false},
      // It is for that of another element.
      {{kPseudoIdBefore}, u"span::before", false},
      {{kPseudoIdBefore, kPseudoIdMarker}, u"#noexist::before::marker", false},
      {{kPseudoIdBefore}, u"p > div::before", false},
      {{kPseudoIdBefore}, u"body > div::before", true},
  };
  const TestDocument document(u"<!doctype html><div id=a class=b></div>");
  for (const auto& test : kCases) {
    SCOPED_TRACE(base::UTF16ToUTF8(test.selector));
    const StyleTarget target = {.element = &document.ById(u"a"),
                                .pseudo_elements = test.pseudo_elements};
    EXPECT_EQ(Applies(test.selector, target, &*document), test.applies);
    EXPECT_EQ(Applies(test.selector, target, /*tree_root=*/nullptr),
              test.applies);
  }
}

TEST(SelectorCheckerTest, PseudoElementsWithArguments) {
  const TestDocument document(u"<!doctype html><div id=a></div>");
  const auto applies = [&](std::u16string_view selector, PseudoId pseudo_id,
                           std::u16string_view name) {
    const std::u16string classes[] = {u"x", u"y"};
    return Applies(selector,
                   {.element = &document.ById(u"a"),
                    .pseudo_elements = base::span_from_ref(pseudo_id),
                    .pseudo_argument = name,
                    .view_transition_classes = classes},
                   &*document);
  };
  EXPECT_TRUE(applies(u"::highlight(h)", kPseudoIdHighlight, u"h"));
  EXPECT_FALSE(applies(u"::highlight(h)", kPseudoIdHighlight, u"i"));
  EXPECT_FALSE(applies(u"::highlight(h)", kPseudoIdSelection, u""));

  const PseudoId group = kPseudoIdViewTransitionGroup;
  EXPECT_TRUE(applies(u"::view-transition-group(n)", group, u"n"));
  EXPECT_TRUE(applies(u"::view-transition-group(*)", group, u"n"));
  EXPECT_TRUE(applies(u"::view-transition-group(.x)", group, u"n"));
  EXPECT_TRUE(applies(u"::view-transition-group(n.y.x)", group, u"n"));
  EXPECT_FALSE(applies(u"::view-transition-group(m)", group, u"n"));
  EXPECT_FALSE(applies(u"::view-transition-group(n.z)", group, u"n"));
  EXPECT_FALSE(applies(u"::view-transition-group(n)",
                       kPseudoIdViewTransitionImagePair, u"n"));

  // In an element with no style, so in horizontal text from left to right.
  const PseudoId inline_start = kPseudoIdScrollButtonInlineStart;
  EXPECT_TRUE(applies(u"::scroll-button(*)", inline_start, u""));
  EXPECT_TRUE(applies(u"::scroll-button(inline-start)", inline_start, u""));
  EXPECT_TRUE(applies(u"::scroll-button(left)", inline_start, u""));
  EXPECT_FALSE(applies(u"::scroll-button(right)", inline_start, u""));
  EXPECT_FALSE(applies(u"::scroll-button(up)", inline_start, u""));
  EXPECT_FALSE(applies(u"::scroll-button(block-start)", inline_start, u""));

  // A state after one is its own: #a is the only child, and not disabled.
  EXPECT_FALSE(applies(u"::view-transition-new(n):only-child",
                       kPseudoIdViewTransitionNew, u"n"));
  EXPECT_TRUE(applies(u"::view-transition-new(n):not(:only-child)",
                      kPseudoIdViewTransitionNew, u"n"));
  EXPECT_TRUE(applies(u"::scroll-button(*):enabled", inline_start, u""));
  EXPECT_FALSE(applies(u"::scroll-button(*):disabled", inline_start, u""));
}

// ::placeholder and its kin are elements in Blink, which have a name there.
TEST(SelectorCheckerTest, ElementsOfUserAgentShadowTrees) {
  const TestDocument document(
      u"<!doctype html><input id=a disabled><div id=inner class=c></div>");
  const auto applies = [&](std::u16string_view selector,
                           bool of_user_agent = false) {
    return Applies(selector,
                   {.element = &document.ById(u"inner"),
                    .shadow_host = &document.ById(u"a"),
                    .shadow_pseudo_id = u"-webkit-input-placeholder"},
                   of_user_agent ? nullptr : &*document);
  };
  EXPECT_TRUE(applies(u"::placeholder"));
  EXPECT_TRUE(applies(u"::-webkit-input-placeholder"));
  EXPECT_TRUE(applies(u"input::placeholder"));
  EXPECT_TRUE(applies(u"input::placeholder", /*of_user_agent=*/true));
  EXPECT_TRUE(applies(u"body > input:disabled::placeholder"));
  EXPECT_FALSE(applies(u"input:enabled::placeholder"));
  EXPECT_FALSE(applies(u"div::placeholder"));
  EXPECT_FALSE(applies(u"::file-selector-button"));
  EXPECT_FALSE(applies(u"input"));
}

TEST(SelectorCheckerTest, Parts) {
  const TestDocument document(
      u"<!doctype html><p id=host><template shadowrootmode=open>"
      u"<i id=part part='a b'></i></template></p>");
  const Element& part = document.ById(u"host", u"part");
  const PartNames names(u"a b");
  const auto applies = [&](std::u16string_view selector,
                           std::vector<PseudoId> pseudo_elements = {}) {
    return Applies(selector,
                   {.element = &part, .pseudo_elements = pseudo_elements},
                   &*document, &names);
  };
  EXPECT_TRUE(applies(u"::part(a)"));
  EXPECT_TRUE(applies(u"::part(b a)"));
  EXPECT_TRUE(applies(u"#host::part(a)"));
  EXPECT_TRUE(applies(u"body > p::part(a)"));
  EXPECT_TRUE(applies(u"::part(a)::before", {kPseudoIdBefore}));
  EXPECT_FALSE(applies(u"::part(a)::before"));
  EXPECT_FALSE(applies(u"::part(a c)"));
  EXPECT_FALSE(applies(u"div::part(a)"));
}

// HTMLDocument::IsCaseSensitiveAttribute() asks whether the selector says
// anything of a namespace, not which one the attribute has.
TEST(SelectorCheckerTest, CaseOfAttributes) {
  const TestDocument document(
      u"<!doctype html><p id=a align=left title=left></p>");
  const struct {
    std::u16string_view selector;
    bool applies;
  } kCases[] = {
      {u"[align=LEFT]", true},    {u"[|align=LEFT]", false},
      {u"[*|align=LEFT]", false}, {u"[|align=left]", true},
      {u"[|align=LEFT i]", true}, {u"[*|align=LEFT i]", true},
      {u"[title=LEFT]", false},   {u"[title=LEFT i]", true},
  };
  for (const auto& test : kCases) {
    SCOPED_TRACE(base::UTF16ToUTF8(test.selector));
    EXPECT_EQ(
        Applies(test.selector, {.element = &document.ById(u"a")}, &*document),
        test.applies);
  }
}

TEST(SelectorCheckerTest, HostAndSlotted) {
  const TestDocument document(
      u"<!doctype html><div id=host class=c><template shadowrootmode=open>"
      u"<p><slot id=slot></slot></p></template><i id=slotted class=d></i>"
      u"</div>");
  const Node* const shadow_root = document.ById(u"host").GetShadowRoot();
  const auto applies = [&](std::u16string_view selector, std::u16string_view id,
                           std::vector<PseudoId> pseudo_elements = {}) {
    return Applies(
        selector,
        {.element = &document.ById(id), .pseudo_elements = pseudo_elements},
        shadow_root);
  };
  EXPECT_TRUE(applies(u":host", u"host"));
  EXPECT_TRUE(applies(u":host(.c)", u"host"));
  EXPECT_TRUE(applies(u":host-context(body)", u"host"));
  EXPECT_TRUE(applies(u":host::before", u"host", {kPseudoIdBefore}));
  EXPECT_FALSE(applies(u":host(.d)", u"host"));
  EXPECT_FALSE(applies(u"div", u"host"));
  EXPECT_FALSE(applies(u"*", u"host"));

  EXPECT_TRUE(applies(u"::slotted(i)", u"slotted"));
  EXPECT_TRUE(applies(u"p > slot::slotted(.d)", u"slotted"));
  EXPECT_TRUE(applies(u":host(.c) ::slotted(*)", u"slotted"));
  EXPECT_TRUE(applies(u"::slotted(i)::before", u"slotted", {kPseudoIdBefore}));
  EXPECT_FALSE(applies(u"::slotted(b)", u"slotted"));
  EXPECT_FALSE(applies(u"div > slot::slotted(i)", u"slotted"));
}

// https://quirks.spec.whatwg.org/#the-active-and-hover-quirk
TEST(SelectorCheckerTest, Hover) {
  for (const std::u16string_view doctype : {u"", u"<!doctype html>"}) {
    const TestDocument document(base::StrCat(
        {doctype, u"<p id=text class=c></p><a id=link href=/></a>"}));
    const bool in_quirks_mode = doctype.empty();
    const auto applies = [&](std::u16string_view selector,
                             std::u16string_view id) {
      return Applies(selector, {.element = &document.ById(id)}, &*document);
    };
    EXPECT_FALSE(applies(u"p:hover", u"text"));
    EXPECT_FALSE(applies(u":hover", u"link"));
    document.ById(u"text").SetHovered(true);
    document.ById(u"link").SetHovered(true);
    EXPECT_TRUE(applies(u"p:hover", u"text"));
    EXPECT_TRUE(applies(u".c:hover", u"text"));
    EXPECT_TRUE(applies(u":hover", u"link"));
    EXPECT_EQ(applies(u":hover", u"text"), !in_quirks_mode);
    EXPECT_EQ(applies(u"*:hover", u"text"), !in_quirks_mode);
    document.ById(u"text").SetHovered(false);
    EXPECT_FALSE(applies(u"p:hover", u"text"));
  }
}

}  // namespace

}  // namespace mitto
