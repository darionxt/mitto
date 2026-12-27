// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Of Blink's tests, those of a pinch zoom, a scrollbar, printing, find-in-page
// and foreignObject are not here, as nothing that they test is.
//
// Upstream: third_party/blink/renderer/core/layout/scroll_anchor_test.cc

#include "mitto/layout/scroll_anchor.h"

#include <string>
#include <string_view>
#include <utility>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/frame_scrolling.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/scrollable_area.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/test/dom/boxed_document.h"
#include "mitto/test/dom/shown_document.h"
#include "mitto/test/unit_test.h"
#include "ui/gfx/geometry/rect_f.h"

namespace mitto {

namespace {

std::string ToText(const ScrollOffset& offset) {
  return base::StrCat({base::NumberToString(offset.x()), ",",
                       base::NumberToString(offset.y())});
}

// A document in a viewport of 800 by 600.
class AnchoredDocument : public BoxedDocument {
 public:
  explicit AnchoredDocument(std::u16string_view markup,
                            std::u16string_view doctype = u"<!doctype html>")
      : BoxedDocument(base::StrCat({doctype, markup})) {
    Layout();
  }

  void Layout() const {
    Update();
    GetBoxTree().Layout(PhysicalSize(LayoutUnit(800), LayoutUnit(600)));
    (**this).EnsureFrameScrolling().PerformScrollAnchoringAdjustments();
  }

  ScrollableArea& Viewport() const { return View().EnsureScrollableArea(); }
  ScrollableArea& Scroller(std::u16string_view id) const {
    return To<LayoutBox>(ById(id).GetLayoutObject())->EnsureScrollableArea();
  }

  // A script's scroll by `delta`, and where that leaves `area`.
  static std::string ScrollBy(ScrollableArea& area, const ScrollOffset& delta) {
    area.SetProgrammaticScrollOffset(area.GetScrollOffset() + delta,
                                     ScrollBehavior::kInstant);
    return ToText(area.GetScrollOffset());
  }
  std::string ScrollBy(float x, float y) const {
    return ScrollBy(Viewport(), ScrollOffset(x, y));
  }

  // Where the viewport is after a layout with `style` on the element `id`.
  std::string OffsetWith(std::u16string_view id,
                         std::u16string_view style) const {
    SetStyle(id, style);
    Layout();
    return ToText(Viewport().GetScrollOffset());
  }

  // Whether the anchor of `area` is the box of `id`.
  bool IsAnchor(std::u16string_view id, const ScrollableArea& area) const {
    return area.GetScrollAnchor() && ById(id).GetLayoutObject() &&
           area.GetScrollAnchor()->AnchorObject() == ById(id).GetLayoutObject();
  }

  // What a history entry keeps of the viewport's anchor, such as
  // "#a>p at 0,-20", or "none".
  std::string Serialized() const {
    const SerializedAnchor anchor =
        Viewport().EnsureScrollAnchor().GetSerializedAnchor();
    return anchor.IsValid() ? base::StrCat({base::UTF16ToUTF8(anchor.selector),
                                            " at ", ToText(anchor.offset)})
                            : "none";
  }

  // Where the viewport goes for what an entry keeps, or "none".
  std::string Restore(std::u16string_view selector,
                      const ScrollOffset& offset) const {
    return Viewport().RestoreScrollAnchor(
               SerializedAnchor(std::u16string(selector), offset))
               ? ToText(Viewport().GetScrollOffset())
               : "none";
  }
};

TEST(ScrollAnchorTest, NoneWhereNothingHasScrolled) {
  const AnchoredDocument document(
      u"<style>#s { height: 100px; overflow: hidden }"
      u"div div { height: 300px }</style>"
      u"<div id=s><div id=a></div><div id=b></div></div>");
  LayoutBox& scroller = *To<LayoutBox>(document.ById(u"s").GetLayoutObject());
  document.SetStyle(u"a", u"height: 200px");
  document.Layout();
  EXPECT_FALSE(scroller.GetScrollableArea());
  EXPECT_FALSE(document.View().GetScrollableArea());

  // Nor where something asked for the offset, or scrolled along the lines.
  document.Scroller(u"s");
  document.SetStyle(u"b", u"width: 2000px");
  document.Layout();
  EXPECT_EQ(document.ScrollBy(document.Scroller(u"s"), ScrollOffset(50, 0)),
            "50,0");
  document.OffsetWith(u"a", u"height: 250px");
  EXPECT_FALSE(scroller.GetScrollableArea()->GetScrollAnchor());

  // One that comes back to the start keeps no anchor.
  document.ScrollBy(*scroller.GetScrollableArea(), ScrollOffset(0, 20));
  document.OffsetWith(u"a", u"height: 200px");
  EXPECT_TRUE(document.IsAnchor(u"a", *scroller.GetScrollableArea()));
  document.ScrollBy(*scroller.GetScrollableArea(), ScrollOffset(0, -20));
  document.OffsetWith(u"a", u"height: 250px");
  EXPECT_FALSE(scroller.GetScrollableArea()->GetScrollAnchor()->AnchorObject());
}

TEST(ScrollAnchorTest, AnotherZoomScalesTheOffset) {
  const AnchoredDocument document(
      u"<style>#s { height: 100px; overflow: hidden; overflow-anchor: none }"
      u"div div { height: 300px }</style>"
      u"<div id=s><div></div><div></div></div>");
  const ScrollableArea& scroller = document.Scroller(u"s");
  EXPECT_EQ(document.ScrollBy(document.Scroller(u"s"), ScrollOffset(0, 480)),
            "0,480");
  constexpr std::pair<std::u16string_view, std::string_view> kOffsets[] = {
      {u"zoom: 2", "0,960"},
      {u"zoom: 0.5", "0,240"},
      {u"", "0,480"},
      // The content reaches less far.
      {u"zoom: 2; height: 200px", "0,800"},
  };
  for (const auto& [style, offset] : kOffsets) {
    document.SetStyle(u"s", style);
    document.Layout();
    EXPECT_EQ(ToText(scroller.GetScrollOffset()), offset);
  }
}

// Whether a key's scroll still waits for its first frame.
enum class KeyScroll { kWaits, kRuns };

// Where a key's scroll of #s from 0,60 to 0,100 ends if the element `id` gets
// `style` meanwhile.
std::string EndOfKeyScroll(std::u16string_view id,
                           std::u16string_view style,
                           KeyScroll key_scroll) {
  ShownDocument document(
      u"<style>#s { height: 100px; overflow-y: auto; scrollbar-width: none }"
      u"#s div { height: 300px }</style>"
      u"<div id=s><div id=before style='height: 50px'></div><div id=a></div>"
      u"<div></div></div>");
  EXPECT_EQ(document.TopOf(u"a"), 50);
  ScrollableArea& area =
      To<LayoutBox>(document.ById(u"s").GetLayoutObject())
          ->EnsureScrollableArea();
  area.SetProgrammaticScrollOffset(ScrollOffset(0, 60),
                                   ScrollBehavior::kInstant);
  document.RunFrame();
  EXPECT_TRUE(area.UserScroll(ScrollGranularity::kScrollByLine,
                              ScrollDirectionPhysical::kScrollDown, {}));
  if (key_scroll == KeyScroll::kRuns) {
    document.RunFrame();
  }
  EXPECT_EQ(ToText(area.GetScrollOffset()), "0,60");
  document.SetStyle(id, style);
  document.RunFrame();
  const base::TimeTicks end = base::TimeTicks::Now() + base::Seconds(10);
  area.ApplyCompositorUpdate(end);
  area.ServiceScrollAnimations(end);
  return ToText(area.GetScrollOffset());
}

// A key's scroll goes on by as much as an anchor moves it, and ends where a
// zoom scales the offset.
TEST(ScrollAnchorTest, ScrollOfAKeyThatRuns) {
  for (const KeyScroll key_scroll : {KeyScroll::kWaits, KeyScroll::kRuns}) {
    SCOPED_TRACE(key_scroll == KeyScroll::kWaits ? "it waits" : "it runs");
    EXPECT_EQ(EndOfKeyScroll(u"a", u"color: red", key_scroll), "0,100");
    EXPECT_EQ(EndOfKeyScroll(u"before", u"height: 70px", key_scroll), "0,120");
    EXPECT_EQ(EndOfKeyScroll(u"s", u"zoom: 2; overflow-anchor: none",
                             key_scroll),
              "0,120");
  }
}

// A non-anchoring scroll on a scroller clears scroll anchors for all parent
// scrollers.
TEST(ScrollAnchorTest, ClearScrollAnchorsOnAncestors) {
  const AnchoredDocument document(
      u"<style>body { height: 1000px } div { height: 200px }"
      u"#scroller { height: 100px; width: 200px; overflow: scroll }</style>"
      u"<div id=changer>abc</div><div id=anchor>def</div>"
      u"<div id=scroller><div></div></div>");
  document.ScrollBy(0, 250);
  EXPECT_EQ(document.OffsetWith(u"changer", u"height: 300px"), "0,350");
  EXPECT_TRUE(document.IsAnchor(u"anchor", document.Viewport()));

  document.ScrollBy(document.Scroller(u"scroller"), ScrollOffset(0, 100));
  EXPECT_FALSE(document.Viewport().GetScrollAnchor()->AnchorObject());
}

TEST(ScrollAnchorTest, AncestorClearingWithSiblingReference) {
  const AnchoredDocument document(
      u"<style>.scroller { overflow: scroll; width: 400px; height: 400px }"
      u".space { width: 100px; height: 600px }</style>"
      u"<div id=s1 class=scroller><div id=anchor class=space></div></div>"
      u"<div id=s2 class=scroller><div class=space></div></div>");
  // Set non-zero scroll offsets for #s1 and #document
  document.ScrollBy(document.Scroller(u"s1"), ScrollOffset(0, 100));
  document.ScrollBy(0, 100);
  // This forces layout, during which both #s1 and #document will anchor to
  // #anchor. Then the scroll clears #s2 and #document.
  document.OffsetWith(u"anchor", u"height: 500px");
  EXPECT_TRUE(document.IsAnchor(u"anchor", document.Scroller(u"s1")));
  EXPECT_TRUE(document.IsAnchor(u"anchor", document.Viewport()));
  document.ScrollBy(document.Scroller(u"s2"), ScrollOffset(0, 100));
  EXPECT_TRUE(document.IsAnchor(u"anchor", document.Scroller(u"s1")));
  EXPECT_FALSE(document.Viewport().GetScrollAnchor()->AnchorObject());
  document.Remove(u"anchor");
  document.Layout();
}

TEST(ScrollAnchorTest, FractionalOffsetsAreRoundedBeforeComparing) {
  const AnchoredDocument document(
      u"<style>body { height: 1000px }</style>"
      u"<div id=block1 style='height: 50.4px'>abc</div>"
      u"<div id=block2 style='height: 100px'>def</div>");
  document.ScrollBy(0, 100);
  EXPECT_EQ(document.OffsetWith(u"block1", u"height: 50.6px"), "0,101");
}

TEST(ScrollAnchorTest, AvoidStickyAnchorWhichMovesWithScroll) {
  const AnchoredDocument document(
      u"<style>body { height: 1000px }</style>"
      u"<div id=block1 style='height: 50px'>abc</div>"
      u"<div id=block2 style='height: 100px; position: sticky; top: 0'>def"
      u"</div>");
  document.ScrollBy(0, 60);
  EXPECT_EQ(document.OffsetWith(u"block1", u"height: 100px"), "0,60");
}

TEST(ScrollAnchorTest, AnchorInScrollingDiv) {
  const AnchoredDocument document(
      u"<style>#scroller { overflow: scroll; width: 500px; height: 400px }"
      u"div { height: 100px } #block2 { overflow: hidden }"
      u"#space { height: 1000px }</style>"
      u"<div id=scroller><div id=space>"
      u"<div id=block1>abc</div><div id=block2>def</div></div></div>");
  ScrollableArea& scroller = document.Scroller(u"scroller");
  document.ScrollBy(scroller, ScrollOffset(0, 150));
  document.OffsetWith(u"block1", u"height: 200px");
  EXPECT_EQ(ToText(scroller.GetScrollOffset()), "0,250");
  EXPECT_TRUE(document.IsAnchor(u"block2", scroller));

  // The anchor object can be destroyed without affecting the scroll position.
  document.Remove(u"block2");
  document.Layout();
  EXPECT_EQ(ToText(scroller.GetScrollOffset()), "0,250");
}

TEST(ScrollAnchorTest, RemoveScrollerWithAnchorOfTwo) {
  const AnchoredDocument document(
      u"<style>body { height: 2000px }"
      u"#scroller { overflow: scroll; width: 500px; height: 400px }"
      u"#block1 { height: 100px; width: 100px; overflow: hidden }"
      u"#anchor { height: 1000px }</style><div id=changer1></div>"
      u"<div id=scroller><div id=changer2></div><div id=block1></div>"
      u"<div id=anchor></div></div>");
  ScrollableArea& scroller = document.Scroller(u"scroller");
  document.ScrollBy(scroller, ScrollOffset(0, 150));
  document.ScrollBy(0, 50);

  // In this layout pass both the inner and outer scroller will anchor to
  // #anchor.
  document.OffsetWith(u"changer1", u"height: 100px");
  document.OffsetWith(u"changer2", u"height: 100px");
  EXPECT_EQ(ToText(scroller.GetScrollOffset()), "0,250");
  EXPECT_TRUE(document.IsAnchor(u"anchor", scroller));
  EXPECT_TRUE(document.IsAnchor(u"anchor", document.Viewport()));

  // Test that the inner scroller can be destroyed without crashing.
  document.Remove(u"scroller");
  document.Layout();
}

constexpr std::u16string_view kFlexbox =
    u"<style>html { overflow: hidden }"
    u"body { position: absolute; display: flex; top: 0; bottom: 0; margin: 0 }"
    u"#scroller { overflow: auto } #spacer { width: 600px; height: 1200px }"
    u"#before { height: 50px } #anchor { width: 100px; height: 100px }</style>"
    u"<div id=scroller><div id=spacer>";

TEST(ScrollAnchorTest, FlexboxDelayedClampingAlsoDelaysAdjustment) {
  const AnchoredDocument document(base::StrCat(
      {kFlexbox, u"<div id=before></div><div id=anchor></div></div></div>"}));
  ScrollableArea& scroller = document.Scroller(u"scroller");
  document.ScrollBy(scroller, ScrollOffset(0, 100));
  document.OffsetWith(u"before", u"height: 100px");
  EXPECT_EQ(ToText(scroller.GetScrollOffset()), "0,150");
}

TEST(ScrollAnchorTest, FlexboxDelayedAdjustmentRespectsStyleChanges) {
  const AnchoredDocument document(base::StrCat(
      {kFlexbox,
       u"<div id=anchor style='position: relative; top: 50px'></div>"
       u"</div></div>"}));
  ScrollableArea& scroller = document.Scroller(u"scroller");
  document.ScrollBy(scroller, ScrollOffset(0, 100));
  document.OffsetWith(u"spacer", u"margin-top: 50px");
  EXPECT_EQ(ToText(scroller.GetScrollOffset()), "0,100");
}

// Blink lays nothing out for an inset, an `opacity` or a transform alone, so
// what such a change says of the box holds until something else lays it out.
TEST(ScrollAnchorTest, StyleOfTheAnchor) {
  // Where the viewport is once 40px more came before the anchor, from 0,130,
  // after a layout for a style of it that was `from` and is `to`, and one for
  // that of what is in it, if any.
  const auto offset_after = [](std::u16string_view from, std::u16string_view to,
                               std::u16string_view style_of_child = u"") {
    const AnchoredDocument document(
        u"<style>body { height: 3000px; margin: 0 }"
        u"#before, #anchor { height: 100px }</style>"
        u"<div id=before></div><div id=anchor><p id=p></p></div>");
    document.SetStyle(u"anchor", from);
    document.Layout();
    document.ScrollBy(0, 120);
    document.OffsetWith(u"before", u"height: 110px");
    document.OffsetWith(u"anchor", to);
    if (!style_of_child.empty()) {
      document.OffsetWith(u"p", style_of_child);
    }
    return document.OffsetWith(u"before", u"height: 150px");
  };
  EXPECT_EQ(offset_after(u"", u"color: red"), "0,170");
  EXPECT_EQ(offset_after(u"", u"padding-left: 1px"), "0,170");
  EXPECT_EQ(offset_after(u"", u"left: 1px"), "0,130");
  EXPECT_EQ(offset_after(u"", u"transform-origin: 0 0"), "0,130");
  EXPECT_EQ(offset_after(u"", u"left: 1px; padding-left: 1px"), "0,170");
  EXPECT_EQ(offset_after(u"", u"left: 1px", u"height: 5px"), "0,170");

  constexpr std::u16string_view kTransform = u"transform: translateX(1px)";
  EXPECT_EQ(offset_after(kTransform, u"transform: translateX(2px)"), "0,130");
  // A stacking context starts or ends.
  EXPECT_EQ(offset_after(u"", kTransform), "0,170");
  EXPECT_EQ(offset_after(kTransform, u""), "0,170");
  EXPECT_EQ(offset_after(u"opacity: 0.5",
                         u"opacity: 0.5; transform: translateX(1px)"),
            "0,130");
  // What is only painted, and what has the box laid out.
  constexpr std::u16string_view kPainted =
      u"transform: translateX(1px); z-index: 1; border-top: 1px solid red";
  EXPECT_EQ(offset_after(kPainted,
                         u"transform: translateX(2px); z-index: 2;"
                         u" border-top: 1px dashed blue; filter: blur(1px)"),
            "0,130");
  EXPECT_EQ(offset_after(kPainted,
                         u"transform: translateX(2px); z-index: 1;"
                         u" border-top: 2px solid red"),
            "0,170");
}

// A style of the anchor that Blink lays nothing out for, with something else
// that changes before the same layout.
TEST(ScrollAnchorTest, StyleOfTheAnchorWithAnotherChange) {
  constexpr std::u16string_view kLeft = u"left: 1px";
  constexpr std::u16string_view kOrigin = u"transform-origin: 0 0";
  // Where the viewport is once 40px more came before the anchor, from 0,130.
  // `around` is the style of the box around it and #after, and `anchor` its own
  // to which `to` comes as `id` gets `style`.
  const auto offset_after = [](std::u16string_view around,
                               std::u16string_view anchor,
                               std::u16string_view to, std::u16string_view id,
                               std::u16string_view style) {
    const AnchoredDocument document(base::StrCat(
        {u"<style>body { height: 3000px; margin: 0 }"
         u"#before { height: 100px }"
         u"#anchor { position: relative; height: 100px }"
         u"#p, #after { height: 10px }</style>"
         u"<div id=before></div><div id=around style='",
         around, u"'><div id=anchor style='", anchor,
         u"'><div id=p></div></div><div id=after></div></div>"}));
    document.ScrollBy(0, 120);
    document.OffsetWith(u"before", u"height: 110px");
    if (!id.empty()) {
      document.SetStyle(id, style);
    }
    document.OffsetWith(u"anchor", base::StrCat({anchor, u"; ", to}));
    return document.OffsetWith(u"before", u"height: 150px");
  };
  for (const std::u16string_view to : {kLeft, kOrigin}) {
    SCOPED_TRACE(base::UTF16ToUTF8(to));
    EXPECT_EQ(offset_after(u"", u"", to, u"", u""), "0,130");
    EXPECT_EQ(offset_after(u"", u"", to, u"p", u"height: 5px"), "0,170");
    EXPECT_EQ(offset_after(u"", u"", to, u"p", u"color: red"), "0,130");
    EXPECT_EQ(offset_after(u"", u"", to, u"after", u"height: 5px"), "0,130");
    // Another size of its own, by the box around it.
    EXPECT_EQ(offset_after(u"", u"", to, u"around", u"width: 300px"), "0,170");
    EXPECT_EQ(offset_after(u"", u"width: 90px", to, u"around", u"width: 300px"),
              "0,130");
    // An item of a column is measured before it is laid out.
    constexpr std::u16string_view kColumn =
        u"display: flex; flex-direction: column; height: 120px";
    constexpr std::u16string_view kGrowing = u"height: auto; flex: 1";
    EXPECT_EQ(offset_after(kColumn, u"", to, u"", u""), "0,130");
    EXPECT_EQ(offset_after(kColumn, u"", to, u"p", u"height: 5px"), "0,170");
    EXPECT_EQ(offset_after(kColumn, u"", to, u"after", u"height: 5px"),
              "0,130");
    EXPECT_EQ(offset_after(kColumn, kGrowing, to, u"", u""), "0,130");
    EXPECT_EQ(offset_after(kColumn, kGrowing, to, u"after", u"height: 5px"),
              "0,170");
  }
}

// A layer that comes or goes has the anchor laid out.
TEST(ScrollAnchorTest, StyleOfTheAnchorWithAnotherLayer) {
  constexpr std::u16string_view kHidden = u"backface-visibility: hidden";
  // Where the viewport is once 40px more came before the anchor, from 0,130.
  const auto offset_after = [](std::u16string_view from,
                               std::u16string_view to) {
    const AnchoredDocument document(
        base::StrCat({u"<style>body { height: 3000px; margin: 0 }"
                      u"div { height: 100px }</style><div id=before></div>"
                      u"<div id=anchor style='",
                      from, u"'></div>"}));
    document.ScrollBy(0, 120);
    document.OffsetWith(u"before", u"height: 110px");
    document.OffsetWith(
        u"anchor", base::StrCat({from, u"; transform-origin: 0 0; ", to}));
    return document.OffsetWith(u"before", u"height: 150px");
  };
  EXPECT_EQ(offset_after(u"", u""), "0,130");
  EXPECT_EQ(offset_after(u"", kHidden), "0,170");
  EXPECT_EQ(offset_after(kHidden, u"backface-visibility: visible"), "0,170");
  // One that paints itself from now on.
  EXPECT_EQ(offset_after(u"overflow: hidden", kHidden), "0,170");
  EXPECT_EQ(offset_after(u"position: relative", kHidden), "0,130");
}

// Blink starts at a box in the anchor where nothing else needs a layout.
TEST(ScrollAnchorTest, StyleOfTheAnchorAroundARelayoutBoundary) {
  constexpr std::u16string_view kOrigin = u"transform-origin: 0 0";
  // Where the viewport is once 40px more came before the anchor, from 0,130.
  // The anchor gets `to` as what is in the box around #p, whose style is `box`,
  // gets another height, and `other` does, before it or after it. `inner` is in
  // the box too.
  enum class Order { kBoxFirst, kBoxLast };
  const auto offset_after = [](std::u16string_view box,
                               std::u16string_view inner,
                               std::u16string_view to,
                               std::u16string_view other, Order order) {
    const AnchoredDocument document(base::StrCat(
        {u"<style>body { height: 3000px; margin: 0 }"
         u"#before { height: 100px }"
         u"#anchor { position: relative; height: 100px }"
         u"#p, #q, #after { height: 10px }</style>"
         u"<div id=before></div><div id=anchor><div style='",
         box, u"'><div id=p></div>", inner,
         u"</div><div id=q></div></div><div id=after></div>"}));
    document.ScrollBy(0, 120);
    document.OffsetWith(u"before", u"height: 110px");
    if (order == Order::kBoxFirst) {
      document.SetStyle(u"p", u"height: 5px");
    }
    if (!other.empty()) {
      document.SetStyle(other, u"height: 5px");
    }
    if (order == Order::kBoxLast) {
      document.SetStyle(u"p", u"height: 5px");
    }
    document.OffsetWith(u"anchor", to);
    return document.OffsetWith(u"before", u"height: 150px");
  };
  constexpr std::u16string_view kStrict = u"contain: strict; height: 40px";
  constexpr std::u16string_view kClipping =
      u"position: relative; overflow: hidden; width: 50px; height: 40px";
  for (const Order order : {Order::kBoxFirst, Order::kBoxLast}) {
    SCOPED_TRACE(order == Order::kBoxFirst ? "the box first" : "the box last");
    EXPECT_EQ(offset_after(u"height: 40px", u"", kOrigin, u"", order), "0,170");
    for (const std::u16string_view box : {kStrict, kClipping}) {
      SCOPED_TRACE(base::UTF16ToUTF8(box));
      EXPECT_EQ(offset_after(box, u"", kOrigin, u"", order), "0,130");
      EXPECT_EQ(offset_after(box, u"", kOrigin, u"q", order), "0,170");
      EXPECT_EQ(offset_after(box, u"", kOrigin, u"after", order), "0,170");
      // An inset has the box around the anchor laid out.
      EXPECT_EQ(offset_after(box, u"", u"left: 1px", u"", order), "0,170");
    }
  }

  // What is in the box may concern those around it.
  constexpr std::u16string_view kSticky =
      u"<div style='position: sticky; top: 0'></div>";
  constexpr std::u16string_view kSnapping =
      u"<div style='scroll-snap-align: start'></div>";
  constexpr std::u16string_view kAbsolute =
      u"<i style='position: absolute'></i>";
  constexpr std::u16string_view kStaticClipping =
      u"overflow: hidden; backface-visibility: hidden; "
      u"width: 50px; height: 40px";
  constexpr Order kFirst = Order::kBoxFirst;
  EXPECT_EQ(offset_after(kStrict, kSticky, kOrigin, u"", kFirst), "0,170");
  EXPECT_EQ(offset_after(kStrict, kSnapping, kOrigin, u"", kFirst), "0,170");
  EXPECT_EQ(offset_after(kClipping, kSticky, kOrigin, u"", kFirst), "0,130");
  // One without an inset sticks to nothing.
  EXPECT_EQ(offset_after(kStrict, u"<div style='position: sticky'></div>",
                         kOrigin, u"", kFirst),
            "0,130");
  // A box that scrolls along one axis takes what sticks along that one, and
  // whatever snaps.
  constexpr std::u16string_view kAlongX =
      u"position: relative; overflow-x: auto; overflow-y: clip; "
      u"width: 50px; height: 40px";
  EXPECT_EQ(offset_after(kAlongX, kSticky, kOrigin, u"", kFirst), "0,170");
  EXPECT_EQ(offset_after(kAlongX,
                         u"<div style='position: sticky; left: 0'></div>",
                         kOrigin, u"", kFirst),
            "0,130");
  EXPECT_EQ(offset_after(kAlongX, kSnapping, kOrigin, u"", kFirst), "0,130");
  EXPECT_EQ(offset_after(kStrict,
                         base::StrCat({u"<div style='", kAlongX, u"'>", kSticky,
                                       u"</div>"}),
                         kOrigin, u"", kFirst),
            "0,170");
  EXPECT_EQ(offset_after(kStaticClipping, u"", kOrigin, u"", kFirst), "0,130");
  EXPECT_EQ(offset_after(kStaticClipping, kAbsolute, kOrigin, u"", kFirst),
            "0,170");
}

TEST(ScrollAnchorTest, SerializeAnchorSimple) {
  const AnchoredDocument document(
      u"<style>body { height: 1000px; margin: 0 } div { height: 100px }</style>"
      u"<div id=block1>abc</div><div id=block2>def</div>");
  document.ScrollBy(0, 150);
  EXPECT_EQ(document.Serialized(), "#block2 at 0,-50");
  // SerializeAnchorSetsSavedRelativeOffset.
  document.Viewport().EnsureScrollAnchor().Clear();
  EXPECT_EQ(document.Serialized(), "#block2 at 0,-50");
  EXPECT_EQ(document.OffsetWith(u"block1", u"height: 200px"), "0,250");
}

// A text is told by the element that it is in, so that is where the offset
// counts from too.
TEST(ScrollAnchorTest, SerializeAnchorOfAText) {
  const AnchoredDocument document(
      u"<style>body { height: 1000px; margin: 0 }"
      u"div { height: 100px; padding-top: 30px }</style>"
      u"<div id=block1></div><div id=block2>def</div>");
  document.ScrollBy(0, 150);
  EXPECT_EQ(document.Serialized(), "#block2 at 0,-20");
  EXPECT_TRUE(document.Viewport().GetScrollAnchor()->AnchorObject()->IsText());
}

TEST(ScrollAnchorTest, SerializeAnchorForSvgText) {
  const AnchoredDocument document(
      u"<style>* { margin: 0; padding: 0 } body { height: 2000px }"
      u"#svg { width: 100px; height: 100px }</style>"
      u"<svg id=svg width=100 height=100><text id=svg-text x=0 y=20"
      u" font-size=20 fill=blue>Hello</text></svg>");
  document.ScrollBy(0, 15);
  const SerializedAnchor anchor =
      document.Viewport().EnsureScrollAnchor().GetSerializedAnchor();
  EXPECT_EQ(base::UTF16ToUTF8(anchor.selector), "#svg-text");
  EXPECT_EQ(document.ScrollBy(0, -15), "0,0");
  EXPECT_EQ(document.Restore(anchor.selector, anchor.offset), "0,15");
}

TEST(ScrollAnchorTest, SerializeAnchorUsesTheLeastSpecificSelector) {
  const auto serialized = [](std::u16string_view markup, float y) {
    const AnchoredDocument document(base::StrCat(
        {u"<style>body { height: 1000px; margin: 0 }"
         u"a, span { display: block; height: 100px }"
         u".hundred { height: 100px } .thousand { height: 1000px }</style>",
         markup}));
    document.ScrollBy(0, y);
    return document.Serialized();
  };
  // Its name.
  EXPECT_EQ(serialized(u"<div id=ancestor><a class=foobar>abc</a>"
                       u"<span class=barbaz>def</span></div>",
                       150),
            "#ancestor>span at 0,-50");
  // Its class.
  EXPECT_EQ(serialized(u"<div id=ancestor><span class=foobar>abc</span>"
                       u"<span class='foobar barbaz'>def</span></div>",
                       150),
            "#ancestor>.barbaz at 0,-50");
  // Its place.
  EXPECT_EQ(serialized(u"<div id=ancestor><span class=foobar>abc</span>"
                       u"<span class=foobar>def</span></div>",
                       150),
            "#ancestor>:nth-child(2) at 0,-50");
  constexpr std::u16string_view kDeep =
      u" class=thousand><div class=hundred>abc</div>"
      u"<div class=hundred>def</div><div class=hundred>"
      u"<div class='hundred foobar'><div class=hundred>ghi</div></div>"
      u"<div class='hundred barbaz'></div></div></div>";
  EXPECT_EQ(serialized(base::StrCat({u"<div id=ancestor", kDeep}), 250),
            "#ancestor>:nth-child(3)>.foobar>div at 0,-50");
  EXPECT_EQ(serialized(base::StrCat({u"<div", kDeep}), 250),
            "html>body>div>:nth-child(3)>.foobar>div at 0,-50");
  // An ID that others have too is none.
  EXPECT_EQ(serialized(u"<div id=ancestor></div>"
                       u"<div id=ancestor><span class=foobar>abc</span>"
                       u"<span class=barbaz>def</span></div>",
                       150),
            "html>body>:nth-child(2)>.barbaz at 0,-50");
  // A class with another case is another one.
  EXPECT_EQ(serialized(u"<div id=ancestor><span class=Item>abc</span>"
                       u"<span class=item>def</span></div>",
                       150),
            "#ancestor>.item at 0,-50");
  // A name with a prefix, as the parser of HTML makes one.
  EXPECT_EQ(serialized(u"<div class=hundred>foobar</div>"
                       u"<ns:div style='height: 100px; display: block'>abc"
                       u"</ns:div>",
                       150),
            "html>body>ns\\:div at 0,-50");
}

// In quirks mode, classes are the same in any case.
TEST(ScrollAnchorTest, SerializeAnchorInQuirksMode) {
  const auto serialized = [](std::u16string_view class_name) {
    const AnchoredDocument document(
        base::StrCat({u"<style>body { height: 1000px; margin: 0 }"
                      u"div { height: 100px }</style>"
                      u"<div class=Item>abc</div><div class=",
                      class_name, u">def</div>"}),
        /*doctype=*/u"");
    EXPECT_TRUE((*document).InQuirksMode());
    document.ScrollBy(0, 150);
    return document.Serialized();
  };
  EXPECT_EQ(serialized(u"item"), "html>body>:nth-child(2) at 0,-50");
  EXPECT_EQ(serialized(u"Other"), "html>body>.other at 0,-50");
}

TEST(ScrollAnchorTest, SerializeAnchorChangesWithScroll) {
  const AnchoredDocument document(
      u"<style>body { height: 1000px; margin: 0 }"
      u"span { margin: 0; display: block; height: 100px }</style>"
      u"<div id=ancestor><span class=foobar>abc</span>"
      u"<span class=barbaz>def</span></div>");
  document.ScrollBy(0, 50);
  EXPECT_EQ(document.Serialized(), "#ancestor>.foobar at 0,-50");
  document.ScrollBy(0, 100);
  EXPECT_EQ(document.Serialized(), "#ancestor>.barbaz at 0,-50");
  document.ScrollBy(0, -100);
  EXPECT_EQ(document.Serialized(), "#ancestor>.foobar at 0,-50");
  document.ScrollBy(0, -49);
  EXPECT_EQ(document.Serialized(), "#ancestor>.foobar at 0,-1");
}

TEST(ScrollAnchorTest, SerializeAnchorVerticalWritingMode) {
  const AnchoredDocument document(
      u"<style>body { height: 100px; width: 1000px; margin: 0;"
      u" writing-mode: vertical-lr } div { width: 100px; height: 100px }"
      u"</style><div class=foobar>abc</div><div class=barbaz>def</div>");
  document.ScrollBy(50, 0);
  EXPECT_EQ(document.Serialized(), "html>body>.foobar at -50,0");
  document.ScrollBy(25, 0);
  EXPECT_EQ(document.Serialized(), "html>body>.foobar at -75,0");
  document.ScrollBy(75, 0);
  EXPECT_EQ(document.Serialized(), "html>body>.barbaz at -50,0");
}

TEST(ScrollAnchorTest, NoSelectorForTheAnchor) {
  const AnchoredDocument long_name(base::StrCat(
      {u"<style>body { height: 1000px; margin: 0 }</style>"
       u"<div style='height: 100px'>foobar</div><",
       std::u16string(501, u'a'), u" style='display: block; height: 100px'>"}));
  long_name.ScrollBy(0, 150);
  EXPECT_EQ(long_name.Serialized(), "none");

  const AnchoredDocument pseudo_element(
      u"<style>body { height: 1000px; margin: 0 } div { height: 100px }"
      u"div::after { content: 'foobar'; display: block; margin-top: 50px }"
      u"</style><div>abc</div><div>def</div>");
  pseudo_element.ScrollBy(0, 50);
  EXPECT_EQ(pseudo_element.Serialized(), "none");

  const AnchoredDocument shadow_tree(
      u"<style>body { height: 5000px; margin: 0 } div { height: 200px }"
      u"</style><div id=host><template shadowrootmode=open>"
      u"<style>div { height: 100px }</style><div></div></template></div>"
      u"<div></div><div></div>");
  shadow_tree.ScrollBy(0, 50);
  EXPECT_EQ(shadow_tree.Serialized(), "none");
  EXPECT_TRUE(shadow_tree.Viewport()
                  .GetScrollAnchor()
                  ->AnchorObject()
                  ->GetNode()
                  ->IsInShadowTree());
}

constexpr std::u16string_view kTwoBlocks =
    u"<style>body { height: 1000px; margin: 0 } div { height: 100px }</style>"
    u"<div id=block1>abc</div><div id=block2>def</div>";

TEST(ScrollAnchorTest, RestoreAnchorSimple) {
  const AnchoredDocument document(kTwoBlocks);
  EXPECT_EQ(document.Restore(u"#block2", ScrollOffset()), "0,100");
  EXPECT_EQ(document.OffsetWith(u"block1", u"height: 200px"), "0,200");
  EXPECT_EQ(document.OffsetWith(u"block1", u"height: 50px"), "0,50");
}

TEST(ScrollAnchorTest, RestoreAnchorNonTrivialSelector) {
  const AnchoredDocument document(
      u"<style>body { height: 1000px; margin: 0 }"
      u".hundred { height: 100px } .thousand { height: 1000px }</style>"
      u"<div id=block1 class=hundred>abc</div>"
      u"<div id=ancestor class=thousand><div class=hundred>abc</div>"
      u"<div class=hundred>def</div><div class=hundred>"
      u"<div class='hundred foobar'><div class=hundred>ghi</div></div>"
      u"<div class='hundred barbaz'></div></div></div>");
  EXPECT_EQ(document.Restore(u"#ancestor>:nth-child(3)>.foobar>div",
                             ScrollOffset(0, -50)),
            "0,350");
  EXPECT_EQ(document.OffsetWith(u"block1", u"height: 200px"), "0,450");
}

TEST(ScrollAnchorTest, RestoreAnchorVerticalRlWritingMode) {
  const AnchoredDocument document(
      u"<style>body { height: 100px; margin: 0; writing-mode: vertical-rl }"
      u"div.big { width: 800px } div { width: 100px; height: 100px }</style>"
      u"<div class=big></div><div id=last></div>");
  EXPECT_EQ(document.Restore(u"#last", ScrollOffset()), "0,0");
}

TEST(ScrollAnchorTest, RestoreAnchorFailsForInvalidSelectors) {
  const AnchoredDocument document(kTwoBlocks);
  for (const std::u16string_view selector :
       {u"article", u"", u"foobar", u".md:flex", u".1", u">"}) {
    EXPECT_EQ(document.Restore(selector, ScrollOffset()), "none");
  }
  EXPECT_EQ(ToText(document.Viewport().GetScrollOffset()), "0,0");
  EXPECT_FALSE(document.Viewport().GetScrollAnchor()->AnchorObject());
}

// Ensure that when the serialized selector refers to a non-box, non-text
// element(meaning its corresponding LayoutObject can't be the anchor object)
// that restoration will still succeed.
TEST(ScrollAnchorTest, RestoreAnchorSucceedsForNonBoxNonTextElement) {
  const AnchoredDocument document(
      u"<style>body { height: 1000px; margin: 0 } div { height: 100px }</style>"
      u"<div id=block1>abc</div><code>some code</code>");
  // Blink's test has text of no size, which starts where its line does.
  const Element& code = *document.ById(u"block1").NextElementSibling();
  const float top = AbsoluteBoundingBoxRectF(*code.GetLayoutObject()).y();
  EXPECT_TRUE(top >= 100);
  EXPECT_EQ(document.Restore(u"html>body>code", ScrollOffset()),
            ToText(ScrollOffset(0, top)));
  EXPECT_EQ(document.OffsetWith(u"block1", u"height: 200px"),
            ToText(ScrollOffset(0, top + 100)));
  EXPECT_EQ(document.Serialized(), "html>body>code at 0,0");
}

TEST(ScrollAnchorTest, RestoreAnchorSucceedsWithExistingAnchorObject) {
  const AnchoredDocument document(kTwoBlocks);
  EXPECT_EQ(document.Restore(u"#block1", ScrollOffset()), "0,0");
  EXPECT_TRUE(document.Viewport().GetScrollAnchor()->AnchorObject());
  EXPECT_EQ(document.Restore(u"#block1", ScrollOffset()), "0,0");
  EXPECT_EQ(document.Restore(u"#block2", ScrollOffset()), "none");
}

TEST(ScrollAnchorTest, RestoreAnchorNotOfAViewportWithoutAnchoring) {
  const AnchoredDocument document(base::StrCat(
      {u"<style>html { overflow-anchor: none }</style>", kTwoBlocks}));
  EXPECT_EQ(document.Restore(u"#block2", ScrollOffset()), "none");
}

// Nothing waits for a frame that would not without scroll anchoring.
TEST(ScrollAnchorTest, NoFrameWhereNothingHasScrolled) {
  ShownDocument document(kTwoBlocks);
  EXPECT_EQ(document.TopOf(u"block2"), 100);
  document.RunFrame();
  EXPECT_FALSE(document.WaitsForFrame());
  document.SetStyle(u"block1", u"height: 120px");
  EXPECT_FALSE(document.WaitsForFrame());
  EXPECT_EQ(document.TopOf(u"block2"), 120);
  EXPECT_FALSE(document.WaitsForFrame());
}

TEST(ScrollAnchorTest, DeleteAnonymousBlock) {
  // Removing #deleteMe will also remove the anonymous block around the text
  // node.
  const AnchoredDocument document(
      u"<div><div id=deleteMe style='height: 20000px'></div>torsk</div>");
  document.ScrollBy(0, 20000);
  document.Remove(u"deleteMe");
  document.Layout();
  EXPECT_EQ(ToText(document.Viewport().GetScrollOffset()), "0,0");
}

TEST(ScrollAnchorTest, DynamicMultiColumn) {
  const AnchoredDocument document(
      u"<div id=target style='container: foo / size; overflow-y: hidden;"
      u" writing-mode: vertical-rl'>x</div>");
  document.OffsetWith(u"target",
                      u"container: foo / size; overflow-y: hidden;"
                      u"writing-mode: vertical-rl; font-size: 0");
  document.OffsetWith(u"target",
                      u"container: foo / size; overflow-y: hidden;"
                      u"writing-mode: vertical-rl; font-size: 0; columns: 2");
}

TEST(ScrollAnchorTest, SuppressScrollAnchorScope) {
  {
    const SuppressScrollAnchorScope scope(nullptr);
  }
  const AnchoredDocument document(kTwoBlocks);
  document.ScrollBy(0, 150);
  {
    const SuppressScrollAnchorScope scope(&document.Viewport());
    EXPECT_EQ(document.OffsetWith(u"block1", u"height: 120px"), "0,150");
  }
  // The anchor is still where it was found.
  EXPECT_EQ(document.OffsetWith(u"block1", u"height: 130px"), "0,180");
}

}  // namespace

}  // namespace mitto
