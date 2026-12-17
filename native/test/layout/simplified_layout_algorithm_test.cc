#include "mitto/layout/simplified_layout_algorithm.h"

#include <optional>

#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/geometry/fragment_geometry.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_input_node.h"
#include "mitto/layout/layout_utils.h"
#include "mitto/layout/length_utils.h"
#include "mitto/layout/min_max_sizes.h"
#include "mitto/style/writing_direction_mode.h"
#include "mitto/test/layout/box_tree_for_test.h"
#include "mitto/test/layout/geometry_for_test.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

// A space of 100px by `block_size`.
ConstraintSpace Space(int block_size) {
  const WritingDirectionMode writing_direction(WritingMode::kHorizontalTb,
                                               TextDirection::kLtr);
  ConstraintSpaceBuilder builder(writing_direction.GetWritingMode(),
                                 writing_direction, /*is_new_fc=*/true);
  const LogicalSize size(100, block_size);
  builder.SetAvailableSize(size);
  builder.SetPercentageResolutionSize(size);
  builder.SetInlineAutoBehavior(AutoSizeBehavior::kStretchImplicit);
  return builder.ToConstraintSpace();
}

// Whether a box that was laid out takes a simplified layout in a new space.
bool TakesSimplifiedLayout(LayoutBox* box, const ConstraintSpace& space) {
  std::optional<FragmentGeometry> fragment_geometry;
  LayoutCacheStatus status;
  box->CachedLayoutResult(space, /*break_token=*/nullptr, &fragment_geometry,
                          &status);
  return status == LayoutCacheStatus::kNeedsSimplifiedLayout;
}

// Marks a positioned box as a change of its style does.
void ChangePositionedBox(LayoutBox* box) {
  // No layout has reached it, so it has its first mark still, which would keep
  // another one from going up to its container.
  box->ClearNeedsLayout();
  box->SetNeedsLayout();
}

TEST(SimplifiedLayoutAlgorithmTest, PositionedBoxThatChanges) {
  BoxTreeForTest tree;
  LayoutBox* const box = tree.AddBox(
      &tree.View(), "display: flow-root; height: 100px; position: relative");
  LayoutBox* const first = tree.AddBox(box, "height: 10px");
  LayoutBox* const positioned =
      tree.AddBox(box, "position: absolute; height: 5px; width: 5px");
  LayoutBox* const last = tree.AddBox(box, "margin-top: 3px; height: 20px");
  const BlockNode node(box);
  node.Layout(Space(100));
  const LayoutResult* const result = box->GetSingleCachedLayoutResult();
  const LayoutResult* const last_result = last->GetSingleCachedLayoutResult();
  EXPECT_FALSE(box->NeedsLayout());

  ChangePositionedBox(positioned);
  EXPECT_TRUE(box->NeedsSimplifiedLayoutOnly());
  EXPECT_TRUE(TakesSimplifiedLayout(box, Space(100)));
  node.Layout(Space(100));
  EXPECT_FALSE(box->NeedsLayout());
  EXPECT_NE(box->GetSingleCachedLayoutResult(), result);
  EXPECT_EQ(Place(box), "100x100@0,0");
  EXPECT_EQ(Place(first), "100x10@0,0");
  EXPECT_EQ(Place(last), "100x20@0,13");
  EXPECT_EQ(positioned->GetStaticPosition().offset.block_offset,
            LayoutUnit(10));
  // The boxes in the flow are not laid out again.
  EXPECT_EQ(last->GetSingleCachedLayoutResult(), last_result);
}

TEST(SimplifiedLayoutAlgorithmTest, PositionedBoxFurtherDown) {
  BoxTreeForTest tree;
  LayoutBox* const box =
      tree.AddBox(&tree.View(), "display: flow-root; height: 100px");
  LayoutBox* const first = tree.AddBox(box, "height: 10px");
  LayoutBox* const container =
      tree.AddBox(box, "position: relative; height: 20px");
  LayoutBox* const positioned = tree.AddBox(container, "position: absolute");
  const BlockNode node(box);
  node.Layout(Space(100));
  const LayoutResult* const first_result = first->GetSingleCachedLayoutResult();
  const LayoutResult* const result = container->GetSingleCachedLayoutResult();

  ChangePositionedBox(positioned);
  EXPECT_TRUE(TakesSimplifiedLayout(box, Space(100)));
  node.Layout(Space(100));
  EXPECT_EQ(first->GetSingleCachedLayoutResult(), first_result);
  EXPECT_NE(container->GetSingleCachedLayoutResult(), result);
  EXPECT_FALSE(container->NeedsLayout());
  EXPECT_EQ(Place(container), "100x20@0,10");
}

TEST(SimplifiedLayoutAlgorithmTest, HeightThatChanges) {
  // That takes a full layout, whether a child goes by the height or not.
  BoxTreeForTest tree;
  LayoutBox* const box =
      tree.AddBox(&tree.View(), "display: flow-root; height: 100%");
  LayoutBox* const fixed = tree.AddBox(box, "height: 10px");
  LayoutBox* const half = tree.AddBox(box, "height: 50%");
  const BlockNode node(box);
  node.Layout(Space(100));
  EXPECT_EQ(Place(half), "100x50@0,10");
  EXPECT_FALSE(TakesSimplifiedLayout(box, Space(200)));
  node.Layout(Space(200));
  EXPECT_EQ(Place(box), "100x200@0,0");
  EXPECT_EQ(Place(fixed), "100x10@0,0");
  EXPECT_EQ(Place(half), "100x100@0,10");
}

TEST(SimplifiedLayoutAlgorithmTest, VerticalRightToLeft) {
  // The places of the children are from the left, and the first is on the
  // right.
  BoxTreeForTest tree;
  LayoutBox* const box =
      tree.AddBox(&tree.View(),
                  "writing-mode: vertical-rl; width: 200px; height: 50px; "
                  "position: relative");
  LayoutBox* const child =
      tree.AddBox(box, "writing-mode: vertical-rl; width: 10px");
  LayoutBox* const positioned = tree.AddBox(
      box, "writing-mode: vertical-rl; position: absolute; width: 5px");
  LayOutRoot(box);
  EXPECT_EQ(Place(child), "10x50@190,0");
  ChangePositionedBox(positioned);
  EXPECT_TRUE(box->NeedsSimplifiedLayoutOnly());
  LayOutRoot(box);
  EXPECT_FALSE(box->NeedsLayout());
  EXPECT_EQ(Place(box), "200x50@0,0");
  EXPECT_EQ(Place(child), "10x50@190,0");
}

TEST(SimplifiedLayoutAlgorithmTest, PositionedBoxInAMeasuringLayout) {
  // A layout that only measures does not move the box for later ones.
  BoxTreeForTest tree;
  LayoutBox* const box = tree.AddBox(
      &tree.View(),
      "writing-mode: vertical-rl; height: 100%; position: relative");
  tree.AddBox(box,
              "writing-mode: vertical-rl; width: 10px; margin-right: 10%");
  LayoutBox* const positioned =
      tree.AddBox(box, "writing-mode: vertical-rl; position: absolute");
  const auto space = [](int block_size) {
    ConstraintSpaceBuilder builder(
        WritingMode::kHorizontalTb,
        {WritingMode::kVerticalRl, TextDirection::kLtr}, /*is_new_fc=*/true);
    const LogicalSize size(100, block_size);
    builder.SetAvailableSize(size);
    builder.SetPercentageResolutionSize(size);
    return builder.ToConstraintSpace();
  };
  const BlockNode node(box);
  node.Layout(space(100));
  EXPECT_EQ(Place(box), "20x100@0,0");
  EXPECT_EQ(positioned->GetStaticPosition().offset.block_offset,
            LayoutUnit(20));

  const MinMaxSizes sizes =
      node.ComputeMinMaxSizes(WritingMode::kHorizontalTb, SizeType::kContent,
                              space(200), MinMaxSizesInput::Unconstrained())
          .sizes;
  EXPECT_EQ(sizes.max_size, LayoutUnit(30));
  EXPECT_EQ(positioned->GetStaticPosition().offset.block_offset,
            LayoutUnit(20));
}

}  // namespace

}  // namespace mitto
