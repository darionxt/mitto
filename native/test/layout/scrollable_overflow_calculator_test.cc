#include "mitto/layout/scrollable_overflow_calculator.h"

#include <string>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/layout_box.h"
#include "mitto/test/layout/box_tree_for_test.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

// The scrollable overflow of a box after its layout, such as "100x80@0,-10".
std::string OverflowOf(LayoutBox* box) {
  LayOut(box, 500);
  const PhysicalRect overflow = box->ScrollableOverflowRect();
  const auto text = [](LayoutUnit value) {
    return base::NumberToString(value.ToDouble());
  };
  return base::StrCat(
      {text(overflow.size.width), "x", text(overflow.size.height), "@",
       text(overflow.offset.left), ",", text(overflow.offset.top)});
}

TEST(ScrollableOverflowCalculatorTest, ContentWithinTheBox) {
  BoxTreeForTest tree;
  LayoutBox* const box = tree.AddBox(
      &tree.View(), "width: 100px; height: 50px; border-width: 3px");
  tree.AddBox(box, "height: 20px");
  EXPECT_EQ(OverflowOf(box), "100x50@3,3");
}

TEST(ScrollableOverflowCalculatorTest, ContentAllAround) {
  BoxTreeForTest tree;
  LayoutBox* const box =
      tree.AddBox(&tree.View(), "width: 100px; height: 50px");
  tree.AddBox(box, "width: 150px; height: 80px; margin-left: -10px");
  EXPECT_EQ(OverflowOf(box), "150x80@-10,0");
}

TEST(ScrollableOverflowCalculatorTest, ContentOfAChild) {
  BoxTreeForTest tree;
  LayoutBox* const box =
      tree.AddBox(&tree.View(), "width: 100px; height: 50px");
  LayoutBox* const child = tree.AddBox(box, "height: 10px");
  tree.AddBox(child, "width: 300px; height: 70px");
  EXPECT_EQ(OverflowOf(box), "300x70@0,0");

  // A child that clips what is in it adds its own box alone.
  tree.SetStyle(child, "height: 10px; overflow: hidden");
  EXPECT_EQ(OverflowOf(box), "100x50@0,0");
  tree.SetStyle(child, "height: 10px; overflow-x: clip");
  EXPECT_EQ(OverflowOf(box), "100x70@0,0");
}

TEST(ScrollableOverflowCalculatorTest, RelativePosition) {
  BoxTreeForTest tree;
  LayoutBox* const box =
      tree.AddBox(&tree.View(), "width: 100px; height: 50px");
  tree.AddBox(box, "position: relative; left: 50px; height: 10px");
  EXPECT_EQ(OverflowOf(box), "150x50@0,0");
}

TEST(ScrollableOverflowCalculatorTest, ScrollContainer) {
  BoxTreeForTest tree;
  // What is left of it or above it cannot be scrolled to, and the padding goes
  // around the content.
  LayoutBox* const box = tree.AddBox(
      &tree.View(), "width: 80px; height: 30px; padding: 10px; overflow: auto");
  tree.AddBox(box, "height: 100px; margin-left: -30px");
  EXPECT_EQ(OverflowOf(box), "85x120@0,0");
}

TEST(ScrollableOverflowCalculatorTest, MarginsInAScrollContainer) {
  BoxTreeForTest tree;
  LayoutBox* const box =
      tree.AddBox(&tree.View(), "width: 100px; height: 50px; overflow: hidden");
  tree.AddBox(box, "width: 120px; height: 60px; margin: 5px 10px 20px");
  EXPECT_EQ(OverflowOf(box), "140x85@0,0");
}

TEST(ScrollableOverflowCalculatorTest, RightToLeftScrollContainer) {
  BoxTreeForTest tree;
  // The vertical scrollbar is on the left, and the content starts on the right.
  LayoutBox* const box =
      tree.AddBox(&tree.View(),
                  "direction: rtl; width: 100px; height: 50px; "
                  "overflow: scroll");
  tree.AddBox(box, "width: 200px; height: 10px");
  EXPECT_EQ(OverflowOf(box), "200x35@-100,0");
}

}  // namespace

}  // namespace mitto
