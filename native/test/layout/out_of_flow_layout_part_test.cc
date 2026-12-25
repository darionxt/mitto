// Copyright 2016 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of where absolutely positioned and fixed boxes go. The first one is
// Blink's, with boxes made by hand in place of their markup.
//
// Upstream: third_party/blink/renderer/core/layout/out_of_flow_layout_part_test.cc

#include "mitto/layout/out_of_flow_layout_part.h"

#include "base/containers/span.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/physical_fragment.h"
#include "mitto/test/layout/box_tree_for_test.h"
#include "mitto/test/layout/geometry_for_test.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

// Fixed blocks inside absolute blocks trigger otherwise unused while loop
// inside OutOfFlowLayoutPart::Run.
// This test exercises this loop by placing two fixed elements inside abs.
TEST(OutOfFlowLayoutPartTest, FixedInsideAbs) {
  BoxTreeForTest tree;
  LayoutBox* const relative = tree.AddBox(&tree.View(), "position: relative");
  LayoutBox* const absolute =
      tree.AddBox(relative, "position: absolute; top: 49px; left: 0px");
  tree.AddBox(absolute, "width: 100px; height: 50px");
  LayoutBox* const fixed_1 =
      tree.AddBox(absolute, "position: fixed; width: 50px");
  LayoutBox* const fixed_2 =
      tree.AddBox(absolute, "position: fixed; top: 9px; left: 7px");
  tree.LayOutView();

  // Both go on from the box that places `absolute`.
  EXPECT_EQ(relative->GetSingleCachedLayoutResult()
                ->GetPhysicalFragment()
                .OutOfFlowPositionedDescendants()
                .size(),
            2u);
  EXPECT_EQ(Place(absolute), "100x50@0,49");
  // The first is below what is in the flow there.
  EXPECT_EQ(Place(fixed_1), "50x0@0,99");
  EXPECT_EQ(Place(fixed_2), "0x0@7,9");
}

TEST(OutOfFlowLayoutPartTest, PaddingBoxOfContainer) {
  BoxTreeForTest tree;
  LayoutBox* const container =
      tree.AddBox(&tree.View(),
                  "position: relative; width: 100px; height: 60px;"
                  "border-width: 1px 2px 3px 4px; padding: 10px");
  LayoutBox* const start = tree.AddBox(
      container,
      "position: absolute; top: 0; left: 0; width: 50%; height: 50%");
  LayoutBox* const end = tree.AddBox(
      container,
      "position: absolute; bottom: 5px; right: 5px; width: 8px; height: 8px");
  LayoutBox* const stretched = tree.AddBox(
      container,
      "position: absolute; top: 10%; right: 10%; bottom: 10%; left: 10%");
  LayoutBox* const centered =
      tree.AddBox(container,
                  "position: absolute; top: 0; right: 0; bottom: 0; left: 0;"
                  "margin: auto; width: 20px; height: 40px");
  tree.LayOutView();
  // The padding box is 120px by 80px.
  EXPECT_EQ(Place(start), "60x40@4,1");
  EXPECT_EQ(Place(end), "8x8@111,68");
  EXPECT_EQ(Place(stretched), "96x64@16,9");
  EXPECT_EQ(Place(centered), "20x40@54,21");

  const PhysicalBoxStrut insets =
      end->GetLayoutResult(0)
          ->OutOfFlowInsetsForGetComputedStyle()
          .ConvertToPhysical(container->Style().GetWritingDirection());
  EXPECT_EQ(insets.top, LayoutUnit(67));
  EXPECT_EQ(insets.left, LayoutUnit(107));
  EXPECT_EQ(insets.right, LayoutUnit(5));
}

TEST(OutOfFlowLayoutPartTest, StaticPositions) {
  BoxTreeForTest tree;
  LayoutBox* const container = tree.AddBox(
      &tree.View(), "position: relative; width: 100px; padding: 5px");
  tree.AddBox(container, "height: 10px; margin-bottom: 7px");
  LayoutBox* const first =
      tree.AddBox(container, "position: absolute; width: 3px; height: 3px");
  LayoutBox* const block = tree.AddBox(container, "direction: rtl");
  LayoutBox* const second =
      tree.AddBox(block, "position: absolute; width: 3px; height: 3px");
  // It shrinks to fit what is in it.
  LayoutBox* const third =
      tree.AddBox(container, "position: absolute; margin: 2px");
  tree.AddBox(third, "width: 30px; height: 4px");
  tree.LayOutView();
  EXPECT_EQ(Place(first), "3x3@5,22");
  EXPECT_EQ(Place(second), "3x3@102,22");
  EXPECT_EQ(Place(third), "30x4@7,24");
}

TEST(OutOfFlowLayoutPartTest, ContainerThatChanges) {
  BoxTreeForTest tree;
  LayoutBox* const outer =
      tree.AddBox(&tree.View(), "position: relative; padding: 10px");
  LayoutBox* const inner = tree.AddBox(outer, "margin: 20px; height: 50px");
  LayoutBox* const box = tree.AddBox(
      inner,
      "position: absolute; top: 1px; left: 1px; width: 5px; height: 5px");
  tree.LayOutView();
  EXPECT_EQ(Place(box), "5x5@1,1");
  EXPECT_EQ(box->ContainingBlock(), outer);

  BoxTreeForTest::SetStyle(inner,
                           "margin: 20px; height: 50px; position: relative");
  tree.LayOutView();
  EXPECT_EQ(box->ContainingBlock(), inner);
  EXPECT_EQ(Place(box), "5x5@1,1");
  EXPECT_EQ(Place(inner), "740x50@30,30");
  EXPECT_FALSE(box->NeedsLayout());
  const auto has_box = [box](const LayoutBox& container) {
    for (const PhysicalFragmentLink& child :
         container.GetPhysicalFragment(0)->Children()) {
      if (child->GetLayoutObject() == box) {
        return true;
      }
    }
    return false;
  };
  EXPECT_TRUE(has_box(*inner));
  EXPECT_FALSE(has_box(*outer));

  BoxTreeForTest::SetStyle(inner, "margin: 20px; height: 50px");
  tree.LayOutView();
  EXPECT_FALSE(has_box(*inner));
  EXPECT_TRUE(has_box(*outer));
}

TEST(OutOfFlowLayoutPartTest, BoxThatMoves) {
  BoxTreeForTest tree;
  LayoutBox* const container =
      tree.AddBox(&tree.View(), "position: relative; height: 100px");
  LayoutBox* const child = tree.AddBox(container, "height: 10px");
  LayoutBox* const box = tree.AddBox(
      container, "position: absolute; left: 5px; width: 5px; height: 5px");
  tree.LayOutView();
  EXPECT_EQ(Place(box), "5x5@5,10");
  const LayoutResult* const child_result = child->GetSingleCachedLayoutResult();

  BoxTreeForTest::SetStyle(
      box, "position: absolute; left: 8px; width: 5px; height: 5px");
  tree.LayOutView();
  EXPECT_EQ(Place(box), "5x5@8,10");
  EXPECT_EQ(child->GetSingleCachedLayoutResult(), child_result);
}

TEST(OutOfFlowLayoutPartTest, ScrollableOverflow) {
  BoxTreeForTest tree;
  LayoutBox* const container = tree.AddBox(
      &tree.View(),
      "position: relative; overflow: hidden; width: 100px; height: 100px");
  tree.AddBox(container,
              "position: absolute; left: 90px; top: 150px; width: 50px;"
              "height: 50px");
  // Nothing scrolls to what is before the start.
  tree.AddBox(container,
              "position: absolute; left: -30px; top: 0; width: 10px;"
              "height: 10px");
  tree.LayOutView();
  EXPECT_EQ(container->ScrollableOverflowRect(), PhysicalRect(0, 0, 140, 200));
}

}  // namespace

}  // namespace mitto
