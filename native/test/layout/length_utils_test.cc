// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of how lengths resolve to sizes, which are Blink's, with boxes made
// by hand in place of their markup.
//
// Upstream: third_party/blink/renderer/core/layout/length_utils_test.cc

#include "mitto/layout/length_utils.h"

#include <optional>

#include "base/memory/scoped_refptr.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/min_max_sizes.h"
#include "mitto/style/calculation_value.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/length.h"
#include "mitto/style/style_box_types.h"
#include "mitto/test/layout/box_tree_for_test.h"
#include "mitto/test/layout/geometry_for_test.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

ConstraintSpace ConstructConstraintSpace(
    int inline_size,
    int block_size,
    bool fixed_inline = false,
    bool fixed_block = false,
    WritingMode writing_mode = WritingMode::kHorizontalTb) {
  const LogicalSize size = {LayoutUnit(inline_size), LayoutUnit(block_size)};

  ConstraintSpaceBuilder builder(writing_mode,
                                 {writing_mode, TextDirection::kLtr},
                                 /*is_new_fc=*/false);
  builder.SetAvailableSize(size);
  builder.SetPercentageResolutionSize(size);
  builder.SetInlineAutoBehavior(AutoSizeBehavior::kStretchImplicit);
  builder.SetIsFixedInlineSize(fixed_inline);
  builder.SetIsFixedBlockSize(fixed_block);
  return builder.ToConstraintSpace();
}

LayoutUnit ResolveMainInlineLength(
    const Length& length,
    const std::optional<MinMaxSizes>& sizes = std::nullopt) {
  return ::mitto::ResolveMainInlineLength(
      ConstructConstraintSpace(200, 300), ComputedStyle::Initial(),
      /*border_padding=*/BoxStrut(),
      [&](SizeType) -> MinMaxSizesResult {
        return {sizes.value(), /*depends_on_block_constraints=*/false};
      },
      length, /*auto_length=*/nullptr);
}

LayoutUnit ResolveMinInlineLength(const Length& length,
                                  const std::optional<MinMaxSizes>& sizes,
                                  const ConstraintSpace& space) {
  return ::mitto::ResolveMinInlineLength(
      space, ComputedStyle::Initial(), /*border_padding=*/BoxStrut(),
      [&](SizeType) -> MinMaxSizesResult {
        return {sizes.value(), /*depends_on_block_constraints=*/false};
      },
      length);
}

LayoutUnit ResolveMaxInlineLength(const Length& length,
                                  const std::optional<MinMaxSizes>& sizes,
                                  const ConstraintSpace& space) {
  return ::mitto::ResolveMaxInlineLength(
      space, ComputedStyle::Initial(), /*border_padding=*/BoxStrut(),
      [&](SizeType) -> MinMaxSizesResult {
        return {sizes.value(), /*depends_on_block_constraints=*/false};
      },
      length);
}

LayoutUnit ResolveMainBlockLength(const Length& length) {
  return ::mitto::ResolveMainBlockLength(
      ConstructConstraintSpace(200, 300), ComputedStyle::Initial(),
      /*border_padding=*/BoxStrut(), length, /*auto_length=*/nullptr,
      /*intrinsic_size=*/LayoutUnit());
}

// A block box in the view, with the style.
BlockNode Node(BoxTreeForTest& tree, StyleFunction set) {
  return BlockNode(
      To<LayoutBox>(tree.Add(&tree.View(), EDisplay::kBlock, set)));
}

Length Calc(float pixels, float percent) {
  return Length(base::MakeRefCounted<CalculationValue>(
      PixelsAndPercent{.pixels = pixels,
                       .percent = percent,
                       .has_explicit_pixels = true,
                       .has_explicit_percent = true},
      Length::ValueRange::kAll));
}

StyleAspectRatio Ratio(float width, float height) {
  return StyleAspectRatio(EAspectRatioType::kRatio, {width, height});
}

BoxStrut BorderPaddingOf(const BlockNode& node, const ConstraintSpace& space) {
  return ComputeBorders(space, node) + ComputePadding(space, node.Style());
}

LayoutUnit InlineSizeOf(
    const BlockNode& node,
    const ConstraintSpace& space = ConstructConstraintSpace(200, 300),
    const MinMaxSizes& sizes = MinMaxSizes()) {
  return ComputeInlineSizeForFragment(space, node, BorderPaddingOf(node, space),
                                      &sizes);
}

LayoutUnit BlockSizeOf(
    const BlockNode& node,
    const ConstraintSpace& space = ConstructConstraintSpace(200, 300),
    LayoutUnit content_size = LayoutUnit(),
    LayoutUnit inline_size = kIndefiniteSize) {
  return ComputeBlockSizeForFragment(space, node, BorderPaddingOf(node, space),
                                     content_size, inline_size);
}

MinMaxSizes ContributionOf(const BlockNode& node,
                           const ConstraintSpace& space,
                           const MinMaxSizes& sizes) {
  return ComputeMinAndMaxContentContributionInternal(
             WritingMode::kHorizontalTb, node, space,
             [&](SizeType) -> MinMaxSizesResult {
               return {sizes, /*depends_on_block_constraints=*/false};
             })
      .sizes;
}

TEST(LengthUtilsTest, ResolveInlineLength) {
  EXPECT_EQ(LayoutUnit(60), ResolveMainInlineLength(Length::Percent(30)));
  EXPECT_EQ(LayoutUnit(150), ResolveMainInlineLength(Length::Fixed(150)));
  EXPECT_EQ(LayoutUnit(200), ResolveMainInlineLength(Length::Stretch()));

  MinMaxSizes sizes;
  sizes.min_size = LayoutUnit(30);
  sizes.max_size = LayoutUnit(40);
  EXPECT_EQ(LayoutUnit(30),
            ResolveMainInlineLength(Length::MinContent(), sizes));
  EXPECT_EQ(LayoutUnit(40),
            ResolveMainInlineLength(Length::MaxContent(), sizes));
  EXPECT_EQ(LayoutUnit(40),
            ResolveMainInlineLength(Length::FitContent(), sizes));
  sizes.max_size = LayoutUnit(800);
  EXPECT_EQ(LayoutUnit(200),
            ResolveMainInlineLength(Length::FitContent(), sizes));
}

TEST(LengthUtilsTest, IndefiniteResolveInlineLength) {
  const ConstraintSpace space = ConstructConstraintSpace(-1, -1);

  EXPECT_EQ(LayoutUnit(0),
            ResolveMinInlineLength(Length::Auto(), std::nullopt, space));
  EXPECT_EQ(LayoutUnit::Max(),
            ResolveMaxInlineLength(Length::Percent(30), std::nullopt, space));
  EXPECT_EQ(LayoutUnit::Max(),
            ResolveMaxInlineLength(Length::Stretch(), std::nullopt, space));
}

TEST(LengthUtilsTest, ResolveBlockLength) {
  EXPECT_EQ(LayoutUnit(90), ResolveMainBlockLength(Length::Percent(30)));
  EXPECT_EQ(LayoutUnit(150), ResolveMainBlockLength(Length::Fixed(150)));
  EXPECT_EQ(LayoutUnit(300), ResolveMainBlockLength(Length::Stretch()));
}

TEST(LengthUtilsTest, ComputeContentContribution) {
  BoxTreeForTest tree;

  MinMaxSizes sizes = {LayoutUnit(30), LayoutUnit(40)};
  const auto space =
      ConstraintSpaceBuilder(WritingMode::kHorizontalTb,
                             {WritingMode::kHorizontalTb, TextDirection::kLtr},
                             /*is_new_fc=*/false)
          .ToConstraintSpace();

  MinMaxSizes expected = sizes;
  BlockNode node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetWidth(Length::Percent(30));
  });
  EXPECT_EQ(expected, ContributionOf(node, space, sizes));

  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetWidth(Length::Stretch());
  });
  EXPECT_EQ(expected, ContributionOf(node, space, sizes));

  expected = MinMaxSizes{LayoutUnit(150), LayoutUnit(150)};
  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetWidth(Length::Fixed(150));
  });
  EXPECT_EQ(expected, ContributionOf(node, space, sizes));

  expected = sizes;
  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetWidth(Length::Auto());
  });
  EXPECT_EQ(expected, ContributionOf(node, space, sizes));

  expected = MinMaxSizes{LayoutUnit(430), LayoutUnit(440)};
  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetWidth(Length::Auto());
    builder.SetPaddingLeft(Length::Fixed(400));
  });
  auto sizes_padding400 = sizes;
  sizes_padding400 += LayoutUnit(400);
  EXPECT_EQ(expected, ContributionOf(node, space, sizes_padding400));

  expected = MinMaxSizes{LayoutUnit(30), LayoutUnit(40)};
  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetWidth(Calc(100, 10));
  });
  EXPECT_EQ(expected, ContributionOf(node, space, sizes));

  expected = MinMaxSizes{LayoutUnit(30), LayoutUnit(35)};
  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetMaxWidth(Length::Fixed(35));
  });
  EXPECT_EQ(expected, ContributionOf(node, space, sizes));

  expected = MinMaxSizes{LayoutUnit(80), LayoutUnit(80)};
  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetMinWidth(Length::Fixed(80));
    builder.SetMaxWidth(Length::Fixed(35));
  });
  EXPECT_EQ(expected, ContributionOf(node, space, sizes));

  expected = MinMaxSizes{LayoutUnit(150), LayoutUnit(150)};
  auto sizes_padding50 = sizes;
  sizes_padding50 += LayoutUnit(50);
  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetWidth(Length::Fixed(100));
    builder.SetPaddingLeft(Length::Fixed(50));
  });
  EXPECT_EQ(expected, ContributionOf(node, space, sizes_padding50));

  expected = MinMaxSizes{LayoutUnit(100), LayoutUnit(100)};
  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetWidth(Length::Fixed(100));
    builder.SetPaddingLeft(Length::Fixed(50));
    builder.SetBoxSizing(EBoxSizing::kBorderBox);
  });
  EXPECT_EQ(expected, ContributionOf(node, space, sizes_padding50));

  // Content size should never be below zero, even with box-sizing: border-box
  // and a large padding...
  expected = MinMaxSizes{LayoutUnit(400), LayoutUnit(400)};
  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetWidth(Length::Fixed(100));
    builder.SetPaddingLeft(Length::Fixed(400));
    builder.SetBoxSizing(EBoxSizing::kBorderBox);
  });
  EXPECT_EQ(expected, ContributionOf(node, space, sizes_padding400));

  expected.min_size = expected.max_size = sizes.min_size + LayoutUnit(400);
  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetWidth(Length::MinContent());
    builder.SetPaddingLeft(Length::Fixed(400));
    builder.SetBoxSizing(EBoxSizing::kBorderBox);
  });
  EXPECT_EQ(expected, ContributionOf(node, space, sizes_padding400));

  // Due to padding and box-sizing, width computes to 400px and max-width to
  // 440px, so the result is 400.
  expected = MinMaxSizes{LayoutUnit(400), LayoutUnit(400)};
  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetWidth(Length::Fixed(100));
    builder.SetMaxWidth(Length::MaxContent());
    builder.SetPaddingLeft(Length::Fixed(400));
    builder.SetBoxSizing(EBoxSizing::kBorderBox);
  });
  EXPECT_EQ(expected, ContributionOf(node, space, sizes_padding400));

  expected = MinMaxSizes{LayoutUnit(40), LayoutUnit(40)};
  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetWidth(Length::Fixed(100));
    builder.SetMaxWidth(Length::MaxContent());
    builder.SetBoxSizing(EBoxSizing::kBorderBox);
  });
  EXPECT_EQ(expected, ContributionOf(node, space, sizes));
}

TEST(LengthUtilsTest, ComputeInlineSizeForFragment) {
  BoxTreeForTest tree;

  MinMaxSizes sizes = {LayoutUnit(30), LayoutUnit(40)};

  BlockNode node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetWidth(Length::Percent(30));
  });
  EXPECT_EQ(LayoutUnit(60), InlineSizeOf(node));

  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetWidth(Length::Stretch());
  });
  EXPECT_EQ(LayoutUnit(200), InlineSizeOf(node));

  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetWidth(Length::Fixed(150));
  });
  EXPECT_EQ(LayoutUnit(150), InlineSizeOf(node));

  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetWidth(Length::Auto());
  });
  EXPECT_EQ(LayoutUnit(200), InlineSizeOf(node));

  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetWidth(Calc(100, -10));
  });
  EXPECT_EQ(LayoutUnit(80), InlineSizeOf(node));

  ConstraintSpace constraint_space =
      ConstructConstraintSpace(120, 120, true, true);
  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetWidth(Length::Fixed(150));
  });
  EXPECT_EQ(LayoutUnit(120), InlineSizeOf(node, constraint_space));

  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetWidth(Length::Fixed(200));
    builder.SetMaxWidth(Length::Percent(80));
  });
  EXPECT_EQ(LayoutUnit(160), InlineSizeOf(node));

  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetMinWidth(Length::Percent(80));
    builder.SetWidth(Length::Fixed(100));
    builder.SetMaxWidth(Length::Percent(80));
  });
  EXPECT_EQ(LayoutUnit(160), InlineSizeOf(node));

  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetMarginRight(Length::Fixed(20));
  });
  EXPECT_EQ(LayoutUnit(180), InlineSizeOf(node));

  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetWidth(Length::Fixed(100));
    builder.SetPaddingLeft(Length::Fixed(50));
    builder.SetMarginRight(Length::Fixed(20));
  });
  EXPECT_EQ(LayoutUnit(150), InlineSizeOf(node));

  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetWidth(Length::Fixed(100));
    builder.SetPaddingLeft(Length::Fixed(50));
    builder.SetMarginRight(Length::Fixed(20));
    builder.SetBoxSizing(EBoxSizing::kBorderBox);
  });
  EXPECT_EQ(LayoutUnit(100), InlineSizeOf(node));

  // Content size should never be below zero, even with box-sizing: border-box
  // and a large padding...
  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetWidth(Length::Fixed(100));
    builder.SetPaddingLeft(Length::Fixed(400));
    builder.SetMarginRight(Length::Fixed(20));
    builder.SetBoxSizing(EBoxSizing::kBorderBox);
  });
  EXPECT_EQ(LayoutUnit(400), InlineSizeOf(node));
  auto sizes_padding400 = sizes;
  sizes_padding400 += LayoutUnit(400);

  // ...and the same goes for fill-available with a large padding.
  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetWidth(Length::Stretch());
    builder.SetPaddingLeft(Length::Fixed(400));
    builder.SetMarginRight(Length::Fixed(20));
    builder.SetBoxSizing(EBoxSizing::kBorderBox);
  });
  EXPECT_EQ(LayoutUnit(400), InlineSizeOf(node));

  ConstraintSpace unconstrained_space = ConstructConstraintSpace(120, 140);
  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetWidth(Length::MinContent());
    builder.SetPaddingLeft(Length::Fixed(400));
    builder.SetMarginRight(Length::Fixed(20));
    builder.SetBoxSizing(EBoxSizing::kBorderBox);
  });
  EXPECT_EQ(LayoutUnit(430),
            InlineSizeOf(node, unconstrained_space, sizes_padding400));

  //  Due to padding and box-sizing, width computes to 400px and max-width to
  //  440px, so the result is 400.
  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetWidth(Length::Fixed(100));
    builder.SetMaxWidth(Length::MaxContent());
    builder.SetPaddingLeft(Length::Fixed(400));
    builder.SetMarginRight(Length::Fixed(20));
    builder.SetBoxSizing(EBoxSizing::kBorderBox);
  });
  EXPECT_EQ(LayoutUnit(400),
            InlineSizeOf(node, unconstrained_space, sizes_padding400));

  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetWidth(Length::Fixed(100));
    builder.SetMaxWidth(Length::MaxContent());
    builder.SetMarginRight(Length::Fixed(20));
    builder.SetBoxSizing(EBoxSizing::kBorderBox);
  });
  EXPECT_EQ(LayoutUnit(40), InlineSizeOf(node, unconstrained_space, sizes));
}

TEST(LengthUtilsTest, ComputeBlockSizeForFragment) {
  BoxTreeForTest tree;

  BlockNode node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetHeight(Length::Percent(30));
  });
  EXPECT_EQ(LayoutUnit(90), BlockSizeOf(node));

  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetHeight(Length::Stretch());
  });
  EXPECT_EQ(LayoutUnit(300), BlockSizeOf(node));

  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetHeight(Length::Fixed(150));
  });
  EXPECT_EQ(LayoutUnit(150), BlockSizeOf(node));

  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetHeight(Length::Auto());
  });
  EXPECT_EQ(LayoutUnit(0), BlockSizeOf(node));

  EXPECT_EQ(
      LayoutUnit(120),
      BlockSizeOf(node, ConstructConstraintSpace(200, 300), LayoutUnit(120)));

  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetHeight(Calc(100, -10));
  });
  EXPECT_EQ(LayoutUnit(70), BlockSizeOf(node));

  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetHeight(Length::Fixed(150));
  });
  EXPECT_EQ(LayoutUnit(200),
            BlockSizeOf(node, ConstructConstraintSpace(200, 200, true, true)));

  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetHeight(Length::Fixed(300));
    builder.SetMaxHeight(Length::Percent(80));
  });
  EXPECT_EQ(LayoutUnit(240), BlockSizeOf(node));

  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetMinHeight(Length::Percent(80));
    builder.SetHeight(Length::Fixed(100));
    builder.SetMaxHeight(Length::Percent(80));
  });
  EXPECT_EQ(LayoutUnit(240), BlockSizeOf(node));

  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetHeight(Length::Stretch());
    builder.SetMarginTop(Length::Fixed(20));
  });
  EXPECT_EQ(LayoutUnit(280), BlockSizeOf(node));

  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetHeight(Length::Fixed(100));
    builder.SetPaddingBottom(Length::Fixed(50));
  });
  EXPECT_EQ(LayoutUnit(150), BlockSizeOf(node));

  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetHeight(Length::Fixed(100));
    builder.SetPaddingBottom(Length::Fixed(50));
    builder.SetBoxSizing(EBoxSizing::kBorderBox);
  });
  EXPECT_EQ(LayoutUnit(100), BlockSizeOf(node));

  // Content size should never be below zero, even with box-sizing: border-box
  // and a large padding...
  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetHeight(Length::Fixed(100));
    builder.SetPaddingBottom(Length::Fixed(400));
    builder.SetBoxSizing(EBoxSizing::kBorderBox);
  });
  EXPECT_EQ(LayoutUnit(400), BlockSizeOf(node));

  // ...and the same goes for fill-available with a large padding.
  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetHeight(Length::Stretch());
    builder.SetPaddingBottom(Length::Fixed(400));
    builder.SetBoxSizing(EBoxSizing::kBorderBox);
  });
  EXPECT_EQ(LayoutUnit(400), BlockSizeOf(node));

  // Now check aspect-ratio.
  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetWidth(Length::Fixed(100));
    builder.SetAspectRatio(Ratio(2, 1));
  });
  EXPECT_EQ(LayoutUnit(50),
            BlockSizeOf(node, ConstructConstraintSpace(200, 300), LayoutUnit(),
                        LayoutUnit(100)));

  // Default box-sizing
  // Should be (100 - 10) / 2 + 20 = 65.
  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetWidth(Length::Fixed(100));
    builder.SetAspectRatio(Ratio(2, 1));
    builder.SetPaddingRight(Length::Fixed(10));
    builder.SetPaddingBottom(Length::Fixed(20));
  });
  EXPECT_EQ(LayoutUnit(65),
            BlockSizeOf(node, ConstructConstraintSpace(200, 300),
                        LayoutUnit(20), LayoutUnit(100)));

  // With box-sizing: border-box, should be 50.
  node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetWidth(Length::Fixed(100));
    builder.SetAspectRatio(Ratio(2, 1));
    builder.SetPaddingRight(Length::Fixed(10));
    builder.SetPaddingBottom(Length::Fixed(20));
    builder.SetBoxSizing(EBoxSizing::kBorderBox);
  });
  EXPECT_EQ(LayoutUnit(50),
            BlockSizeOf(node, ConstructConstraintSpace(200, 300),
                        LayoutUnit(20), LayoutUnit(100)));
}

TEST(LengthUtilsTest, IndefinitePercentages) {
  BoxTreeForTest tree;

  BlockNode node = Node(tree, [](ComputedStyleBuilder& builder) {
    builder.SetMinHeight(Length::Fixed(20));
    builder.SetHeight(Length::Percent(20));
  });
  EXPECT_EQ(
      kIndefiniteSize,
      BlockSizeOf(node, ConstructConstraintSpace(200, -1), LayoutUnit(-1)));
  EXPECT_EQ(LayoutUnit(20), BlockSizeOf(node, ConstructConstraintSpace(200, -1),
                                        LayoutUnit(10)));
  EXPECT_EQ(
      LayoutUnit(120),
      BlockSizeOf(node, ConstructConstraintSpace(200, -1), LayoutUnit(120)));
}

TEST(LengthUtilsTest, Margins) {
  ComputedStyleBuilder builder(ComputedStyle::Initial());
  builder.SetMarginTop(Length::Percent(10));
  builder.SetMarginRight(Length::Fixed(52));
  builder.SetMarginBottom(Length::Auto());
  builder.SetMarginLeft(Length::Percent(11));
  const scoped_refptr<const ComputedStyle> style = builder.BuildStyle();

  ConstraintSpace constraint_space = ConstructConstraintSpace(200, 300);

  PhysicalBoxStrut margins = ComputePhysicalMargins(constraint_space, *style);

  EXPECT_EQ(LayoutUnit(20), margins.top);
  EXPECT_EQ(LayoutUnit(52), margins.right);
  EXPECT_EQ(LayoutUnit(), margins.bottom);
  EXPECT_EQ(LayoutUnit(22), margins.left);
}

TEST(LengthUtilsTest, Borders) {
  ComputedStyleBuilder builder(ComputedStyle::Initial());
  builder.SetBorderTopWidth(1);
  builder.SetBorderRightWidth(2);
  builder.SetBorderBottomWidth(3);
  builder.SetBorderLeftWidth(4);
  builder.SetBorderTopStyle(EBorderStyle::kSolid);
  builder.SetBorderRightStyle(EBorderStyle::kSolid);
  builder.SetBorderBottomStyle(EBorderStyle::kSolid);
  builder.SetBorderLeftStyle(EBorderStyle::kSolid);
  builder.SetWritingMode(WritingMode::kVerticalLr);
  const scoped_refptr<const ComputedStyle> style = builder.BuildStyle();

  const BoxStrut borders = ComputeBordersForInline(*style);

  EXPECT_EQ(LayoutUnit(4), borders.block_start);
  EXPECT_EQ(LayoutUnit(3), borders.inline_end);
  EXPECT_EQ(LayoutUnit(2), borders.block_end);
  EXPECT_EQ(LayoutUnit(1), borders.inline_start);
}

TEST(LengthUtilsTest, Padding) {
  ComputedStyleBuilder builder(ComputedStyle::Initial());
  builder.SetPaddingTop(Length::Percent(10));
  builder.SetPaddingRight(Length::Fixed(52));
  builder.SetPaddingBottom(Length::Auto());
  builder.SetPaddingLeft(Length::Percent(11));
  builder.SetWritingMode(WritingMode::kVerticalRl);
  const scoped_refptr<const ComputedStyle> style = builder.BuildStyle();

  ConstraintSpace constraint_space = ConstructConstraintSpace(
      200, 300, false, false, WritingMode::kVerticalRl);

  BoxStrut padding = ComputePadding(constraint_space, *style);

  EXPECT_EQ(LayoutUnit(52), padding.block_start);
  EXPECT_EQ(LayoutUnit(), padding.inline_end);
  EXPECT_EQ(LayoutUnit(22), padding.block_end);
  EXPECT_EQ(LayoutUnit(20), padding.inline_start);
}

// The margins of a box of 150px in 200px, with the margins that are not auto.
BoxStrut AutoMargins(const Length& left,
                     const Length& right,
                     BoxStrut margins = BoxStrut()) {
  ComputedStyleBuilder builder(ComputedStyle::Initial());
  builder.SetMarginLeft(left);
  builder.SetMarginRight(right);
  const scoped_refptr<const ComputedStyle> style = builder.BuildStyle();
  ResolveInlineAutoMargins(*style, *style,
                           /*available_inline_size=*/LayoutUnit(200),
                           /*inline_size=*/LayoutUnit(150), &margins);
  return margins;
}

TEST(LengthUtilsTest, AutoMargins) {
  BoxStrut margins = AutoMargins(Length::Auto(), Length::Auto());
  EXPECT_EQ(LayoutUnit(), margins.block_start);
  EXPECT_EQ(LayoutUnit(), margins.block_end);
  EXPECT_EQ(LayoutUnit(25), margins.inline_start);
  EXPECT_EQ(LayoutUnit(25), margins.inline_end);

  margins = AutoMargins(Length::Fixed(0), Length::Auto());
  EXPECT_EQ(LayoutUnit(0), margins.inline_start);
  EXPECT_EQ(LayoutUnit(50), margins.inline_end);

  margins = AutoMargins(Length::Auto(), Length::Fixed(0));
  EXPECT_EQ(LayoutUnit(50), margins.inline_start);
  EXPECT_EQ(LayoutUnit(0), margins.inline_end);

  // Test that we don't end up with negative "auto" margins when the box is too
  // big.
  BoxStrut fixed;
  fixed.inline_end = LayoutUnit(5000);
  margins = AutoMargins(Length::Auto(), Length::Fixed(5000), fixed);
  EXPECT_EQ(LayoutUnit(0), margins.inline_start);
  EXPECT_EQ(LayoutUnit(5000), margins.inline_end);
}

LayoutUnit ComputeInlineSize(LogicalSize aspect_ratio, LayoutUnit block_size) {
  return InlineSizeFromAspectRatio(BoxStrut(), aspect_ratio,
                                   EBoxSizing::kBorderBox, block_size);
}

TEST(LengthUtilsTest, AspectRatio) {
  EXPECT_EQ(LayoutUnit(8000),
            ComputeInlineSize(LogicalSize(8000, 8000), LayoutUnit(8000)));
  EXPECT_EQ(LayoutUnit(1),
            ComputeInlineSize(LogicalSize(1, 10000), LayoutUnit(10000)));
  EXPECT_EQ(LayoutUnit(4),
            ComputeInlineSize(LogicalSize(1, 1000000), LayoutUnit(4000000)));
  EXPECT_EQ(LayoutUnit(0),
            ComputeInlineSize(LogicalSize(3, 5000000), LayoutUnit(5)));
  // The literals are 8 million, 20 million, 10 million, 4 million.
  EXPECT_EQ(
      LayoutUnit(8000000),
      ComputeInlineSize(LogicalSize(20000000, 10000000), LayoutUnit(4000000)));
  // If you specify an aspect ratio of 10000:1 with a large block size,
  // LayoutUnit saturates.
  EXPECT_EQ(LayoutUnit::Max(),
            ComputeInlineSize(LogicalSize(10000, 1), LayoutUnit(10000)));
}

}  // namespace

}  // namespace mitto
