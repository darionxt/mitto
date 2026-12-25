// Copyright 2017 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What an element, its parent and its other values do to its style once its
// rules have applied. Of Blink's own cases, those of touch actions, use
// counters, canvas descendants and the trees that `use` makes are left out.
//
// Upstream: third_party/blink/renderer/core/css/resolver/style_adjuster_test.cc
// Upstream: third_party/blink/renderer/core/css/resolver/style_resolver_test.cc

#include "mitto/dom/style_adjuster.h"

#include <string_view>
#include <utility>

#include "base/strings/strcat.h"
#include "mitto/dom/element.h"
#include "mitto/dom/style_engine.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/font_description.h"
#include "mitto/fonts/font_orientation.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/style_font.h"
#include "mitto/test/dom/styled_document.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

// The display that an element with these declarations has in a block.
EDisplay DisplayOf(std::u16string_view declarations) {
  const StyledDocument document(
      base::StrCat({u"<div id=target style='", declarations, u"'></div>"}));
  return document.StyleOf(u"target").Display();
}

// The same of one in a parent of this display.
EDisplay DisplayIn(std::u16string_view parent_display,
                   std::u16string_view declarations) {
  const StyledDocument document(base::StrCat(
      {u"<div style='display: ", parent_display, u"'><div id=target style='",
       declarations, u"'></div></div>"}));
  return document.StyleOf(u"target").Display();
}

EDisplay RootDisplay(std::u16string_view display) {
  const StyledDocument document(
      base::StrCat({u"<html style='display: ", display, u"'>"}));
  return document.RootStyle().Display();
}

// The display of an element of this name whose rules give `contents`.
EDisplay ContentsDisplay(std::u16string_view name) {
  const StyledDocument document(
      base::StrCat({u"<", name, u" id=target style='display: contents'>"}));
  return document.StyleOf(u"target").Display();
}

}  // namespace

TEST(StyleAdjusterTest, SingleAxisAdjustOverflow) {
  const auto run_test = [](std::u16string_view overflow, EOverflow expected_x,
                           EOverflow expected_y) {
    const StyledDocument document(
        base::StrCat({u"<div id=target style='overflow-x: ", overflow,
                      u"; overflow-y: scroll'></div>"}));
    const ComputedStyle& style = document.StyleOf(u"target");
    EXPECT_EQ(style.OverflowX(), expected_x);
    EXPECT_EQ(style.OverflowY(), expected_y);
  };
  run_test(u"clip", EOverflow::kClip, EOverflow::kScroll);
  run_test(u"visible", EOverflow::kAuto, EOverflow::kScroll);
}

TEST(StyleAdjusterTest, Blockify) {
  EXPECT_EQ(DisplayOf(u"display: inline"), EDisplay::kInline);
  EXPECT_EQ(DisplayOf(u"display: inline; float: left"), EDisplay::kBlock);
  EXPECT_EQ(DisplayOf(u"display: inline-grid; position: absolute"),
            EDisplay::kGrid);
  EXPECT_EQ(DisplayOf(u"display: inline-table; position: fixed"),
            EDisplay::kTable);
  EXPECT_EQ(DisplayOf(u"display: table-cell; float: right"), EDisplay::kBlock);
  EXPECT_EQ(DisplayOf(u"display: contents; float: left"), EDisplay::kContents);
  EXPECT_EQ(DisplayOf(u"display: none; float: left"), EDisplay::kNone);

  EXPECT_EQ(DisplayIn(u"flex", u"display: inline"), EDisplay::kBlock);
  EXPECT_EQ(DisplayIn(u"inline-grid", u"display: inline-flex"),
            EDisplay::kFlex);
  EXPECT_EQ(DisplayIn(u"flex", u"display: contents"), EDisplay::kContents);
  EXPECT_EQ(DisplayIn(u"block", u"display: inline"), EDisplay::kInline);
}

TEST(StyleAdjusterTest, BlockifyThroughContents) {
  const StyledDocument document(
      u"<div style='display: flex'><div style='display: contents'>"
      u"<span id=target></span></div></div>");
  EXPECT_EQ(document.StyleOf(u"target").Display(), EDisplay::kBlock);
}

TEST(StyleAdjusterTest, RootDisplay) {
  EXPECT_EQ(RootDisplay(u"inline"), EDisplay::kBlock);
  EXPECT_EQ(RootDisplay(u"contents"), EDisplay::kBlock);
  EXPECT_EQ(RootDisplay(u"inline-flex"), EDisplay::kFlex);
  EXPECT_EQ(RootDisplay(u"none"), EDisplay::kNone);
}

// https://drafts.csswg.org/css-display/#unbox
TEST(StyleAdjusterTest, UnusualContents) {
  for (const std::u16string_view name :
       {u"br", u"wbr", u"meter", u"progress", u"canvas", u"embed", u"object",
        u"audio", u"iframe", u"img", u"video", u"input", u"textarea",
        u"select"}) {
    const unit_test::ScopedTrace trace(name);
    EXPECT_EQ(ContentsDisplay(name), EDisplay::kNone);
  }
  EXPECT_EQ(ContentsDisplay(u"button"), EDisplay::kContents);
  EXPECT_EQ(ContentsDisplay(u"fieldset"), EDisplay::kContents);
  EXPECT_EQ(ContentsDisplay(u"div"), EDisplay::kContents);
}

TEST(StyleAdjusterTest, AdjustForDisplayInlinify) {
  const StyledDocument document(
      u"<ruby><video id=video></video><audio id=audio></audio>"
      u"<div id=div></div></ruby>");
  document.Engine().UpdateStyles();
  EXPECT_EQ(document.StyleOf(u"div").Display(), EDisplay::kInlineBlock);
}

// Not one of Blink's tests: the fonts take the orientation of the writing mode
// and `text-orientation`, which have none in horizontal and sideways writing,
// and that of their parent in the parts of a table that writing-mode does not
// apply to.
TEST(StyleAdjusterTest, FontOrientation) {
  using fonts::FontOrientation;
  for (const auto& [markup, orientation] : {
           std::pair<std::u16string_view, FontOrientation>{
               u"<div id=target></div>", FontOrientation::kHorizontal},
           {u"<div id=target style='writing-mode: vertical-rl'></div>",
            FontOrientation::kVerticalMixed},
           {u"<div id=target style='writing-mode: vertical-lr; "
            u"text-orientation: upright'></div>",
            FontOrientation::kVerticalUpright},
           {u"<div id=target style='writing-mode: vertical-rl; "
            u"text-orientation: sideways'></div>",
            FontOrientation::kVerticalRotated},
           {u"<div id=target style='writing-mode: vertical-rl; "
            u"-webkit-text-orientation: upright'></div>",
            FontOrientation::kVerticalUpright},
           {u"<div id=target style='writing-mode: sideways-rl; "
            u"text-orientation: upright'></div>",
            FontOrientation::kHorizontal},
           {u"<div style='writing-mode: vertical-rl; "
            u"text-orientation: upright'><span id=target></span></div>",
            FontOrientation::kVerticalUpright},
           {u"<div style='writing-mode: vertical-rl'>"
            u"<span id=target style='writing-mode: horizontal-tb'></span>"
            u"</div>",
            FontOrientation::kHorizontal},
           {u"<div style='display: table'><div id=target "
            u"style='display: table-row; writing-mode: vertical-rl'></div>"
            u"</div>",
            FontOrientation::kHorizontal},
       }) {
    const unit_test::ScopedTrace trace(markup);
    const StyledDocument document(markup);
    const ComputedStyle& style = document.StyleOf(u"target");
    EXPECT_EQ(style.GetFontDescription().orientation, orientation);
    EXPECT_EQ(style.GetFont()->GetFont().description().orientation,
              orientation);
  }
}

// https://drafts.csswg.org/css-color-adjust-1/#forced-colors-properties
TEST(StyleAdjusterTest, ForcedColors) {
  constexpr std::u16string_view kHtml =
      u"<div style='color: red; background-color: blue'>"
      u"<p id=forced style='text-shadow: 1px 1px red'></p>"
      u"<p id=own style='forced-color-adjust: none; text-shadow: 1px 1px red'>"
      u"</p><svg id=svg></svg></div>";
  const auto expect = [](const StyledDocument& document, std::u16string_view id,
                         std::string_view values) {
    EXPECT_EQ(ValuesOf(document.StyleOf(id), values), values);
  };

  const StyledDocument themed(kHtml, {.contrast_theme = "high-contrast-1",
                                      .platform_version = "10.0.0"});
  expect(themed, u"forced",
         "color: rgb(255, 255, 0); text-shadow: none; "
         "color-scheme: light dark");
  // It inherits the color scheme that the mode gives its parent.
  expect(themed, u"own",
         "color: rgb(255, 0, 0); text-shadow: rgb(255, 0, 0) 1px 1px 0px; "
         "color-scheme: light dark");
  // It keeps the color that its parent is painted with.
  expect(themed, u"svg",
         "color: rgb(255, 255, 0); forced-color-adjust: preserve-parent-color");

  const StyledDocument plain(kHtml);
  expect(plain, u"forced",
         "color: rgb(255, 0, 0); text-shadow: rgb(255, 0, 0) 1px 1px 0px; "
         "color-scheme: normal");
}

}  // namespace mitto
