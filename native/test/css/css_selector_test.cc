// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/css_selector_test.cc

#include "mitto/css/css_selector.h"

#include <stdint.h>

#include <string>
#include <string_view>

#include "base/check.h"
#include "base/memory/scoped_refptr.h"
#include "base/strings/strcat.h"
#include "mitto/css/css_selector_parser.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

scoped_refptr<const CssSelectorList> Parse(std::u16string_view text) {
  scoped_refptr<const CssSelectorList> list = ParseCssSelectorList(
      text, CssSelectorParserContext::From(*MakeTestParserContext()));
  CHECK(list);
  return list;
}

uint32_t Specificity(std::u16string_view text) {
  return Parse(text)->complexes.front().Specificity();
}

std::u16string Repeated(std::u16string_view part, int times) {
  std::u16string text;
  for (int i = 0; i < times; ++i) {
    text += part;
  }
  return text;
}

}  // namespace

// As Blink's: a functional pseudo-class adds its argument's whole number, which
// can carry, and where a simple selector carries a component past its maximum,
// the component stays at it and the rest of that selector's is dropped. Blink
// adds the compounds from right to left, the parts of one split at a
// pseudo-element with a combinator of its own from the last, and the simple
// selectors of a part from left to right.
TEST(CssSelectorTest, SpecificityOverflow) {
  const std::u16string classes = Repeated(u".a", 255);
  EXPECT_EQ(Specificity(base::StrCat({u":nth-child(1 of ", classes, u")"})),
            0x010000u);
  EXPECT_EQ(Specificity(base::StrCat({classes, u".b"})), 0x00ff00u);
  EXPECT_EQ(Specificity(base::StrCat({u"#x", classes, u":is(.b)"})), 0x01ff00u);
  EXPECT_EQ(Specificity(base::StrCat({classes, u":is(#x.b)"})), 0x00ff00u);
  EXPECT_EQ(Specificity(base::StrCat({classes, u" :is(#x.b)"})), 0x01ff00u);
  EXPECT_EQ(Specificity(base::StrCat({classes, u"::slotted(#x.b)"})),
            0x01ff01u);
}

TEST(CssSelectorTest, Specificity_Is) {
  EXPECT_EQ(Specificity(u".a :is(.b, div.c)"), Specificity(u".a div.c"));
  EXPECT_EQ(Specificity(u".a :is(.c#d, .e)"), Specificity(u".a .c#d"));
  EXPECT_EQ(Specificity(u":is(.e+.f, .g>.b, .h)"), Specificity(u".e+.f"));
  EXPECT_EQ(Specificity(u".a :is(.e+.f, .g>.b, .h#i)"),
            Specificity(u".a .h#i"));
  EXPECT_EQ(Specificity(u".a+:is(.b+span.f, :is(.c>.e, .g))"),
            Specificity(u".a+.b+span.f"));
  EXPECT_EQ(Specificity(u"div > :is(div:where(span:where(.b ~ .c)))"),
            Specificity(u"div > div"));
  EXPECT_EQ(Specificity(u":is(.c + .c + .c, .b + .c:not(span), .b + .c + .e)"),
            Specificity(u".c + .c + .c"));
}

TEST(CssSelectorTest, Specificity_Where) {
  EXPECT_EQ(Specificity(u".a :where(.b, div.c)"), Specificity(u".a"));
  EXPECT_EQ(Specificity(u".a :where(.c#d, .e)"), Specificity(u".a"));
  EXPECT_EQ(Specificity(u":where(.e+.f, .g>.b, .h)"), Specificity(u"*"));
  EXPECT_EQ(Specificity(u".a :where(.e+.f, .g>.b, .h#i)"), Specificity(u".a"));
  EXPECT_EQ(Specificity(u"div > :where(.b+span.f, :where(.c>.e, .g))"),
            Specificity(u"div"));
  EXPECT_EQ(Specificity(u"div > :where(div:is(span:is(.b ~ .c)))"),
            Specificity(u"div"));
  EXPECT_EQ(
      Specificity(u":where(.c + .c + .c, .b + .c:not(span), .b + .c + .e)"),
      Specificity(u"*"));
}

TEST(CssSelectorTest, Specificity_Slotted) {
  EXPECT_EQ(Specificity(u"::slotted(.a)"), Specificity(u".a::first-line"));
  EXPECT_EQ(Specificity(u"::slotted(*)"), Specificity(u"::first-line"));
}

TEST(CssSelectorTest, Specificity_Host) {
  EXPECT_EQ(Specificity(u":host"), Specificity(u".host"));
  EXPECT_EQ(Specificity(u":host(.a)"), Specificity(u".host .a"));
  EXPECT_EQ(Specificity(u":host(div#a.b)"), Specificity(u".host div#a.b"));
}

TEST(CssSelectorTest, Specificity_HostContext) {
  EXPECT_EQ(Specificity(u":host-context(.a)"),
            Specificity(u".host-context .a"));
  EXPECT_EQ(Specificity(u":host-context(div#a.b)"),
            Specificity(u".host-context div#a.b"));
}

TEST(CssSelectorTest, Specificity_Not) {
  EXPECT_EQ(Specificity(u":not(div)"), Specificity(u":is(div)"));
  EXPECT_EQ(Specificity(u":not(.a)"), Specificity(u":is(.a)"));
  EXPECT_EQ(Specificity(u":not(div.a)"), Specificity(u":is(div.a)"));
  EXPECT_EQ(Specificity(u".a :not(.b, div.c)"),
            Specificity(u".a :is(.b, div.c)"));
  EXPECT_EQ(Specificity(u".a :not(.c#d, .e)"),
            Specificity(u".a :is(.c#d, .e)"));
  EXPECT_EQ(Specificity(u".a :not(.e+.f, .g>.b, .h#i)"),
            Specificity(u".a :is(.e+.f, .g>.b, .h#i)"));
  EXPECT_EQ(Specificity(u":not(.c + .c + .c, .b + .c:not(span), .b + .c + .e)"),
            Specificity(u":is(.c + .c + .c, .b + .c:not(span), .b + .c + .e)"));
}

TEST(CssSelectorTest, Specificity_Has) {
  EXPECT_EQ(Specificity(u":has(div)"), Specificity(u"div"));
  EXPECT_EQ(Specificity(u":has(div)"), Specificity(u"* div"));
  EXPECT_EQ(Specificity(u":has(~ div)"), Specificity(u"* ~ div"));
  EXPECT_EQ(Specificity(u":has(> .a)"), Specificity(u"* > .a"));
  EXPECT_EQ(Specificity(u":has(+ div.a)"), Specificity(u"* + div.a"));
  EXPECT_EQ(Specificity(u".a :has(.b, div.c)"), Specificity(u".a div.c"));
  EXPECT_EQ(Specificity(u".a :has(.c#d, .e)"), Specificity(u".a .c#d"));
  EXPECT_EQ(Specificity(u":has(.e+.f, .g>.b, .h)"), Specificity(u".e+.f"));
  EXPECT_EQ(Specificity(u".a :has(.e+.f, .g>.b, .h#i)"),
            Specificity(u".a .h#i"));
  EXPECT_EQ(Specificity(u"div > :has(div, div:where(span:where(.b ~ .c)))"),
            Specificity(u"div > div"));
  EXPECT_EQ(Specificity(u":has(.c + .c + .c, .b + .c:not(span), .b + .c + .e)"),
            Specificity(u".c + .c + .c"));
}

// Not Blink's own tests from here on.

TEST(CssSelectorTest, Specificity_Components) {
  EXPECT_EQ(Specificity(u"*"), 0u);
  EXPECT_EQ(Specificity(u"a"), 0x000001u);
  EXPECT_EQ(Specificity(u".a"), 0x000100u);
  EXPECT_EQ(Specificity(u"[a]"), 0x000100u);
  EXPECT_EQ(Specificity(u"#a"), 0x010000u);
  EXPECT_EQ(Specificity(u"#a b.c:hover > d::before"), 0x010203u);
  EXPECT_EQ(Specificity(u":nth-child(2)"), 0x000100u);
  EXPECT_EQ(Specificity(u":nth-child(2 of a, #b)"), 0x010100u);
  EXPECT_EQ(Specificity(u":scope"), 0x000100u);
  EXPECT_EQ(Specificity(u"::highlight(a)"), 0x000001u);
  EXPECT_EQ(Specificity(u"::part(a b)"), 0x000001u);
  EXPECT_EQ(Specificity(u"::view-transition-group(*)"), 0u);
  EXPECT_EQ(Specificity(u"::view-transition-group(a)"), 0x000001u);
  EXPECT_EQ(Specificity(u"::view-transition-group(*.a)"), 0x000001u);
}

// Each component has a byte, and stays at its most.
TEST(CssSelectorTest, Specificity_Saturates) {
  std::u16string types = u"a";
  std::u16string classes = u"a";
  for (int i = 0; i < 300; ++i) {
    types += u" a";
    classes += u".b";
  }
  EXPECT_EQ(Specificity(types), 0x0000ffu);
  EXPECT_EQ(Specificity(classes), 0x00ff01u);
}

TEST(CssSelectorTest, HostPseudoClasses) {
  const auto first = [](std::u16string_view text) {
    return Parse(text)->complexes.front().compounds.back().simples.front();
  };
  EXPECT_TRUE(first(u":host").ContainsHostPseudoClass());
  EXPECT_TRUE(first(u":host(.a)").IsDeeplyHostPseudoClass());
  EXPECT_TRUE(first(u":is(:host)").IsDeeplyHostPseudoClass());
  EXPECT_TRUE(
      first(u":where(:is(:host-context(.a)))").IsDeeplyHostPseudoClass());
  EXPECT_TRUE(first(u":is(.a, :host)").ContainsHostPseudoClass());
  EXPECT_FALSE(first(u":is(.a, :host)").IsDeeplyHostPseudoClass());
  EXPECT_TRUE(first(u":not(:host)").ContainsHostPseudoClass());
  EXPECT_FALSE(first(u":not(:host)").IsDeeplyHostPseudoClass());
  // Only the last compound counts.
  EXPECT_FALSE(first(u":is(:host .a)").ContainsHostPseudoClass());
  EXPECT_FALSE(first(u".a").ContainsHostPseudoClass());
}

TEST(CssSelectorTest, ImplicitCombinators) {
  const auto last = [](std::u16string_view text) {
    return Parse(text)
        ->complexes.front()
        .compounds.back()
        .simples.back()
        .ImplicitCombinator();
  };
  EXPECT_TRUE(last(u"slot::slotted(a)") == CssImplicitCombinator::kShadowSlot);
  EXPECT_TRUE(last(u"a::part(b)") == CssImplicitCombinator::kShadowPart);
  EXPECT_TRUE(last(u"a::placeholder") == CssImplicitCombinator::kUaShadow);
  EXPECT_TRUE(last(u"a::-webkit-slider-thumb") ==
              CssImplicitCombinator::kUaShadow);
  EXPECT_TRUE(last(u"a::details-content") == CssImplicitCombinator::kUaShadow);
  EXPECT_TRUE(last(u"a::before") == CssImplicitCombinator::kNone);
  EXPECT_TRUE(last(u"a::-webkit-scrollbar") == CssImplicitCombinator::kNone);
  EXPECT_TRUE(last(u"a:hover") == CssImplicitCombinator::kNone);
}

}  // namespace mitto
