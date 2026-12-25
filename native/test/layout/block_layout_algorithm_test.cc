// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Blink's tests of the layout of blocks, as far as they need no columns, and of
// lines only the room for ruby between them, and ours of what Blink tests with
// its web tests: margin-trim, the alignment of blocks and relative positions.
// Blink reads the fragments of some boxes by their number among their siblings,
// and these the boxes themselves.
//
// Upstream: third_party/blink/renderer/core/layout/block_layout_algorithm_test.cc

#include "mitto/layout/block_layout_algorithm.h"

#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/inline/fragment_item.h"
#include "mitto/layout/inline/fragment_items.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/length_utils.h"
#include "mitto/layout/min_max_sizes.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/test/layout/box_tree_for_test.h"
#include "mitto/test/layout/geometry_for_test.h"
#include "mitto/test/layout/inline_tree_for_test.h"
#include "mitto/test/unit_test.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

namespace {

// A document whose root element has a <body> with the user agent's margin.
class PageForTest : public BoxTreeForTest {
 public:
  explicit PageForTest(std::string_view body_style = "margin: 8px")
      : html_(AddBox(&View(), "display: flow-root")),
        body_(AddBox(html_, body_style)) {}

  LayoutBox* html() const { return html_; }
  LayoutBox* body() const { return body_; }

  void LayOut() { LayOutRoot(html_); }

 private:
  const cppgc::Persistent<LayoutBox> html_;
  const cppgc::Persistent<LayoutBox> body_;
};

// The min-content and max-content widths of what is in a box.
std::string MinMaxOf(LayoutBox* box) {
  const WritingDirectionMode writing_direction(WritingMode::kHorizontalTb,
                                               TextDirection::kLtr);
  ConstraintSpaceBuilder builder(writing_direction.GetWritingMode(),
                                 writing_direction, /*is_new_fc=*/false);
  builder.SetAvailableSize(LogicalSize(0, 0));
  builder.SetPercentageResolutionSize(LogicalSize(0, 0));
  const MinMaxSizes sizes =
      BlockNode(box)
          .ComputeMinMaxSizes(WritingMode::kHorizontalTb, SizeType::kContent,
                              builder.ToConstraintSpace(),
                              MinMaxSizesInput::Unconstrained())
          .sizes;
  return base::StrCat({base::NumberToString(sizes.min_size.ToDouble()), " ",
                       base::NumberToString(sizes.max_size.ToDouble())});
}

TEST(BlockLayoutAlgorithmTest, FixedSize) {
  BoxTreeForTest tree;
  LayoutBox* const box = tree.AddBox(&tree.View(), "width: 30px; height: 40px");
  LayOut(box, 100);
  EXPECT_EQ(Place(box), "30x40@0,0");
}

// Verifies that two children are laid out with the correct size and position.
TEST(BlockLayoutAlgorithmTest, LayoutBlockChildren) {
  BoxTreeForTest tree;
  LayoutBox* const container = tree.AddBox(&tree.View(), "width: 30px");
  LayoutBox* const first = tree.AddBox(container, "height: 20px");
  LayoutBox* const second = tree.AddBox(
      container, "height: 30px; margin-top: 5px; margin-bottom: 20px");
  LayOut(container, 100);
  EXPECT_EQ(Place(container), "30x55@0,0");
  EXPECT_EQ(Place(first), "30x20@0,0");
  EXPECT_EQ(Place(second), "30x30@0,25");
}

// Verifies that a child is laid out correctly if its writing mode is different
// from the parent's one.
TEST(BlockLayoutAlgorithmTest, LayoutBlockChildrenWithWritingMode) {
  BoxTreeForTest tree;
  LayoutBox* const container = tree.AddBox(&tree.View(), "");
  LayoutBox* const div1 = tree.AddBox(container, "writing-mode: vertical-lr");
  LayoutBox* const div2 =
      tree.AddBox(div1, "width: 50px; height: 50px; margin-left: 100px");
  LayOut(container, 500);
  EXPECT_EQ(Place(div1), "150x50@0,0");
  EXPECT_EQ(Place(div2), "50x50@100,0");
}

// Verifies that floats are positioned at the top of the first child that can
// determine its position after margins collapsed.
TEST(BlockLayoutAlgorithmTest, CollapsingMarginsCase1WithFloats) {
  PageForTest page;
  LayoutBox* const container = page.AddBox(
      page.body(),
      "height: 200px; width: 200px; margin-top: 10px; padding: 0 7px");
  LayoutBox* const left = page.AddBox(
      container,
      "float: left; height: 10px; width: 10px; padding: 10px; margin: 10px");
  LayoutBox* const right =
      page.AddBox(container, "float: right; height: 30px; width: 30px");
  LayoutBox* const first_child =
      page.AddBox(container, "margin-top: 20px; height: 10px");
  page.LayOut();
  // 20 = max(first child's margin top, container's margin top)
  EXPECT_EQ(Place(page.body()), "784x200@8,20");
  // Collapsed with body's margin.
  EXPECT_EQ(Place(container), "214x200@0,0");
  // Collapsed with container's margin.
  EXPECT_EQ(Place(first_child), "200x10@7,0");
  EXPECT_EQ(Place(left), "30x30@17,10");
  EXPECT_EQ(Place(right), "30x30@177,0");
}

// Verifies the collapsing margins case for the next pairs:
// - bottom margin of box and top margin of its next in-flow following sibling.
// - top and bottom margins of a box that does not establish a new block
//   formatting context and that has zero computed 'min-height', zero or 'auto'
//   computed 'height', and no in-flow children
TEST(BlockLayoutAlgorithmTest, CollapsingMarginsCase2WithFloats) {
  PageForTest page;
  LayoutBox* const first_child =
      page.AddBox(page.body(), "height: 50px; margin-bottom: 20px");
  page.AddBox(first_child, "margin-bottom: -15px");
  page.AddBox(first_child, "float: left; height: 30px; width: 30px");
  page.AddBox(first_child, "");
  LayoutBox* const float_between_nonempties =
      page.AddBox(page.body(), "float: left; height: 40px; width: 40px");
  LayoutBox* const second_child =
      page.AddBox(page.body(), "height: 50px; margin-top: 10px");
  page.AddBox(second_child, "float: left; height: 50px; width: 50px");
  page.AddBox(second_child, "");
  page.AddBox(second_child, "margin-top: -30px");
  LayoutBox* const empty5 = page.AddBox(page.body(), "");
  page.LayOut();

  // -7 = empty1's margin(-15) + body's margin(8)
  EXPECT_EQ(Place(page.body()), "784x90@8,-7");
  EXPECT_EQ(Place(first_child), "784x50@0,0");
  // 70 = first_child's height(50) + first child's margin-bottom(20)
  EXPECT_EQ(Place(float_between_nonempties), "40x40@0,70");
  // 40 = first_child's height(50) - margin's collapsing result(10)
  EXPECT_EQ(Place(second_child), "784x50@0,40");
  // 90 = first_child's height(50) + collapsed margins(-10) +
  // second child's height(50)
  EXPECT_EQ(Place(empty5), "784x0@0,90");
}

// Verifies the collapsing margins case for the next pair:
// - bottom margin of a last in-flow child and bottom margin of its parent if
//   the parent has 'auto' computed height
TEST(BlockLayoutAlgorithmTest, CollapsingMarginsCase3) {
  PageForTest page;
  LayoutBox* const container = page.AddBox(page.body(), "margin-bottom: 20px");
  page.AddBox(container, "margin-bottom: 200px; height: 50px");
  page.LayOut();
  // Margins are collapsed with the result 200 = std::max(20, 200)
  // The fragment size 258 == body's margin 8 + child's height 50 + 200
  EXPECT_EQ(Place(page.html()), "800x258@0,0");

  page.SetStyle(container, "margin-bottom: 20px; height: 50px");
  page.LayOut();
  // Margins are not collapsed, so fragment still has margins == 20.
  // The fragment size 78 == body's margin 8 + child's height 50 + 20
  EXPECT_EQ(Place(page.html()), "800x78@0,0");
}

// Verifies that 2 adjoining margins are not collapsed if there is padding or
// border that separates them.
TEST(BlockLayoutAlgorithmTest, CollapsingMarginsCase4) {
  PageForTest page;
  LayoutBox* const container = page.AddBox(
      page.body(), "margin: 30px 0; width: 200px; padding-top: 20px");
  LayoutBox* const child =
      page.AddBox(container, "margin: 200px 0; height: 50px");
  page.LayOut();
  // 500 = child's height 50 + 2xmargin 400 + padding-top 20 +
  // container's margin 30
  EXPECT_EQ(Place(page.html()), "800x500@0,0");
  // 30 = max(body's margin 8, container margin 30)
  EXPECT_EQ(Place(page.body()), "784x270@8,30");
  // 220 = container's padding top 20 + child's margin
  EXPECT_EQ(Place(child), "200x50@0,220");

  page.SetStyle(container, "margin: 30px 0; width: 200px");
  page.LayOut();
  // 450 = 2xmax(body's margin 8, container's margin 30, child's margin 200) +
  //       child's height 50
  EXPECT_EQ(Place(page.html()), "800x450@0,0");
  // 200 = (body's margin 8, container's margin 30, child's margin 200)
  EXPECT_EQ(Place(page.body()), "784x50@8,200");
  // 0 = collapsed margins
  EXPECT_EQ(Place(child), "200x50@0,0");
}

// Verifies that margins of 2 adjoining blocks with different writing modes
// get collapsed.
TEST(BlockLayoutAlgorithmTest, CollapsingMarginsCase5) {
  PageForTest page;
  LayoutBox* const container =
      page.AddBox(page.body(), "margin-top: 10px; writing-mode: vertical-lr");
  LayoutBox* const vertical =
      page.AddBox(container,
                  "writing-mode: vertical-lr; margin-right: 90px; "
                  "height: 70px; width: 30px");
  LayoutBox* const horizontal =
      page.AddBox(container, "margin-left: 100px; height: 60px; width: 30px");
  page.LayOut();
  // 10 = std::max(body's margin 8, container's margin top)
  // 70 = std::max(vertical height's 70, horizontal's height's 60)
  EXPECT_EQ(Place(page.body()), "784x70@8,10");
  // Container's margins are collapsed with body's fragment.
  EXPECT_EQ(Place(container), "160x70@0,0");
  EXPECT_EQ(Place(vertical), "30x70@0,0");
  // 130 = vertical's width 30 +
  //       std::max(vertical's margin right 90, horizontal's margin-left 100)
  EXPECT_EQ(Place(horizontal), "30x60@130,0");
}

// Verifies that the margin strut of a child with a different writing mode does
// not get used in the collapsing margins calculation.
TEST(BlockLayoutAlgorithmTest, CollapsingMarginsCase6) {
  BoxTreeForTest tree;
  LayoutBox* const container =
      tree.AddBox(&tree.View(), "width: 500px; height: 500px");
  LayoutBox* const div1 =
      tree.AddBox(container,
                  "margin-bottom: 10px; width: 10px; height: 60px; "
                  "writing-mode: vertical-rl");
  tree.AddBox(div1,
              "margin-left: -20px; width: 10px; writing-mode: vertical-rl");
  LayoutBox* const div3 =
      tree.AddBox(container, "margin-top: 40px; height: 60px");
  LayOut(container, 500);
  EXPECT_EQ(Place(div1), "10x60@0,0");
  // 100 = div1's height 60 + max(its margin bottom 10, div3's margin top 40)
  EXPECT_EQ(Place(div3), "500x60@0,100");
}

// Verifies that a child with clearance - which does nothing - still shifts its
// parent's offset.
TEST(BlockLayoutAlgorithmTest, CollapsingMarginsCase7) {
  PageForTest page("margin: 8px; width: 200px");
  LayoutBox* const zero = page.AddBox(page.body(), "margin-top: 10px");
  page.AddBox(zero, "float: right; width: 20px; height: 20px");
  LayoutBox* const inflow =
      page.AddBox(page.body(), "clear: left; height: 20px; margin-top: 20px");
  page.LayOut();
  EXPECT_EQ(Place(page.body()), "200x20@8,20");
  EXPECT_EQ(Place(zero), "200x0@0,0");
  EXPECT_EQ(Place(inflow), "200x20@0,0");
}

// An empty block level element (with margins collapsing through it) has
// non-trivial behavior with margins collapsing.
TEST(BlockLayoutAlgorithmTest, CollapsingMarginsEmptyBlockWithClearance) {
  PageForTest page(
      "position: relative; display: flow-root; width: 200px; margin: 8px");
  LayoutBox* const floating =
      page.AddBox(page.body(), "float: left; width: 50px; height: 50px");
  LayoutBox* const zero_top = page.AddBox(page.body(), "");
  LayoutBox* const zero = page.AddBox(page.body(), "clear: left");
  // This exists to produce complex margin struts.
  LayoutBox* const zero_inner = page.AddBox(zero, "");
  LayoutBox* const abs =
      page.AddBox(page.body(), "position: absolute; width: 20px; height: 20px");
  LayoutBox* const inflow = page.AddBox(page.body(), "height: 20px");
  const auto run_test = [&](std::string_view zero_top_margin_bottom,
                            std::string_view zero_inner_margins,
                            std::string_view zero_margin_bottom,
                            std::string_view inflow_margin_top) {
    page.SetStyle(zero_top,
                  base::StrCat({"margin-bottom: ", zero_top_margin_bottom}));
    page.SetStyle(zero_inner, base::StrCat({"margin: ", zero_inner_margins}));
    page.SetStyle(zero, base::StrCat({"clear: left; margin-bottom: ",
                                      zero_margin_bottom}));
    page.SetStyle(inflow, base::StrCat({"height: 20px; margin-top: ",
                                        inflow_margin_top}));
    page.LayOut();
    EXPECT_EQ(Place(floating), "50x50@0,0");
  };
  // The place that the absolutely positioned box would have in the flow.
  const auto static_top = [&] {
    return abs->GetStaticPosition().offset.block_offset;
  };

  // With no margins, all should be positioned at the float.
  run_test("0", "0", "0", "0");
  EXPECT_EQ(Place(zero), "200x0@0,50");
  EXPECT_EQ(static_top(), LayoutUnit(50));
  EXPECT_EQ(Place(inflow), "200x20@0,50");

  // A margin strut which resolves to -50 (-70 + 20) adjusts the position of
  // #zero to the float clearance.
  run_test("0", "-60px 0 20px", "-70px", "50px");
  // #zero is placed at the float, the margin strut is at:
  // 90 = (50 - (-60 + 20)).
  EXPECT_EQ(Place(zero), "200x0@0,50");
  // #abs estimates its position with the margin strut:
  // 40 = (90 + (-70 + 20)).
  EXPECT_EQ(static_top(), LayoutUnit(40));
  // #inflow has similar behavior to #abs, but includes its margin.
  // 70 = (90 + (-70 + 50))
  EXPECT_EQ(Place(inflow), "200x20@0,70");

  // A margin strut which resolves to 60 (-10 + 70) means that #zero doesn't
  // get adjusted to clear the float, and we have normal behavior.
  run_test("0", "70px 0 -10px", "-20px", "80px");
  // #zero is placed at 60 (-10 + 70).
  EXPECT_EQ(Place(zero), "200x0@0,60");
  // #abs estimates its position with the margin strut:
  // 50 = (0 + (-20 + 70)).
  EXPECT_EQ(static_top(), LayoutUnit(50));
  // #inflow has similar behavior to #abs, but includes its margin.
  // 60 = (0 + (-20 + 80))
  EXPECT_EQ(Place(inflow), "200x20@0,60");

  // #zero-top produces a margin which needs to be ignored, as #zero is
  // affected by clearance, it needs to have layout performed again, starting
  // with an empty margin strut.
  run_test("30px", "20px 0 -10px", "0", "25px");
  // #zero is placed at the float, the margin strut is at:
  // 40 = (50 - (-10 + 20)).
  EXPECT_EQ(Place(zero), "200x0@0,50");
  // The margin strut is now disjoint, this is placed at:
  // 55 = (40 + (-10 + 25))
  EXPECT_EQ(Place(inflow), "200x20@0,55");
}

// Tests that when auto margins are applied to a new formatting context, they
// are applied within the layout opportunity.
TEST(BlockLayoutAlgorithmTest, NewFormattingContextAutoMargins) {
  BoxTreeForTest tree;
  LayoutBox* const container = tree.AddBox(
      &tree.View(), "width: 200px; direction: rtl; display: flow-root");
  LayoutBox* const floating =
      tree.AddBox(container, "width: 100px; height: 60px; float: left");
  constexpr std::string_view kNewFc =
      "direction: rtl; width: 50px; height: 20px; overflow: hidden; ";
  LayoutBox* const right_auto =
      tree.AddBox(container, base::StrCat({kNewFc, "margin-right: auto"}));
  LayoutBox* const both_auto =
      tree.AddBox(container, base::StrCat({kNewFc,
                                           "margin-left: auto; "
                                           "margin-right: auto"}));
  LayoutBox* const left_auto =
      tree.AddBox(container, base::StrCat({kNewFc, "margin-left: auto"}));
  LayOut(container, 800);
  EXPECT_EQ(Place(container), "200x60@0,0");
  EXPECT_EQ(Place(floating), "100x60@0,0");
  EXPECT_EQ(Place(right_auto), "50x20@100,0");
  EXPECT_EQ(Place(both_auto), "50x20@125,20");
  EXPECT_EQ(Place(left_auto), "50x20@150,40");
}

// Verifies that a box's size includes its borders and padding, and that
// children are positioned inside the content box.
TEST(BlockLayoutAlgorithmTest, BorderAndPadding) {
  BoxTreeForTest tree;
  LayoutBox* const container = tree.AddBox(&tree.View(), "");
  LayoutBox* const div1 =
      tree.AddBox(container,
                  "width: 100px; height: 100px; border-width: 1px 2px 3px 4px; "
                  "padding: 5px 6px 7px 8px");
  LayoutBox* const div2 = tree.AddBox(div1, "");
  LayOut(container, 1000);
  EXPECT_EQ(Place(div1), "120x116@0,0");
  EXPECT_EQ(Place(div2), "100x0@12,6");
}

TEST(BlockLayoutAlgorithmTest, PercentageResolutionSize) {
  BoxTreeForTest tree;
  LayoutBox* const container =
      tree.AddBox(&tree.View(), "width: 30px; padding-left: 10px");
  LayoutBox* const div1 = tree.AddBox(container, "width: 40%");
  LayOut(container, 100);
  EXPECT_EQ(Place(container), "40x0@0,0");
  EXPECT_EQ(Place(div1), "12x0@10,0");
}

// A very simple auto margin case. We rely on the tests in length_utils_test
// for the more complex cases; just make sure we handle auto at all here.
TEST(BlockLayoutAlgorithmTest, AutoMargin) {
  BoxTreeForTest tree;
  LayoutBox* const container =
      tree.AddBox(&tree.View(), "width: 30px; padding-left: 10px");
  LayoutBox* const first = tree.AddBox(
      container, "width: 10px; margin-left: auto; margin-right: auto");
  LayOut(container, 100);
  EXPECT_EQ(Place(container), "40x0@0,0");
  EXPECT_EQ(Place(first), "10x0@20,0");
}

// Verifies that floats can be correctly positioned if they are inside of nested
// empty blocks.
TEST(BlockLayoutAlgorithmTest, PositionFloatInsideEmptyBlocks) {
  PageForTest page;
  LayoutBox* const container =
      page.AddBox(page.body(), "height: 300px; width: 300px");
  LayoutBox* const empty1 =
      page.AddBox(container, "margin: 20px; padding: 0 20px");
  LayoutBox* const empty2 =
      page.AddBox(empty1, "margin: 15px; padding: 0 15px");
  LayoutBox* const left_float = page.AddBox(
      empty2,
      "float: left; height: 5px; width: 5px; padding: 10px; margin: 10px");
  LayoutBox* const right_float = page.AddBox(
      empty2, "float: right; height: 15px; width: 15px; margin: 15px 10px");
  page.LayOut();
  // 20 = std::max(empty1's margin, empty2's margin, body's margin)
  EXPECT_EQ(Place(page.body()), "784x300@8,20");
  EXPECT_EQ(Place(container), "300x300@0,0");
  // The vertical margins got collapsed, and 20 is empty1's margin.
  EXPECT_EQ(Place(empty1), "260x0@20,0");
  // 35 = empty1's padding(20) + empty2's margin(15)
  EXPECT_EQ(Place(empty2), "190x0@35,0");
  // 25 = left float's margin(10) + empty2's padding(15).
  EXPECT_EQ(Place(left_float), "25x25@25,10");
  // 150 = empty2's padding(15) + its content(160) - right float's margin(10) -
  // right float's width(15)
  EXPECT_EQ(Place(right_float), "15x15@150,15");
}

// Verifies that left/right floating and regular blocks can be positioned
// correctly by the algorithm.
TEST(BlockLayoutAlgorithmTest, PositionFloatFragments) {
  PageForTest page;
  LayoutBox* const container =
      page.AddBox(page.body(), "height: 200px; width: 200px");
  LayoutBox* const left_float =
      page.AddBox(container, "float: left; height: 30px; width: 30px");
  LayoutBox* const left_wide_float =
      page.AddBox(container, "float: left; height: 30px; width: 180px");
  LayoutBox* const regular =
      page.AddBox(container, "width: 40px; height: 40px");
  LayoutBox* const right_float =
      page.AddBox(container, "float: right; width: 50px; height: 50px");
  LayoutBox* const left_float_with_margin = page.AddBox(
      container, "float: left; height: 120px; margin: 10px; width: 120px");
  page.LayOut();
  EXPECT_EQ(Place(page.body()), "784x200@8,8");
  EXPECT_EQ(Place(left_float), "30x30@0,0");
  // left-wide-float is positioned right below left-float as it's too wide.
  EXPECT_EQ(Place(left_wide_float), "180x30@0,30");
  EXPECT_EQ(Place(regular), "40x40@0,0");
  // It's positioned right after our left_wide_float.
  // 150 = container's width 200 - right_float's width 50
  // 60 = left_wide_float's top 30 + its height 30
  EXPECT_EQ(Place(right_float), "50x50@150,60");
  // 70 = left_wide_float's top 30 + its height 30 +
  //      left-float-with-margin's margin(10)
  EXPECT_EQ(Place(left_float_with_margin), "120x120@10,70");
}

// Verifies that the block layout algorithm respects "clear" CSS property.
TEST(BlockLayoutAlgorithmTest, PositionFragmentsWithClear) {
  PageForTest page;
  LayoutBox* const container =
      page.AddBox(page.body(), "height: 200px; width: 200px");
  page.AddBox(container, "float: left; height: 30px; width: 30px");
  page.AddBox(container, "float: right; height: 170px; width: 40px");
  LayoutBox* const clearance = page.AddBox(container, "");
  LayoutBox* const block =
      page.AddBox(container, "margin: 40px; height: 60px; width: 60px");
  LayoutBox* const adjoining_clearance = page.AddBox(
      container, "clear: left; height: 20px; width: 20px; margin: 30px");
  const auto run_with_clearance = [&](std::string_view clear) {
    page.SetStyle(clearance,
                  base::StrCat({"height: 60px; width: 60px; margin: 20px; "
                                "clear: ",
                                clear}));
    page.LayOut();
    EXPECT_EQ(Place(container), "200x200@0,0");
  };

  run_with_clearance("none");
  // 20 = std::max(body's margin 8, clearance's margins 20)
  EXPECT_EQ(Place(page.body()), "784x200@8,20");
  // 0 = collapsed margins
  EXPECT_EQ(Place(clearance), "60x60@20,0");
  // 100 = clearance's height 60 +
  //       std::max(clearance's margins 20, block's margins 40)
  EXPECT_EQ(Place(block), "60x60@40,100");
  // 200 = 100 + block's height 60 + max(adjoining_clearance's margins 30,
  //                                     block's margins 40)
  EXPECT_EQ(Place(adjoining_clearance), "20x20@30,200");

  // With "both" the same as with "right".
  for (const std::string_view clear : {"right", "both"}) {
    SCOPED_TRACE(std::string(clear));
    run_with_clearance(clear);
    // 8 = body's margin. This doesn't collapse its margins with 'clearance'
    // block as it's not an adjoining block to body.
    EXPECT_EQ(Place(page.body()), "784x200@8,8");
    // 170 = float-right's height
    EXPECT_EQ(Place(clearance), "60x60@20,170");
    // 270 = float-right's height + clearance's height 60 +
    //       max(clearance's margin 20, block margin 40)
    EXPECT_EQ(Place(block), "60x60@40,270");
    // 370 = block's offset 270 + block's height 60 +
    //       std::max(block's margin 40, adjoining_clearance's margin 30)
    EXPECT_EQ(Place(adjoining_clearance), "20x20@30,370");
  }

  run_with_clearance("left");
  EXPECT_EQ(Place(page.body()), "784x200@8,8");
  // 30 = float_left's height
  EXPECT_EQ(Place(clearance), "60x60@20,30");
  // 130 = float_left's height + clearance's height 60 +
  //       max(clearance's margin 20, block margin 40)
  EXPECT_EQ(Place(block), "60x60@40,130");
  // 230 = block's offset 130 + block's height 60 +
  //       std::max(block's margin 40, adjoining_clearance's margin 30)
  EXPECT_EQ(Place(adjoining_clearance), "20x20@30,230");
}

// Verifies that we compute the right min and max-content size.
TEST(BlockLayoutAlgorithmTest, ComputeMinMaxContent) {
  BoxTreeForTest tree;
  LayoutBox* const container = tree.AddBox(&tree.View(), "");
  tree.AddBox(container, "width: 20px");
  tree.AddBox(container, "width: 30px");
  EXPECT_EQ(MinMaxOf(container), "30 30");
}

TEST(BlockLayoutAlgorithmTest, ComputeMinMaxContentFloats) {
  BoxTreeForTest tree;
  LayoutBox* const container = tree.AddBox(&tree.View(), "");
  tree.AddBox(container, "float: left; width: 20px");
  tree.AddBox(container, "float: left; width: 30px");
  tree.AddBox(container, "float: right; width: 40px");
  EXPECT_EQ(MinMaxOf(container), "40 90");
}

TEST(BlockLayoutAlgorithmTest, ComputeMinMaxContentFloatsClearance) {
  BoxTreeForTest tree;
  LayoutBox* const container = tree.AddBox(&tree.View(), "");
  tree.AddBox(container, "float: left; width: 20px");
  tree.AddBox(container, "float: left; width: 30px");
  tree.AddBox(container, "float: right; width: 40px; clear: left");
  EXPECT_EQ(MinMaxOf(container), "40 50");
}

TEST(BlockLayoutAlgorithmTest, ComputeMinMaxContentNewFormattingContext) {
  BoxTreeForTest tree;
  LayoutBox* const container = tree.AddBox(&tree.View(), "");
  tree.AddBox(container, "float: left; width: 20px");
  tree.AddBox(container, "float: left; width: 30px");
  tree.AddBox(container, "display: flex; width: 40px; margin-left: 60px");
  EXPECT_EQ(MinMaxOf(container), "100 100");
}

TEST(BlockLayoutAlgorithmTest,
     ComputeMinMaxContentNewFormattingContextNegativeMargins) {
  BoxTreeForTest tree;
  LayoutBox* const container = tree.AddBox(&tree.View(), "");
  tree.AddBox(container, "float: left; width: 20px");
  tree.AddBox(container, "float: left; width: 30px");
  tree.AddBox(container, "display: flex; width: 40px; margin-left: -20px");
  EXPECT_EQ(MinMaxOf(container), "30 70");
}

TEST(BlockLayoutAlgorithmTest,
     ComputeMinMaxContentSingleNewFormattingContextNegativeMargins) {
  BoxTreeForTest tree;
  LayoutBox* const container = tree.AddBox(&tree.View(), "");
  tree.AddBox(container, "display: flex; width: 20px; margin-left: -40px");
  EXPECT_EQ(MinMaxOf(container), "0 0");
}

// Tests that we correctly handle shrink-to-fit
TEST(BlockLayoutAlgorithmTest, ShrinkToFit) {
  BoxTreeForTest tree;
  LayoutBox* const container = tree.AddBox(&tree.View(), "width: fit-content");
  tree.AddBox(container, "width: 20px");
  tree.AddBox(container, "width: 30px");
  LayOut(container, 100);
  EXPECT_EQ(Place(container), "30x0@0,0");
}

// Verifies that we position empty blocks and floats correctly inside of the
// block that establishes new BFC.
TEST(BlockLayoutAlgorithmTest, PositionEmptyBlocksInNewBfc) {
  PageForTest page;
  LayoutBox* const container = page.AddBox(page.body(), "overflow: hidden");
  page.AddBox(container,
              "float: left; height: 20px; width: 10px; margin: 15px");
  LayoutBox* const empty_block1 = page.AddBox(container, "margin: 8px");
  LayoutBox* const empty_block2 = page.AddBox(container, "margin-top: 50px");
  page.LayOut();
  EXPECT_EQ(Place(empty_block1), "768x0@8,8");
  EXPECT_EQ(Place(empty_block2), "784x0@0,50");
}

// Verifies that we can correctly position blocks with clearance and
// intruding floats.
TEST(BlockLayoutAlgorithmTest, PositionBlocksWithClearanceAndIntrudingFloats) {
  PageForTest page("margin: 80px");
  page.AddBox(page.body(), "float: left; width: 50px; height: 50px");
  page.AddBox(page.body(),
              "float: right; margin: 0 80px 0 10px; width: 50px; height: 80px");
  LayoutBox* const block1 =
      page.AddBox(page.body(), "height: 30px; margin: 130px 0 20px");
  LayoutBox* const container_clear = page.AddBox(page.body(), "clear: left");
  page.AddBox(container_clear, "margin-top: 30px");
  LayoutBox* const clears_right =
      page.AddBox(container_clear, "clear: right; height: 20px");
  page.LayOut();
  EXPECT_EQ(page.body()->PhysicalLocation().top, LayoutUnit(130));
  EXPECT_EQ(Place(block1), "640x30@0,0");
  // 60 = block1's height 30 + std::max(block1's margin 20, zero's margin 30)
  EXPECT_EQ(Place(container_clear), "640x40@0,60");
  // 20 = right-float's block end offset (130 + 80) -
  //      container_clear's top in the viewport 190
  EXPECT_EQ(Place(clears_right), "640x20@0,20");
}

// Verifies that we correctly position a new FC block with the Layout
// Opportunity iterator.
TEST(BlockLayoutAlgorithmTest, NewFcBlockWithAdjoiningFloatCollapsesMargins) {
  PageForTest page;
  LayoutBox* const container = page.AddBox(page.body(), "width: 200px");
  page.AddBox(container, "float: left; width: 100px; height: 30px");
  LayoutBox* const new_fc = page.AddBox(
      container, "contain: paint; margin-top: 20px; height: 50px; width: 80px");
  page.LayOut();
  // #new-fc is small enough to fit on the same line with #float.
  // 100 = float's width, 0 = no margin collapsing
  EXPECT_EQ(Place(new_fc), "80x50@100,0");
  // 8 = body's margins, 20 = new-fc's margin top(20) collapses with
  // body's margin(8)
  EXPECT_EQ(Place(page.body()), "784x50@8,20");

  page.SetStyle(new_fc,
                "contain: paint; margin-top: 20px; height: 50px; width: 120px");
  page.LayOut();
  // #new-fc is too wide to be positioned on the same line with #float
  // 30 = #float's height
  EXPECT_EQ(Place(new_fc), "120x50@0,30");
  // 8 = body's margins, no margin collapsing
  EXPECT_EQ(Place(page.body()), "784x80@8,8");
}

TEST(BlockLayoutAlgorithmTest, NewFcAvoidsFloats) {
  BoxTreeForTest tree;
  LayoutBox* const container = tree.AddBox(&tree.View(), "width: 200px");
  LayoutBox* const floating =
      tree.AddBox(container, "float: left; width: 100px; height: 30px");
  LayoutBox* const fc =
      tree.AddBox(container, "width: 150px; height: 120px; display: flow-root");
  LayOut(container, 1000);
  EXPECT_EQ(Place(container), "200x150@0,0");
  EXPECT_EQ(Place(floating), "100x30@0,0");
  EXPECT_EQ(Place(fc), "150x120@0,30");
}

TEST(BlockLayoutAlgorithmTest, ZeroBlockSizeAboveEdge) {
  BoxTreeForTest tree;
  LayoutBox* const container =
      tree.AddBox(&tree.View(), "width: 200px; display: flow-root");
  LayoutBox* const inflow =
      tree.AddBox(container, "width: 50px; height: 50px; margin-top: -70px");
  LayoutBox* const zero =
      tree.AddBox(container, "width: 70px; margin: 10px 0 30px 0");
  LayOutRoot(container);
  EXPECT_EQ(Place(container), "200x10@0,0");
  EXPECT_EQ(Place(inflow), "50x50@0,-70");
  EXPECT_EQ(Place(zero), "70x0@0,-10");
}

TEST(BlockLayoutAlgorithmTest, NewFcFirstChildIsZeroBlockSize) {
  BoxTreeForTest tree;
  LayoutBox* const container =
      tree.AddBox(&tree.View(), "width: 200px; display: flow-root");
  LayoutBox* const zero1 = tree.AddBox(
      container, "width: 50px; margin-top: -30px; margin-bottom: 10px");
  LayoutBox* const zero2 = tree.AddBox(
      container, "width: 70px; margin-top: 20px; margin-bottom: -40px");
  LayoutBox* const inflow =
      tree.AddBox(container, "width: 90px; height: 20px; margin-top: 30px");
  LayOutRoot(container);
  EXPECT_EQ(Place(container), "200x10@0,0");
  EXPECT_EQ(Place(zero1), "50x0@0,-30");
  EXPECT_EQ(Place(zero2), "70x0@0,-10");
  EXPECT_EQ(Place(inflow), "90x20@0,-10");
}

TEST(BlockLayoutAlgorithmTest, MarginTrim) {
  BoxTreeForTest tree;
  LayoutBox* const container = tree.AddBox(&tree.View(), "display: flow-root");
  LayoutBox* const first =
      tree.AddBox(container, "height: 10px; margin: 20px 0");
  LayoutBox* const second = tree.AddBox(container, "margin: 20px 0");
  // Its margin below collapses with that of the box that it is in.
  LayoutBox* const inner =
      tree.AddBox(second, "height: 10px; margin-bottom: 30px");
  LayOut(container, 100);
  EXPECT_EQ(Place(container), "100x90@0,0");
  EXPECT_EQ(Place(first), "100x10@0,20");
  EXPECT_EQ(Place(second), "100x10@0,50");

  tree.SetStyle(container, "display: flow-root; margin-trim: block-start");
  LayOut(container, 100);
  EXPECT_EQ(Place(container), "100x70@0,0");
  EXPECT_EQ(Place(first), "100x10@0,0");
  EXPECT_EQ(Place(second), "100x10@0,30");

  tree.SetStyle(container, "display: flow-root; margin-trim: block");
  LayOut(container, 100);
  EXPECT_EQ(Place(container), "100x40@0,0");
  EXPECT_EQ(Place(second), "100x10@0,30");
  EXPECT_EQ(Place(inner), "100x10@0,0");
}

TEST(BlockLayoutAlgorithmTest, AlignContent) {
  BoxTreeForTest tree;
  LayoutBox* const container = tree.AddBox(&tree.View(), "height: 100px");
  LayoutBox* const child =
      tree.AddBox(container, "height: 20px; margin-top: 10px");
  LayOut(container, 50);
  EXPECT_EQ(Place(child), "50x20@0,0");

  // Any value makes a formatting context, which keeps the margin in the box.
  tree.SetStyle(container, "height: 100px; align-content: start");
  LayOut(container, 50);
  EXPECT_EQ(Place(child), "50x20@0,10");

  tree.SetStyle(container, "height: 100px; align-content: center");
  LayOut(container, 50);
  EXPECT_EQ(Place(child), "50x20@0,45");

  tree.SetStyle(container, "height: 100px; align-content: end");
  LayOut(container, 50);
  EXPECT_EQ(Place(child), "50x20@0,80");
}

TEST(BlockLayoutAlgorithmTest, InlineAlignmentOfBlocks) {
  BoxTreeForTest tree;
  LayoutBox* const container = tree.AddBox(&tree.View(), "");
  LayoutBox* const child = tree.AddBox(container, "width: 20px");
  LayOut(container, 100);
  EXPECT_EQ(Place(child), "20x0@0,0");

  tree.SetStyle(container, "text-align: -webkit-center");
  LayOut(container, 100);
  EXPECT_EQ(Place(child), "20x0@40,0");

  tree.SetStyle(container, "text-align: -webkit-right");
  LayOut(container, 100);
  EXPECT_EQ(Place(child), "20x0@80,0");

  tree.SetStyle(container, "");
  tree.SetStyle(child, "width: 20px; justify-self: center");
  LayOut(container, 100);
  EXPECT_EQ(Place(child), "20x0@40,0");

  tree.SetStyle(container, "direction: rtl");
  tree.SetStyle(child, "width: 20px");
  LayOut(container, 100);
  EXPECT_EQ(Place(child), "20x0@80,0");
}

TEST(BlockLayoutAlgorithmTest, RelativePositions) {
  BoxTreeForTest tree;
  LayoutBox* const container =
      tree.AddBox(&tree.View(), "height: 200px; padding-left: 5px");
  LayoutBox* const first = tree.AddBox(
      container, "position: relative; left: 10px; top: 20%; height: 10px");
  LayoutBox* const second = tree.AddBox(
      container, "position: relative; right: 10px; bottom: 3px; height: 10px");
  LayOut(container, 100);
  EXPECT_EQ(Place(first), "95x10@15,40");
  // The place in the flow of what comes after stays the same.
  EXPECT_EQ(Place(second), "95x10@-5,7");
}

// The two rubies below have lines as high as their text, so that what is over
// the base finds no room in the line.
constexpr std::u16string_view kTargetRuby =
    u"<ruby style='line-height: 10px'>base"
    u"<rt style='font-size: 20px; line-height: 20px'>annotation</rt></ruby>";

// A tree whose view knows of the ruby in it, as a document's does.
void LayOutWithAnnotations(const InlineTreeForTest& tree) {
  tree.Block().View()->SetContainsAnnotations();
  tree.Update();
}

LayoutUnit TopOfFirstLine(const InlineTreeForTest& tree,
                          std::u16string_view id) {
  const FragmentItems* const items =
      To<LayoutBox>(tree.BoxOf(id)).GetPhysicalFragment(0)->Items();
  CHECK(items);
  return (*items)[0].OffsetInContainerFragment().top;
}

// The lines in the next two tests are where Chrome 157 has them with a web font
// that has the numbers of this one.

// Annotations over the first line take the padding and the margin over it.
// Blink's ComputeInitialBlockStartAnnotationSpace asks the algorithm for that
// room, and this reads where the line goes.
TEST(BlockLayoutAlgorithmTest, BlockStartAnnotationSpace) {
  const auto top = [](std::u16string_view style) {
    const InlineTreeForTest tree(base::StrCat(
        {u"<div style='display: flow-root; font-family: Consolas; "
         u"font-size: 10px; line-height: 10px'><div id=target style='",
         style, u"'>", kTargetRuby, u"</div></div>"}));
    LayOutWithAnnotations(tree);
    return TopOfFirstLine(tree, u"target");
  };
  // The annotation reaches 28 pixels over the baseline, and the line only 8.
  constexpr LayoutUnit kPushDown(20);
  EXPECT_EQ(top(u""), kPushDown);

  // 20 pixels of margin and 10 of padding.
  EXPECT_EQ(top(u"margin-top: 20px; padding-top: 10px"), LayoutUnit(10));
  // The margin is out of reach over a border, in another formatting context and
  // when it is negative.
  EXPECT_EQ(
      top(u"margin-top: 20px; padding-top: 10px; border-width: 5px 0px 0px"),
      kPushDown + 5);
  EXPECT_EQ(top(u"margin-top: 20px; padding-top: 10px; overflow: hidden"),
            kPushDown);
  EXPECT_EQ(top(u"margin-top: 20px; padding-top: 10px; contain: paint"),
            kPushDown);
  EXPECT_EQ(top(u"margin-top: -20px; padding-top: 10px"), kPushDown);
}

TEST(BlockLayoutAlgorithmTest, PreviousSiblingBlockEndAnnotationSpace) {
  const std::u16string previous_ruby =
      u"<ruby style='line-height: 60px; ruby-position: under'>base"
      u"<rt style='font-size: 5px; line-height: 5px'>annotation</rt></ruby>";
  const auto container = [](std::u16string_view content) {
    return base::StrCat(
        {u"<div style='width: 200px; font-family: Consolas; font-size: 10px; "
         u"line-height: 10px'>",
         content, u"</div>"});
  };
  const auto target = [](std::u16string_view style) {
    return base::StrCat(
        {u"<div id=target style='", style, u"'>", kTargetRuby, u"</div>"});
  };
  // `top` is how far the target's annotation, which lacks 20 pixels, pushes its
  // line down.
  struct Case {
    std::u16string_view previous_style;
    std::u16string previous;
    std::u16string_view target_style;
    int space;
    int top;
  };
  for (const Case& test : {
           Case{u"", previous_ruby, u"", 19, 1},
           // It is not high enough for its content, which overflows.
           Case{u"height: 10px", base::StrCat({u"line1<br>", previous_ruby}),
                u"", 0, 20},
           Case{u"border-width: 0px 0px 5px", previous_ruby, u"", 0, 20},
           Case{u"overflow: hidden", previous_ruby, u"", 0, 20},
           Case{u"writing-mode: vertical-rl", previous_ruby, u"", 0, 20},
           // It has no ruby, but room under its text: less than the annotation
           // needs, as much, and more.
           Case{u"line-height: 40px", u"normal text", u"", 14, 6},
           Case{u"line-height: 50px", u"normal text", u"", 19, 1},
           Case{u"line-height: 52px", u"normal text", u"", 20, 0},
           Case{u"line-height: 60px", u"normal text", u"", 24, 0},
           Case{u"", previous_ruby, u"overflow: clip", 19, 1},
       }) {
    SCOPED_TRACE(
        base::StrCat({test.previous_style, u" | ", test.target_style}));
    const InlineTreeForTest tree(container(
        base::StrCat({u"<div id=previous style='", test.previous_style, u"'>",
                      test.previous, u"</div>", target(test.target_style)})));
    LayOutWithAnnotations(tree);
    EXPECT_EQ(To<LayoutBox>(tree.BoxOf(u"previous"))
                  .GetLayoutResult(0)
                  ->BlockEndAnnotationSpace(),
              LayoutUnit(test.space));
    EXPECT_EQ(TopOfFirstLine(tree, u"target"), LayoutUnit(test.top));
  }
}

}  // namespace

}  // namespace mitto
