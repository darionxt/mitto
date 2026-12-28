// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// How an anchored box goes along with the scrollers around its anchor, frame by
// frame. tests/anchored_scroll_cases.js has what a script sees of that, in
// Chrome too.
//
// Upstream: third_party/blink/renderer/core/layout/anchor_position_scroll_data_test.cc

#include "mitto/layout/anchor_position_scroll_data.h"

#include <optional>
#include <string>
#include <string_view>

#include "base/functional/bind.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/window.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/scroll_offset_range.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/paint_properties.h"
#include "mitto/layout/scrollable_area.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/writing_direction_mode.h"
#include "mitto/test/dom/shown_document.h"
#include "mitto/test/unit_test.h"
#include "mitto/text/text_direction.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

namespace {

// `s` scrolls, by 300px at most. An anchor `a` is at its top.
constexpr std::u16string_view kScroller =
    u"<!doctype html><style>body { margin: 0 }"
    u"#s { overflow: hidden; height: 100px } #a { anchor-name: --a }"
    u"#p { height: 400px } .b { position: absolute; position-anchor: --a }"
    u"</style><div style='position: relative'>"
    u"<div id=s><div id=a></div><div id=p></div></div>";

std::u16string WithScroller(std::u16string_view content) {
  return base::StrCat({kScroller, content, u"</div>"});
}

void ScrollTo(const ShownDocument& document,
              std::u16string_view id,
              float top) {
  (*document).UpdateStyleAndLayout();
  To<LayoutBox>(document.ById(id).GetLayoutObject())
      ->EnsureScrollableArea()
      .SetProgrammaticScrollOffset(ScrollOffset(0, top),
                                   ScrollBehavior::kInstant);
}

// Where the box is, as the place that layout gave it and how far it has gone
// along since then.
std::string PlaceOf(const ShownDocument& document, std::u16string_view id) {
  const int top = document.TopOf(id);
  return base::StrCat(
      {base::NumberToString(top), "+",
       base::NumberToString(
           AnchorPositionScrollOffset(*document.ById(id).GetLayoutObject())
               .top.ToInt())});
}

// Adds up in `count` how often the frames of `window` run style and layout.
void CountLayouts(const cppgc::WeakPersistent<Window>& window, int* count) {
  if (!window) {
    return;
  }
  window->RequestLayoutInFrame(base::BindOnce(
      [](const cppgc::WeakPersistent<Window>& window, int* count) {
        ++*count;
        CountLayouts(window, count);
      },
      window, base::Unretained(count)));
}

bool WaitsForSnapshots(const ShownDocument& document) {
  return (*document).WaitsForLayoutInFrame(LayoutReason::kPostLayoutSnapshots);
}

TEST(AnchorPositionScrollTest, HasDataAndScrollAdjustment) {
  ShownDocument document(
      WithScroller(u"<div class=b id=anchored style='top: anchor(top)'></div>"
                   u"<div class=b id=no-use></div>"
                   u"<div class=b id=no-anchor style='position-anchor: --b;"
                   u"top: anchor(top)'></div>"
                   u"<div class=b id=in-flow style='position: static'></div>"));
  document.RunFrame();
  const auto data_of = [&document](std::u16string_view id) {
    return document.ById(id).GetAnchorPositionScrollData();
  };
  // Nothing asks for a layout before the first read.
  EXPECT_FALSE(data_of(u"anchored"));
  document.TopOf(u"anchored");
  EXPECT_TRUE(data_of(u"anchored")->NeedsScrollAdjustment());
  EXPECT_FALSE(data_of(u"no-use")->NeedsScrollAdjustment());
  EXPECT_FALSE(data_of(u"no-anchor")->NeedsScrollAdjustment());
  EXPECT_FALSE(data_of(u"in-flow"));
}

TEST(AnchorPositionScrollTest, Detach) {
  ShownDocument document(
      WithScroller(u"<div class=b id=none></div><div class=b id=in-flow></div>"
                   u"<div class=b id=no-anchor></div>"));
  document.TopOf(u"none");
  document.RunFrame();
  constexpr std::u16string_view kIds[] = {u"none", u"in-flow", u"no-anchor"};
  for (const std::u16string_view id : kIds) {
    EXPECT_TRUE(document.ById(id).GetAnchorPositionScrollData());
  }
  document.SetStyle(u"none", u"display: none");
  document.SetStyle(u"in-flow", u"position: static");
  document.SetStyle(u"no-anchor", u"position-anchor: none");
  document.RunFrame();
  for (const std::u16string_view id : kIds) {
    EXPECT_FALSE(document.ById(id).GetAnchorPositionScrollData());
  }
  document.RunFrame();
  EXPECT_FALSE(WaitsForSnapshots(document));
}

// A change of the size of a scroller, or of its content, changes how far it is
// scrolled.
TEST(AnchorPositionScrollTest, SizeChange) {
  struct Change {
    std::u16string_view id;
    std::u16string_view style;
  };
  constexpr Change kChanges[] = {{u"s", u"height: 200px"},
                                 {u"p", u"height: 300px"}};
  for (const Change& change : kChanges) {
    ShownDocument document(
        WithScroller(u"<div class=b id=b style='top: anchor(top)'></div>"));
    ScrollTo(document, u"s", 300);
    EXPECT_EQ(PlaceOf(document, u"b"), "0+0");
    document.RunFrame();
    EXPECT_EQ(PlaceOf(document, u"b"), "-300+0");

    document.SetStyle(change.id, change.style);
    EXPECT_EQ(PlaceOf(document, u"b"), "-300+0");
    document.RunFrame();
    EXPECT_EQ(PlaceOf(document, u"b"), "-300+100");
    document.RunFrame();
    EXPECT_FALSE(WaitsForSnapshots(document));
  }
}

TEST(AnchorPositionScrollTest, OffsetsOfTheLastFrame) {
  ShownDocument document(
      WithScroller(u"<div class=b id=b style='top: anchor(top)'></div>"));
  document.RunFrame();
  EXPECT_EQ(PlaceOf(document, u"b"), "0+0");
  ScrollTo(document, u"s", 80);
  EXPECT_TRUE(WaitsForSnapshots(document));
  EXPECT_EQ(PlaceOf(document, u"b"), "0+0");
  document.RunFrame();
  EXPECT_EQ(PlaceOf(document, u"b"), "0+-80");
  // Another layout places it by the offsets that it remembers.
  document.SetStyle(u"b", u"top: anchor(top); width: 7px");
  EXPECT_EQ(PlaceOf(document, u"b"), "0+-80");
  // One that comes to have an anchor again takes those of that frame.
  document.SetStyle(u"b", u"position-anchor: none; top: 5px");
  document.RunFrame();
  EXPECT_EQ(PlaceOf(document, u"b"), "5+0");
  document.SetStyle(u"b", u"top: anchor(top)");
  document.RunFrame();
  EXPECT_EQ(PlaceOf(document, u"b"), "-80+0");
}

// A change takes the boxes of hidden content away. One that a read brings back
// is where the last frame that it was there for had it.
TEST(AnchorPositionScrollTest, OffsetsInHiddenContent) {
  ShownDocument document(
      WithScroller(u"<style>body > div { content-visibility: hidden }</style>"
                   u"<div class=b id=b style='top: anchor(top)'></div>"));
  const auto place = [&document] {
    document.ById(u"b").GetBoundingClientRectForBinding();
    return PlaceOf(document, u"b");
  };
  document.RunFrame();
  EXPECT_EQ(place(), "0+0");
  document.ById(u"s").SetScrollTop(80);
  EXPECT_EQ(place(), "0+0");
  document.RunFrame();
  EXPECT_EQ(place(), "0+-80");

  document.SetStyle(u"p", u"width: 7px");
  EXPECT_EQ(place(), "0+-80");
  document.SetStyle(u"p", u"");
  document.RunFrame();
  EXPECT_FALSE(document.ById(u"b").GetLayoutObject());
  EXPECT_FALSE(WaitsForSnapshots(document));
  EXPECT_EQ(place(), "0+-80");
}

// A layout that no frame has seen yet brings one, and another counts at once as
// what the last frame laid out.
TEST(AnchorPositionScrollTest, FrameForALayoutThatNoneHasSeen) {
  constexpr std::u16string_view kStyles[] = {
      u"top: anchor(top)", u"position-anchor: none; top: anchor(--a top)"};
  for (const std::u16string_view style : kStyles) {
    SCOPED_TRACE(style);
    const std::u16string page = WithScroller(
        base::StrCat({u"<div class=b id=b style='", style, u"'></div>"}));
    {
      ShownDocument document(page);
      EXPECT_EQ(document.TopOf(u"b"), 0);
      EXPECT_TRUE(document.WaitsForFrame());
      document.RunFrame();
      EXPECT_FALSE(document.WaitsForFrame());
    }
    ShownDocument document(page);
    document.RunFrame();
    EXPECT_FALSE(document.WaitsForFrame());
    EXPECT_EQ(document.TopOf(u"b"), 0);
    EXPECT_FALSE(document.WaitsForFrame());
  }
}

// The offset by which a box is painted, which its size in pixels goes by, has
// nothing of the scroll in it, also where that is no whole number.
TEST(AnchorPositionScrollTest, PaintOffsetWithoutTheScroll) {
  ShownDocument document(WithScroller(
      u"<div class=b id=b style='top: anchor(top); left: 100px'></div>"));
  document.SetStyle(u"s", u"transform: scale(.5); transform-origin: 0 0");
  EXPECT_EQ(document.TopOf(u"b"), 0);
  document.RunFrame();
  const LayoutObject* const box = document.ById(u"b").GetLayoutObject();
  const PhysicalOffset before = PaintProperties::PaintOffsetOf(*box);
  ScrollTo(document, u"s", 25);
  document.RunFrame();
  EXPECT_EQ(document.ById(u"b").GetLayoutObject(), box);
  EXPECT_TRUE(AnchorPositionScrollOffset(*box) ==
              PhysicalOffset(LayoutUnit(), LayoutUnit(-12.5)));
  EXPECT_TRUE(PaintProperties::PaintOffsetOf(*box) == before);
}

// The step costs a page nothing that has no anchored box: its frames lay it out
// once, and a scroll asks for no layout.
TEST(AnchorPositionScrollTest, OneLayoutWithoutAnAnchoredBox) {
  struct Case {
    std::u16string_view style;
    bool is_anchored;
  };
  constexpr Case kCases[] = {{u"position-anchor: none; top: 5px", false},
                             {u"top: anchor(top)", true}};
  for (const Case& test_case : kCases) {
    SCOPED_TRACE(test_case.style);
    ShownDocument document(WithScroller(base::StrCat(
        {u"<div class=b id=b style='", test_case.style, u"'></div>"})));
    int layouts = 0;
    ScrollTo(document, u"s", 80);
    CountLayouts(cppgc::WeakPersistent<Window>((*document).DefaultView()),
                 &layouts);
    EXPECT_EQ(WaitsForSnapshots(document), test_case.is_anchored);
    document.RunFrame();
    // The first one finds the scroller, which places the box again.
    EXPECT_EQ(layouts, test_case.is_anchored ? 2 : 1);
    EXPECT_FALSE(WaitsForSnapshots(document));

    layouts = 0;
    ScrollTo(document, u"s", 90);
    EXPECT_EQ(WaitsForSnapshots(document), test_case.is_anchored);
    document.RunFrame();
    EXPECT_EQ(layouts, 1);

    layouts = 0;
    document.SetStyle(u"p", u"width: 7px");
    EXPECT_EQ(WaitsForSnapshots(document), test_case.is_anchored);
    document.RunFrame();
    EXPECT_EQ(layouts, 1);
  }
}

TEST(AnchorPositionScrollTest, PhysicalRange) {
  // The inline axis from -1 to 2, the block axis from -3 on.
  const LogicalScrollRange range = {.inline_min = LayoutUnit(-1),
                                    .inline_max = LayoutUnit(2),
                                    .block_min = LayoutUnit(-3)};
  const auto to_text = [&range](WritingMode writing_mode,
                                TextDirection direction) {
    const auto bound = [](const std::optional<LayoutUnit>& value) {
      return value ? base::NumberToString(value->ToInt()) : "none";
    };
    const PhysicalScrollRange physical =
        range.ToPhysical(WritingDirectionMode(writing_mode, direction));
    return base::StrCat({bound(physical.x_min), " to ", bound(physical.x_max),
                         ", ", bound(physical.y_min), " to ",
                         bound(physical.y_max)});
  };
  EXPECT_EQ(to_text(WritingMode::kHorizontalTb, TextDirection::kLtr),
            "-1 to 2, -3 to none");
  EXPECT_EQ(to_text(WritingMode::kHorizontalTb, TextDirection::kRtl),
            "-2 to 1, -3 to none");
  EXPECT_EQ(to_text(WritingMode::kVerticalLr, TextDirection::kLtr),
            "-3 to none, -1 to 2");
  EXPECT_EQ(to_text(WritingMode::kVerticalLr, TextDirection::kRtl),
            "-3 to none, -2 to 1");
  EXPECT_EQ(to_text(WritingMode::kVerticalRl, TextDirection::kLtr),
            "none to 3, -1 to 2");
  EXPECT_EQ(to_text(WritingMode::kSidewaysLr, TextDirection::kLtr),
            "-3 to none, -2 to 1");
}

}  // namespace

}  // namespace mitto
