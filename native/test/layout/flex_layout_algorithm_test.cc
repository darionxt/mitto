// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Blink's tests of the layout of flexible boxes, and ours. Blink checks what
// DevTools shows of the lines and their items, which is not here, so these
// check the places of the items' boxes. The places are those that Chrome for
// Testing 157.0.8103.79 gave for the same boxes in a block 800px wide. Blink's
// tests of gap decorations, of fragmentation and of use counters have nothing
// to check here, and those of text and images wait for them.
//
// Upstream: third_party/blink/renderer/core/layout/flex/flex_layout_algorithm_test.cc

#include "mitto/layout/flex/flex_layout_algorithm.h"

#include <algorithm>
#include <array>
#include <string>
#include <vector>

#include "base/containers/span.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/dom/node.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/geometry/static_position.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/length_utils.h"
#include "mitto/layout/min_max_sizes.h"
#include "mitto/test/layout/box_tree_for_test.h"
#include "mitto/test/layout/geometry_for_test.h"
#include "mitto/test/unit_test.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

namespace {

// The min-content and max-content widths of a box.
std::string MinMaxOf(LayoutBox* box) {
  const WritingDirectionMode writing_direction(WritingMode::kHorizontalTb,
                                               TextDirection::kLtr);
  ConstraintSpaceBuilder builder(writing_direction.GetWritingMode(),
                                 writing_direction, /*is_new_fc=*/true);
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

// Which of `items` the nodes are of, in the order that reading-flow gives them.
std::vector<int> ReadingFlowOrder(const LayoutBox* box,
                                  base::span<LayoutBox* const> items) {
  std::vector<int> order;
  for (const cppgc::Member<Node>& node : box->ReadingFlowNodes()) {
    const auto item = std::ranges::find(items, node.Get(), &LayoutBox::GetNode);
    order.push_back(
        item == items.end() ? -1 : static_cast<int>(item - items.begin()));
  }
  return order;
}

TEST(FlexLayoutAlgorithmTest, DevtoolsBasic) {
  BoxTreeForTest tree;
  LayoutBox* const flexbox =
      tree.AddBox(&tree.View(), "display: flex; width: 100px");
  LayoutBox* const first = tree.AddBox(flexbox, "flex-grow: 1; height: 50px");
  LayoutBox* const second = tree.AddBox(flexbox, "flex-grow: 1");
  LayOut(flexbox, 800);
  EXPECT_EQ(Place(flexbox), "100x50@0,0");
  EXPECT_EQ(Place(first), "50x50@0,0");
  EXPECT_EQ(Place(second), "50x50@50,0");
}

TEST(FlexLayoutAlgorithmTest, DevtoolsWrap) {
  BoxTreeForTest tree;
  LayoutBox* const flexbox =
      tree.AddBox(&tree.View(), "display: flex; width: 100px; flex-wrap: wrap");
  LayoutBox* const first =
      tree.AddBox(flexbox, "min-width: 100px; height: 50px");
  LayoutBox* const second =
      tree.AddBox(flexbox, "flex: 1 0 20px; height: 90px");
  LayOut(flexbox, 800);
  EXPECT_EQ(Place(flexbox), "100x140@0,0");
  EXPECT_EQ(Place(first), "100x50@0,0");
  EXPECT_EQ(Place(second), "100x90@0,50");
}

TEST(FlexLayoutAlgorithmTest, DevtoolsCoordinates) {
  BoxTreeForTest tree;
  // The block that places the flexbox at its margin, which a box that is laid
  // out alone has no place for.
  LayoutBox* const container = tree.AddBox(&tree.View(), "display: block");
  LayoutBox* const flexbox = tree.AddBox(
      container,
      "display: flex; width: 100px; flex-wrap: wrap; border-width: 2px 0 0 3px;"
      "padding: 3px 0 0 5px; margin-left: 19px");
  LayoutBox* const first =
      tree.AddBox(flexbox, "margin-left: 5px; min-width: 95px; height: 50px");
  LayoutBox* const second =
      tree.AddBox(flexbox, "flex: 1 0 20px; height: 90px");
  LayOut(container, 800);
  EXPECT_EQ(Place(flexbox), "108x145@19,0");
  EXPECT_EQ(Place(first), "95x50@13,5");
  EXPECT_EQ(Place(second), "100x90@8,55");
}

TEST(FlexLayoutAlgorithmTest, DevtoolsOverflow) {
  BoxTreeForTest tree;
  LayoutBox* const flexbox = tree.AddBox(
      &tree.View(), "display: flex; width: 100px; border-width: 0 3px 0 1px");
  LayoutBox* const item =
      tree.AddBox(flexbox, "min-width: 150px; height: 75px");
  LayOut(flexbox, 800);
  EXPECT_EQ(Place(flexbox), "104x75@0,0");
  EXPECT_EQ(Place(item), "150x75@1,0");
}

// A relative position moves the item, and leaves it on its line.
TEST(FlexLayoutAlgorithmTest, DevtoolsWithRelPosItem) {
  BoxTreeForTest tree;
  LayoutBox* const flexbox = tree.AddBox(&tree.View(), "display: flex");
  LayoutBox* const first = tree.AddBox(flexbox, "flex: 0 0 50px; height: 50px");
  LayoutBox* const second = tree.AddBox(
      flexbox,
      "flex: 0 0 50px; height: 50px; position: relative; top: 60px; "
      "left: -10px");
  LayOut(flexbox, 800);
  EXPECT_EQ(Place(flexbox), "800x50@0,0");
  EXPECT_EQ(Place(first), "50x50@0,0");
  EXPECT_EQ(Place(second), "50x50@40,60");
}

TEST(FlexLayoutAlgorithmTest, DevtoolsColumnWrap) {
  BoxTreeForTest tree;
  LayoutBox* const flexbox = tree.AddBox(
      &tree.View(),
      "display: flex; flex-direction: column; flex-wrap: wrap; width: 300px; "
      "height: 100px");
  LayoutBox* const item = tree.AddBox(flexbox, "height: 200px");
  LayoutBox* const inner = tree.AddBox(item, "height: 90%");
  LayOut(flexbox, 800);
  EXPECT_EQ(Place(flexbox), "300x100@0,0");
  EXPECT_EQ(Place(item), "300x100@0,0");
  EXPECT_EQ(Place(inner), "300x90@0,0");
}

TEST(FlexLayoutAlgorithmTest, DevtoolsColumnWrapOrtho) {
  BoxTreeForTest tree;
  LayoutBox* const flexbox = tree.AddBox(
      &tree.View(),
      "display: flex; flex-direction: column; flex-wrap: wrap; width: 300px; "
      "height: 100px");
  LayoutBox* const item =
      tree.AddBox(flexbox, "height: 200px; writing-mode: vertical-lr");
  // The tree's boxes inherit no style, where Chrome's inherit writing-mode.
  LayoutBox* const inner =
      tree.AddBox(item, "width: 90%; writing-mode: vertical-lr");
  LayOut(flexbox, 800);
  EXPECT_EQ(Place(flexbox), "300x100@0,0");
  EXPECT_EQ(Place(item), "300x100@0,0");
  EXPECT_EQ(Place(inner), "270x100@0,0");
}

TEST(FlexLayoutAlgorithmTest, DevtoolsRowWrapOrtho) {
  BoxTreeForTest tree;
  LayoutBox* const flexbox = tree.AddBox(
      &tree.View(),
      "display: flex; flex-wrap: wrap; width: 300px; height: 100px");
  LayoutBox* const item =
      tree.AddBox(flexbox, "height: 200px; writing-mode: vertical-lr");
  // The tree's boxes inherit no style, where Chrome's inherit writing-mode.
  LayoutBox* const first =
      tree.AddBox(item, "width: 90%; writing-mode: vertical-lr");
  LayoutBox* const second =
      tree.AddBox(item, "height: 90%; writing-mode: vertical-lr");
  LayOut(flexbox, 800);
  EXPECT_EQ(Place(flexbox), "300x100@0,0");
  EXPECT_EQ(Place(item), "0x200@0,0");
  EXPECT_EQ(Place(first), "0x200@0,0");
  EXPECT_EQ(Place(second), "0x180@0,0");
}

// An item whose scrollbar comes with its layout is laid out again, and the
// scrollbar goes once the content fits. Blink's test makes the scrollbar 10px
// wide with ::-webkit-scrollbar, for which these boxes have no rules, and
// checks only that the layouts end. Here it is 15px wide, as Chrome's are on
// Windows.
TEST(FlexLayoutAlgorithmTest, DevtoolsAutoScrollbar) {
  BoxTreeForTest tree;
  LayoutBox* const flexbox =
      tree.AddBox(&tree.View(), "display: flex; height: 100px");
  LayoutBox* const item = tree.AddBox(flexbox, "overflow: auto; width: 100px");
  LayoutBox* const inner = tree.AddBox(item, "height: 200px");
  LayOut(flexbox, 800);
  EXPECT_EQ(Place(item), "100x100@0,0");
  EXPECT_EQ(Place(inner), "85x200@0,0");

  BoxTreeForTest::SetStyle(inner, "height: 50px");
  LayOut(flexbox, 800);
  EXPECT_EQ(Place(item), "100x100@0,0");
  EXPECT_EQ(Place(inner), "100x50@0,0");
}

TEST(FlexLayoutAlgorithmTest, JustifyContent) {
  struct {
    const char* justify_content;
    std::array<const char*, 3> places;
  } const kCases[] = {
      {"center", {"20x10@70,0", "20x10@90,0", "20x10@110,0"}},
      {"flex-end", {"20x10@140,0", "20x10@160,0", "20x10@180,0"}},
      {"space-between", {"20x10@0,0", "20x10@90,0", "20x10@180,0"}},
      {"space-around",
       {"20x10@23.328125,0", "20x10@90,0", "20x10@156.65625,0"}},
      {"space-evenly", {"20x10@35,0", "20x10@90,0", "20x10@145,0"}},
  };
  for (const auto& test_case : kCases) {
    SCOPED_TRACE(test_case.justify_content);
    BoxTreeForTest tree;
    LayoutBox* const flexbox =
        tree.AddBox(&tree.View(), base::StrCat({"display: flex; width: 200px; "
                                                "justify-content: ",
                                                test_case.justify_content}));
    std::array<LayoutBox*, 3> items;
    for (LayoutBox*& item : items) {
      item = tree.AddBox(flexbox, "width: 20px; height: 10px");
    }
    LayOut(flexbox, 800);
    EXPECT_EQ(Place(flexbox), "200x10@0,0");
    for (size_t i = 0; i < 3; ++i) {
      EXPECT_EQ(Place(items[i]), test_case.places[i]);
    }
  }
}

// The space that does not divide evenly goes to the gaps in the middle.
TEST(FlexLayoutAlgorithmTest, JustifyContentUnevenSpace) {
  BoxTreeForTest tree;
  LayoutBox* const flexbox = tree.AddBox(
      &tree.View(),
      "display: flex; width: 100px; justify-content: space-between");
  LayoutBox* items[4];
  for (LayoutBox*& item : items) {
    item = tree.AddBox(flexbox, "width: 0px; height: 10px");
  }
  LayOut(flexbox, 800);
  EXPECT_EQ(Place(items[0]), "0x10@0,0");
  EXPECT_EQ(Place(items[1]), "0x10@33.328125,0");
  EXPECT_EQ(Place(items[2]), "0x10@66.671875,0");
  EXPECT_EQ(Place(items[3]), "0x10@100,0");
}

TEST(FlexLayoutAlgorithmTest, AlignItems) {
  BoxTreeForTest tree;
  LayoutBox* const center = tree.AddBox(
      &tree.View(),
      "display: flex; width: 100px; height: 100px; align-items: center");
  LayoutBox* const center_short =
      tree.AddBox(center, "width: 20px; height: 10px");
  LayoutBox* const center_tall =
      tree.AddBox(center, "width: 20px; height: 30px");
  LayoutBox* const center_auto = tree.AddBox(center, "width: 20px");
  LayOut(center, 800);
  EXPECT_EQ(Place(center_short), "20x10@0,45");
  EXPECT_EQ(Place(center_tall), "20x30@20,35");
  EXPECT_EQ(Place(center_auto), "20x0@40,50");

  LayoutBox* const end = tree.AddBox(
      &tree.View(),
      "display: flex; width: 100px; height: 100px; align-items: flex-end");
  LayoutBox* const end_short = tree.AddBox(end, "width: 20px; height: 10px");
  LayoutBox* const end_tall = tree.AddBox(end, "width: 20px; height: 30px");
  LayOut(end, 800);
  EXPECT_EQ(Place(end_short), "20x10@0,90");
  EXPECT_EQ(Place(end_tall), "20x30@20,70");

  LayoutBox* const stretch =
      tree.AddBox(&tree.View(), "display: flex; width: 100px; height: 100px");
  LayoutBox* const stretch_auto = tree.AddBox(stretch, "width: 20px");
  LayoutBox* const stretch_fixed =
      tree.AddBox(stretch, "width: 20px; height: 30px");
  LayOut(stretch, 800);
  EXPECT_EQ(Place(stretch_auto), "20x100@0,0");
  EXPECT_EQ(Place(stretch_fixed), "20x30@20,0");
}

TEST(FlexLayoutAlgorithmTest, AlignSelf) {
  BoxTreeForTest tree;
  LayoutBox* const flexbox = tree.AddBox(
      &tree.View(),
      "display: flex; width: 100px; height: 100px; align-items: flex-end");
  LayoutBox* const start =
      tree.AddBox(flexbox, "width: 20px; height: 10px; align-self: flex-start");
  LayoutBox* const center =
      tree.AddBox(flexbox, "width: 20px; height: 10px; align-self: center");
  LayoutBox* const stretch =
      tree.AddBox(flexbox, "width: 20px; align-self: stretch");
  LayOut(flexbox, 800);
  EXPECT_EQ(Place(start), "20x10@0,0");
  EXPECT_EQ(Place(center), "20x10@20,45");
  EXPECT_EQ(Place(stretch), "20x100@40,0");
}

TEST(FlexLayoutAlgorithmTest, Directions) {
  for (const char* const style :
       {"display: flex; width: 100px; flex-direction: row-reverse",
        "display: flex; width: 100px; direction: rtl"}) {
    SCOPED_TRACE(style);
    BoxTreeForTest tree;
    LayoutBox* const flexbox = tree.AddBox(&tree.View(), style);
    LayoutBox* const first = tree.AddBox(flexbox, "width: 10px; height: 10px");
    LayoutBox* const second = tree.AddBox(flexbox, "width: 20px; height: 10px");
    LayOut(flexbox, 800);
    EXPECT_EQ(Place(flexbox), "100x10@0,0");
    EXPECT_EQ(Place(first), "10x10@90,0");
    EXPECT_EQ(Place(second), "20x10@70,0");
  }
}

TEST(FlexLayoutAlgorithmTest, Column) {
  BoxTreeForTest tree;
  LayoutBox* const column = tree.AddBox(
      &tree.View(), "display: flex; flex-direction: column; height: 100px");
  LayoutBox* const first = tree.AddBox(column, "height: 10px");
  LayoutBox* const second = tree.AddBox(column, "height: 20px; width: 30px");
  LayOut(column, 800);
  EXPECT_EQ(Place(column), "800x100@0,0");
  EXPECT_EQ(Place(first), "800x10@0,0");
  EXPECT_EQ(Place(second), "30x20@0,10");

  LayoutBox* const reverse = tree.AddBox(
      &tree.View(),
      "display: flex; flex-direction: column-reverse; height: 100px");
  LayoutBox* const reverse_first = tree.AddBox(reverse, "height: 10px");
  LayoutBox* const reverse_second = tree.AddBox(reverse, "height: 20px");
  LayOut(reverse, 800);
  EXPECT_EQ(Place(reverse_first), "800x10@0,90");
  EXPECT_EQ(Place(reverse_second), "800x20@0,70");
}

TEST(FlexLayoutAlgorithmTest, AlignContent) {
  BoxTreeForTest tree;
  LayoutBox* const wrap_reverse = tree.AddBox(
      &tree.View(),
      "display: flex; flex-wrap: wrap-reverse; width: 100px; height: 100px; "
      "align-content: flex-start");
  LayoutBox* const reverse_first =
      tree.AddBox(wrap_reverse, "width: 60px; height: 10px");
  LayoutBox* const reverse_second =
      tree.AddBox(wrap_reverse, "width: 60px; height: 20px");
  LayOut(wrap_reverse, 800);
  EXPECT_EQ(Place(reverse_first), "60x10@0,90");
  EXPECT_EQ(Place(reverse_second), "60x20@0,70");

  // `normal` stretches the lines.
  LayoutBox* const stretch = tree.AddBox(
      &tree.View(),
      "display: flex; flex-wrap: wrap; width: 100px; height: 100px");
  LayoutBox* const stretch_first =
      tree.AddBox(stretch, "width: 60px; height: 10px");
  LayoutBox* const stretch_second = tree.AddBox(stretch, "width: 60px");
  LayOut(stretch, 800);
  EXPECT_EQ(Place(stretch_first), "60x10@0,0");
  EXPECT_EQ(Place(stretch_second), "60x45@0,55");

  LayoutBox* const between = tree.AddBox(
      &tree.View(),
      "display: flex; flex-wrap: wrap; width: 100px; height: 100px; "
      "align-content: space-between");
  LayoutBox* const between_first =
      tree.AddBox(between, "width: 60px; height: 10px");
  LayoutBox* const between_second =
      tree.AddBox(between, "width: 60px; height: 20px");
  LayOut(between, 800);
  EXPECT_EQ(Place(between_first), "60x10@0,0");
  EXPECT_EQ(Place(between_second), "60x20@0,80");
}

TEST(FlexLayoutAlgorithmTest, Order) {
  BoxTreeForTest tree;
  LayoutBox* const flexbox = tree.AddBox(&tree.View(), "display: flex");
  LayoutBox* const first =
      tree.AddBox(flexbox, "order: 2; width: 10px; height: 10px");
  LayoutBox* const second =
      tree.AddBox(flexbox, "order: 1; width: 20px; height: 10px");
  LayoutBox* const third = tree.AddBox(flexbox, "width: 30px; height: 10px");
  LayOut(flexbox, 800);
  EXPECT_EQ(Place(first), "10x10@50,0");
  EXPECT_EQ(Place(second), "20x10@30,0");
  EXPECT_EQ(Place(third), "30x10@0,0");
}

TEST(FlexLayoutAlgorithmTest, AutoMargins) {
  BoxTreeForTest tree;
  LayoutBox* const centered =
      tree.AddBox(&tree.View(), "display: flex; width: 100px; height: 50px");
  LayoutBox* const item =
      tree.AddBox(centered, "margin: auto; width: 20px; height: 10px");
  LayOut(centered, 800);
  EXPECT_EQ(Place(item), "20x10@40,20");

  LayoutBox* const apart =
      tree.AddBox(&tree.View(), "display: flex; width: 100px");
  LayoutBox* const first =
      tree.AddBox(apart, "width: 20px; height: 10px; margin-right: auto");
  LayoutBox* const second = tree.AddBox(apart, "width: 20px; height: 10px");
  LayOut(apart, 800);
  EXPECT_EQ(Place(first), "20x10@0,0");
  EXPECT_EQ(Place(second), "20x10@80,0");
}

TEST(FlexLayoutAlgorithmTest, FlexFactors) {
  BoxTreeForTest tree;
  LayoutBox* const shrink =
      tree.AddBox(&tree.View(), "display: flex; width: 100px");
  LayoutBox* const shrink_first =
      tree.AddBox(shrink, "width: 80px; height: 10px");
  LayoutBox* const shrink_second =
      tree.AddBox(shrink, "width: 80px; height: 10px; flex-shrink: 3");
  LayOut(shrink, 800);
  EXPECT_EQ(Place(shrink_first), "65x10@0,0");
  EXPECT_EQ(Place(shrink_second), "35x10@65,0");

  LayoutBox* const grow =
      tree.AddBox(&tree.View(), "display: flex; width: 100px");
  LayoutBox* const grow_first =
      tree.AddBox(grow, "flex: 1 1 20px; height: 10px");
  LayoutBox* const grow_second =
      tree.AddBox(grow, "flex: 3 1 0px; height: 10px");
  LayOut(grow, 800);
  EXPECT_EQ(Place(grow_first), "40x10@0,0");
  EXPECT_EQ(Place(grow_second), "60x10@40,0");

  // An item that reaches its max-width is frozen, and the rest grows on.
  LayoutBox* const frozen =
      tree.AddBox(&tree.View(), "display: flex; width: 100px");
  LayoutBox* const frozen_first =
      tree.AddBox(frozen, "flex-grow: 1; max-width: 10px; height: 10px");
  LayoutBox* const frozen_second =
      tree.AddBox(frozen, "flex-grow: 1; height: 10px");
  LayOut(frozen, 800);
  EXPECT_EQ(Place(frozen_first), "10x10@0,0");
  EXPECT_EQ(Place(frozen_second), "90x10@10,0");
}

// min-width: auto keeps an item from shrinking under its content, unless it
// scrolls or has a min-width of its own.
TEST(FlexLayoutAlgorithmTest, AutoMinSize) {
  for (const auto& [item_style, place] :
       {std::pair{"width: 200px; height: 10px", "150x10@0,0"},
        std::pair{"width: 200px; height: 10px; overflow: hidden", "100x10@0,0"},
        std::pair{"width: 200px; height: 10px; min-width: 0px",
                  "100x10@0,0"}}) {
    SCOPED_TRACE(item_style);
    BoxTreeForTest tree;
    LayoutBox* const flexbox =
        tree.AddBox(&tree.View(), "display: flex; width: 100px");
    LayoutBox* const item = tree.AddBox(flexbox, item_style);
    LayoutBox* const content = tree.AddBox(item, "width: 150px; height: 10px");
    LayOut(flexbox, 800);
    EXPECT_EQ(Place(flexbox), "100x10@0,0");
    EXPECT_EQ(Place(item), place);
    EXPECT_EQ(Place(content), "150x10@0,0");
  }
}

TEST(FlexLayoutAlgorithmTest, Gaps) {
  BoxTreeForTest tree;
  LayoutBox* const flexbox = tree.AddBox(
      &tree.View(),
      "display: flex; flex-wrap: wrap; width: 100px; row-gap: 10px; "
      "column-gap: 5px");
  LayoutBox* items[3];
  for (LayoutBox*& item : items) {
    item = tree.AddBox(flexbox, "width: 40px; height: 10px");
  }
  LayOut(flexbox, 800);
  EXPECT_EQ(Place(flexbox), "100x30@0,0");
  EXPECT_EQ(Place(items[0]), "40x10@0,0");
  EXPECT_EQ(Place(items[1]), "40x10@45,0");
  EXPECT_EQ(Place(items[2]), "40x10@0,20");

  LayoutBox* const percent =
      tree.AddBox(&tree.View(), "display: flex; width: 200px; column-gap: 10%");
  tree.AddBox(percent, "width: 20px; height: 10px");
  LayoutBox* const second = tree.AddBox(percent, "width: 20px; height: 10px");
  LayOut(percent, 800);
  EXPECT_EQ(Place(second), "20x10@40,0");
}

TEST(FlexLayoutAlgorithmTest, ColumnPercentFlexBasis) {
  BoxTreeForTest tree;
  LayoutBox* const flexbox = tree.AddBox(
      &tree.View(), "display: flex; flex-direction: column; height: 200px");
  LayoutBox* const first = tree.AddBox(flexbox, "flex-basis: 25%");
  LayoutBox* const second = tree.AddBox(flexbox, "flex-grow: 1");
  LayOut(flexbox, 800);
  EXPECT_EQ(Place(first), "800x50@0,0");
  EXPECT_EQ(Place(second), "800x150@0,50");
}

TEST(FlexLayoutAlgorithmTest, WebkitBox) {
  BoxTreeForTest tree;
  LayoutBox* const horizontal =
      tree.AddBox(&tree.View(), "display: -webkit-box; width: 100px");
  LayoutBox* const first =
      tree.AddBox(horizontal, "-webkit-box-flex: 1; height: 10px");
  LayoutBox* const second =
      tree.AddBox(horizontal, "-webkit-box-flex: 3; height: 20px");
  LayOut(horizontal, 800);
  EXPECT_EQ(Place(horizontal), "100x20@0,0");
  EXPECT_EQ(Place(first), "25x10@0,0");
  EXPECT_EQ(Place(second), "75x20@25,0");

  LayoutBox* const vertical = tree.AddBox(
      &tree.View(),
      "display: -webkit-box; -webkit-box-orient: vertical; height: 100px; "
      "width: 50px");
  LayoutBox* const flexible = tree.AddBox(vertical, "-webkit-box-flex: 1");
  LayoutBox* const fixed = tree.AddBox(vertical, "height: 20px");
  LayOut(vertical, 800);
  EXPECT_EQ(Place(flexible), "50x80@0,0");
  EXPECT_EQ(Place(fixed), "50x20@0,80");
}

// A positioned child is placed as if it were the only item: with no insets,
// its middle goes to the middle of the flexbox.
TEST(FlexLayoutAlgorithmTest, AbsoluteChild) {
  BoxTreeForTest tree;
  LayoutBox* const flexbox = tree.AddBox(
      &tree.View(),
      "display: flex; width: 100px; height: 50px; justify-content: center; "
      "align-items: center; position: relative");
  LayoutBox* const positioned =
      tree.AddBox(flexbox, "position: absolute; width: 20px; height: 10px");
  LayoutBox* const item = tree.AddBox(flexbox, "width: 10px; height: 10px");
  LayOut(flexbox, 800);
  const LogicalStaticPosition& position = positioned->GetStaticPosition();
  EXPECT_EQ(position.offset.inline_offset.ToDouble(), 50);
  EXPECT_EQ(position.offset.block_offset.ToDouble(), 25);
  EXPECT_EQ(position.inline_edge, LogicalStaticPosition::kInlineCenter);
  EXPECT_EQ(position.block_edge, LogicalStaticPosition::kBlockCenter);
  EXPECT_EQ(Place(positioned), "20x10@40,20");
  EXPECT_EQ(Place(item), "10x10@45,20");
}

TEST(FlexLayoutAlgorithmTest, NestedFlexbox) {
  BoxTreeForTest tree;
  LayoutBox* const flexbox =
      tree.AddBox(&tree.View(), "display: flex; width: 200px");
  LayoutBox* const inner = tree.AddBox(flexbox, "display: flex; flex-grow: 1");
  LayoutBox* const inner_first =
      tree.AddBox(inner, "width: 30px; height: 10px");
  LayoutBox* const inner_second =
      tree.AddBox(inner, "flex-grow: 1; height: 20px");
  LayoutBox* const last = tree.AddBox(flexbox, "width: 50px; height: 5px");
  LayOut(flexbox, 800);
  EXPECT_EQ(Place(flexbox), "200x20@0,0");
  EXPECT_EQ(Place(inner), "150x20@0,0");
  EXPECT_EQ(Place(inner_first), "30x10@0,0");
  EXPECT_EQ(Place(inner_second), "120x20@30,0");
  EXPECT_EQ(Place(last), "50x5@150,0");
}

TEST(FlexLayoutAlgorithmTest, VerticalWritingMode) {
  BoxTreeForTest tree;
  LayoutBox* const flexbox = tree.AddBox(
      &tree.View(),
      "display: flex; writing-mode: vertical-rl; height: 100px; width: 50px");
  LayoutBox* const first = tree.AddBox(flexbox, "height: 30px; width: 10px");
  LayoutBox* const second = tree.AddBox(flexbox, "flex-grow: 1");
  LayOut(flexbox, 800);
  EXPECT_EQ(Place(flexbox), "50x100@0,0");
  EXPECT_EQ(Place(first), "10x30@40,0");
  EXPECT_EQ(Place(second), "50x70@0,30");
}

// The widths that Chrome gave a flexbox of width: min-content and
// width: max-content.
TEST(FlexLayoutAlgorithmTest, IntrinsicSizes) {
  struct {
    const char* style;
    const char* items[2];
    const char* min_max;
  } const kCases[] = {
      {"display: flex", {"width: 30px", "width: 50px"}, "80 80"},
      {"display: flex; flex-wrap: wrap",
       {"width: 30px", "width: 50px"},
       "50 80"},
      {"display: flex; column-gap: 7px",
       {"width: 30px", "width: 50px"},
       "87 87"},
      {"display: flex; flex-direction: column",
       {"width: 30px", "width: 50px"},
       "50 50"},
      {"display: flex; padding: 0 4px",
       {"width: 30px; margin-left: 5px", "width: 50px"},
       "93 93"},
  };
  for (const auto& test_case : kCases) {
    SCOPED_TRACE(test_case.style);
    BoxTreeForTest tree;
    LayoutBox* const flexbox = tree.AddBox(&tree.View(), test_case.style);
    for (const char* const item : test_case.items) {
      tree.AddBox(flexbox, item);
    }
    EXPECT_EQ(MinMaxOf(flexbox), test_case.min_max);
  }

  // An item that can neither grow nor shrink takes its flex basis, whatever
  // is in it.
  BoxTreeForTest tree;
  LayoutBox* const flexbox = tree.AddBox(&tree.View(), "display: flex");
  LayoutBox* const item = tree.AddBox(flexbox, "flex: 0 0 40px");
  tree.AddBox(item, "width: 30px");
  tree.AddBox(flexbox, "width: 50px; flex-shrink: 0");
  EXPECT_EQ(MinMaxOf(flexbox), "90 90");
}

// The items are in the order of their order property, third, second and
// first, which reading-flow then takes in the order of the lines or of where
// they are.
TEST(FlexLayoutAlgorithmTest, ReadingFlow) {
  struct {
    const char* style;
    bool is_container;
    std::vector<int> order;
  } const kCases[] = {
      {"display: flex; reading-flow: flex-visual", true, {2, 1, 0}},
      {"display: flex; flex-direction: row-reverse; reading-flow: flex-visual",
       true,
       {0, 1, 2}},
      {"display: flex; flex-direction: row-reverse; reading-flow: flex-flow",
       true,
       {2, 1, 0}},
      // The first line is [third, second] and the last [first].
      {"display: flex; flex-wrap: wrap-reverse; width: 25px; "
       "reading-flow: flex-flow",
       true,
       {2, 1, 0}},
      {"display: flex; flex-wrap: wrap-reverse; width: 25px; "
       "reading-flow: flex-visual",
       true,
       {0, 2, 1}},
      {"display: flex; flex-direction: row-reverse", false, {}},
  };
  for (const auto& test_case : kCases) {
    SCOPED_TRACE(test_case.style);
    BoxTreeForTest tree;
    LayoutBox* const flexbox = tree.AddBox(&tree.View(), test_case.style);
    const std::array<LayoutBox*, 3> items = {
        tree.AddBox(flexbox, "width: 10px; height: 10px; order: 1"),
        tree.AddBox(flexbox, "width: 10px; height: 10px"),
        tree.AddBox(flexbox, "width: 10px; height: 10px; order: -1"),
    };
    LayOut(flexbox, 800);
    EXPECT_EQ(flexbox->IsReadingFlowContainer(), test_case.is_container);
    EXPECT_EQ(ReadingFlowOrder(flexbox, items), test_case.order);
  }
}

// Where content can overflow a flexbox, which its scrolling starts from.
TEST(FlexLayoutAlgorithmTest, OverflowSides) {
  struct {
    const char* style;
    bool has_top_overflow;
    bool has_left_overflow;
  } const kCases[] = {
      {"display: flex", false, false},
      {"display: flex; flex-direction: row-reverse", false, true},
      {"display: flex; flex-direction: column-reverse", true, false},
      {"display: flex; flex-wrap: wrap-reverse", true, false},
      {"display: flex; flex-direction: column; flex-wrap: wrap-reverse", false,
       true},
      {"display: flex; direction: rtl", false, true},
      {"display: flex; direction: rtl; flex-direction: row-reverse", false,
       false},
      {"display: flex; writing-mode: vertical-rl", false, true},
  };
  for (const auto& test_case : kCases) {
    SCOPED_TRACE(test_case.style);
    BoxTreeForTest tree;
    const LayoutBox* const flexbox = tree.AddBox(&tree.View(), test_case.style);
    EXPECT_EQ(flexbox->HasTopOverflow(), test_case.has_top_overflow);
    EXPECT_EQ(flexbox->HasLeftOverflow(), test_case.has_left_overflow);
  }
}

}  // namespace

}  // namespace mitto
