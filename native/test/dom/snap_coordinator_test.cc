// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What a snap container and its areas are after a layout: the rects, and which
// boxes the areas are. Where a script's scrolls end is the Page tests'.
//
// Upstream: third_party/blink/renderer/core/page/scrolling/snap_coordinator_test.cc

#include "mitto/layout/snap_coordinator.h"

#include <string>
#include <string_view>
#include <vector>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/scroll_snap_data.h"
#include "mitto/layout/scrollable_area.h"
#include "mitto/layout/snap_container.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/style_scroll_types.h"
#include "mitto/test/dom/boxed_document.h"
#include "mitto/test/unit_test.h"
#include "ui/gfx/geometry/rect_conversions.h"
#include "ui/gfx/geometry/rect_f.h"

namespace mitto {

namespace {

class SnappingDocument : public BoxedDocument {
 public:
  using BoxedDocument::BoxedDocument;

  void Layout() const {
    Update();
    GetBoxTree().Layout(PhysicalSize(LayoutUnit(800), LayoutUnit(600)));
    snap_coordinator::UpdateSnapContainers(View());
  }

  // What the box of `id` has been found to be, or null.
  const SnapContainerData* Data(std::u16string_view id) const {
    const auto* const box = To<LayoutBox>(ById(id).GetLayoutObject());
    const ScrollableArea* const area = box->GetScrollableArea();
    const SnapContainer* const container =
        area ? area->GetSnapContainer() : nullptr;
    return container ? &container->Data() : nullptr;
  }

  // Which of #a to #d are areas of `id`, such as "a b", or "none" for one that
  // is no snap container.
  std::string Areas(std::u16string_view id) const {
    const SnapContainerData* const data = Data(id);
    if (!data) {
      return "none";
    }
    std::string areas;
    for (const SnapAreaData& area : data->areas()) {
      for (const std::u16string_view name : {u"a", u"b", u"c", u"d"}) {
        Element* const element = (**this).GetElementById(std::u16string(name));
        if (element && element->SnapAreaId() == area.id) {
          base::StrAppend(&areas,
                          {areas.empty() ? "" : " ", base::UTF16ToUTF8(name)});
        }
      }
    }
    return areas;
  }
};

std::string ToText(const gfx::RectF& rect) {
  return gfx::ToEnclosingRect(rect).ToString();
}

constexpr std::u16string_view kOneArea =
    u"<!doctype html><style>"
    u"#s { width: 140px; height: 160px; scroll-snap-type: both mandatory;"
    u" scroll-padding: 10px; overflow: hidden }"
    u"#room { width: 500px; height: 500px }"
    u"#a { position: relative; top: 200px; left: 200px; width: 100px;"
    u" height: 100px; scroll-margin: 8px }</style>"
    u"<div id=s><div id=room><div id=a></div></div></div>";

// The rects of the snapport of a scroller with `scroller_style` and of its one
// area, which has `area_style`.
std::string RectsOf(std::u16string_view area_style,
                    std::u16string_view scroller_style = u"") {
  const SnappingDocument document(kOneArea);
  document.SetStyle(u"a", area_style);
  document.SetStyle(u"s", scroller_style);
  document.Layout();
  const SnapContainerData* const data = document.Data(u"s");
  if (!data || data->areas().size() != 1) {
    return "no area";
  }
  return base::StrCat(
      {ToText(data->rect()), " and ", ToText(data->areas()[0].rect)});
}

TEST(SnapCoordinatorTest, Rects) {
  EXPECT_EQ(RectsOf(u"scroll-snap-align: start"),
            "10,10 120x140 and 192,192 116x116");
  // rect.x = scroller.border + scroller.padding + area.left + area.margin
  //          - area.scroll-margin
  // rect.width = area.width +
  //              2 * (area.padding + area.border + area.scroll-margin)
  EXPECT_EQ(RectsOf(u"scroll-snap-align: start; margin: 2px;"
                    u"border: 9px solid; padding: 5px",
                    u"margin: 3px; border: 10px solid; padding: 4px"),
            "20,20 128x148 and 208,208 144x144");
  EXPECT_EQ(RectsOf(u"scroll-snap-align: start; scroll-margin: -8px"),
            "10,10 120x140 and 208,208 84x84");
  EXPECT_EQ(RectsOf(u"scroll-snap-align: center;"
                    u"scroll-margin: 2px 4px 6px 8px",
                    u"scroll-padding: 10px 12px 14px 16px"),
            "16,10 112x136 and 192,198 112x108");
  // The area is scaled from center, so it pushes the area's top-left corner to
  // (50, 50).
  EXPECT_EQ(RectsOf(u"scroll-snap-align: end; transform: scale(4, 4)"),
            "10,10 120x140 and 42,42 416x416");
}

TEST(SnapCoordinatorTest, VerticalRl) {
  const SnappingDocument document(kOneArea);
  document.SetStyle(u"a", u"scroll-snap-align: start; left: -200px");
  document.SetStyle(u"s", u"writing-mode: vertical-rl");
  document.Layout();
  const SnapContainerData* const data = document.Data(u"s");
  ASSERT_TRUE(data);
  ASSERT_EQ(data->areas().size(), 1u);
  EXPECT_EQ(ToText(data->rect()), "10,10 120x140");
  const SnapAreaData& area = data->areas()[0];
  EXPECT_EQ(ToText(area.rect), "192,192 116x116");
  // Under vertical-rl writing mode, 'start' should align to the right and 'end'
  // should align to the left.
  EXPECT_TRUE(area.align.inline_ == SnapAlignment::kEnd);
  EXPECT_TRUE(area.align.block == SnapAlignment::kStart);
}

// The rects are the same wherever the scroller is.
TEST(SnapCoordinatorTest, ScrolledRects) {
  const SnappingDocument document(kOneArea);
  document.Layout();
  LayoutBox& scroller = *To<LayoutBox>(document.ById(u"s").GetLayoutObject());
  EXPECT_TRUE(scroller.EnsureScrollableArea().SetProgrammaticScrollOffset(
      ScrollOffset(20, 20), ScrollBehavior::kInstant));
  document.SetStyle(u"a", u"scroll-snap-align: start");
  document.Layout();
  const SnapContainerData* const data = document.Data(u"s");
  ASSERT_TRUE(data);
  EXPECT_EQ(ToText(data->rect()), "10,10 120x140");
  EXPECT_EQ(ToText(data->areas()[0].rect), "192,192 116x116");
  // The layout has the scroller snap.
  EXPECT_EQ(scroller.GetScrollableArea()->GetScrollOffset().ToString(),
            ScrollOffset(182, 182).ToString());
}

TEST(SnapCoordinatorTest, AreasInOneAnother) {
  const SnappingDocument document(
      u"<!doctype html><style>div { padding: 100px }"
      u"#s { overflow: hidden; scroll-snap-type: both mandatory; width: 200px;"
      u" height: 200px } #a, #b, #d { scroll-snap-align: start }"
      u"#c { scroll-snap-align: none start }</style>"
      u"<div id=s><div id=a><div id=b></div><div id=c><div id=d></div></div>"
      u"</div></div>");
  document.Layout();
  EXPECT_EQ(document.Areas(u"s"), "a b c d");
  std::string offsets;
  for (const SnapAreaData& area : document.Data(u"s")->areas()) {
    offsets += base::NumberToString(area.parent_offset);
  }
  EXPECT_EQ(offsets, "0121");
}

TEST(SnapCoordinatorTest, ContainerOfAnArea) {
  const SnappingDocument document(
      u"<!doctype html><style>"
      u"div { scroll-snap-align: start; min-height: 10px }"
      u"#s { overflow: hidden; scroll-snap-type: both mandatory }</style>"
      u"<div id=s><div id=a></div><div id=o><div id=b></div></div>"
      u"<div id=c style='position: fixed'></div></div>");
  document.Layout();
  // A fixed one is the viewport's, which does not snap.
  EXPECT_EQ(document.Areas(u"s"), "a b");

  // The nearest scroll container takes an area, though it does not snap.
  document.SetStyle(u"o", u"overflow: hidden");
  document.Layout();
  EXPECT_EQ(document.Areas(u"s"), "a");
  EXPECT_EQ(document.Areas(u"o"), "none");

  // One that does not scroll any more has none, and gets them back.
  document.SetStyle(u"s", u"overflow: visible");
  document.Layout();
  EXPECT_EQ(document.Areas(u"s"), "none");
  document.SetStyle(u"s", u"");
  document.Layout();
  EXPECT_EQ(document.Areas(u"s"), "a");
}

TEST(SnapCoordinatorTest, LastTypeThatGoes) {
  const SnappingDocument document(kOneArea);
  document.Update();
  EXPECT_TRUE(snap_coordinator::HasScrollSnapping(document.View()));
  document.SetStyle(u"a", u"scroll-snap-align: start");
  document.Layout();
  EXPECT_EQ(document.Areas(u"s"), "a");

  // It takes one more layout for the container to be none.
  document.SetStyle(u"s", u"scroll-snap-type: none");
  document.Update();
  EXPECT_TRUE(snap_coordinator::HasScrollSnapping(document.View()));
  document.Layout();
  EXPECT_EQ(document.Areas(u"s"), "none");
  EXPECT_FALSE(snap_coordinator::HasScrollSnapping(document.View()));
}

TEST(SnapCoordinatorTest, AreaThatItIsSnappedTo) {
  const SnappingDocument document(
      u"<!doctype html><style>"
      u"#s { width: 140px; height: 160px; overflow: hidden;"
      u" scroll-snap-type: both mandatory; position: relative }"
      u"#room { width: 900px; height: 900px }"
      u"#a, #b { position: absolute; left: 200px; top: 200px; width: 100px;"
      u" height: 100px } #b { left: 400px; top: 400px }</style>"
      u"<div id=s><div id=room></div><div id=a></div><div id=b></div></div>");
  document.SetStyle(u"a", u"scroll-snap-align: start");
  document.Layout();
  const SnapAreaId id = document.ById(u"a").SnapAreaId();
  const TargetSnapAreaIds snapped = {.x = id, .y = id};
  EXPECT_TRUE(document.Data(u"s")->target_ids() == snapped);

  // Adding another snap area should not affect the current snapped target.
  document.SetStyle(u"b", u"scroll-snap-align: start");
  document.Layout();
  EXPECT_EQ(document.Areas(u"s"), "a b");
  EXPECT_TRUE(document.Data(u"s")->target_ids() == snapped);

  // Removing a snap area should also remove it as the target snap area.
  document.SetStyle(u"b", u"");
  document.SetStyle(u"a", u"");
  document.Layout();
  EXPECT_EQ(document.Areas(u"s"), "");
  EXPECT_TRUE(document.Data(u"s")->target_ids() == TargetSnapAreaIds());
}

}  // namespace

}  // namespace mitto
