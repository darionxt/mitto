#include "mitto/layout/scroll_into_view_util.h"

#include <string>
#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/layout/geometry/axis.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/scrollable_area.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/test/layout/box_tree_for_test.h"
#include "mitto/test/layout/geometry_for_test.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

using scroll_into_view_util::GetScrollOffsetToExpose;
using scroll_into_view_util::LogicalPosition;
using scroll_into_view_util::ResolveToPhysicalAlignment;
using scroll_into_view_util::ScrollRectToVisible;

constexpr ScrollAlignment kStart =
    ScrollAlignment::Always(ScrollAlignment::Behavior::kStart);
constexpr ScrollAlignment kCenter =
    ScrollAlignment::Always(ScrollAlignment::Behavior::kCenter);
constexpr ScrollAlignment kEnd =
    ScrollAlignment::Always(ScrollAlignment::Behavior::kEnd);
constexpr ScrollAlignment kNearest = ScrollAlignment::ToEdgeIfNeeded();
constexpr ScrollAlignment kCenterIfNeeded = ScrollAlignment::CenterIfNeeded();

std::string ToText(const ScrollOffset& offset) {
  return base::StrCat({base::NumberToString(offset.x()), ",",
                       base::NumberToString(offset.y())});
}

// How far `box` has scrolled.
std::string OffsetOf(const LayoutBox* box) {
  const ScrollableArea* const area = box->GetScrollableArea();
  return ToText(area ? area->GetScrollOffset() : ScrollOffset());
}

void ScrollTo(LayoutBox* box, const ScrollOffset& offset) {
  box->EnsureScrollableArea().SetProgrammaticScrollOffset(
      offset, ScrollBehavior::kInstant);
}

// The offset at which a scroller of 100px by 100px, whose content is 1000px by
// 1000px and which is at `offset`, shows `rect` of it.
std::string Expose(const PhysicalRect& rect,
                   const ScrollAlignment& alignment,
                   const ScrollOffset& offset = ScrollOffset(),
                   std::string_view style = "",
                   const PhysicalBoxStrut& margin = PhysicalBoxStrut()) {
  BoxTreeForTest tree;
  LayoutBox* const box = tree.AddBox(
      &tree.View(),
      base::StrCat({"width: 100px; height: 100px; overflow: hidden;", style}));
  tree.AddBox(box, "width: 1000px; height: 1000px");
  tree.LayOutView();
  ScrollTo(box, offset);
  // The rect as the box's coordinates have it, now that it has scrolled.
  PhysicalRect local_rect = rect;
  local_rect.Move(box->BorderOutsets().Offset() -
                  PhysicalOffset::FromVector2dFRound(offset));
  return ToText(GetScrollOffsetToExpose(*box->GetScrollableArea(), local_rect,
                                        margin, alignment, alignment));
}

TEST(ScrollIntoViewUtilTest, RectThatDoesNotShow) {
  const PhysicalRect rect(300, 400, 50, 20);
  EXPECT_EQ(Expose(rect, kStart, ScrollOffset(1, 1)), "300,400");
  EXPECT_EQ(Expose(rect, kCenter, ScrollOffset(1, 1)), "275,360");
  EXPECT_EQ(Expose(rect, kEnd, ScrollOffset(1, 1)), "250,320");
  EXPECT_EQ(Expose(rect, kCenterIfNeeded, ScrollOffset(1, 1)), "275,360");
  // The nearest edge is the one that comes into view first.
  EXPECT_EQ(Expose(rect, kNearest, ScrollOffset(1, 1)), "250,320");
  EXPECT_EQ(Expose(rect, kNearest, ScrollOffset(600, 600)), "300,400");
}

TEST(ScrollIntoViewUtilTest, RectThatShows) {
  const PhysicalRect rect(300, 400, 50, 20);
  const ScrollOffset all_of_it(290, 390);
  EXPECT_EQ(Expose(rect, kNearest, all_of_it), "290,390");
  EXPECT_EQ(Expose(rect, kCenterIfNeeded, all_of_it), "290,390");
  EXPECT_EQ(Expose(rect, kStart, all_of_it), "300,400");
  const ScrollOffset some_of_it(310, 310);
  EXPECT_EQ(Expose(rect, kNearest, some_of_it), "300,320");
  EXPECT_EQ(Expose(rect, kCenterIfNeeded, some_of_it), "300,320");
}

TEST(ScrollIntoViewUtilTest, RectThatIsLargerThanTheBox) {
  const PhysicalRect rect(300, 400, 150, 160);
  // It fills the box.
  EXPECT_EQ(Expose(rect, kNearest, ScrollOffset(320, 420)), "320,420");
  // The nearest edge is the one that fills the box first.
  EXPECT_EQ(Expose(rect, kNearest, ScrollOffset(1, 1)), "300,400");
  EXPECT_EQ(Expose(rect, kNearest, ScrollOffset(600, 600)), "350,460");
  EXPECT_EQ(Expose(rect, kCenter, ScrollOffset(1, 1)), "325,430");
}

TEST(ScrollIntoViewUtilTest, MarginAndPadding) {
  const PhysicalRect rect(300, 400, 50, 20);
  const PhysicalBoxStrut margin(LayoutUnit(1), LayoutUnit(2), LayoutUnit(3),
                                LayoutUnit(4));
  EXPECT_EQ(Expose(rect, kStart, ScrollOffset(), "", margin), "296,399");
  EXPECT_EQ(Expose(rect, kEnd, ScrollOffset(), "", margin), "252,323");
  // A percentage is of what shows.
  EXPECT_EQ(
      Expose(rect, kStart, ScrollOffset(), "scroll-padding: 10px 0px 0px 20%"),
      "280,390");
  EXPECT_EQ(Expose(rect, kEnd, ScrollOffset(), "scroll-padding: 0px 5px 6px"),
            "255,326");
  // The box shows the rect, but not the margin.
  EXPECT_EQ(Expose(rect, kNearest, ScrollOffset(300, 400), "", margin),
            "296,399");
  // It shows the margin alone, which does not count as some of the rect.
  EXPECT_EQ(Expose(rect, kCenterIfNeeded, ScrollOffset(199, 298), "", margin),
            "274,361");
  // Padding that leaves no room to show anything in.
  EXPECT_EQ(Expose(rect, kStart, ScrollOffset(), "scroll-padding: 60px"),
            "240,340");
}

TEST(ScrollIntoViewUtilTest, Border) {
  EXPECT_EQ(Expose(PhysicalRect(300, 400, 50, 20), kStart, ScrollOffset(7, 8),
                   "border-width: 3px 4px 5px 6px"),
            "300,400");
}

// The edges of the horizontal and the vertical axis that `inline` and `block`
// come to in a style, such as "left bottom".
std::string EdgesOf(std::string_view style,
                    LogicalPosition inline_position,
                    LogicalPosition block_position) {
  BoxTreeForTest tree;
  const LayoutBox* const box = tree.AddBox(&tree.View(), style);
  const auto edge = [&](PhysicalAxis axis, std::string_view start,
                        std::string_view end) -> std::string_view {
    switch (ResolveToPhysicalAlignment(inline_position, block_position, axis,
                                       box->Style())
                .rect_partial) {
      case ScrollAlignment::Behavior::kStart:
        return start;
      case ScrollAlignment::Behavior::kEnd:
        return end;
      case ScrollAlignment::Behavior::kCenter:
        return "center";
      case ScrollAlignment::Behavior::kClosestEdge:
        return "nearest";
      case ScrollAlignment::Behavior::kNoScroll:
        return "none";
    }
  };
  return base::StrCat({edge(PhysicalAxis::kHorizontal, "left", "right"), " ",
                       edge(PhysicalAxis::kVertical, "top", "bottom")});
}

TEST(ScrollIntoViewUtilTest, WritingModes) {
  constexpr LogicalPosition kAtStart = LogicalPosition::kStart;
  constexpr LogicalPosition kAtEnd = LogicalPosition::kEnd;
  EXPECT_EQ(EdgesOf("", kAtStart, kAtStart), "left top");
  EXPECT_EQ(EdgesOf("", kAtEnd, kAtStart), "right top");
  EXPECT_EQ(EdgesOf("", LogicalPosition::kNearest, LogicalPosition::kCenter),
            "nearest center");
  EXPECT_EQ(EdgesOf("direction: rtl", kAtStart, kAtStart), "right top");
  EXPECT_EQ(EdgesOf("writing-mode: vertical-rl", kAtStart, kAtStart),
            "right top");
  EXPECT_EQ(EdgesOf("writing-mode: vertical-rl", kAtEnd, kAtStart),
            "right bottom");
  EXPECT_EQ(EdgesOf("writing-mode: vertical-lr", kAtStart, kAtEnd),
            "right top");
  EXPECT_EQ(
      EdgesOf("writing-mode: vertical-lr; direction: rtl", kAtStart, kAtStart),
      "left bottom");
  EXPECT_EQ(EdgesOf("writing-mode: vertical-rl", LogicalPosition::kNearest,
                    LogicalPosition::kCenter),
            "center nearest");
}

// Scrolls the boxes around `target` so that it shows.
void Show(const LayoutBox* target, const ScrollIntoViewParams& params) {
  ScrollRectToVisible(
      *target, PhysicalRect::EnclosingRect(AbsoluteBoundingBoxRectF(*target)),
      params);
}

TEST(ScrollIntoViewUtilTest, BoxesAroundTheTarget) {
  BoxTreeForTest tree;
  LayoutBox* const outer = tree.AddBox(
      &tree.View(), "width: 200px; height: 200px; overflow: hidden");
  tree.AddBox(outer, "height: 500px");
  LayoutBox* const inner =
      tree.AddBox(outer, "width: 100px; height: 100px; overflow: hidden");
  tree.AddBox(outer, "height: 500px");
  tree.AddBox(inner, "height: 400px");
  LayoutBox* const target =
      tree.AddBox(inner, "height: 20px; scroll-margin: 5px 0px 0px");
  tree.AddBox(inner, "height: 400px");
  tree.LayOutView();

  // The margin applies in each of them.
  Show(target, {.align_x = kNearest, .align_y = kStart});
  EXPECT_EQ(OffsetOf(inner), "0,395");
  EXPECT_EQ(OffsetOf(outer), "0,500");

  ScrollTo(inner, ScrollOffset());
  ScrollTo(outer, ScrollOffset());
  Show(
      target,
      {.align_x = kNearest, .align_y = kStart, .only_nearest_container = true});
  EXPECT_EQ(OffsetOf(inner), "0,395");
  EXPECT_EQ(OffsetOf(outer), "0,0");

  // A box that is to show leaves its own content where it is.
  Show(inner, {.align_x = kNearest, .align_y = kEnd, .include_self = false});
  EXPECT_EQ(OffsetOf(inner), "0,395");
  EXPECT_EQ(OffsetOf(outer), "0,400");
}

TEST(ScrollIntoViewUtilTest, BoxesThatDoNotContainTheTarget) {
  BoxTreeForTest tree;
  LayoutBox* const outer =
      tree.AddBox(&tree.View(),
                  "width: 200px; height: 200px; overflow: hidden;"
                  "position: relative");
  LayoutBox* const inner =
      tree.AddBox(outer, "width: 100px; height: 100px; overflow: hidden");
  tree.AddBox(inner, "height: 900px");
  LayoutBox* const target = tree.AddBox(
      inner, "position: absolute; top: 700px; width: 10px; height: 10px");
  LayoutBox* const fixed = tree.AddBox(
      inner, "position: fixed; top: 700px; width: 10px; height: 10px");
  tree.LayOutView();

  Show(target, {.align_x = kNearest, .align_y = kEnd});
  EXPECT_EQ(OffsetOf(inner), "0,0");
  EXPECT_EQ(OffsetOf(outer), "0,510");

  ScrollTo(outer, ScrollOffset());
  Show(fixed, {.align_x = kNearest, .align_y = kEnd});
  EXPECT_EQ(OffsetOf(outer), "0,0");
}

}  // namespace

}  // namespace mitto
