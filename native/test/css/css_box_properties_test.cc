// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of the properties of a box: its sizes, margins, borders, outline
// and position. Blink tests most of them in Web Platform Tests alone, so the
// texts here are those that Chrome for Testing 157 gave for each declaration.
//
// Upstream: third_party/blink/renderer/core/css/css_ratio_value_test.cc

#include <string>
#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_box_values.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_list.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

struct Declaration {
  std::u16string_view text;
  // What the style attribute keeps of it, or the same text if it is empty.
  std::u16string_view expected = {};
};

template <size_t N>
void ExpectDeclarations(const Declaration (&declarations)[N],
                        CssParserMode mode = CssParserMode::kHtmlStandardMode) {
  for (const Declaration& declaration : declarations) {
    SCOPED_TRACE(declaration.text);
    EXPECT_EQ(
        declaration.expected.empty() ? declaration.text : declaration.expected,
        DeclarationsText(*ParseTestDeclarations(declaration.text, mode)));
  }
}

template <size_t N>
void ExpectRefused(const std::u16string_view (&declarations)[N],
                   CssParserMode mode = CssParserMode::kHtmlStandardMode) {
  for (const std::u16string_view declaration : declarations) {
    SCOPED_TRACE(declaration);
    EXPECT_EQ(u"", DeclarationsText(*ParseTestDeclarations(declaration, mode)));
  }
}

TEST(CssRatioValueTest, TextAndEquality) {
  const auto context = MakeTestParserContext();
  const auto parse = [&](std::u16string_view text) {
    return ParseTestValue(CssPropertyId::kAspectRatio, text, *context);
  };
  // Blink wraps the ratio in a list, which may start with `auto`.
  const scoped_refptr<const CssValue> ratio = parse(u"1/2");
  ASSERT_TRUE(ratio);
  ASSERT_EQ(1u, To<CssValueList>(*ratio).size());
  EXPECT_TRUE(CssRatioValue::Is(To<CssValueList>(*ratio).Item(0)));
  EXPECT_EQ(u"1 / 2", ratio->CssText());
  EXPECT_TRUE(*ratio == *parse(u"1 / 2"));
  EXPECT_FALSE(*ratio == *parse(u"1 / 3"));
  EXPECT_FALSE(*ratio == *parse(u"3 / 2"));
}

TEST(CssBoxPropertiesTest, Sizes) {
  ExpectDeclarations({
      {u"width: 10px;"},
      {u"width: 0", u"width: 0px;"},
      {u"width: 50%;"},
      {u"width: auto;"},
      {u"width: fit-content;"},
      {u"width: -webkit-fill-available;"},
      {u"width: stretch;"},
      {u"width: calc(10px + 5%)", u"width: calc(5% + 10px);"},
      {u"width: calc-size(auto, size + 10px)",
       u"width: calc-size(auto, 10px + size);"},
      {u"min-width: auto;"},
      {u"max-width: none;"},
      {u"aspect-ratio: auto;"},
      {u"aspect-ratio: 16/9", u"aspect-ratio: 16 / 9;"},
      {u"aspect-ratio: 2", u"aspect-ratio: 2 / 1;"},
      {u"aspect-ratio: 2 / 1 auto", u"aspect-ratio: auto 2 / 1;"},
      {u"contain-intrinsic-width: auto 10px;"},
  });
  ExpectRefused({u"width: 10", u"width: -1px", u"width: fit-content(10px)",
                 u"width: none", u"width: 10px 10px", u"max-width: auto",
                 u"min-width: none", u"aspect-ratio: 1 /", u"aspect-ratio: -1",
                 u"contain-intrinsic-width: auto"});
}

TEST(CssBoxPropertiesTest, QuirkyLengths) {
  ExpectDeclarations({{u"width: 10", u"width: 10px;"},
                      {u"margin-left: -1", u"margin-left: -1px;"},
                      {u"padding: 1 2",
                       u"padding-top: 1px; padding-right: 2px; "
                       u"padding-bottom: 1px; padding-left: 2px;"},
                      {u"color: 123456", u"color: rgb(18, 52, 86);"}},
                     CssParserMode::kHtmlQuirksMode);
  ExpectRefused(
      {u"margin-block-start: 1", u"outline-width: 1", u"width: calc(1)"},
      CssParserMode::kHtmlQuirksMode);
}

TEST(CssBoxPropertiesTest, MarginsAndPaddings) {
  ExpectDeclarations({
      {u"margin: 1px 2px 3px",
       u"margin-top: 1px; margin-right: 2px; margin-bottom: 3px; "
       u"margin-left: 2px;"},
      {u"margin: auto !important",
       u"margin-top: auto !important; margin-right: auto !important; "
       u"margin-bottom: auto !important; margin-left: auto !important;"},
      {u"margin-inline: -1em",
       u"margin-inline-start: -1em; "
       u"margin-inline-end: -1em;"},
      {u"inset: 0 10%", u"top: 0px; right: 10%; bottom: 0px; left: 10%;"},
      {u"scroll-margin-top: -1px;"},
      {u"scroll-padding-top: auto;"},
  });
  ExpectRefused({u"padding: -1px", u"padding: auto", u"margin: 1px,2px",
                 u"margin: 1px 2px 3px 4px 5px", u"scroll-margin-top: 1%",
                 u"scroll-padding-top: -1px"});
  // Blink parses a scroll padding in standard mode, in a user agent sheet too.
  ExpectDeclarations({{u"margin-top: 1__qem", u"margin-top: 1em;"}},
                     CssParserMode::kUaSheetMode);
  ExpectRefused({u"scroll-padding-top: 1__qem"}, CssParserMode::kUaSheetMode);
}

TEST(CssBoxPropertiesTest, Borders) {
  ExpectDeclarations({
      {u"border-top: solid",
       u"border-top-width: medium; border-top-style: solid; "
       u"border-top-color: currentcolor;"},
      {u"border-width: thin 1px",
       u"border-top-width: thin; border-right-width: 1px; "
       u"border-bottom-width: thin; border-left-width: 1px;"},
      {u"border-radius: 1px / 2px 3px",
       u"border-top-left-radius: 1px 2px; border-top-right-radius: 1px 3px; "
       u"border-bottom-right-radius: 1px 2px; "
       u"border-bottom-left-radius: 1px 3px;"},
      {u"border-top-left-radius: 1px 1px", u"border-top-left-radius: 1px;"},
      {u"outline: auto",
       u"outline-color: initial; outline-style: auto; "
       u"outline-width: initial;"},
  });
  ExpectRefused({u"border-top: solid solid", u"border-top: ",
                 u"border-radius: -1px", u"border-radius: 1px / ",
                 u"border-width: -1px", u"border-width: 10%",
                 u"outline-color: auto auto"});

  // `border` resets the border's image, too.
  const scoped_refptr<const CssPropertyValueSet> border =
      ParseTestDeclarations(u"border: 1px solid red");
  EXPECT_EQ(17u, border->size());
  EXPECT_TRUE(border->HasProperty(CssPropertyId::kBorderImageSource));
  const CssValue* const width = border->GetPropertyCssValue(
      CssPropertyName(CssPropertyId::kBorderLeftWidth));
  ASSERT_TRUE(width);
  EXPECT_EQ(u"1px", width->CssText());
}

TEST(CssBoxPropertiesTest, Display) {
  ExpectDeclarations({
      {u"display: block;"},
      {u"display: block flow", u"display: block;"},
      {u"display: flow-root block", u"display: flow-root;"},
      {u"display: inline flex", u"display: inline-flex;"},
      {u"display: list-item block", u"display: list-item;"},
      {u"display: inline list-item;"},
      {u"display: math;"},
      {u"display: ruby;"},
  });
  ExpectRefused({u"display: block inline", u"display: flow flow",
                 u"display: none block", u"display: flex list-item",
                 u"display: table-row block"});
}

TEST(CssBoxPropertiesTest, OtherProperties) {
  ExpectDeclarations({
      {u"clip: rect(1px, 2px, auto, 0)", u"clip: rect(1px, 2px, auto, 0px);"},
      {u"clip: rect(1px 2px 3px 4px)", u"clip: rect(1px, 2px, 3px, 4px);"},
      {u"z-index: -1;"},
      {u"z-index: calc(1.6)", u"z-index: calc(1.6);"},
      {u"zoom: 150%;"},
      {u"tab-size: 4;"},
      {u"tab-size: 1em;"},
      {u"scrollbar-color: red blue;"},
      {u"border-spacing: 1px 2px",
       u"-webkit-border-horizontal-spacing: 1px; "
       u"-webkit-border-vertical-spacing: 2px;"},
      {u"overflow-clip-margin: content-box 5px;"},
      {u"overflow: hidden auto", u"overflow-x: hidden; overflow-y: auto;"},
      {u"accent-color: auto;"},
  });
  ExpectRefused({u"clip: rect(1px, 2px 3px, 4px)", u"clip: rect(1px)",
                 u"z-index: 1.5", u"zoom: -1", u"tab-size: -1", u"tab-size: 1%",
                 u"scrollbar-color: red"});
}

}  // namespace

}  // namespace mitto
