// The tests of how a set's declarations and its shorthands are written. Blink
// tests this in Web Platform Tests alone, so the texts here are those that
// Chrome for Testing 157 gave for `cssText` and getPropertyValue() of a rule's
// declarations.

#include "mitto/css/style_property_serializer.h"

#include <stddef.h>

#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_parser.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/white_space.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/unit_test.h"
#include "url/gurl.h"

namespace mitto {

namespace {

std::u16string TextOf(std::u16string_view declarations) {
  return ParseTestDeclarations(declarations)
      ->AsText(MakeTestParserContext()->features());
}

std::u16string ValueOf(std::u16string_view declarations,
                       std::u16string_view property) {
  const scoped_refptr<const CssParserContext> context = MakeTestParserContext();
  const std::optional<CssPropertyName> name =
      CssPropertyName::From(property, context->features());
  return name ? ParseTestDeclarations(declarations)
                    ->GetPropertyValue(*name, context->features())
              : u"no property";
}

struct Block {
  std::u16string_view text;
  // Its `cssText`, or the same text if it is empty.
  std::u16string_view expected = {};
};

template <size_t N>
void ExpectTexts(const Block (&blocks)[N]) {
  for (const Block& block : blocks) {
    SCOPED_TRACE(block.text);
    EXPECT_EQ(block.expected.empty() ? block.text : block.expected,
              TextOf(block.text));
  }
}

TEST(StylePropertySerializerTest, DeclarationsAlone) {
  ExpectTexts({
      {u""},
      {u"display: none;"},
      {u"display: block; display: none", u"display: none;"},
      {u"--\\31 a: 1; --a\\ b: 3", u"--1a: 1; --a\\ b: 3;"},
      {u"--1\\ b:  x ; color: red !important",
       u"--1\\ b: x; color: red !important;"},
  });
}

TEST(StylePropertySerializerTest, SidesAndCorners) {
  ExpectTexts({
      {u"margin: 2px 2px 10% anchor-size(--a height);"},
      {u"margin-top: 1px; margin-right: 0px; margin-bottom: 1px; margin-left: "
       u"1px",
       u"margin: 1px 0px 1px 1px;"},
      {u"margin-top: 1px; margin-right: 0px; margin-bottom: 1px",
       u"margin-top: 1px; margin-right: 0px; margin-bottom: 1px;"},
      {u"margin: 1px 2px 1px 2px", u"margin: 1px 2px;"},
      // One value for both sides is equal to itself.
      {u"inset-block: calc(NaN * 1px);"},
      {u"margin: 1px 2px 3px 2px", u"margin: 1px 2px 3px;"},
      {u"margin-block: 1px 1px; margin-inline: 1px 2px",
       u"margin-block: 1px; margin-inline: 1px 2px;"},
      {u"margin-left: 1px; margin-inline-start: 2px; margin-right: 1px; "
       u"margin-top: 1px; margin-bottom: 1px",
       u"margin: 1px; margin-inline-start: 2px;"},
      {u"border-radius: 2px 4lh; border-top-right-radius: .5em",
       u"border-radius: 2px 0.5em 2px 4lh;"},
      {u"border-radius: 1px / 2px;"},
      {u"border-radius: 1px 2px / 2px 2px", u"border-radius: 1px 2px / 2px;"},
      {u"corner-shape: squircle; corner-top-shape: bevel",
       u"corner-shape: bevel bevel squircle squircle;"},
      {u"corner-shape: squircle; corner-top-left-shape: notch",
       u"corner-shape: notch squircle squircle;"},
      {u"contain-intrinsic-width: 1in; contain-intrinsic-height: 1.5px",
       u"contain-intrinsic-size: 1in 1.5px;"},
      {u"contain-intrinsic-size: none none", u"contain-intrinsic-size: none;"},
      {u"overflow-y: hidden; overflow-x: auto", u"overflow: auto hidden;"},
  });
}

TEST(StylePropertySerializerTest, Borders) {
  ExpectTexts({
      {u"border: 0px; border-color: Canvas", u"border: 0px canvas;"},
      {u"border: 1px solid red; border-image: initial",
       u"border: 1px solid red;"},
      // What is written without a value has to be written as its longhands.
      {u"border: medium",
       u"border-width: medium; border-style: none; border-color: "
       u"currentcolor; border-image: none;"},
      {u"border-top: none",
       u"border-top-width: medium; border-top-style: none; border-top-color: "
       u"currentcolor;"},
      {u"border: solid; border-top: initial",
       u"border-right: solid; border-bottom: solid; border-left: solid; "
       u"border-image: none; border-top: initial;"},
      {u"outline: 2px; outline-style: hidden; outline-color: currentcolor",
       u"outline: currentcolor 2px;"},
      {u"outline-style: none; outline-color: currentcolor; outline-width: 1px",
       u"outline: currentcolor none 1px;"},
  });
  EXPECT_EQ(u"1px solid red",
            ValueOf(u"border: 1px solid red", u"border-left"));
  EXPECT_EQ(u"", ValueOf(u"border: medium", u"border"));
  EXPECT_EQ(u"none", ValueOf(u"border: medium", u"border-style"));
}

TEST(StylePropertySerializerTest, Fonts) {
  ExpectTexts({
      {u"font: small-caps bold condensed italic 12px/1 a, b",
       u"font: italic small-caps bold condensed 12px / 1 a, b;"},
      {u"font: 12px a; font-size: 50%", u"font: 50% a;"},
      {u"font: 12px a; font-stretch: 75%", u"font: condensed 12px a;"},
      {u"font: caption;"},
      // A system font has no text for its longhands.
      {u"font: caption; font-variant: small-caps",
       u"font-style: ; font-weight: ; font-stretch: ; font-size: ; "
       u"line-height: ; font-family: ; font-optical-sizing: ; "
       u"font-size-adjust: ; font-kerning: ; font-feature-settings: ; "
       u"font-variation-settings: ; font-language-override: ; font-variant: "
       u"small-caps;"},
      {u"font: 12px a; font-variant: none",
       u"font-style: normal; font-size-adjust: none; font-language-override: "
       u"normal; font-kerning: auto; font-optical-sizing: auto; "
       u"font-feature-settings: normal; font-variation-settings: normal; "
       u"font-weight: normal; font-stretch: normal; font-size: 12px; "
       u"line-height: normal; font-family: a; font-variant: none;"},
      {u"font-variant: historical-ligatures text sub",
       u"font-variant: historical-ligatures sub text;"},
      {u"font-variant: none; font-variant-caps: small-caps",
       u"font-variant-ligatures: none; font-variant-numeric: normal; "
       u"font-variant-east-asian: normal; font-variant-alternates: normal; "
       u"font-variant-position: normal; font-variant-emoji: normal; "
       u"font-variant-caps: small-caps;"},
      {u"font-synthesis: style small-caps weight",
       u"font-synthesis: weight style small-caps;"},
      {u"font-synthesis: weight; font-synthesis-weight: none",
       u"font-synthesis: none;"},
  });
  EXPECT_EQ(u"", ValueOf(u"font: 12px a; font-stretch: 90%", u"font"));
}

TEST(StylePropertySerializerTest, Texts) {
  ExpectTexts({
      {u"white-space-collapse: preserve; text-wrap-mode: wrap",
       u"white-space: pre-wrap;"},
      {u"white-space: preserve-breaks nowrap;"},
      {u"white-space: pre-line; text-wrap: balance wrap",
       u"white-space: pre-line; text-wrap-style: balance;"},
      {u"white-space: nowrap; text-wrap: auto",
       u"white-space: normal; text-wrap-style: auto;"},
      {u"text-wrap: auto nowrap; text-wrap-style: stable",
       u"text-wrap: nowrap stable;"},
      {u"text-wrap-mode: wrap; text-wrap-style: pretty", u"text-wrap: pretty;"},
      {u"text-decoration: auto", u"text-decoration: none;"},
      {u"text-decoration: from-font transparent underline",
       u"text-decoration: underline from-font transparent;"},
      {u"text-emphasis: filled;"},
      {u"text-box: none auto", u"text-box: normal;"},
      {u"text-box: text text trim-both", u"text-box: text;"},
      {u"text-box: ex text none", u"text-box: none ex text;"},
      {u"text-box-trim: trim-start; text-box-edge: auto",
       u"text-box: trim-start;"},
      {u"-webkit-text-stroke: 1px red;"},
  });
}

// A shorthand whose own value does not parse here yet still has one where its
// longhands can say it.
TEST(StylePropertySerializerTest, Backgrounds) {
  ExpectTexts({
      {u"background: none;"},
      {u"background: red;"},
      {u"background: initial;"},
      {u"background: 0% 0% url(a.png)", u"background: url(\"a.png\") 0% 0%;"},
      {u"background: left 10px top 20px / auto repeat;"},
      {u"background: url(a.png) 10px / 5px repeat-x fixed border-box",
       u"background: url(\"a.png\") 10px center / 5px auto repeat-x fixed "
       u"border-box border-box;"},
      {u"background: url(a.png) padding-box border-box, content-box blue",
       u"background: url(\"a.png\") padding-box border-box, content-box "
       u"content-box blue;"},
      {u"background: border-box border-box url(a.png)",
       u"background: url(\"a.png\") border-box border-box;"},
      {u"background: text content-box url(a.png)",
       u"background: url(\"a.png\") content-box text;"},
      {u"background: url(a.png), none center, red",
       u"background: url(\"a.png\"), none center center, red;"},
      {u"background: none; background-position: 1px 2px",
       u"background: none 1px 2px;"},
      {u"background: none; background-size: cover",
       u"background: none 0% 0% / cover;"},
      {u"background: red; background-image: url(a.png), url(b.png)",
       u"background: url(\"a.png\"), url(\"b.png\") red;"},
      {u"background: url(a.png), url(b.png); background-repeat: round",
       u"background: url(\"a.png\") round, url(\"b.png\");"},
      {u"background: none; background-position-x: 1px, 2px",
       u"background: none 1px, 2px;"},
      {u"background: none; background-color: inherit",
       u"background-image: none; background-position: initial; "
       u"background-size: initial; background-repeat: initial; "
       u"background-attachment: initial; background-origin: initial; "
       u"background-clip: initial; background-color: inherit;"},
      {u"background: none !important; background-color: red !important",
       u"background: none red !important;"},
      {u"background-position-x: 1px; background-position-y: 2px",
       u"background-position: 1px 2px;"},
      {u"background-position-x: 1px, 2px; background-position-y: 2px",
       u"background-position: 1px 2px, 2px;"},
      {u"background-position: left 10px bottom; background-position-y: initial",
       u"background-position-x: left 10px; background-position-y: initial;"},
      {u"background-position: initial; background-position-x: inherit",
       u"background-position-y: initial; background-position-x: inherit;"},
      {u"background-image: none; background-position: 0 0; background-size: "
       u"auto; background-repeat: repeat; background-attachment: scroll; "
       u"background-origin: initial; background-clip: border-box; "
       u"background-color: transparent",
       u"background: none 0px 0px / auto repeat scroll border-box "
       u"transparent;"},
  });
}

TEST(StylePropertySerializerTest, Masks) {
  ExpectTexts({
      {u"mask: none;"},
      {u"mask: none, none;"},
      {u"mask: url(a.png)", u"mask: url(\"a.png\");"},
      {u"mask: url(a.png) 10px 20px / cover no-repeat",
       u"mask: url(\"a.png\") 10px 20px / cover no-repeat;"},
      {u"mask: url(a.png) content-box content-box",
       u"mask: url(\"a.png\") content-box;"},
      {u"mask: url(a.png) border-box border-box", u"mask: url(\"a.png\");"},
      {u"mask: url(a.png) content-box border-box",
       u"mask: url(\"a.png\") content-box border-box;"},
      {u"mask: url(a.png) border-box no-clip",
       u"mask: url(\"a.png\") no-clip;"},
      {u"mask: url(a.png) no-clip add match-source",
       u"mask: url(\"a.png\") no-clip;"},
      {u"mask: url(a.png) subtract alpha, linear-gradient(red, blue) luminance",
       u"mask: url(\"a.png\") subtract alpha, linear-gradient(red, blue) "
       u"luminance;"},
      {u"mask: 0 0", u"mask: 0px 0px;"},
      {u"mask: 0 0 / 10px", u"mask: 0px 0px / 10px auto;"},
      {u"mask: none; mask-mode: alpha, luminance", u"mask: alpha, luminance;"},
      {u"mask: none; mask-size: cover", u"mask:  0% 0% / cover;"},
      {u"mask: url(a.png); mask-origin: fill-box",
       u"mask: url(\"a.png\") fill-box border-box;"},
      {u"mask: none; mask-clip: inherit",
       u"mask-image: none; mask-position: 0% 0%; mask-size: auto; mask-repeat: "
       u"repeat; mask-origin: border-box; mask-composite: add; mask-mode: "
       u"match-source; mask-clip: inherit;"},
      {u"-webkit-mask: text url(a.png)",
       u"mask: url(\"a.png\") border-box text;"},
      {u"mask-position: 10px center; -webkit-mask-position-x: left",
       u"mask-position: left center;"},
      {u"-webkit-mask-position-x: 1px; -webkit-mask-position-y: 2px, 3px",
       u"mask-position: 1px 2px, 3px;"},
      {u"mask: url(a.png); mask-border-source: none", u"mask: url(\"a.png\");"},
  });
}

TEST(StylePropertySerializerTest, BorderImages) {
  ExpectTexts({
      {u"border-image: none;"},
      {u"border-image: 10", u"border-image: none 10 / 1 / 0 stretch;"},
      {u"border-image: url(a.png) 100% / 1 / 0 stretch",
       u"border-image: url(\"a.png\");"},
      {u"border-image: url(a.png) 10 fill / 1px",
       u"border-image: url(\"a.png\") 10 fill / 1px / 0 stretch;"},
      {u"border-image: url(a.png) 10 / / 2",
       u"border-image: url(\"a.png\") 10 / 1 / 2 stretch;"},
      {u"border-image: url(a.png) round",
       u"border-image: url(\"a.png\") 100% / 1 / 0 round;"},
      {u"border-image: none; border-image-width: 2",
       u"border-image: none 100% / 2 / 0 stretch;"},
      {u"border-image: none; border-image-width: inherit",
       u"border-image-source: none; border-image-slice: 100%; "
       u"border-image-outset: 0; border-image-repeat: stretch; "
       u"border-image-width: inherit;"},
      {u"border-image: none; border-image-slice: 10",
       u"border-image: none 10 / 1 / 0 stretch;"},
      {u"border-image: none; border-image-repeat: space round",
       u"border-image: none 100% / 1 / 0 space round;"},
      {u"border-image-source: none; border-image-slice: 1; border-image-width: "
       u"1; border-image-outset: 0;"},
      {u"-webkit-mask-box-image: url(a.png) 10 / 1px",
       u"-webkit-mask-box-image-source: url(\"a.png\"); "
       u"-webkit-mask-box-image-slice: 10 fill; -webkit-mask-box-image-width: "
       u"1px; -webkit-mask-box-image-outset: initial; "
       u"-webkit-mask-box-image-repeat: initial;"},
      {u"-webkit-mask-box-image: none; -webkit-mask-box-image-slice: 1; "
       u"-webkit-mask-box-image-width: 1; -webkit-mask-box-image-outset: 1; "
       u"-webkit-mask-box-image-repeat: round",
       u"-webkit-mask-box-image-source: none; -webkit-mask-box-image-slice: 1; "
       u"-webkit-mask-box-image-width: 1; -webkit-mask-box-image-outset: 1; "
       u"-webkit-mask-box-image-repeat: round;"},
      {u"-webkit-border-image: url(a.png) 10",
       u"-webkit-border-image: url(\"a.png\") 10 fill;"},
  });
}

TEST(StylePropertySerializerTest, OffsetsListsAndMarkers) {
  ExpectTexts({
      {u"offset: none", u"offset: normal;"},
      {u"offset: normal;"},
      {u"offset: auto;"},
      {u"offset: 10px 20px none", u"offset: 10px 20px;"},
      {u"offset: path(\"M0 0\")", u"offset: path(\"M 0 0\");"},
      {u"offset: path(\"M0 0\") 10px", u"offset: path(\"M 0 0\") 10px;"},
      {u"offset: path(\"M0 0\") 0px auto", u"offset: path(\"M 0 0\");"},
      {u"offset: path(\"M0 0\") 45deg", u"offset: path(\"M 0 0\") 45deg;"},
      {u"offset: 10px / auto", u"offset: 10px center;"},
      {u"offset: none; offset-distance: 10px", u"offset: none 10px;"},
      {u"offset: none; offset-rotate: reverse", u"offset: none reverse;"},
      {u"offset: auto; offset-anchor: center",
       u"offset: auto / center center;"},
      {u"offset: none; offset-anchor: inherit",
       u"offset-position: normal; offset-path: none; offset-distance: 0px; "
       u"offset-rotate: auto; offset-anchor: inherit;"},
      {u"offset-position: normal; offset-path: none; offset-distance: 0; "
       u"offset-rotate: auto",
       u"offset-position: normal; offset-path: none; offset-distance: 0px; "
       u"offset-rotate: auto;"},
      {u"list-style: none;"},
      {u"list-style: none none;"},
      {u"list-style: disc;"},
      {u"list-style: inside;"},
      {u"list-style: outside disc none", u"list-style: outside none disc;"},
      {u"list-style: url(a.png) inside 'x'",
       u"list-style: inside url(\"a.png\") \"x\";"},
      {u"list-style: none; list-style-image: url(a.png)",
       u"list-style: url(\"a.png\") none;"},
      {u"list-style-position: outside; list-style-image: none; "
       u"list-style-type: disc",
       u"list-style: outside none disc;"},
      {u"marker: none;"},
      {u"marker: url(#a)", u"marker: url(\"#a\");"},
      {u"marker: url(#a); marker-mid: none",
       u"marker-start: url(\"#a\"); marker-end: url(\"#a\"); marker-mid: "
       u"none;"},
      {u"marker-start: none; marker-mid: none; marker-end: none",
       u"marker: none;"},
      {u"marker-start: none; marker-mid: none; marker-end: none !important;"},
  });
}

// The markers of one URL are the same, however they write it.
TEST(StylePropertySerializerTest, MarkersOfOneUrl) {
  CssParserContext::Options options;
  options.base_url = GURL("https://example.test/a/");
  const auto marker = [context = base::MakeRefCounted<CssParserContext>(
                           std::move(options))](std::u16string_view text) {
    return ParseInlineStyleDeclaration(text, *context)
        ->GetPropertyValue(
            *CssPropertyName::From(u"marker", context->features()),
            context->features());
  };
  EXPECT_EQ(u"url(\"a.svg\")",
            marker(u"marker-start: url(a.svg); marker-mid: url(./a.svg); "
                   u"marker-end: url(a.svg)"));
  EXPECT_EQ(u"url(\"./a.svg\")",
            marker(u"marker-start: url(./a.svg); marker-mid: url(a.svg); "
                   u"marker-end: url(a.svg)"));
  EXPECT_EQ(u"", marker(u"marker-start: url(a.svg); marker-mid: url(b.svg); "
                        u"marker-end: url(a.svg)"));
}

TEST(StylePropertySerializerTest, LonghandsOfUnparsedShorthands) {
  ExpectTexts({
      {u"background: initial; background-color: red", u"background: red;"},
      {u"list-style: initial; list-style-position: inside",
       u"list-style: inside;"},
      {u"list-style: initial; list-style-type: 'x'; list-style-position: "
       u"outside",
       u"list-style: outside \"x\";"},
      {u"columns: initial; column-wrap: wrap",
       u"columns: initial initial / initial;"},
      {u"break-before: page; break-inside: avoid",
       u"break-before: page; break-inside: avoid;"},
      {u"row-rule-break: intersection; column-rule-break: intersection",
       u"rule-break: intersection;"},
      {u"row-rule-break: normal; column-rule-break: intersection;"},
      {u"row-rule-visibility-items: around; column-rule-visibility-items: "
       u"around",
       u"rule-visibility-items: around;"},
      {u"row-rule-visibility-items: around; column-rule-visibility-items: "
       u"initial;"},
  });
  EXPECT_EQ(u"always", ValueOf(u"break-before: page", u"page-break-before"));
  EXPECT_EQ(u"left", ValueOf(u"break-after: left", u"page-break-after"));
  EXPECT_EQ(u"avoid", ValueOf(u"break-inside: avoid", u"page-break-inside"));
  EXPECT_EQ(u"", ValueOf(u"break-before: recto", u"page-break-before"));
  EXPECT_EQ(u"",
            ValueOf(u"break-before: page", u"-webkit-column-break-before"));
  EXPECT_EQ(u"",
            ValueOf(u"row-rule-break: normal; column-rule-break: intersection",
                    u"rule-break"));
}

// What one value set all the longhands to is written back as that value, and
// any of it that another one has changed cannot be.
TEST(StylePropertySerializerTest, WholeValues) {
  ExpectTexts({
      {u"margin: inherit;"},
      {u"margin: inherit; margin-left: 1px",
       u"margin-top: inherit; margin-right: inherit; margin-bottom: inherit; "
       u"margin-left: 1px;"},
      {u"margin: var(--a);"},
      {u"margin: var(--a); margin-left: 1px",
       u"margin-top: ; margin-right: ; margin-bottom: ; margin-left: 1px;"},
      {u"background: inherit;"},
      {u"margin: 1px !important; margin-left: 2px", u"margin: 1px !important;"},
      {u"margin: 1px; margin-left: 2px !important",
       u"margin-top: 1px; margin-right: 1px; margin-bottom: 1px; margin-left: "
       u"2px !important;"},
  });
  EXPECT_EQ(u"var(--a)", ValueOf(u"margin: var(--a)", u"margin"));
  EXPECT_EQ(u"", ValueOf(u"margin: var(--a)", u"margin-left"));
  EXPECT_EQ(u"", ValueOf(u"margin: var(--a)", u"margin-inline"));
}

TEST(StylePropertySerializerTest, All) {
  ExpectTexts({
      {u"all: inherit;"},
      {u"--x: 1; all: revert;"},
      {u"width: 50px; all: revert", u"all: revert;"},
      {u"all: initial; color: initial", u"all: initial;"},
      {u"all: initial !important; color: red", u"all: initial !important;"},
      {u"all: inherit; direction: ltr;"},
  });
  // Another value among them leaves no `all`, but each property that it sets.
  const std::u16string text = TextOf(u"all: revert; width: 50px");
  EXPECT_TRUE(text.starts_with(
      u"color-scheme: revert; forced-color-adjust: revert; math-depth: "
      u"revert; position: revert;"));
  EXPECT_TRUE(text.ends_with(u" width: 50px;"));
  EXPECT_TRUE(text.contains(u" margin: revert;"));
  EXPECT_FALSE(text.contains(u" all: "));
  EXPECT_FALSE(text.contains(u" direction: revert"));

  EXPECT_EQ(u"revert", ValueOf(u"all: revert", u"all"));
  EXPECT_EQ(u"", ValueOf(u"all: revert; width: 50px", u"all"));
  EXPECT_EQ(u"50px", ValueOf(u"all: revert; width: 50px", u"width"));
  EXPECT_EQ(u"revert", ValueOf(u"width: 50px; all: revert", u"width"));
  EXPECT_EQ(u"revert", ValueOf(u"all: revert", u"margin"));
  EXPECT_EQ(u"inherit",
            ValueOf(u"all: inherit; margin: 1px", u"margin-inline"));
  // `border-block` cannot say that the border's image is at `inherit`, and so
  // counts as not set.
  EXPECT_EQ(u"inherit",
            ValueOf(u"all: inherit; border-block: double", u"border-block"));
  EXPECT_EQ(u"double", ValueOf(u"all: inherit; border-block-style: double",
                               u"border-block-style"));
  EXPECT_EQ(u"", ValueOf(u"all: revert", u"direction"));
  // Chrome has it so for a custom property too, which `all` does not set.
  EXPECT_EQ(u"revert", ValueOf(u"--x: 1; all: revert", u"--x"));
  EXPECT_EQ(u"1", ValueOf(u"all: revert; --x: 1", u"--x"));
}

TEST(StylePropertySerializerTest, WhiteSpaceKeywords) {
  for (const CssValueId keyword :
       {CssValueId::kNormal, CssValueId::kNowrap, CssValueId::kPre,
        CssValueId::kPreLine, CssValueId::kPreWrap, CssValueId::kBreakSpaces}) {
    const auto longhands = WhiteSpaceLonghandsOf(keyword);
    ASSERT_TRUE(longhands);
    EXPECT_EQ(keyword, WhiteSpaceKeywordOf(*longhands));
  }
  EXPECT_FALSE(WhiteSpaceLonghandsOf(CssValueId::kPreserve));
  EXPECT_FALSE(
      WhiteSpaceKeywordOf({CssValueId::kPreserveBreaks, CssValueId::kNowrap}));
}

}  // namespace

}  // namespace mitto
