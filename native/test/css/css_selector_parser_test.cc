// Copyright 2015 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The cases of Blink's CSSSelectorParserTest that are about namespaces, nesting
// and what a selector is serialized as. css_selector_fuzzer and the Page tests
// of querySelector() have the others.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_selector_parser_test.cc
// Upstream: third_party/blink/renderer/core/css/css_selector_test.cc

#include "mitto/css/css_selector_parser.h"

#include <optional>
#include <string>
#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_namespaces.h"
#include "mitto/css/css_nesting_type.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_selector.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

CssSelectorParserContext SelectorContext() {
  return CssSelectorParserContext::From(*MakeTestParserContext());
}

// With this feature, which Chrome leaves off, a list says what it dropped.
CssSelectorParserContext SerializesInvalidContext() {
  return CssSelectorParserContext::From(*MakeTestParserContext(
      CssParserMode::kHtmlStandardMode, /*disabled_features=*/{},
      "SerializeInvalidSelectorsInForgivingSelectorList"));
}

struct SelectorTestCase {
  // The input string to parse as a selector list.
  const char16_t* input;

  // The expected serialization of the parsed selector list. If nullptr, then
  // the expected serialization is the same as the input value.
  const char16_t* expected = nullptr;
};

void ExpectSerialized(const SelectorTestCase& test,
                      const CssSelectorParserContext& context) {
  SCOPED_TRACE(std::u16string_view(test.input));
  const scoped_refptr<const CssSelectorList> list =
      ParseCssSelectorList(test.input, context);
  ASSERT_TRUE(list);
  EXPECT_EQ(std::u16string_view(test.expected ? test.expected : test.input),
            list->SelectorsText());
}

void ExpectInvalid(std::u16string_view selector) {
  SCOPED_TRACE(selector);
  EXPECT_FALSE(ParseCssSelectorList(selector, SelectorContext()));
}

TEST(CssSelectorParserTest, UnresolvedNamespacePrefix) {
  ExpectInvalid(u"ns|div");
  ExpectInvalid(u"div ns|div");
  ExpectInvalid(u"div ns|div ");
}

TEST(CssSelectorParserTest, UnexpectedPipe) {
  ExpectInvalid(u"div | .c");
  ExpectInvalid(u"| div");
  ExpectInvalid(u" | div");
}

TEST(CssSelectorParserTest, SerializedUniversal) {
  CssNamespaces namespaces;
  namespaces.Add(u"ns", u"http://ns.org");
  CssSelectorParserContext context = SelectorContext();
  context.namespaces = &namespaces;
  constexpr SelectorTestCase kCases[] = {
      {u"*::-webkit-volume-slider", u"::-webkit-volume-slider"},
      {u"*::cue(i)", u"::cue(i)"},
      {u"*:host-context(.x)", u"*:host-context(.x)"},
      {u"*:host", u"*:host"},
      {u"|*::-webkit-volume-slider", u"|*::-webkit-volume-slider"},
      {u"|*::cue(i)", u"|*::cue(i)"},
      {u"*|*::-webkit-volume-slider", u"::-webkit-volume-slider"},
      {u"*|*::cue(i)", u"::cue(i)"},
      {u"ns|*::-webkit-volume-slider", u"ns|*::-webkit-volume-slider"},
      {u"ns|*::cue(i)", u"ns|*::cue(i)"}};
  for (const SelectorTestCase& test : kCases) {
    ExpectSerialized(test, context);
  }
}

// A sheet that names a long namespace once can have many selectors in it.
TEST(CssSelectorTest, Representations) {
  constexpr SelectorTestCase kCases[] = {
      {u"summary::-webkit-details-marker"},
      {u"*"},
      {u"div"},
      {u"#id"},
      {u".class"},
      {u"[attr]"},
      {u"div:hover"},
      {u"div:nth-child(2)"},
      {u"div:nth-child(2n+1 of .a)"},
      {u".class#id"},
      {u"#id.class"},
      {u"[attr]#id"},
      {u"div[attr]#id"},
      {u"div::first-line"},
      {u".a.b.c"},
      {u"div:not(.a)"},
      {u"div:not(:visited)"},
      {u"[attr=\"value\"]"},
      {u"[attr~=\"value\"]"},
      {u"[attr^=\"value\"]"},
      {u"[attr$=\"value\"]"},
      {u"[attr*=\"value\"]"},
      {u"[attr|=\"value\"]"},
      {u".a .b"},
      {u".a > .b"},
      {u".a ~ .b"},
      {u".a + .b"},
      {u".a, .b"},
      {u".a.b .c"},
      // A name is in lower case even if it was written otherwise.
      {u":IS(.a)", u":is(.a)"},
      {u":has(.a:hover)"},
  };
  for (const SelectorTestCase& test : kCases) {
    ExpectSerialized(test, SelectorContext());
  }
}

// The default namespace does not go for the nodes of a WebVTT cue.
TEST(CssSelectorTest, CueDefaultNamespace) {
  CssNamespaces namespaces;
  namespaces.Add(std::nullopt, u"http://www.w3.org/1999/xhtml");
  CssSelectorParserContext context = SelectorContext();
  context.namespaces = &namespaces;
  const scoped_refptr<const CssSelectorList> list =
      ParseCssSelectorList(u"video::cue(b)", context);
  ASSERT_TRUE(list);
  const CssSimpleSelector& video =
      list->complexes[0].compounds[0].simples.front();
  EXPECT_TRUE(video.name_space == CssSimpleSelector::Namespace::kUri);
  const CssSimpleSelector& cue =
      list->complexes[0].compounds.back().simples.back();
  EXPECT_TRUE(cue.pseudo_type == CssPseudoType::kCue);
  ASSERT_TRUE(cue.selector_list);
  const CssSimpleSelector& type =
      cue.selector_list->complexes[0].compounds[0].simples[0];
  EXPECT_EQ(u"b", type.name);
  EXPECT_TRUE(type.name_space == CssSimpleSelector::Namespace::kAny);
}

TEST(CssSelectorParserTest, SelectorsShareTheirNamespace) {
  CssNamespaces namespaces;
  namespaces.Add(std::nullopt, u"http://default.org");
  namespaces.Add(u"ns", u"http://ns.org");
  CssSelectorParserContext context = SelectorContext();
  context.namespaces = &namespaces;

  const scoped_refptr<const CssSelectorList> list =
      ParseCssSelectorList(u"a, .b, ns|a, [ns|b], |a, *|a", context);

  ASSERT_TRUE(list);
  const auto& complexes = list->complexes;
  ASSERT_EQ(6u, complexes.size());
  const auto uri = [&](size_t index) {
    return complexes[index].compounds[0].simples[0].namespace_uri.get();
  };
  EXPECT_EQ(namespaces.DefaultNamespace().get(), uri(0));
  EXPECT_EQ(namespaces.DefaultNamespace().get(), uri(1));
  EXPECT_EQ(namespaces.UriFromPrefix(u"ns").get(), uri(2));
  EXPECT_FALSE(uri(4));
  EXPECT_FALSE(uri(5));
}

// An escaped "*" is a name like any other, but as a prefix it names any
// namespace.
TEST(CssSelectorParserTest, EscapedStar) {
  constexpr SelectorTestCase kCases[] = {
      {u"\\*"},
      {u"*|\\*", u"\\*"},
      {u"|\\*"},
      {u"\\*|a", u"a"},
      {u"[\\*]"},
      {u"::highlight(\\*)"},
      {u"::view-transition-group(\\*)"},
      {u"::view-transition-group(*)"},
      {u"::view-transition-group(.a)", u"::view-transition-group(*.a)"}};
  for (const SelectorTestCase& test : kCases) {
    ExpectSerialized(test, SelectorContext());
  }
}

// The parser puts this pseudo-class before the first combinator of :has(), and
// no text shows it there. An author can write it, too, though Chrome 157 ends
// the page that then reads the selector's text.
TEST(CssSelectorParserTest, RelativeAnchor) {
  static const SelectorTestCase kTestCases[] = {
      {u"a:has(> b)"},
      {u"a:has(b)"},
      {u":-internal-relative-anchor"},
      {u"a:-internal-relative-anchor"},
      {u":-internal-relative-anchor.b > c"},
      {u"a:has(:-internal-relative-anchor)"},
  };
  for (const SelectorTestCase& test : kTestCases) {
    ExpectSerialized(test, SelectorContext());
  }
}

// Blink's own style sheet of overscroll areas has this one.
TEST(CssSelectorParserTest, OverscrollAreaParent) {
  CssSelectorParserContext context = SelectorContext();
  context.ua_sheet = true;
  context.features.overscroll_areas = true;
  ExpectSerialized({u"::-internal-overscroll-area-parent(*)"}, context);
  EXPECT_FALSE(
      ParseCssSelectorList(u"::-internal-overscroll-area-parent(a)", context));
  ExpectInvalid(u"::-internal-overscroll-area-parent(*)");
}

TEST(CssSelectorParserTest, ScopeBoundaryTakesTheWholeStream) {
  const auto is_boundary = [](std::u16string_view text) {
    CssTokenStream stream(text);
    return !!ConsumeCssScopeBoundary(stream, SelectorContext(),
                                     CssNestingType::kNone, nullptr);
  };
  EXPECT_TRUE(is_boundary(u" .a, .b "));
  EXPECT_FALSE(is_boundary(u".a {}"));
  EXPECT_FALSE(is_boundary(u".a::before"));
}

TEST(CssSelectorParserTest, AttributeSelectorUniversalInvalid) {
  ExpectInvalid(u"[*]");
  ExpectInvalid(u"[*|*]");
}

// Pseudo-elements are not valid within :is() as per the spec:
// https://drafts.csswg.org/selectors-4/#matches
constexpr SelectorTestCase kInvalidPseudoIsArguments[] = {
    {u":is(::-webkit-progress-bar)"},
    {u":is(::-webkit-progress-value)"},
    {u":is(::-webkit-slider-runnable-track)"},
    {u":is(::-webkit-slider-thumb)"},
    {u":is(::after)"},
    {u":is(::backdrop)"},
    {u":is(::before)"},
    {u":is(::cue)"},
    {u":is(::first-letter)"},
    {u":is(::first-line)"},
    {u":is(::grammar-error)"},
    {u":is(::marker)"},
    {u":is(::placeholder)"},
    {u":is(::selection)"},
    {u":is(::slotted)"},
    {u":is(::spelling-error)"},
    {u":is(:after)"},
    {u":is(:before)"},
    {u":is(:cue)"},
    {u":is(:first-letter)"},
    {u":is(:first-line)"},
    // If the selector is nest-containing, it serializes as-is:
    // https://drafts.csswg.org/css-nesting-1/#syntax
    {u":is(:unknown(&))"},
};

constexpr SelectorTestCase kNestedSelectorValidity[] = {
    // These pseudos only accept compound selectors:
    {u"::slotted(:is(.a .b))"},
    {u"::slotted(:is(.a + .b))"},
    {u"::slotted(:is(.a, .b + .c))"},
    {u":host(:is(.a .b))"},
    {u":host(:is(.a + .b))"},
    {u":host(:is(.a, .b + .c))"},
    {u":host-context(:is(.a .b))"},
    {u":host-context(:is(.a + .b))"},
    {u":host-context(:is(.a, .b + .c))"},
    {u"::cue(:is(.a .b))"},
    {u"::cue(:is(.a + .b))"},
    {u"::cue(:is(.a, .b + .c))"},
    // Structural pseudos are not allowed after ::part().
    {u"::part(foo):is(.a)"},
    {u"::part(foo):is(.a:hover)"},
    {u"::part(foo):is(:hover.a)"},
    {u"::part(foo):is(:hover + .a)"},
    {u"::part(foo):is(.a + :hover)"},
    {u"::part(foo):is(:hover:first-child)"},
    {u"::part(foo):is(:first-child:hover)"},
    {u"::part(foo):is(:hover, :where(.a))"},
    {u"::part(foo):is(:hover, .a)"},
    {u"::part(foo):is(:state(bar), .a)"},
    {u"::part(foo):is(:first-child)"},
    // Only scrollbar pseudos after kPseudoScrollbar:
    {u"::-webkit-scrollbar:is(:focus)"},
    // Only :window-inactive after kPseudoSelection:
    {u"::selection:is(:focus)"},
    // Only user-action pseudos after webkit pseudos:
    {u"::-webkit-input-placeholder:is(:enabled)"},
    {u"::-webkit-input-placeholder:is(:not(:enabled))"},

    // Valid selectors:
    {u":is(.a, .b)"},
    {u":is(.a\n)", u":is(.a)"},
    {u":is(.a .b, .c)"},
    {u":is(.a :is(.b .c), .d)"},
    {u":is(.a :where(.b .c), .d)"},
    {u":where(.a :is(.b .c), .d)"},
    {u":not(:is(.a))"},
    {u":not(:is(.a, .b))"},
    {u":not(:is(.a + .b, .c .d))"},
    {u":not(:where(:not(.a)))"},
    {u"::slotted(:is(.a))"},
    {u"::slotted(:is(div.a))"},
    {u"::slotted(:is(.a, .b))"},
    {u":host(:is(.a))"},
    {u":host(:is(div.a))"},
    {u":host(:is(.a, .b))"},
    {u":host(:is(.a\n))", u":host(:is(.a))"},
    {u":host-context(:is(.a))"},
    {u":host-context(:is(div.a))"},
    {u":host-context(:is(.a, .b))"},
    {u"::cue(:is(.a))"},
    {u"::cue(:is(div.a))"},
    {u"::cue(:is(.a, .b))"},
    {u"::part(foo):is(:hover)"},
    {u"::part(foo):is(:hover:focus)"},
    {u"::part(foo):is(:is(:hover))"},
    {u"::part(foo):is(:focus, :hover)"},
    {u"::part(foo):is(:focus, :is(:hover))"},
    {u"::part(foo):is(:focus, :state(bar))"},
    {u"::-webkit-scrollbar:is(:enabled)"},
    {u"::selection:is(:window-inactive)"},
    {u"::-webkit-input-placeholder:is(:hover)"},
    {u"::-webkit-input-placeholder:is(:not(:hover))"},
    {u"::-webkit-input-placeholder:where(:hover)"},
    {u"::-webkit-input-placeholder:is()"},
    {u"::-webkit-input-placeholder:is(:where(:hover))"},
};

constexpr SelectorTestCase kIsWhereForgiving[] = {
    {u":is():where()"},
    {u":is(.a, .b):where(.c)"},
    {u":is(.a, :unknown, .b)"},
    {u":where(.a, :unknown, .b)"},
    {u":is(.a, :unknown)"},
    {u":is(:unknown, .a)"},
    {u":is(:unknown)"},
    {u":is(:unknown, :where(.a))"},
    {u":is(:unknown, :where(:unknown))"},
    {u":is(.a, :is(.b, :unknown), .c)"},
    {u":host(:is(.a, .b + .c, .d))"},
    {u":host(:is(,,,,))", u":host(:is(, , , , ))"},
    {u":is(,,  ,, )", u":is(, , , , )"},
    {u":is(.a,,,,)", u":is(.a, , , , )"},
    {u":is(,,.a,,)", u":is(, , .a, , )"},
    {u":is(,,,,.a)", u":is(, , , , .a)"},
    {u":is(@x {,.b,}, .a)"},
    {u":is({,.b,} @x, .a)"},
    {u":is((@x), .a)"},
    {u":is((.b), .a)"},
};

TEST(CssSelectorParserTest, InvalidPseudoIsArguments) {
  for (const SelectorTestCase& test : kInvalidPseudoIsArguments) {
    ExpectSerialized(test, SerializesInvalidContext());
  }
}

TEST(CssSelectorParserTest, NestedSelectorValidity) {
  for (const SelectorTestCase& test : kNestedSelectorValidity) {
    ExpectSerialized(test, SerializesInvalidContext());
  }
}

TEST(CssSelectorParserTest, IsWhereForgiving) {
  for (const SelectorTestCase& test : kIsWhereForgiving) {
    ExpectSerialized(test, SerializesInvalidContext());
  }
}

// The parser recurses once for each list in a list. Chrome 157 for macOS takes
// 5,000 of them in a sheet, and loses its renderer at 10,000, where its stack
// of 8 MiB is full. StyleSheetRulesTest.DeeplyNestedRules says why 100 stand
// here.
TEST(CssSelectorParserTest, DeeplyNestedLists) {
  constexpr int kDepth = 100;
  std::u16string selector;
  for (int i = 0; i < kDepth; ++i) {
    selector += u":is(";
  }
  selector += u"a";
  selector.append(kDepth, u')');
  const scoped_refptr<const CssSelectorList> list =
      ParseCssSelectorList(selector, SelectorContext());
  ASSERT_TRUE(list);
  EXPECT_EQ(selector, list->SelectorsText());
}

TEST(CssSelectorParserTest, UnparsedInvalid) {
  constexpr SelectorTestCase kCases[] = {
      {u":is(:unknown)", u":is()"},
      {u":is(.a:unknown)", u":is()"},
      {u":is(::before:HOVER, .a)", u":is(.a)"},
      {u":is(col.selected || td)", u":is()"},
  };
  for (const SelectorTestCase& test : kCases) {
    ExpectSerialized(test, SelectorContext());
    ExpectSerialized({test.input}, SerializesInvalidContext());
  }
}

// The pseudo-class that the parser put before `inner_rule`, a selector in a
// rule for div, if it put one there.
std::optional<CssPseudoType> GetImplicitlyAddedPseudo(
    std::u16string_view inner_rule,
    CssNestingType nesting_type) {
  const CssSelectorParserContext context = SelectorContext();
  const scoped_refptr<const CssSelectorList> list =
      ParseCssSelectorList(inner_rule, context, nesting_type,
                           nesting_type == CssNestingType::kNone
                               ? nullptr
                               : ParseCssSelectorList(u"div", context));
  if (!list || list->complexes.empty()) {
    return std::nullopt;
  }
  const CssSimpleSelector& leftmost =
      list->complexes.front().compounds.front().simples.front();
  if (leftmost.match != CssSimpleSelector::Match::kPseudoClass ||
      !leftmost.is_implicit) {
    return std::nullopt;
  }
  return leftmost.pseudo_type;
}

TEST(CssSelectorParserTest, NestingTypeImpliedDescendant) {
  // Nesting selector (&)
  EXPECT_EQ(CssPseudoType::kParent,
            GetImplicitlyAddedPseudo(u".foo", CssNestingType::kNesting));
  EXPECT_EQ(
      CssPseudoType::kParent,
      GetImplicitlyAddedPseudo(u".foo:is(.bar)", CssNestingType::kNesting));
  EXPECT_EQ(CssPseudoType::kParent,
            GetImplicitlyAddedPseudo(u"> .foo", CssNestingType::kNesting));
  EXPECT_EQ(std::nullopt,
            GetImplicitlyAddedPseudo(u".foo > &", CssNestingType::kNesting));
  EXPECT_EQ(std::nullopt, GetImplicitlyAddedPseudo(u".foo > :is(.b, &)",
                                                   CssNestingType::kNesting));
  EXPECT_EQ(std::nullopt,
            GetImplicitlyAddedPseudo(u"& .foo", CssNestingType::kNesting));

  // :scope
  EXPECT_EQ(CssPseudoType::kScope,
            GetImplicitlyAddedPseudo(u".foo", CssNestingType::kScope));
  EXPECT_EQ(CssPseudoType::kScope,
            GetImplicitlyAddedPseudo(u".foo:is(.bar)", CssNestingType::kScope));
  EXPECT_EQ(CssPseudoType::kScope,
            GetImplicitlyAddedPseudo(u"> .foo", CssNestingType::kScope));
  // :scope makes a selector :scope-containing:
  EXPECT_EQ(std::nullopt,
            GetImplicitlyAddedPseudo(u".foo > :scope", CssNestingType::kScope));
  EXPECT_EQ(std::nullopt, GetImplicitlyAddedPseudo(u".foo > :is(.b, :scope)",
                                                   CssNestingType::kScope));
  EXPECT_EQ(std::nullopt,
            GetImplicitlyAddedPseudo(u":scope .foo", CssNestingType::kScope));
  // '&' also makes a selector :scope-containing:
  EXPECT_EQ(std::nullopt,
            GetImplicitlyAddedPseudo(u".foo > &", CssNestingType::kScope));
  EXPECT_EQ(std::nullopt, GetImplicitlyAddedPseudo(u".foo > :is(.b, &)",
                                                   CssNestingType::kScope));
  EXPECT_EQ(std::nullopt, GetImplicitlyAddedPseudo(u".foo > :is(.b, !&)",
                                                   CssNestingType::kScope));
  EXPECT_EQ(std::nullopt, GetImplicitlyAddedPseudo(u".foo > :is(.b, :scope)",
                                                   CssNestingType::kScope));
  EXPECT_EQ(std::nullopt, GetImplicitlyAddedPseudo(u".foo > :is(.b, :SCOPE)",
                                                   CssNestingType::kScope));
  EXPECT_EQ(std::nullopt, GetImplicitlyAddedPseudo(u".foo > :is(.b, !:scope)",
                                                   CssNestingType::kScope));
  EXPECT_EQ(std::nullopt,
            GetImplicitlyAddedPseudo(u"& .foo", CssNestingType::kScope));

  // kNone
  EXPECT_EQ(std::nullopt,
            GetImplicitlyAddedPseudo(u".foo", CssNestingType::kNone));
  EXPECT_EQ(std::nullopt,
            GetImplicitlyAddedPseudo(u".foo:is(.bar)", CssNestingType::kNone));
  EXPECT_EQ(std::nullopt,
            GetImplicitlyAddedPseudo(u"> .foo", CssNestingType::kNone));
  EXPECT_EQ(std::nullopt,
            GetImplicitlyAddedPseudo(u".foo > &", CssNestingType::kNone));
  EXPECT_EQ(std::nullopt, GetImplicitlyAddedPseudo(u".foo > :is(.b, &)",
                                                   CssNestingType::kNone));
  EXPECT_EQ(std::nullopt,
            GetImplicitlyAddedPseudo(u"& .foo", CssNestingType::kNone));
  EXPECT_EQ(std::nullopt,
            GetImplicitlyAddedPseudo(u".foo > :scope", CssNestingType::kNone));
  EXPECT_EQ(std::nullopt, GetImplicitlyAddedPseudo(u".foo > :is(.b, :scope)",
                                                   CssNestingType::kNone));
  EXPECT_EQ(std::nullopt,
            GetImplicitlyAddedPseudo(u":scope .foo", CssNestingType::kNone));
}

// Blink has no test of ParsePseudoElement()'s own; Chrome 157 gave or refused a
// style for these.
TEST(CssSelectorParserTest, PseudoElementArgument) {
  const auto parse = [](std::u16string_view text) {
    return ParseCssPseudoElement(text, MakeTestParserContext()->features());
  };
  // The element itself.
  for (const char16_t* const text :
       {u"", u"marker", u"no-such", u"-webkit-no-such", u"::-webkit-no-such",
        u" ::before"}) {
    SCOPED_TRACE(std::u16string_view(text));
    EXPECT_TRUE(parse(text).is_valid);
    EXPECT_EQ(CssPseudoType::kUnknown, parse(text).type);
  }
  for (const char16_t* const text :
       {u"before", u":before", u"::before", u"::BEFORE", u"::b\\65 fore"}) {
    SCOPED_TRACE(std::u16string_view(text));
    EXPECT_TRUE(parse(text).is_valid);
    EXPECT_EQ(CssPseudoType::kBefore, parse(text).type);
  }
  EXPECT_EQ(CssPseudoType::kMarker, parse(u"::marker").type);
  for (const char16_t* const text :
       {u":::before", u"::before ", u"::before::after", u":marker", u":no-such",
        u"::no-such", u"::slotted(a)", u"::part(a)", u"::cue(a)",
        u"::highlight", u"::highlight()", u"::highlight(a, b)"}) {
    SCOPED_TRACE(std::u16string_view(text));
    EXPECT_FALSE(parse(text).is_valid);
  }
  const CssPseudoElementArgument highlight = parse(u"::highlight(a)");
  EXPECT_TRUE(highlight.is_valid);
  EXPECT_EQ(CssPseudoType::kHighlight, highlight.type);
  EXPECT_EQ(u"a", highlight.argument);
}

}  // namespace

}  // namespace mitto
