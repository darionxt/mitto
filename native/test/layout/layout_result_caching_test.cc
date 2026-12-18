// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Blink's tests of when a box keeps the result of its last layout, as far as
// they need no algorithm of a kind of box. Where Blink lays out a second box to
// have the space that it compares with, these make the space.
//
// Upstream: third_party/blink/renderer/core/layout/layout_result_caching_test.cc

#include <optional>

#include "base/functional/function_ref.h"
#include "mitto/dom/document.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/box_fragment_builder.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/exclusions/exclusion_area.h"
#include "mitto/layout/exclusions/exclusion_space.h"
#include "mitto/layout/geometry/bfc_offset.h"
#include "mitto/layout/geometry/bfc_rect.h"
#include "mitto/layout/geometry/fragment_geometry.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/layout_utils.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/length.h"
#include "mitto/test/layout/box_tree_for_test.h"
#include "mitto/test/layout/geometry_for_test.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

using SpaceFunction = base::FunctionRef<void(ConstraintSpaceBuilder&)>;

// The space of a box in the flow.
ConstraintSpace Space(int inline_size, int block_size, SpaceFunction set) {
  ConstraintSpaceBuilder builder(
      WritingMode::kHorizontalTb,
      {WritingMode::kHorizontalTb, TextDirection::kLtr},
      /*is_new_fc=*/false);
  const LogicalSize size(inline_size, block_size);
  builder.SetAvailableSize(size);
  builder.SetPercentageResolutionSize(size);
  builder.SetInlineAutoBehavior(AutoSizeBehavior::kStretchImplicit);
  set(builder);
  return builder.ToConstraintSpace();
}

ConstraintSpace Space(int inline_size, int block_size) {
  return Space(inline_size, block_size, [](ConstraintSpaceBuilder&) {});
}

// The space of a box in the flow, whose place is `block_offset` in a context
// with a float of 50px by `float_block_size` at its start.
ConstraintSpace SpaceWithFloat(int block_offset, int float_block_size) {
  return Space(300, 300, [&](ConstraintSpaceBuilder& builder) {
    ExclusionSpace exclusion_space;
    exclusion_space.Add(ExclusionArea::Create(
        BfcRect(BfcOffset(),
                BfcOffset(LayoutUnit(50), LayoutUnit(float_block_size))),
        EFloat::kLeft));
    builder.SetBfcOffset({LayoutUnit(), LayoutUnit(block_offset)});
    builder.SetExclusionSpace(exclusion_space);
  });
}

// What is left to do on a box that was laid out in one space when it is laid
// out in another.
LayoutCacheStatus StatusIn(LayoutObject* object,
                           const ConstraintSpace& old_space,
                           const ConstraintSpace& new_space,
                           const LayoutResult** out_result = nullptr) {
  auto* const box = To<LayoutBox>(object);
  BlockNode(box).Layout(old_space);
  std::optional<FragmentGeometry> fragment_geometry;
  LayoutCacheStatus status;
  const LayoutResult* const result = box->CachedLayoutResult(
      new_space, /*break_token=*/nullptr, &fragment_geometry, &status);
  EXPECT_EQ(result != nullptr, status != LayoutCacheStatus::kNeedsLayout);
  if (out_result) {
    *out_result = result;
  }
  return status;
}

TEST(LayoutResultCachingTest, MissDifferentAvailableSize) {
  BoxTreeForTest tree;
  LayoutObject* const test = tree.Add(&tree.View(), EDisplay::kBlock);
  EXPECT_EQ(StatusIn(test, Space(300, 300), Space(300, 200)),
            LayoutCacheStatus::kHit);
  EXPECT_EQ(StatusIn(test, Space(300, 300), Space(200, 300)),
            LayoutCacheStatus::kNeedsLayout);
}

TEST(LayoutResultCachingTest, HitDifferentExclusionSpace) {
  // Same BFC offset, different exclusion space.
  BoxTreeForTest tree;
  LayoutObject* const test = tree.Add(&tree.View(), EDisplay::kBlock,
                                      [](ComputedStyleBuilder& builder) {
                                        builder.SetHeight(Length::Fixed(20));
                                      });
  const LayoutResult* result;
  EXPECT_EQ(
      StatusIn(test, SpaceWithFloat(50, 20), SpaceWithFloat(50, 30), &result),
      LayoutCacheStatus::kHit);
  ASSERT_TRUE(result);
  EXPECT_EQ(result->BfcBlockOffset().value(), LayoutUnit(50));
  EXPECT_EQ(result->BfcLineOffset(), LayoutUnit());
}

TEST(LayoutResultCachingTest, HitDifferentBFCOffset) {
  // Different BFC offset, with a float that ends above both.
  BoxTreeForTest tree;
  LayoutObject* const test = tree.Add(&tree.View(), EDisplay::kBlock,
                                      [](ComputedStyleBuilder& builder) {
                                        builder.SetHeight(Length::Fixed(20));
                                      });
  const LayoutResult* result;
  EXPECT_EQ(
      StatusIn(test, SpaceWithFloat(50, 20), SpaceWithFloat(40, 20), &result),
      LayoutCacheStatus::kHit);
  ASSERT_TRUE(result);
  EXPECT_EQ(result->BfcBlockOffset().value(), LayoutUnit(40));
  EXPECT_EQ(result->BfcLineOffset(), LayoutUnit());
}

TEST(LayoutResultCachingTest, MissFloatWillIntrude1) {
  // Same BFC offset, different exclusion space, float will intrude.
  BoxTreeForTest tree;
  LayoutObject* const test = tree.Add(&tree.View(), EDisplay::kBlock,
                                      [](ComputedStyleBuilder& builder) {
                                        builder.SetHeight(Length::Fixed(20));
                                      });
  EXPECT_EQ(StatusIn(test, SpaceWithFloat(50, 40), SpaceWithFloat(50, 60)),
            LayoutCacheStatus::kNeedsLayout);
}

TEST(LayoutResultCachingTest, MissFloatWillIntrude2) {
  // Different BFC offset, same exclusion space, float will intrude.
  BoxTreeForTest tree;
  LayoutObject* const test = tree.Add(&tree.View(), EDisplay::kBlock,
                                      [](ComputedStyleBuilder& builder) {
                                        builder.SetHeight(Length::Fixed(60));
                                      });
  EXPECT_EQ(StatusIn(test, SpaceWithFloat(50, 40), SpaceWithFloat(30, 40)),
            LayoutCacheStatus::kNeedsLayout);
}

TEST(LayoutResultCachingTest, HitPercentageMinWidth) {
  // min-width calculates to different values, but doesn't change size.
  BoxTreeForTest tree;
  LayoutObject* const test = tree.Add(
      &tree.View(), EDisplay::kBlock, [](ComputedStyleBuilder& builder) {
        builder.SetWidth(Length::Fixed(100));
        builder.SetMinWidth(Length::Percent(25));
      });
  EXPECT_EQ(StatusIn(test, Space(300, 300), Space(200, 200)),
            LayoutCacheStatus::kHit);
}

TEST(LayoutResultCachingTest, HitFixedMinWidth) {
  // min-width is always larger than the available size.
  BoxTreeForTest tree;
  LayoutObject* const test = tree.Add(&tree.View(), EDisplay::kBlock,
                                      [](ComputedStyleBuilder& builder) {
                                        builder.SetMinWidth(Length::Fixed(300));
                                      });
  EXPECT_EQ(StatusIn(test, Space(300, 300), Space(200, 200)),
            LayoutCacheStatus::kHit);
}

TEST(LayoutResultCachingTest, ShrinkToFit) {
  BoxTreeForTest tree;
  const auto fit_content = [](ConstraintSpaceBuilder& builder) {
    builder.SetInlineAutoBehavior(AutoSizeBehavior::kFitContent);
  };
  const auto add_child = [&tree](LayoutObject* parent, int width) {
    tree.Add(parent, EDisplay::kBlock, [&](ComputedStyleBuilder& builder) {
      builder.SetWidth(Length::Fixed(width));
    });
  };

  // It was sized to its max-content size, passing an available size larger than
  // the fragment should hit the cache.
  LayoutObject* const test1 = tree.Add(&tree.View(), EDisplay::kBlock);
  add_child(test1, 150);
  EXPECT_EQ(StatusIn(test1, Space(300, 100, fit_content),
                     Space(400, 100, fit_content)),
            LayoutCacheStatus::kHit);

  // It was sized to its min-content size, passing an available size smaller
  // than the fragment should hit the cache.
  LayoutObject* const test2 = tree.Add(&tree.View(), EDisplay::kBlock);
  add_child(test2, 350);
  EXPECT_EQ(StatusIn(test2, Space(300, 100, fit_content),
                     Space(200, 100, fit_content)),
            LayoutCacheStatus::kHit);

  // It was sized to its min-width, which is another one in the other space.
  LayoutObject* const test3 = tree.Add(
      &tree.View(), EDisplay::kBlock, [](ComputedStyleBuilder& builder) {
        builder.SetMinWidth(Length::Percent(80));
      });
  add_child(test3, 150);
  EXPECT_EQ(StatusIn(test3, Space(300, 100, fit_content),
                     Space(400, 100, fit_content)),
            LayoutCacheStatus::kNeedsLayout);
}

void AddPercentageHeightChild(BoxTreeForTest& tree, LayoutObject* parent) {
  tree.Add(parent, EDisplay::kBlock, [](ComputedStyleBuilder& builder) {
    builder.SetHeight(Length::Percent(50));
  });
}

TEST(LayoutResultCachingTest, MissQuirksModePercentageBasedChild) {
  // Quirks-mode %-block-size child.
  BoxTreeForTest tree;
  tree.GetDocument().SetCompatibilityMode(Document::CompatibilityMode::kQuirks);
  LayoutObject* const test = tree.Add(&tree.View(), EDisplay::kBlock);
  AddPercentageHeightChild(tree, test);
  EXPECT_EQ(StatusIn(test, Space(300, 300), Space(300, 200)),
            LayoutCacheStatus::kNeedsLayout);
}

TEST(LayoutResultCachingTest, HitQuirksModePercentageBasedParentAndChild) {
  // Quirks-mode %-block-size parent *and* child. Here we mark the parent as
  // depending on %-block-size changes, however itself doesn't change in
  // height.
  // We are able to hit the cache as we detect that the height for the child
  // *isn't* indefinite, and results in the same height as before.
  BoxTreeForTest tree;
  tree.GetDocument().SetCompatibilityMode(Document::CompatibilityMode::kQuirks);
  LayoutObject* const test = tree.Add(
      &tree.View(), EDisplay::kBlock, [](ComputedStyleBuilder& builder) {
        builder.SetHeight(Length::Percent(50));
        builder.SetMinHeight(Length::Fixed(200));
      });
  AddPercentageHeightChild(tree, test);
  EXPECT_EQ(StatusIn(test, Space(300, 300), Space(300, 200)),
            LayoutCacheStatus::kHit);
}

TEST(LayoutResultCachingTest, HitStandardsModePercentageBasedChild) {
  // Standards-mode %-block-size child.
  BoxTreeForTest tree;
  LayoutObject* const test = tree.Add(&tree.View(), EDisplay::kBlock);
  AddPercentageHeightChild(tree, test);
  EXPECT_EQ(StatusIn(test, Space(300, 300), Space(300, 200)),
            LayoutCacheStatus::kHit);
}

TEST(LayoutResultCachingTest, IsInitialBlockSizeIndefinite) {
  // The block-size is fixed in both spaces, and one of them says that it is
  // not definite for the children.
  const auto fixed = [](ConstraintSpaceBuilder& builder) {
    builder.SetIsFixedBlockSize(true);
  };
  const auto fixed_indefinite = [](ConstraintSpaceBuilder& builder) {
    builder.SetIsFixedBlockSize(true);
    builder.SetIsInitialBlockSizeIndefinite(true);
  };
  BoxTreeForTest tree;

  // Without a %-block-size child we can hit the cache.
  LayoutObject* const test1 = tree.Add(&tree.View(), EDisplay::kBlock);
  tree.Add(test1, EDisplay::kBlock, [](ComputedStyleBuilder& builder) {
    builder.SetHeight(Length::Fixed(50));
  });
  EXPECT_EQ(StatusIn(test1, Space(100, 100, fixed),
                     Space(100, 100, fixed_indefinite)),
            LayoutCacheStatus::kHit);

  // With one we need to miss it.
  LayoutObject* const test2 = tree.Add(&tree.View(), EDisplay::kBlock);
  AddPercentageHeightChild(tree, test2);
  EXPECT_EQ(StatusIn(test2, Space(100, 100, fixed),
                     Space(100, 100, fixed_indefinite)),
            LayoutCacheStatus::kNeedsLayout);
}

TEST(LayoutResultCachingTest, MeasuringLayoutLeavesTheResult) {
  BoxTreeForTest tree;
  auto* const test = To<LayoutBox>(tree.Add(&tree.View(), EDisplay::kBlock));
  const auto measure = [](ConstraintSpaceBuilder& builder) {
    builder.SetCacheSlot(LayoutResultCacheSlot::kMeasure);
  };
  const BlockNode node(test);
  const LayoutResult* const wide = node.Layout(Space(300, 300, measure));
  const LayoutResult* const narrow = node.Layout(Space(200, 300, measure));
  EXPECT_NE(wide, narrow);
  // Each is there still.
  EXPECT_EQ(node.Layout(Space(300, 300, measure)), wide);
  EXPECT_EQ(node.Layout(Space(200, 300, measure)), narrow);
}

// The highest status and adjoining objects come back as they went in. Stored
// in a bit-field of an enum or of int, they would come back negative in the
// Windows ABI.
TEST(LayoutResultCachingTest, KeepsTheHighestKinds) {
  BoxTreeForTest tree;
  const BlockNode node(
      To<LayoutBox>(tree.Add(&tree.View(), EDisplay::kBlock)));
  const ConstraintSpace space = Space(300, 300);
  BoxFragmentBuilder builder(node, &node.Style(), space,
                             space.GetWritingDirection(),
                             /*previous_break_token=*/nullptr);
  const AdjoiningObjectTypes all =
      kAdjoiningFloatBoth | kAdjoiningInlineOutOfFlow;
  builder.SetAdjoiningObjectTypes(all);
  const LayoutResult* const result =
      builder.Abort(LayoutResult::kAlgorithmSpecific1);
  EXPECT_EQ(result->Status(), LayoutResult::kAlgorithmSpecific1);
  EXPECT_EQ(result->GetAdjoiningObjectTypes(), all);
}

}  // namespace

}  // namespace mitto
