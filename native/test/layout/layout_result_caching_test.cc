// Copyright 2019 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Blink's tests of when a box keeps the result of its last layout, as far as
// they need no lines, columns, or kinds of boxes other than blocks. Where a
// layout of a second box only has to give the space to compare with, some make
// the space themselves.
//
// Upstream: third_party/blink/renderer/core/layout/layout_result_caching_test.cc
// Upstream: third_party/blink/renderer/core/layout/block_layout_algorithm_test.cc

#include <optional>
#include <string_view>

#include "base/functional/function_ref.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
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
#include "mitto/layout/geometry/margin_strut.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/layout_utils.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/length.h"
#include "mitto/test/layout/box_tree_for_test.h"
#include "mitto/test/layout/geometry_for_test.h"
#include "mitto/test/unit_test.h"
#include "v8/include/cppgc/persistent.h"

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
      new_space, /*break_token=*/nullptr, /*early_break=*/nullptr,
      /*column_spanner_path=*/nullptr, &fragment_geometry, &status);
  EXPECT_EQ(result != nullptr, status != LayoutCacheStatus::kNeedsLayout);
  if (out_result) {
    *out_result = result;
  }
  return status;
}

// Two or more formatting contexts below each other, laid out as Blink's tests
// do, of which one gives the space for a box of another.
class ContextsForTest : public BoxTreeForTest {
 public:
  ContextsForTest() : root_(AddBox(&View(), "display: flow-root")) {}

  LayoutBox* AddContext(std::string_view declarations =
                            "display: flow-root; width: 300px; height: 300px") {
    return AddBox(root_, declarations);
  }

  // A box in a context of its own, below one of `height` that has a float.
  LayoutBox* AddBelowFloat(int height,
                           int float_height,
                           std::string_view declarations) {
    LayoutBox* const context = AddContext();
    LayoutBox* const above = AddBox(
        context, base::StrCat({"height: ", base::NumberToString(height)}));
    AddBox(above, base::StrCat({"float: left; width: 50px; height: ",
                                base::NumberToString(float_height)}));
    return AddBox(context, declarations);
  }

  // What is left to do on `test` when it is laid out in the space of `source`.
  LayoutCacheStatus Compare(LayoutBox* test,
                            LayoutBox* source,
                            const LayoutResult** out_result = nullptr) {
    LayOutRoot(root_);
    std::optional<FragmentGeometry> fragment_geometry;
    LayoutCacheStatus status;
    const LayoutResult* const result = test->CachedLayoutResult(
        source->GetCachedLayoutResult(/*break_token=*/nullptr)
            ->GetConstraintSpaceForCaching(),
        /*break_token=*/nullptr, /*early_break=*/nullptr,
        /*column_spanner_path=*/nullptr, &fragment_geometry, &status);
    EXPECT_EQ(result != nullptr, status != LayoutCacheStatus::kNeedsLayout);
    if (out_result) {
      *out_result = result;
    }
    return status;
  }

 private:
  const cppgc::Persistent<LayoutBox> root_;
};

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

TEST(LayoutResultCachingTest, HitMovesTheFloatsInside) {
  // Different BFC offset, with a float in the box, which moves with it.
  ContextsForTest page;
  LayoutBox* const test =
      page.AddBelowFloat(50, 20, "height: 20px; padding-top: 5px");
  page.AddBox(test, "float: left; width: 50px; height: 20px");
  LayoutBox* const source =
      page.AddBelowFloat(40, 20, "height: 20px; padding-top: 5px");
  page.AddBox(source, "float: left; width: 50px; height: 20px");
  const LayoutResult* result;
  EXPECT_EQ(page.Compare(test, source, &result), LayoutCacheStatus::kHit);
  ASSERT_TRUE(result);
  EXPECT_EQ(result->BfcBlockOffset().value(), LayoutUnit(40));
  EXPECT_EQ(result->BfcLineOffset(), LayoutUnit());

  // Also check that the exclusion(s) got moved correctly.
  const LayoutOpportunityVector opportunities =
      result->GetExclusionSpace().AllLayoutOpportunities(
          /*offset=*/BfcOffset(),
          /*available_inline_size=*/LayoutUnit(100), TextDirection::kLtr);
  ASSERT_EQ(opportunities.size(), 3u);
  EXPECT_TRUE(opportunities[0].rect ==
              BfcRect(BfcOffset(LayoutUnit(50), LayoutUnit()),
                      BfcOffset(LayoutUnit(100), LayoutUnit::Max())));
  EXPECT_TRUE(opportunities[1].rect ==
              BfcRect(BfcOffset(LayoutUnit(), LayoutUnit(20)),
                      BfcOffset(LayoutUnit(100), LayoutUnit(45))));
  EXPECT_TRUE(opportunities[2].rect ==
              BfcRect(BfcOffset(LayoutUnit(), LayoutUnit(65)),
                      BfcOffset(LayoutUnit(100), LayoutUnit::Max())));
}

TEST(LayoutResultCachingTest, HitDifferentBFCOffsetSameMarginStrut) {
  // Different BFC offset, same margin-strut.
  ContextsForTest page;
  LayoutBox* const context1 = page.AddContext();
  page.AddBox(context1, "height: 50px; margin-bottom: 20px");
  LayoutBox* const test = page.AddBox(context1, "height: 20px");
  LayoutBox* const context2 = page.AddContext();
  page.AddBox(context2, "height: 40px; margin-bottom: 20px");
  LayoutBox* const source = page.AddBox(context2, "height: 20px");
  EXPECT_EQ(page.Compare(test, source), LayoutCacheStatus::kHit);
}

TEST(LayoutResultCachingTest, MissDescendantAboveBlockStart) {
  ContextsForTest page;
  LayoutBox* const test =
      page.AddBelowFloat(50, 20, "height: 20px; padding-top: 5px");
  page.AddBox(test, "height: 10px; margin-top: -10px");
  // Same BFC offset, different exclusion space.
  LayoutBox* const other_float = page.AddBelowFloat(50, 30, "height: 20px");
  // Different BFC offset, same exclusion space.
  LayoutBox* const other_offset = page.AddBelowFloat(40, 20, "height: 20px");
  EXPECT_EQ(page.Compare(test, other_float), LayoutCacheStatus::kNeedsLayout);
  EXPECT_EQ(page.Compare(test, other_offset), LayoutCacheStatus::kNeedsLayout);
}

TEST(LayoutResultCachingTest, HitOOFDescendantAboveBlockStart) {
  // Different BFC offset, same exclusion space, OOF-descendant above
  // block start.
  ContextsForTest page;
  LayoutBox* const test = page.AddBelowFloat(
      50, 20, "position: relative; height: 20px; padding-top: 5px");
  page.AddBox(test, "position: absolute; height: 10px; top: -10px");
  LayoutBox* const source = page.AddBelowFloat(40, 20, "height: 20px");
  EXPECT_EQ(page.Compare(test, source), LayoutCacheStatus::kHit);
}

TEST(LayoutResultCachingTest, MissFloatInitiallyIntruding) {
  ContextsForTest page;
  LayoutBox* const test1 = page.AddBelowFloat(50, 60, "height: 20px");
  LayoutBox* const test2 = page.AddBelowFloat(50, 60, "height: 60px");
  // Same BFC offset, different exclusion space.
  LayoutBox* const other_float = page.AddBelowFloat(50, 30, "height: 20px");
  // Different BFC offset, same exclusion space.
  LayoutBox* const other_offset = page.AddBelowFloat(70, 60, "height: 20px");
  EXPECT_EQ(page.Compare(test1, other_float), LayoutCacheStatus::kNeedsLayout);
  EXPECT_EQ(page.Compare(test2, other_offset), LayoutCacheStatus::kNeedsLayout);
}

TEST(LayoutResultCachingTest, PushedByFloats) {
  constexpr std::string_view kClear = "height: 20px; clear: left";
  ContextsForTest page;
  // Same BFC offset, different exclusion space.
  EXPECT_EQ(page.Compare(page.AddBelowFloat(50, 60, kClear),
                         page.AddBelowFloat(50, 70, kClear)),
            LayoutCacheStatus::kHit);
  // Different BFC offset, same exclusion space.
  EXPECT_EQ(page.Compare(page.AddBelowFloat(50, 60, kClear),
                         page.AddBelowFloat(30, 60, kClear)),
            LayoutCacheStatus::kHit);
  // The same two with an offset that shrinks.
  EXPECT_EQ(page.Compare(page.AddBelowFloat(50, 70, kClear),
                         page.AddBelowFloat(50, 60, kClear)),
            LayoutCacheStatus::kNeedsLayout);
  EXPECT_EQ(page.Compare(page.AddBelowFloat(30, 60, kClear),
                         page.AddBelowFloat(50, 60, kClear)),
            LayoutCacheStatus::kNeedsLayout);
}

TEST(LayoutResultCachingTest, HitShrinkToFitSameIntrinsicSizes) {
  // We have a shrink-to-fit node, with the min, and max intrinsic sizes being
  // equal (the available size doesn't affect the final size).
  ContextsForTest page;
  LayoutBox* const test = page.AddBox(page.AddContext(), "width: fit-content");
  page.AddBox(test, "width: 250px");
  LayoutBox* const source = page.AddBox(
      page.AddContext("display: flow-root; width: 200px; height: 200px"),
      "width: fit-content");
  page.AddBox(source, "width: 250px");
  EXPECT_EQ(page.Compare(test, source), LayoutCacheStatus::kHit);
}

TEST(LayoutResultCachingTest, HitShrinkToFitDifferentParent) {
  // The parent "bfc" node changes from shrink-to-fit, to a fixed width. But
  // these calculate as the same available space to the "test" element.
  ContextsForTest page;
  LayoutBox* const test = page.AddBox(
      page.AddContext("display: flow-root; width: fit-content; height: 100px"),
      "");
  page.AddBox(test, "width: 250px");
  LayoutBox* const source = page.AddBox(
      page.AddContext("display: flow-root; width: 250px; height: 100px"), "");
  page.AddBox(source, "width: 250px");
  EXPECT_EQ(page.Compare(test, source), LayoutCacheStatus::kHit);
}

TEST(LayoutResultCachingTest, OptimisticFloatPlacementNoRelayout) {
  BoxTreeForTest tree;
  LayoutBox* const root =
      tree.AddBox(&tree.View(), "display: flow-root; width: 300px");
  LayoutBox* const empty = tree.AddBox(root, "");
  tree.AddBox(empty, "float: left; width: 10px; height: 10px");
  LayOutRoot(root);
  // We shouldn't have a "forced" BFC block-offset, as the "empty"
  // self-collapsing block should have its "expected" BFC block-offset at the
  // correct place.
  EXPECT_FALSE(empty->GetSingleCachedLayoutResult()
                   ->GetConstraintSpaceForCaching()
                   .ForcedBfcBlockOffset()
                   .has_value());
}

TEST(LayoutResultCachingTest, SelfCollapsingShifting) {
  ContextsForTest page;
  const auto add = [&page](std::string_view float_style, bool has_space,
                           bool has_adjoining_oof) {
    LayoutBox* const context = page.AddContext();
    page.AddBox(context, float_style);
    if (has_space) {
      page.AddBox(context, "height: 30px");
    }
    LayoutBox* const box = page.AddBox(context, "");
    if (has_adjoining_oof) {
      page.AddBox(box, "position: absolute; display: inline");
    }
    return box;
  };
  constexpr std::string_view kFloat = "float: left; width: 10px; height: 10px";
  constexpr std::string_view kHighFloat =
      "float: left; width: 10px; height: 20px";

  // Case 1: We have a different set of constraints, but as the child has no
  // adjoining descendants it can be shifted anywhere.
  EXPECT_EQ(
      page.Compare(add(kFloat, false, false), add(kHighFloat, false, false)),
      LayoutCacheStatus::kHit);
  // Case 2: We have a different set of constraints, but the child has an
  // adjoining object and isn't "past" the floats - it can't be reused.
  EXPECT_EQ(
      page.Compare(add(kFloat, false, true), add(kHighFloat, false, true)),
      LayoutCacheStatus::kNeedsLayout);
  // Case 3: We have a different set of constraints, and adjoining descendants,
  // but have a position past where they might affect us.
  EXPECT_EQ(page.Compare(add(kFloat, true, true), add(kHighFloat, true, true)),
            LayoutCacheStatus::kHit);
}

TEST(LayoutResultCachingTest, ClearancePastAdjoiningFloatsMovement) {
  ContextsForTest page;
  const auto add = [&page](std::string_view left_float,
                           std::string_view declarations) {
    LayoutBox* const container = page.AddBox(page.AddContext(), "");
    page.AddBox(container, left_float);
    page.AddBox(container, "float: right; width: 10px; height: 20px");
    return page.AddBox(container, declarations);
  };
  constexpr std::string_view kFloat = "float: left; width: 10px; height: 10px";
  constexpr std::string_view kHighFloat =
      "float: left; width: 10px; height: 20px";

  // Case 1: We have forced clearance, but floats won't impact our children.
  EXPECT_EQ(page.Compare(add(kFloat, "clear: both; height: 10px"),
                         add(kHighFloat, "clear: both; height: 10px")),
            LayoutCacheStatus::kHit);
  // Case 2: We have forced clearance, and floats will impact our children.
  EXPECT_EQ(page.Compare(add(kFloat, "clear: left; height: 10px"),
                         add(kHighFloat, "clear: left; height: 10px")),
            LayoutCacheStatus::kNeedsLayout);
}

TEST(LayoutResultCachingTest, MarginStrutMovement) {
  ContextsForTest page;
  // A box in one whose margin is adjoining.
  const auto add = [&page](int margin_top, std::string_view declarations) {
    return page.AddBox(
        page.AddBox(
            page.AddContext(),
            base::StrCat({"margin-top: ", base::NumberToString(margin_top)})),
        declarations);
  };
  LayoutBox* test = add(10, "");
  LayoutBox* source = add(5, "");
  page.AddBox(test, "");
  page.AddBox(source, "");
  const LayoutResult* result;
  // We can safely re-use this fragment as it doesn't append anything to the
  // margin-strut within the sub-tree.
  EXPECT_EQ(page.Compare(test, source, &result), LayoutCacheStatus::kHit);
  ASSERT_TRUE(result);
  // The "end" margin-strut should be updated.
  MarginStrut expected_margin_strut;
  expected_margin_strut.Append(LayoutUnit(5), /*is_quirky=*/false);
  EXPECT_TRUE(result->EndMarginStrut() == expected_margin_strut);

  // We can't re-use this fragment as it appended a non-zero value to the
  // margin-strut within the sub-tree.
  test = add(10, "");
  source = add(5, "");
  page.AddBox(test, "margin-bottom: 8px");
  page.AddBox(source, "margin-bottom: 8px");
  EXPECT_EQ(page.Compare(test, source), LayoutCacheStatus::kNeedsLayout);

  // The same two with content, which keeps the box from collapsing.
  test = add(10, "");
  source = add(5, "");
  page.AddBox(test, "height: 10px");
  page.AddBox(source, "height: 10px");
  EXPECT_EQ(page.Compare(test, source), LayoutCacheStatus::kHit);

  test = add(10, "");
  source = add(5, "");
  page.AddBox(test, "margin-top: 8px; height: 10px");
  page.AddBox(source, "margin-top: 8px; height: 10px");
  EXPECT_EQ(page.Compare(test, source), LayoutCacheStatus::kNeedsLayout);

  // We can't re-use this fragment as a (inner) self-collapsing block appended
  // a non-zero value to the margin-strut within the sub-tree.
  test = add(10, "");
  source = add(5, "");
  for (LayoutBox* const box : {test, source}) {
    page.AddBox(page.AddBox(box, ""), "margin-top: 8px");
    page.AddBox(box, "height: 10px");
  }
  EXPECT_EQ(page.Compare(test, source), LayoutCacheStatus::kNeedsLayout);

  // A percentage counts as a non-zero value whatever it is of.
  test = add(10, "width: 0px");
  source = add(5, "width: 0px");
  page.AddBox(test, "margin-top: 50%; height: 10px");
  page.AddBox(source, "margin-top: 50%; height: 10px");
  EXPECT_EQ(page.Compare(test, source), LayoutCacheStatus::kNeedsLayout);
}

TEST(LayoutResultCachingTest, PercentageHeight) {
  BoxTreeForTest tree;
  LayoutBox* const box = tree.AddBox(&tree.View(), "width: 30px; height: 40%");
  // The inner element exists so that "simplified" layout logic isn't invoked.
  tree.AddBox(box, "height: 100%");
  EXPECT_EQ(StatusIn(box, Space(100, 100), Space(100, 100)),
            LayoutCacheStatus::kHit);
  EXPECT_EQ(Place(box), "30x40@0,0");
  EXPECT_EQ(StatusIn(box, Space(100, 100), Space(200, 100)),
            LayoutCacheStatus::kHit);
  // A space that will actually result in a different sized fragment.
  EXPECT_EQ(StatusIn(box, Space(100, 100), Space(200, 200)),
            LayoutCacheStatus::kNeedsLayout);
}

TEST(LayoutResultCachingTest, PercentageMinWidthOverWidth) {
  BoxTreeForTest tree;
  LayoutBox* const box =
      tree.AddBox(&tree.View(), "min-width: 30%; width: 10px; height: 40px");
  EXPECT_EQ(StatusIn(box, Space(100, 100), Space(100, 200)),
            LayoutCacheStatus::kHit);
  EXPECT_EQ(Place(box), "30x40@0,0");
  EXPECT_EQ(StatusIn(box, Space(100, 100), Space(200, 100)),
            LayoutCacheStatus::kNeedsLayout);
}

TEST(LayoutResultCachingTest, PercentageBlockSizeQuirkDescendants) {
  // Quirks mode triggers the interesting parent-child %-resolution behavior.
  BoxTreeForTest tree;
  tree.GetDocument().SetCompatibilityMode(Document::CompatibilityMode::kQuirks);
  const auto status_with = [&tree](std::string_view declarations) {
    LayoutBox* const box = tree.AddBox(&tree.View(), "");
    tree.AddBox(box, "height: 20px");
    tree.AddBox(box, declarations);
    const auto in_flow = [](ConstraintSpaceBuilder&) {};
    return StatusIn(box, Space(100, 100, in_flow), Space(100, 200, in_flow));
  };
  // No %-height descendants.
  EXPECT_EQ(status_with("height: 20px"), LayoutCacheStatus::kHit);
  // A %-height descendant.
  EXPECT_EQ(status_with("height: 50%"), LayoutCacheStatus::kNeedsLayout);
  // A flexbox, which doesn't use the quirks mode behavior.
  EXPECT_EQ(status_with("display: flex"), LayoutCacheStatus::kHit);
  // A flexbox that is %-sized itself.
  EXPECT_EQ(status_with("display: flex; height: 50%"),
            LayoutCacheStatus::kNeedsLayout);
  // An OOF positioned descendant which has a %-height, should not count as a
  // percentage descendant.
  EXPECT_EQ(status_with("position: absolute; width: 10px; height: 100%"),
            LayoutCacheStatus::kHit);
}

TEST(LayoutResultCachingTest, HitDifferentLineOffset) {
  BoxTreeForTest tree;
  LayoutBox* const box =
      tree.AddBox(&tree.View(), "width: 100px; margin: 0 auto");
  const auto at = [](int line_offset) {
    return Space(300, 100, [line_offset](ConstraintSpaceBuilder& builder) {
      builder.SetBfcOffset({LayoutUnit(line_offset), LayoutUnit()});
    });
  };
  EXPECT_EQ(StatusIn(box, at(100), at(50)), LayoutCacheStatus::kHit);
}

// The highest status and adjoining objects come back as they went in. Stored
// in a bit-field of an enum or of int, they would come back negative in the
// Windows ABI.
TEST(LayoutResultCachingTest, KeepsTheHighestKinds) {
  BoxTreeForTest tree;
  const BlockNode node(To<LayoutBox>(tree.Add(&tree.View(), EDisplay::kBlock)));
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
