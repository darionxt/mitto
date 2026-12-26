#include "mitto/layout/scrollable_area.h"

#include <optional>
#include <string>
#include <string_view>

#include "base/functional/bind.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/layout/layout_box.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/test/layout/box_tree_for_test.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

std::string ToText(const ScrollOffset& offset) {
  return base::StrCat({base::NumberToString(offset.x()), ",",
                       base::NumberToString(offset.y())});
}

// Where a script's scroll to `offset` leaves `box`.
std::string ScrollTo(LayoutBox* box, const ScrollOffset& offset) {
  ScrollableArea& area = box->EnsureScrollableArea();
  area.SetProgrammaticScrollOffset(offset, ScrollBehavior::kInstant);
  return ToText(area.GetScrollOffset());
}

// How far a box with `style`, whose content has `content_style`, scrolls, such
// as "0,0 to 200,150".
std::string RangeOf(std::string_view style, std::string_view content_style) {
  BoxTreeForTest tree;
  LayoutBox* const box =
      tree.AddBox(&tree.View(), base::StrCat({"width: 100px; height: 100px;"
                                              "overflow: hidden;",
                                              style}));
  tree.AddBox(box, content_style);
  tree.LayOutView();
  const std::string start = ScrollTo(box, ScrollOffset(-10000, -10000));
  return base::StrCat({start, " to ", ScrollTo(box, ScrollOffset(1e9, 1e9))});
}

TEST(ScrollableAreaTest, RangeOfTheContent) {
  EXPECT_EQ(RangeOf("", "width: 300px; height: 250px"), "0,0 to 200,150");
  EXPECT_EQ(RangeOf("", "width: 50px; height: 60px"), "0,0 to 0,0");
  // The padding scrolls with the content, and the border does not scroll.
  EXPECT_EQ(RangeOf("padding: 10px; border-width: 3px",
                    "width: 300px; height: 250px"),
            "0,0 to 200,150");
}

TEST(ScrollableAreaTest, RangeOnTheOtherSide) {
  EXPECT_EQ(RangeOf("direction: rtl", "width: 300px; height: 250px"),
            "-200,0 to 0,150");
  EXPECT_EQ(RangeOf("writing-mode: vertical-rl", "width: 300px; height: 250px"),
            "-200,0 to 0,150");
}

TEST(ScrollableAreaTest, AxisThatDoesNotScroll) {
  EXPECT_EQ(RangeOf("overflow-y: clip", "width: 300px; height: 250px"),
            "0,0 to 200,0");
  EXPECT_EQ(RangeOf("overflow-x: clip", "width: 300px; height: 250px"),
            "0,0 to 0,150");
}

TEST(ScrollableAreaTest, WholePixels) {
  BoxTreeForTest tree;
  LayoutBox* const box = tree.AddBox(
      &tree.View(), "width: 100px; height: 100px; overflow: hidden");
  tree.AddBox(box, "width: 300px; height: 250px");
  tree.LayOutView();
  ScrollableArea& area = box->EnsureScrollableArea();
  EXPECT_FALSE(area.SetProgrammaticScrollOffset(ScrollOffset(0.4f, 0),
                                                ScrollBehavior::kInstant));
  EXPECT_TRUE(area.SetProgrammaticScrollOffset(ScrollOffset(10.4f, 10.6f),
                                               ScrollBehavior::kInstant));
  EXPECT_EQ(ToText(area.GetScrollOffset()), "10,11");
  EXPECT_FALSE(area.SetProgrammaticScrollOffset(ScrollOffset(10, 11),
                                                ScrollBehavior::kInstant));
}

TEST(ScrollableAreaTest, ContentThatReachesLessFar) {
  BoxTreeForTest tree;
  LayoutBox* const box = tree.AddBox(
      &tree.View(), "width: 100px; height: 100px; overflow: hidden");
  LayoutBox* const content = tree.AddBox(box, "width: 300px; height: 250px");
  tree.LayOutView();
  EXPECT_EQ(ScrollTo(box, ScrollOffset(150, 20)), "150,20");

  tree.SetStyle(content, "width: 120px; height: 250px");
  tree.LayOutView();
  ScrollableArea& area = *box->GetScrollableArea();
  area.ClampScrollOffsetAfterOverflowChange();
  EXPECT_EQ(ToText(area.GetScrollOffset()), "20,20");
  // It does not come back.
  tree.SetStyle(content, "width: 300px; height: 250px");
  tree.LayOutView();
  area.ClampScrollOffsetAfterOverflowChange();
  EXPECT_EQ(ToText(area.GetScrollOffset()), "20,20");
}

// A document that has no frames to come is at the end of a smooth scroll at
// once, and tells who waits for it that it was cut short.
TEST(ScrollableAreaTest, SmoothScrollWithoutFrames) {
  using ScrollCompletionMode = ScrollableArea::ScrollCompletionMode;
  BoxTreeForTest tree;
  LayoutBox* const box = tree.AddBox(
      &tree.View(), "width: 100px; height: 100px; overflow: hidden");
  tree.AddBox(box, "width: 300px; height: 250px");
  tree.LayOutView();
  ScrollableArea& area = box->EnsureScrollableArea();
  std::optional<ScrollCompletionMode> result;
  const auto on_finish = [&result] {
    return base::BindOnce([](std::optional<ScrollCompletionMode>* result,
                             ScrollCompletionMode mode) { *result = mode; },
                          &result);
  };
  EXPECT_TRUE(area.SetProgrammaticScrollOffset(
      ScrollOffset(30, 40), ScrollBehavior::kSmooth, on_finish()));
  EXPECT_EQ(ToText(area.GetScrollOffset()), "30,40");
  EXPECT_FALSE(area.NeedsFrames());
  EXPECT_TRUE(result == ScrollCompletionMode::kInterruptedByScroll);

  EXPECT_TRUE(area.SetProgrammaticScrollOffset(
      ScrollOffset(30, 50), ScrollBehavior::kInstant, on_finish()));
  EXPECT_TRUE(result == ScrollCompletionMode::kFinished);

  // One that goes nowhere tells nobody.
  result.reset();
  EXPECT_FALSE(area.SetProgrammaticScrollOffset(
      ScrollOffset(30, 50), ScrollBehavior::kSmooth, on_finish()));
  EXPECT_FALSE(result.has_value());
}

TEST(ScrollableAreaTest, BoxThatScrollsAgain) {
  BoxTreeForTest tree;
  LayoutBox* const box = tree.AddBox(
      &tree.View(), "width: 100px; height: 100px; overflow: hidden");
  tree.AddBox(box, "width: 300px; height: 250px");
  tree.LayOutView();
  EXPECT_TRUE(!box->GetScrollableArea());
  EXPECT_EQ(ScrollTo(box, ScrollOffset(30, 40)), "30,40");

  tree.SetStyle(box, "width: 100px; height: 100px");
  EXPECT_TRUE(!box->GetScrollableArea());
  tree.SetStyle(box, "width: 100px; height: 100px; overflow: hidden");
  ASSERT_TRUE(box->GetScrollableArea());
  EXPECT_EQ(ToText(box->GetScrollableArea()->GetScrollOffset()), "30,40");
}

}  // namespace

}  // namespace mitto
