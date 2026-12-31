// Copyright 2015 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Where boxes paint: Blink's cases of the visual overflow of boxes that need no
// font, and ours of what is worked out only when something asks.
//
// Upstream: third_party/blink/renderer/core/layout/layout_block_test.cc
// Upstream: third_party/blink/renderer/core/layout/layout_box_test.cc
// Upstream: third_party/blink/renderer/core/layout/physical_box_fragment_test.cc
// Upstream: third_party/blink/renderer/core/layout/table/layout_table_section_test.cc
// Upstream: third_party/blink/renderer/core/layout/visual_rect_mapping_test.cc

#include "mitto/layout/ink_overflow.h"

#include <optional>
#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/frame_places.h"
#include "mitto/dom/intersection_geometry.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_box_model_object.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/paint_properties.h"
#include "mitto/test/dom/shown_document.h"
#include "mitto/test/unit_test.h"
#include "ui/gfx/geometry/rect_f.h"

namespace mitto {

namespace {

// "x,y widthxheight".
std::string ToText(const PhysicalRect& rect) {
  return gfx::RectF(rect).ToString();
}

std::string ToText(float x, float y, float width, float height) {
  return gfx::RectF(x, y, width, height).ToString();
}

const LayoutBox& BoxOf(const ShownDocument& document, std::u16string_view id) {
  (*document).UpdateStyleAndLayout();
  return To<LayoutBox>(*document.ById(id).GetLayoutObject());
}

std::string VisualOverflowOf(const ShownDocument& document,
                             std::u16string_view id) {
  InkOverflow ink_overflow;
  return ToText(ink_overflow.VisualOverflowRect(BoxOf(document, id)));
}

std::string InkOverflowOfFragment(const ShownDocument& document,
                                  std::u16string_view id,
                                  size_t index) {
  InkOverflow ink_overflow;
  return ToText(ink_overflow.InkOverflowRect(
      *BoxOf(document, id).GetPhysicalFragment(index)));
}

}  // namespace

TEST(InkOverflowTest, VisualOverflowRectWithBlockChild) {
  const ShownDocument document(
      uR"HTML(
    <div id='target' style='width: 100px; height: 100px; baground: blue'>
      <div style='width: 300px; height: 300px; background: green'></div>
    </div>
  )HTML");
  EXPECT_EQ(VisualOverflowOf(document, u"target"), ToText(0, 0, 300, 300));
}

TEST(InkOverflowTest, VisualOverflowRectWithLegacyChild) {
  const ShownDocument document(
      uR"HTML(
    <div id='target' style='width: 100px; height: 100px; baground: blue'>
      <svg height='300' width='300' style='display: block'></svg>
    </div>
  )HTML");
  EXPECT_EQ(VisualOverflowOf(document, u"target"), ToText(0, 0, 300, 300));
}

TEST(InkOverflowTest, VisualOverflowRectWithMask) {
  const ShownDocument document(
      uR"HTML(
    <div id='target' style='-webkit-mask-image: url(#a);
         width: 100px; height: 100px; baground: blue'>
      <div style='width: 300px; height: 300px; background: green'></div>
    </div>
  )HTML");
  EXPECT_EQ(VisualOverflowOf(document, u"target"), ToText(0, 0, 100, 100));
}

TEST(InkOverflowTest, VisualOverflowRectWithMaskAndOverflowHidden) {
  const ShownDocument document(
      uR"HTML(
    <div id='target' style='-webkit-mask-image: url(#a); overflow: hidden;
         width: 100px; height: 100px; background: blue'>
      <div style='width: 300px; height: 300px; background: green'></div>
    </div>
  )HTML");
  EXPECT_EQ(VisualOverflowOf(document, u"target"), ToText(0, 0, 100, 100));
}

TEST(InkOverflowTest, VisualOverflowRectWithMaskWithOutset) {
  const ShownDocument document(
      uR"HTML(
    <div id='target' style='-webkit-mask-box-image-source: url(#a);
    -webkit-mask-box-image-outset: 10px 20px;
         width: 100px; height: 100px; background: blue'>
      <div style='width: 300px; height: 300px; background: green'></div>
    </div>
  )HTML");
  EXPECT_EQ(VisualOverflowOf(document, u"target"), ToText(-20, -10, 140, 120));
}

TEST(InkOverflowTest, VisualOverflowRectWithMaskWithOutsetAndOverflowHidden) {
  const ShownDocument document(
      uR"HTML(
    <div id='target' style='-webkit-mask-box-image-source: url(#a);
    -webkit-mask-box-image-outset: 10px 20px; overflow: hidden;
         width: 100px; height: 100px; background: blue'>
      <div style='width: 300px; height: 300px; background: green'></div>
    </div>
  )HTML");
  EXPECT_EQ(VisualOverflowOf(document, u"target"), ToText(-20, -10, 140, 120));
}

TEST(InkOverflowTest, VisualOverflowRectOverflowHidden) {
  const ShownDocument document(
      uR"HTML(
    <div id='target' style='overflow: hidden;
         width: 100px; height: 100px; background: blue'>
      <div style='width: 300px; height: 300px; background: green'></div>
    </div>
  )HTML");
  EXPECT_EQ(VisualOverflowOf(document, u"target"), ToText(0, 0, 100, 100));
}

TEST(InkOverflowTest, VisualOverflowRectOverflowClip) {
  const ShownDocument document(
      uR"HTML(
    <style>
      .parent { width: 100px; height: 50px; }
      .child { width: 300px; height: 300px; }
    </style>
    <div id="clip" style="overflow: clip" class="parent">
      <div class="child"></div>
    </div>
    <div id="clip-x" style="overflow-x: clip" class="parent">
      <div class="child"></div>
    </div>
    <div id="clip-y" style="overflow-y: clip" class="parent">
      <div class="child"></div>
    </div>
  )HTML");
  EXPECT_EQ(VisualOverflowOf(document, u"clip"), ToText(0, 0, 100, 50));
  EXPECT_EQ(VisualOverflowOf(document, u"clip-x"), ToText(0, 0, 100, 300));
  EXPECT_EQ(VisualOverflowOf(document, u"clip-y"), ToText(0, 0, 300, 50));
}

TEST(InkOverflowTest, VisualOverflowRectWithOverflowClipMargin) {
  const ShownDocument document(
      uR"HTML(
    <style>
      .parent { width: 100px; height: 50px; overflow: clip; }
      .parent2 { width: 100px; height: 50px; contain: paint; }
      .child { width: 110px; height: 55px; }
    </style>
    <div id="clip1" style="overflow-clip-margin: 4px" class="parent">
      <div class="child"></div>
    </div>
    <div id="clip2" style="overflow-clip-margin: 11px" class="parent">
      <div class="child"></div>
    </div>
    <div id="clip3" style="overflow-clip-margin: 11px" class="parent2">
      <div class="child"></div>
    </div>
  )HTML");
  EXPECT_EQ(VisualOverflowOf(document, u"clip1"), ToText(0, 0, 104, 54));
  EXPECT_EQ(VisualOverflowOf(document, u"clip2"), ToText(0, 0, 110, 55));
  EXPECT_EQ(VisualOverflowOf(document, u"clip3"), ToText(0, 0, 110, 55));
}

TEST(InkOverflowTest, ContentsVisualOverflowPropagation) {
  const ShownDocument document(
      uR"HTML(
    <style>
      div { width: 100px; height: 100px }
    </style>
    <div id='a'>
      <div style='height: 50px'></div>
      <div id='b' style='writing-mode: vertical-rl; margin-left: 60px'>
        <div style='width: 30px'></div>
        <div id='c' style='margin-top: 40px'>
          <div style='width: 10px'></div>
          <div style='margin-top: 20px; margin-left: 10px'></div>
        </div>
        <div id='d' style='writing-mode: vertical-lr; margin-top: 40px'>
          <div style='width: 10px'></div>
          <div style='margin-top: 20px'></div>
        </div>
      </div>
    </div>
  )HTML");
  EXPECT_EQ(VisualOverflowOf(document, u"c"), ToText(-10, 0, 110, 120));
  EXPECT_EQ(VisualOverflowOf(document, u"d"), ToText(0, 0, 110, 120));
  EXPECT_EQ(VisualOverflowOf(document, u"b"), ToText(-130, 0, 230, 160));
  EXPECT_EQ(VisualOverflowOf(document, u"a"), ToText(-70, 0, 230, 210));
}

TEST(InkOverflowTest, VisualOverflowRectIncludingFilters) {
  const ShownDocument document(
      uR"HTML(
    <div style="zoom: 2">
      <div id="target" style="filter: blur(2px); width: 100px; height: 100px">
        <!-- An overflowing self-painting child -->
        <div style="position: relative; height: 200px"></div>
      </div>
    </div>
  )HTML");
  InkOverflow ink_overflow;
  // 12: blur(2) * blur-extent-ratio(3) * zoom(2)
  EXPECT_EQ(ToText(ink_overflow.VisualOverflowRectIncludingFilters(
                BoxOf(document, u"target"))),
            ToText(-12, -12, 224, 424));
}

// The default font size of Blink's tests is 0, so that the line is as high as
// its image.
TEST(InkOverflowTest, NestedInlineVisualOverflow) {
  const ShownDocument document(
      uR"HTML(
    <div id="target" style="width: 0; height: 0; font-size: 0">
      <span style="font-size: 10px/10px">
        <img style="margin-left: -15px; width: 40px; height: 40px">
      </span>
    </div>
  )HTML");
  EXPECT_EQ(VisualOverflowOf(document, u"target"), ToText(-15, 0, 40, 40));
}

TEST(InkOverflowTest, NestedInlineVisualOverflowVerticalRL) {
  const ShownDocument document(
      uR"HTML(
    <div style="width: 100px; writing-mode: vertical-rl">
      <div id="target" style="width: 0; height: 0; font-size: 0">
        <span style="font-size: 10px/10px">
          <img style="margin-right: -15px; width: 40px; height: 40px">
        </span>
      </div>
    </div>
  )HTML");
  EXPECT_EQ(VisualOverflowOf(document, u"target"), ToText(-25, 0, 40, 40));
}

TEST(InkOverflowTest, VisualOverflowWithCollapsedBorders) {
  const ShownDocument document(
      uR"HTML(
    <style>
      table { border-collapse: collapse }
      td { border: 0px solid blue; padding: 0 }
      div { width: 100px; height: 100px }
    </style>
    <table>
      <tbody id='section'>
        <tr>
          <td style='border-bottom-width: 10px;
              outline: 3px solid blue'><div></div></td>
          <td style='border-width: 3px 15px'><div></div></td>
        </tr>
        <tr style='outline: 8px solid green'><td><div></div></td></tr>
      </tbody>
    </table>
  )HTML");
  // The section's visual overflow covers self visual overflow and visual
  // overflows rows.
  PhysicalRect expected_visual_overflow =
      PhysicalBorderBoxRect(BoxOf(document, u"section"));
  expected_visual_overflow.ExpandEdges(LayoutUnit(3), LayoutUnit(8),
                                       LayoutUnit(8), LayoutUnit(8));
  EXPECT_EQ(VisualOverflowOf(document, u"section"),
            ToText(expected_visual_overflow));
}

TEST(InkOverflowTest, OverflowClipMarginVisualBox) {
  const ShownDocument document(
      uR"HTML(
    <style>
      body {
        width: 200px;
        height: 50px;
        column-count: 2;
      }

      .container {
        width: 50px;
        height: 50px;
        border: 5px solid grey;
        padding: 5px;
        overflow: clip;
        overflow-clip-margin: content-box 15px;
      }

      .content {
        width: 100px;
        height: 200px;
      }
    </style>
    <div class="container" id="test">
      <div class="content" style="background:blue"></div>
    </div>
  )HTML");
  ASSERT_EQ(BoxOf(document, u"test").PhysicalFragmentCount(), 2u);
  EXPECT_EQ(InkOverflowOfFragment(document, u"test", 0), ToText(0, 0, 75, 35));
  EXPECT_EQ(InkOverflowOfFragment(document, u"test", 1), ToText(0, 0, 75, 40));

  document.SetStyle(u"test", u"overflow-clip-margin: padding-box 15px");
  EXPECT_EQ(InkOverflowOfFragment(document, u"test", 0), ToText(0, 0, 80, 35));
  EXPECT_EQ(InkOverflowOfFragment(document, u"test", 1), ToText(0, 0, 80, 45));

  document.SetStyle(u"test", u"overflow-clip-margin: border-box 15px");
  EXPECT_EQ(InkOverflowOfFragment(document, u"test", 0), ToText(0, 0, 85, 35));
  EXPECT_EQ(InkOverflowOfFragment(document, u"test", 1), ToText(0, 0, 85, 50));
}

// VisualRectMappingTest.IgnoreFilters.
TEST(InkOverflowTest, FiltersOnTheWayToAnAncestorWidenARect) {
  const ShownDocument document(
      uR"HTML(
    <div id="parent">
      <div id="filter" style="filter: blur(1px)">
        <div id="child"></div>
      </div>
    </div>
  )HTML");
  const auto map = [&document](std::u16string_view id,
                               std::u16string_view ancestor,
                               bool respects_filters) {
    InkOverflow ink_overflow;
    PaintProperties properties;
    gfx::RectF rect(0, 0, 50, 50);
    EXPECT_TRUE(properties.MapToVisualRectInAncestorSpace(
        BoxOf(document, id), BoxOf(document, ancestor), rect, {},
        respects_filters ? &ink_overflow : nullptr));
    return rect.ToString();
  };
  EXPECT_EQ(map(u"child", u"filter", true), ToText(0, 0, 50, 50));
  EXPECT_EQ(map(u"child", u"filter", false), ToText(0, 0, 50, 50));
  EXPECT_EQ(map(u"child", u"parent", true), ToText(-3, -3, 56, 56));
  EXPECT_EQ(map(u"child", u"parent", false), ToText(0, 0, 50, 50));
  EXPECT_EQ(map(u"filter", u"parent", true), ToText(-3, -3, 56, 56));
  EXPECT_EQ(map(u"filter", u"parent", false), ToText(0, 0, 50, 50));
}

// Blink takes a blur's kernel for what a box paints, but three standard
// deviations for where in the page that shows, and there in whole pixels.
TEST(InkOverflowTest, AFilterGoesFurtherForTheCompositor) {
  const ShownDocument document(
      uR"HTML(
    <div style="zoom: 2">
      <div id="blur" style="filter: blur(5px); width: 25px; height: 25px"></div>
      <svg>
        <rect id="shape" width="50" height="50"
              style="filter: drop-shadow(0 -10.5px red)" />
      </svg>
    </div>
  )HTML");
  InkOverflow ink_overflow;
  const LayoutBox& blur = BoxOf(document, u"blur");
  EXPECT_EQ(ToText(ink_overflow.VisualOverflowRectIncludingFilters(blur)),
            ToText(-28.5, -28.5, 107, 107));
  const gfx::RectF rect(0, 0, 50, 50);
  EXPECT_EQ(ink_overflow.MapRectInEffect(blur, rect).ToString(),
            ToText(-30, -30, 110, 110));
  // In the units of the svg, and with an offset rounded down.
  EXPECT_EQ(
      ink_overflow
          .MapRectInEffect(*document.ById(u"shape").GetLayoutObject(), rect)
          .ToString(),
      ToText(0, -11, 50, 61));
}

TEST(InkOverflowTest, AVeryLargeBlurFillsTheRegionOfItsFilter) {
  const ShownDocument document(
      uR"HTML(
    <svg width="0" height="0">
      <filter id="blur" x="-1" y="-1" width="3" height="3">
        <feGaussianBlur stdDeviation="1e30" />
      </filter>
      <filter id="shadow" x="-1" y="-1" width="3" height="3">
        <feDropShadow stdDeviation="1e30" dx="0" dy="0" />
      </filter>
    </svg>
    <div id="target" style="width: 50px; height: 50px"></div>
  )HTML");
  for (const std::u16string_view filter :
       {u"filter: url(#blur); width: 50px; height: 50px",
        u"filter: url(#shadow); width: 50px; height: 50px"}) {
    document.SetStyle(u"target", filter);
    const LayoutBox& target = BoxOf(document, u"target");
    InkOverflow ink_overflow;
    EXPECT_EQ(ToText(ink_overflow.VisualOverflowRectIncludingFilters(target)),
              ToText(-50, -50, 150, 150));
    EXPECT_EQ(ink_overflow.MapRectInEffect(target, gfx::RectF(0, 0, 50, 50))
                  .ToString(),
              ToText(-50, -50, 150, 150));
  }
}

TEST(InkOverflowTest, ABoxInAForeignObjectHasFilters) {
  const ShownDocument document(
      uR"HTML(
    <svg>
      <foreignObject id="around" width="100" height="100"
                     style="filter: blur(10px)">
        <div id="target" style="filter: blur(10px); width: 50px; height: 50px">
        </div>
      </foreignObject>
    </svg>
  )HTML");
  InkOverflow ink_overflow;
  const LayoutBox& target = BoxOf(document, u"target");
  EXPECT_EQ(ToText(ink_overflow.VisualOverflowRectIncludingFilters(target)),
            ToText(-28.5, -28.5, 107, 107));
  const gfx::RectF rect(0, 0, 50, 50);
  EXPECT_EQ(ink_overflow.MapRectInEffect(target, rect).ToString(),
            ToText(-30, -30, 110, 110));
  EXPECT_EQ(
      ink_overflow.MapRectInEffect(BoxOf(document, u"around"), rect).ToString(),
      ToText(-30, -30, 110, 110));
}

// The percentages of a filter's region are of the svg around the element there,
// and not of its own box.
TEST(InkOverflowTest, AForeignObjectGivesItsFilterNoViewport) {
  const ShownDocument document(
      uR"HTML(
    <svg width="200" height="150">
      <filter id="fill" filterUnits="userSpaceOnUse" x="0" y="0" width="100%"
              height="100%">
        <feFlood />
      </filter>
      <foreignObject id="target" width="50" height="50"
                     style="filter: url(#fill)"></foreignObject>
    </svg>
    <div id="box" style="filter: url(#fill); width: 50px; height: 50px"></div>
  )HTML");
  InkOverflow ink_overflow;
  EXPECT_EQ(ToText(ink_overflow.VisualOverflowRectIncludingFilters(
                BoxOf(document, u"target"))),
            ToText(0, 0, 200, 150));
  EXPECT_EQ(ToText(ink_overflow.VisualOverflowRectIncludingFilters(
                BoxOf(document, u"box"))),
            ToText(0, 0, 50, 50));
}

// A page pays for it only where an observer tracks visibility.
TEST(InkOverflowTest, AnIntersectionAsksForItOnlyToFindOutTheVisibility) {
  const ShownDocument document(
      uR"HTML(
    <div id="target" style="width: 50px; height: 50px"></div>
    <div style="width: 50px; height: 50px; box-shadow: 0 0 9px red"></div>
  )HTML");
  (*document).UpdateStyleAndLayout();
  const auto fragments_asked_for = [&document](
                                       IntersectionGeometry::Flags flags) {
    InkOverflow ink_overflow;
    PaintProperties properties;
    FramePlaces places(ink_overflow, properties);
    std::optional<IntersectionGeometry::RootGeometry> root_geometry;
    const IntersectionGeometry geometry(
        /*root=*/nullptr, document.ById(u"target"), /*root_margin=*/{}, {0.5f},
        /*target_margin=*/{}, /*scroll_margin=*/{}, flags, root_geometry,
        places);
    EXPECT_TRUE(geometry.IsIntersecting());
    return ink_overflow.size();
  };
  using Flag = IntersectionGeometry::Flag;
  EXPECT_EQ(fragments_asked_for({}), 0u);
  EXPECT_EQ(fragments_asked_for({Flag::kRespectFilters}), 0u);
  EXPECT_NE(fragments_asked_for({Flag::kShouldComputeVisibility}), 0u);
}

}  // namespace mitto
