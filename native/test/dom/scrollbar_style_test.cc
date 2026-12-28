// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The scrollbars that ::-webkit-scrollbar gives a box. What Chrome makes of
// more of the same is in tests/data/scroll_container_cases.json.
//
// Upstream: third_party/blink/renderer/core/layout/scrollbars_test.cc

#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/scrollbars.h"
#include "mitto/test/dom/boxed_document.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

// A document in a viewport of 800 by 600.
class ScrolledDocument : public BoxedDocument {
 public:
  explicit ScrolledDocument(std::u16string_view markup,
                            const StyledDocumentOptions& options = {})
      : BoxedDocument(base::StrCat({u"<!doctype html>", markup}), options) {
    Layout();
  }

  void Layout() const {
    Update();
    GetBoxTree().Layout(PhysicalSize(LayoutUnit(800), LayoutUnit(600)));
  }

  // The width of the vertical scrollbar and the height of the horizontal one,
  // "-" for one that is not there.
  static std::string SizesOf(const LayoutBox& box) {
    const Scrollbars& scrollbars = *box.GetScrollbars();
    return base::StrCat(
        {scrollbars.HasVertical()
             ? base::NumberToString(scrollbars.VerticalWidth(box))
             : "-",
         " ",
         scrollbars.HasHorizontal()
             ? base::NumberToString(scrollbars.HorizontalHeight(box))
             : "-"});
  }
  LayoutBox& Box(std::u16string_view id) const {
    return *To<LayoutBox>(ById(id).GetLayoutObject());
  }
  // The same after a layout.
  std::string Sizes(std::u16string_view id) const {
    Layout();
    return SizesOf(Box(id));
  }
  std::string ViewportSizes() const {
    Layout();
    return SizesOf(View());
  }
};

TEST(ScrollbarStyleTest, CustomScrollbarHypotheticalThickness) {
  const ScrolledDocument document(
      u"<style>"
      u"#target1::-webkit-scrollbar { width: 22px; height: 33px; }"
      u"#target2::-webkit-scrollbar:horizontal { height: 13px; }"
      u"::-webkit-scrollbar:vertical { width: 21px; }"
      u"</style>"
      u"<div id=target1 style='width: 60px; height: 70px; overflow: scroll'>"
      u"</div>"
      u"<div id=target2 style='width: 80px; height: 90px; overflow: scroll'>"
      u"</div>");
  EXPECT_EQ(document.Sizes(u"target1"), "22 33");
  // Without a rule for ::-webkit-scrollbar alone, which Blink's test does not
  // ask of the box itself, the theme's stay.
  EXPECT_EQ(document.Sizes(u"target2"), "15 15");
}

TEST(ScrollbarStyleTest, SizeLeftToTheTheme) {
  const ScrolledDocument document(
      u"<style>"
      u"div { width: 100px; height: 100px; overflow: scroll }"
      u"#a::-webkit-scrollbar { color: red }"
      u"#b::-webkit-scrollbar { width: 8px; scrollbar-width: thin }"
      u"#c::-webkit-scrollbar { min-width: 20px; max-height: 12px }"
      u"#d::-webkit-scrollbar { width: min-content; scrollbar-width: none }"
      u"</style><div id=a></div><div id=b></div><div id=c></div>"
      u"<div id=d></div>");
  EXPECT_EQ(document.Sizes(u"a"), "15 15");
  EXPECT_EQ(document.Sizes(u"b"), "8 10");
  EXPECT_EQ(document.Sizes(u"c"), "20 12");
  EXPECT_EQ(document.Sizes(u"d"), "0 0");
}

TEST(ScrollbarStyleTest, BetweenTheThemesAndItsOwn) {
  const ScrolledDocument document(
      u"<style>.own::-webkit-scrollbar { width: 40px; height: 30px }</style>"
      u"<div id=a class=own style='width: 100px; overflow: scroll'></div>");
  EXPECT_EQ(document.Sizes(u"a"), "40 30");
  document.SetStyle(u"a", u"overflow: scroll; scrollbar-width: thin");
  EXPECT_EQ(document.Sizes(u"a"), "10 10");
  document.SetStyle(u"a", u"overflow: scroll; scrollbar-color: red blue");
  EXPECT_EQ(document.Sizes(u"a"), "15 15");
  document.SetStyle(u"a", u"overflow: scroll");
  EXPECT_EQ(document.Sizes(u"a"), "40 30");
  document.SetClass(u"a", u"");
  EXPECT_EQ(document.Sizes(u"a"), "15 15");
}

// The rules that a class around the box brings give it the same style, and only
// another scrollbar.
TEST(ScrollbarStyleTest, OtherRules) {
  const ScrolledDocument document(
      u"<style>#s::-webkit-scrollbar, #f::-webkit-scrollbar { width: 8px }"
      u".b #s::-webkit-scrollbar, .b #f::-webkit-scrollbar { width: 12px }"
      u"#s, #f { width: 100px; height: 100px; overflow-y: scroll; border: 0;"
      u" margin: 0; padding: 0 }</style>"
      u"<div id=around><div id=s><div id=in-s>1</div></div>"
      u"<fieldset id=f><div id=in-f>1</div></fieldset></div>");
  EXPECT_EQ(document.Place(u"in-s").substr(0, 3), "92x");
  EXPECT_EQ(document.Place(u"in-f").substr(0, 3), "92x");
  document.SetClass(u"around", u"b");
  EXPECT_EQ(document.Place(u"in-s").substr(0, 3), "88x");
  EXPECT_EQ(document.Place(u"in-f").substr(0, 3), "88x");
}

// One that can scroll goes by :enabled only once a layout has found that.
TEST(ScrollbarStyleTest, ScrollbarsThatGoByEachOther) {
  const ScrolledDocument document(
      u"<style>#s { width: 100px; height: 100px; overflow: scroll auto }"
      u"#s::-webkit-scrollbar { width: 15px; height: 3px }"
      u"#s::-webkit-scrollbar:disabled { height: 20px }</style>"
      u"<div id=s><div id=c style='width: 90px; height: 90px'></div></div>");
  EXPECT_EQ(document.Sizes(u"s"), "15 3");
  document.SetStyle(u"c", u"width: 90px; height: 70px");
  EXPECT_EQ(document.Sizes(u"s"), "- 20");
}

TEST(ScrollbarStyleTest, Viewport) {
  const ScrolledDocument document(
      u"<style>:root { overflow: scroll }"
      u":root::-webkit-scrollbar { width: 8px; height: 6px }"
      u".own::-webkit-scrollbar { width: 11px; height: 9px }"
      u"</style><body id=b>1");
  EXPECT_EQ(document.ViewportSizes(), "8 6");
  document.SetClass(u"b", u"own");
  EXPECT_EQ(document.ViewportSizes(), "11 9");
  // It has scrollbars of the body's no more, and none of a box that is gone.
  document.SetStyle(u"b", u"scrollbar-width: thin");
  EXPECT_EQ(document.ViewportSizes(), "8 6");
  document.SetStyle(u"b", u"");
  EXPECT_EQ(document.ViewportSizes(), "11 9");
  document.Remove(u"b");
  EXPECT_EQ(document.ViewportSizes(), "8 6");
}

// The rule is the root element's, and the overflow the body's.
TEST(ScrollbarStyleTest, ViewportThatGetsAnotherStyle) {
  const ScrolledDocument document(
      u"<html id=r><style>body { overflow: scroll }"
      u":root::-webkit-scrollbar { width: 8px; height: 6px }"
      u".own::-webkit-scrollbar { width: 11px; height: 9px }"
      u"</style><body id=b>1");
  EXPECT_EQ(document.ViewportSizes(), "8 6");
  document.SetClass(u"r", u"own");
  EXPECT_EQ(document.ViewportSizes(), "8 6");
  document.SetStyle(u"r", u"font-size: 30px");
  EXPECT_EQ(document.ViewportSizes(), "8 6");
  document.SetStyle(u"r", u"color: red");
  EXPECT_EQ(document.ViewportSizes(), "11 9");
  document.SetClass(u"r", u"");
  EXPECT_EQ(document.ViewportSizes(), "11 9");
  // The root element has no background of its own.
  document.SetStyle(u"b", u"background-image: linear-gradient(red, blue)");
  EXPECT_EQ(document.ViewportSizes(), "8 6");
  // Two styles are equal whatever their color schemes are.
  document.SetClass(u"r", u"own");
  document.SetStyle(u"r", u"color: red; color-scheme: light");
  EXPECT_EQ(document.ViewportSizes(), "11 9");
}

// The rule alone is enough there, which it is not without a contrast theme.
TEST(ScrollbarStyleTest, ViewportInForcedColorsMode) {
  const ScrolledDocument document(
      u"<html id=r><style>body { overflow: scroll }"
      u":root::-webkit-scrollbar { width: 8px; height: 6px }"
      u".own::-webkit-scrollbar { width: 11px; height: 9px }"
      u"</style><body>1",
      {.contrast_theme = "dusk"});
  EXPECT_EQ(document.ViewportSizes(), "8 6");
  document.SetClass(u"r", u"own");
  EXPECT_EQ(document.ViewportSizes(), "11 9");
}

TEST(ScrollbarStyleTest, Gutter) {
  const ScrolledDocument document(
      u"<style>#s::-webkit-scrollbar { width: 8px; height: 6px }"
      u"#s { width: 100px; height: 100px; overflow: auto;"
      u" scrollbar-gutter: stable }</style><div id=s><div id=c></div></div>");
  EXPECT_EQ(document.Sizes(u"s"), "- -");
  EXPECT_EQ(document.Place(u"c"), "92x0@0,0");
  document.SetStyle(u"s", u"writing-mode: vertical-lr");
  EXPECT_EQ(document.Place(u"c"), "0x94@0,0");
}

}  // namespace

}  // namespace mitto
