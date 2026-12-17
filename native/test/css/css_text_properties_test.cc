// The tests of the properties of text, lists and color schemes. Blink tests
// their parsing in Web Platform Tests alone, so the texts here are those that
// Chrome for Testing 157 gave for each declaration, with no shorthand put
// together.

#include <string>
#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/css/declaration_expectations.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

TEST(CssTextPropertiesTest, Decorations) {
  ExpectDeclarations({
      {u"text-decoration: underline",
       u"text-decoration-line: underline; text-decoration-thickness: initial; "
       u"text-decoration-style: initial; text-decoration-color: initial;"},
      {u"text-decoration: underline overline wavy red 2px",
       u"text-decoration-line: underline overline; text-decoration-thickness: "
       u"2px; text-decoration-style: wavy; text-decoration-color: red;"},
      {u"text-decoration: none",
       u"text-decoration-line: none; text-decoration-thickness: initial; "
       u"text-decoration-style: initial; text-decoration-color: initial;"},
      {u"text-decoration: red",
       u"text-decoration-line: initial; text-decoration-thickness: initial; "
       u"text-decoration-style: initial; text-decoration-color: red;"},
      {u"text-decoration: blink dotted",
       u"text-decoration-line: blink; text-decoration-thickness: initial; "
       u"text-decoration-style: dotted; text-decoration-color: initial;"},
      {u"text-decoration: spelling-error",
       u"text-decoration-line: spelling-error; text-decoration-thickness: "
       u"initial; text-decoration-style: initial; text-decoration-color: "
       u"initial;"},
      {u"text-decoration-line: line-through underline",
       u"text-decoration-line: underline line-through;"},
      {u"text-decoration-line: grammar-error;"},
      {u"text-decoration-thickness: from-font;"},
      {u"text-decoration-thickness: 10%;"},
      {u"text-decoration-thickness: -1px;"},
      {u"text-decoration-inset: auto;"},
      {u"text-decoration-inset: 1px;"},
      {u"text-decoration-inset: 1px -2px;"},
      {u"text-decoration-inset: 10%;"},
      {u"text-decoration-inset: 1px 1px", u"text-decoration-inset: 1px;"},
      {u"text-underline-offset: auto;"},
      {u"text-underline-offset: -1px;"},
      {u"text-underline-offset: 10%;"},
      {u"text-underline-position: auto;"},
      {u"text-underline-position: under left;"},
      {u"text-underline-position: right from-font",
       u"text-underline-position: from-font right;"},
  });
  ExpectRefused({u"text-decoration: underline underline",
                 u"text-decoration: underline none",
                 u"text-decoration: underline solid wavy",
                 u"text-decoration: 2px 3px",
                 u"text-decoration-line: grammar-error underline",
                 u"text-decoration-thickness: thin",
                 u"text-underline-position: left right",
                 u"text-underline-position: auto under"});
}

TEST(CssTextPropertiesTest, Emphasis) {
  ExpectDeclarations({
      {u"text-emphasis: none",
       u"text-emphasis-style: none; text-emphasis-color: initial;"},
      {u"text-emphasis: filled",
       u"text-emphasis-style: filled; text-emphasis-color: initial;"},
      {u"text-emphasis: open dot red",
       u"text-emphasis-style: open dot; text-emphasis-color: red;"},
      {u"text-emphasis: blue 'x'",
       u"text-emphasis-style: \"x\"; text-emphasis-color: blue;"},
      {u"text-emphasis-style: filled circle;"},
      {u"text-emphasis-style: triangle open",
       u"text-emphasis-style: open triangle;"},
      {u"text-emphasis-style: 'ab'", u"text-emphasis-style: \"ab\";"},
      {u"text-emphasis-position: over;"},
      {u"text-emphasis-position: under left;"},
      {u"text-emphasis-position: right over",
       u"text-emphasis-position: over right;"},
  });
  ExpectRefused(
      {u"text-emphasis: dot sesame", u"text-emphasis-style: none open",
       u"text-emphasis-position: left", u"text-emphasis-position: auto",
       u"text-emphasis-position: over under"});
}

TEST(CssTextPropertiesTest, Shadows) {
  ExpectDeclarations({
      {u"text-shadow: none;"},
      {u"text-shadow: 1px 2px;"},
      {u"text-shadow: red 1px 2px 3px;"},
      {u"text-shadow: 1px 2px 3px red, 4px 5px",
       u"text-shadow: red 1px 2px 3px, 4px 5px;"},
      {u"box-shadow: none;"},
      {u"box-shadow: 1px 2px 3px 4px red inset",
       u"box-shadow: red 1px 2px 3px 4px inset;"},
      {u"box-shadow: inset 1px 2px", u"box-shadow: 1px 2px inset;"},
      {u"box-shadow: red 1px 2px, inset 1px 2px 3px -4px",
       u"box-shadow: red 1px 2px, 1px 2px 3px -4px inset;"},
  });
  ExpectRefused({u"text-shadow: 1px 2px 3px 4px", u"text-shadow: 1px 2px -3px",
                 u"text-shadow: inset 1px 2px", u"text-shadow: 1px",
                 u"text-shadow: none, 1px 2px", u"box-shadow: 1px 2px -3px",
                 u"box-shadow: inset 1px 2px inset",
                 u"box-shadow: 1px 2px red 3px"});
}

TEST(CssTextPropertiesTest, SpacingAndIndents) {
  ExpectDeclarations({
      {u"letter-spacing: normal;"},
      {u"letter-spacing: -1px;"},
      {u"letter-spacing: 10%;"},
      {u"word-spacing: 0", u"word-spacing: 0px;"},
      {u"word-spacing: 10%;"},
      {u"text-indent: 1em;"},
      {u"text-indent: 10% hanging each-line;"},
      {u"text-indent: hanging 1px", u"text-indent: 1px hanging;"},
      {u"initial-letter: normal;"},
      {u"initial-letter: 2;"},
      {u"initial-letter: 2 1;"},
      {u"initial-letter: 2.5 drop;"},
      {u"hyphenate-limit-chars: auto;"},
      {u"hyphenate-limit-chars: 5;"},
      {u"hyphenate-limit-chars: 10 auto 4;"},
      {u"hyphenate-character: auto;"},
      {u"hyphenate-character: '-'", u"hyphenate-character: \"-\";"},
      {u"text-size-adjust: auto;"},
      {u"text-size-adjust: 50%;"},
      {u"text-size-adjust: none;"},
  });
  ExpectRefused({u"letter-spacing: 1", u"word-spacing: auto",
                 u"text-indent: each-line", u"text-indent: 1px hanging hanging",
                 u"initial-letter: 0.5", u"initial-letter: raise",
                 u"initial-letter: 2 0", u"hyphenate-limit-chars: 0",
                 u"hyphenate-limit-chars: 1 2 3 4", u"hyphenate-character: -",
                 u"text-size-adjust: -1%", u"text-size-adjust: 1px"});
}

TEST(CssTextPropertiesTest, Wrapping) {
  ExpectDeclarations({
      {u"white-space: normal",
       u"white-space-collapse: collapse; text-wrap-mode: wrap;"},
      {u"white-space: pre",
       u"white-space-collapse: preserve; text-wrap-mode: nowrap;"},
      {u"white-space: pre-wrap",
       u"white-space-collapse: preserve; text-wrap-mode: wrap;"},
      {u"white-space: break-spaces",
       u"white-space-collapse: break-spaces; text-wrap-mode: wrap;"},
      {u"white-space: preserve nowrap",
       u"white-space-collapse: preserve; text-wrap-mode: nowrap;"},
      {u"white-space: collapse",
       u"white-space-collapse: collapse; text-wrap-mode: initial;"},
      {u"white-space: nowrap collapse",
       u"white-space-collapse: collapse; text-wrap-mode: nowrap;"},
      {u"text-wrap: wrap", u"text-wrap-mode: wrap; text-wrap-style: initial;"},
      {u"text-wrap: balance",
       u"text-wrap-mode: initial; text-wrap-style: balance;"},
      {u"text-wrap: nowrap pretty",
       u"text-wrap-mode: nowrap; text-wrap-style: pretty;"},
      {u"text-wrap: stable",
       u"text-wrap-mode: initial; text-wrap-style: stable;"},
      {u"text-wrap: wrap balance",
       u"text-wrap-mode: wrap; text-wrap-style: balance;"},
      {u"vertical-align: baseline;"},
      {u"vertical-align: top;"},
      {u"vertical-align: 10%;"},
      {u"vertical-align: -1px;"},
      {u"vertical-align: middle;"},
      {u"vertical-align: super;"},
      {u"text-overflow: clip;"},
      {u"text-overflow: ellipsis;"},
      {u"text-overflow: 'x'", u"text-overflow: \"x\";"},
      {u"text-transform: none;"},
      {u"text-transform: uppercase;"},
      {u"text-transform: math-auto;"},
      {u"text-box: normal", u"text-box-trim: none; text-box-edge: auto;"},
      {u"text-box: trim-both cap alphabetic",
       u"text-box-trim: trim-both; text-box-edge: cap alphabetic;"},
      {u"text-box: trim-start",
       u"text-box-trim: trim-start; text-box-edge: auto;"},
      {u"text-box: cap alphabetic",
       u"text-box-trim: trim-both; text-box-edge: cap alphabetic;"},
      {u"text-box-edge: auto;"},
      {u"text-box-edge: text;"},
      {u"text-box-edge: ex text;"},
      {u"ruby-position: over;"},
      {u"ruby-position: under;"},
      {u"baseline-shift: sub;"},
      {u"baseline-shift: 10%;"},
      {u"baseline-shift: 1px;"},
  });
  ExpectRefused({u"white-space: -webkit-nowrap", u"white-space: wrap wrap",
                 u"white-space: pre nowrap", u"text-wrap: wrap nowrap",
                 u"vertical-align: top 1px", u"text-overflow: clip ellipsis",
                 u"text-transform: full-width capitalize",
                 u"text-transform: uppercase lowercase",
                 u"text-transform: full-size-kana full-width uppercase",
                 u"text-box: trim-both trim-start", u"text-box-edge: cap",
                 u"text-box-edge: alphabetic",
                 u"ruby-position: inter-character", u"ruby-position: alternate",
                 u"ruby-position: alternate over"});
}

TEST(CssTextPropertiesTest, ListsAndCounters) {
  ExpectDeclarations({
      {u"list-style-type: disc;"},
      {u"list-style-type: none;"},
      {u"list-style-type: 'x'", u"list-style-type: \"x\";"},
      {u"list-style-type: lower-roman;"},
      {u"list-style-type: a;"},
      {u"list-style-type: --a;"},
      {u"list-style-type: symbols(cyclic 'a' 'b')",
       u"list-style-type: symbols(cyclic \"a\" \"b\");"},
      {u"list-style-type: symbols('a')", u"list-style-type: symbols(\"a\");"},
      {u"counter-reset: none;"},
      {u"counter-reset: a", u"counter-reset: a 0;"},
      {u"counter-reset: a 1 b -2;"},
      {u"counter-reset: a calc(1 + 1)", u"counter-reset: a calc(2);"},
      {u"counter-increment: a", u"counter-increment: a 1;"},
      {u"counter-increment: a 2 b", u"counter-increment: a 2 b 1;"},
      {u"counter-set: a 3;"},
      {u"quotes: auto;"},
      {u"quotes: none;"},
      {u"quotes: 'a' 'b'", u"quotes: \"a\" \"b\";"},
      {u"quotes: 'a' 'b' 'c' 'd'", u"quotes: \"a\" \"b\" \"c\" \"d\";"},
  });
  ExpectRefused({u"list-style-type: symbols(alphabetic 'a')",
                 u"list-style-type: symbols(cyclic)",
                 u"list-style-type: inherit a", u"counter-reset: reversed(a)",
                 u"counter-reset: reversed(a) 3", u"counter-reset: a 1.5",
                 u"counter-reset: none a", u"counter-increment: reversed(a)",
                 u"counter-set: 3", u"quotes: 'a'", u"quotes: 'a' 'b' 'c'",
                 u"quotes: match-parent"});
}

TEST(CssTextPropertiesTest, ColorSchemes) {
  ExpectDeclarations({
      {u"color-scheme: normal;"},
      {u"color-scheme: light;"},
      {u"color-scheme: dark light;"},
      {u"color-scheme: only light", u"color-scheme: light only;"},
      {u"color-scheme: light only;"},
      {u"color-scheme: a;"},
      {u"color-scheme: light a dark;"},
      {u"color-scheme: dark dark;"},
      {u"color-scheme: none;"},
      {u"dynamic-range-limit: standard;"},
      {u"dynamic-range-limit: no-limit;"},
      {u"dynamic-range-limit: dynamic-range-limit-mix(standard 10%, no-limit "
       u"80%);"},
      {u"dynamic-range-limit: dynamic-range-limit-mix(standard 10%);"},
      {u"dynamic-range-limit: dynamic-range-limit-mix(standard 100.000001%)",
       u"dynamic-range-limit: dynamic-range-limit-mix(standard 100%);"},
      {u"dynamic-range-limit: "
       u"dynamic-range-limit-mix(dynamic-range-limit-mix(standard 10%, "
       u"constrained 20%) 30%, no-limit 80%);"},
      {u"math-depth: auto-add;"},
      {u"math-depth: add(1);"},
      {u"math-depth: -1;"},
      {u"-webkit-line-clamp: none;"},
      {u"-webkit-line-clamp: 2;"},
      {u"-webkit-text-stroke: 1px red",
       u"-webkit-text-stroke-width: 1px; -webkit-text-stroke-color: red;"},
      {u"-webkit-text-stroke: thin",
       u"-webkit-text-stroke-width: thin; -webkit-text-stroke-color: initial;"},
  });
  ExpectRefused(
      {u"color-scheme: only", u"color-scheme: normal light",
       u"color-scheme: default", u"dynamic-range-limit: high",
       u"dynamic-range-limit: dynamic-range-limit-mix(standard, no-limit 80%)",
       u"dynamic-range-limit: dynamic-range-limit-mix(standard 0%, no-limit "
       u"0%)",
       u"dynamic-range-limit: dynamic-range-limit-mix(standard 100.1%)",
       u"dynamic-range-limit: dynamic-range-limit-mix(standard 1e-46%)",
       u"math-depth: add(1.5)", u"math-depth: 1.5", u"-webkit-line-clamp: 0",
       u"-webkit-text-stroke: -1px"});
}

// What each of these features changes, which a Persona of an older release may
// have off.
TEST(CssTextPropertiesTest, FeaturesOff) {
  const auto parses = [](CssPropertyId property, std::u16string_view value,
                         std::string_view disabled_feature) {
    return ParseTestValue(
               property, value,
               *MakeTestParserContext(CssParserMode::kHtmlStandardMode,
                                      disabled_feature)) != nullptr;
  };
  EXPECT_FALSE(
      parses(CssPropertyId::kTextOverflow, u"'x'", "TextOverflowString"));
  EXPECT_TRUE(
      parses(CssPropertyId::kTextOverflow, u"clip", "TextOverflowString"));
  EXPECT_FALSE(parses(CssPropertyId::kListStyleType, u"symbols('a')",
                      "CSSCounterStyleSymbolsFunction"));
  EXPECT_TRUE(parses(CssPropertyId::kListStyleType, u"disc",
                     "CSSCounterStyleSymbolsFunction"));
}

// The texts that Chrome for Testing 157 gave with the feature on, as Chrome 155
// has it.
TEST(CssTextPropertiesTest, DecorationSkipSpaces) {
  const scoped_refptr<const CssParserContext> context = MakeTestParserContext(
      CssParserMode::kHtmlStandardMode, /*disabled_features=*/{},
      "CSSTextDecorationSkipSpaces");
  const auto text = [&context](std::u16string_view value) -> std::u16string {
    const scoped_refptr<const CssValue> parsed = ParseTestValue(
        CssPropertyId::kTextDecorationSkipSpaces, value, *context);
    return parsed ? parsed->CssText() : u"refused";
  };
  for (const std::u16string_view value :
       {u"none", u"start", u"end", u"all", u"start end"}) {
    EXPECT_EQ(value, text(value));
  }
  EXPECT_EQ(u"start end", text(u"end start"));
  EXPECT_EQ(u"start end", text(u"START /**/ end"));
  for (const std::u16string_view value :
       {u"start start", u"all start", u"start all", u"none start",
        u"start end start", u"start, end", u"auto"}) {
    EXPECT_EQ(u"refused", text(value));
  }
}

}  // namespace

}  // namespace mitto
