#include "mitto/layout/simplified_layout_algorithm.h"

#include <optional>

#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/geometry/fragment_geometry.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_utils.h"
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

TEST(SimplifiedLayoutAlgorithmTest, HeightThatChangesAlone) {
  BoxTreeForTest tree;
  LayoutBox* const box =
      tree.AddBox(&tree.View(), "height: 100%; position: relative");
  LayoutBox* const first = tree.AddBox(box, "height: 10px");
  LayoutBox* const abs =
      tree.AddBox(box, "position: absolute; height: 5px; width: 5px");
  LayoutBox* const last = tree.AddBox(box, "margin-top: 3px; height: 20px");
  const BlockNode node(box);
  node.Layout(Space(100));
  EXPECT_EQ(Place(box), "100x100@0,0");
  const LayoutResult* const last_result = last->GetSingleCachedLayoutResult();

  EXPECT_TRUE(TakesSimplifiedLayout(box, Space(200)));
  node.Layout(Space(200));
  EXPECT_EQ(Place(box), "100x200@0,0");
  EXPECT_EQ(Place(first), "100x10@0,0");
  EXPECT_EQ(Place(last), "100x20@0,13");
  EXPECT_EQ(abs->GetStaticPosition().offset.block_offset, LayoutUnit(10));
  // The boxes in the flow are not laid out again.
  EXPECT_EQ(last->GetSingleCachedLayoutResult(), last_result);
}

TEST(SimplifiedLayoutAlgorithmTest, ContentThatGoesByTheHeight) {
  BoxTreeForTest tree;
  LayoutBox* const box = tree.AddBox(&tree.View(), "height: 100%");
  LayoutBox* const child = tree.AddBox(box, "height: 50%");
  const BlockNode node(box);
  node.Layout(Space(100));
  EXPECT_FALSE(TakesSimplifiedLayout(box, Space(200)));
  node.Layout(Space(200));
  EXPECT_EQ(Place(child), "100x100@0,0");
}

TEST(SimplifiedLayoutAlgorithmTest, VerticalRightToLeft) {
  // The places of the children are from the left, and the box grows there.
  BoxTreeForTest tree;
  LayoutBox* const box =
      tree.AddBox(&tree.View(), "writing-mode: vertical-rl; width: 100%");
  LayoutBox* const child =
      tree.AddBox(box, "writing-mode: vertical-rl; width: 10px");
  const auto space = [](int width) {
    const WritingDirectionMode writing_direction(WritingMode::kVerticalRl,
                                                 TextDirection::kLtr);
    ConstraintSpaceBuilder builder(writing_direction.GetWritingMode(),
                                   writing_direction, /*is_new_fc=*/true);
    const LogicalSize size(50, width);
    builder.SetAvailableSize(size);
    builder.SetPercentageResolutionSize(size);
    builder.SetInlineAutoBehavior(AutoSizeBehavior::kStretchImplicit);
    return builder.ToConstraintSpace();
  };
  const BlockNode node(box);
  node.Layout(space(100));
  EXPECT_EQ(Place(child), "10x50@90,0");
  node.Layout(space(200));
  EXPECT_EQ(Place(box), "200x50@0,0");
  EXPECT_EQ(Place(child), "10x50@190,0");
}

}  // namespace

}  // namespace mitto
