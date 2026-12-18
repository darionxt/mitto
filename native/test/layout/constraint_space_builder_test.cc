// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of the constraint space's builder, which are Blink's.
//
// Upstream: third_party/blink/renderer/core/layout/constraint_space_builder_test.cc

#include "mitto/layout/constraint_space_builder.h"

#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

// A space of `child` whose size is indefinite, in one of `parent`.
ConstraintSpace OrthogonalSpace(WritingMode parent,
                                WritingMode child,
                                LayoutUnit fallback_inline_size) {
  ConstraintSpaceBuilder parent_builder(parent, {parent, TextDirection::kLtr},
                                        /*is_new_fc=*/true);
  const LogicalSize fixed_size{LayoutUnit(100), LayoutUnit(200)};
  const LogicalSize indefinite_size{kIndefiniteSize, kIndefiniteSize};

  parent_builder.SetOrthogonalFallbackInlineSize(fallback_inline_size);
  parent_builder.SetAvailableSize(fixed_size);
  parent_builder.SetPercentageResolutionSize(fixed_size);

  ConstraintSpaceBuilder child_builder(parent_builder.ToConstraintSpace(),
                                       {child, TextDirection::kLtr},
                                       /*is_new_fc=*/true);

  child_builder.SetOrthogonalFallbackInlineSize(fallback_inline_size);
  child_builder.SetAvailableSize(indefinite_size);
  child_builder.SetPercentageResolutionSize(indefinite_size);
  return child_builder.ToConstraintSpace();
}

// Asserts that indefinite inline length becomes initial containing
// block width for horizontal-tb inside vertical document.
TEST(ConstraintSpaceBuilderTest, AvailableSizeFromHorizontalICB) {
  const PhysicalSize icb_size{kIndefiniteSize, LayoutUnit(51)};
  const ConstraintSpace space = OrthogonalSpace(
      WritingMode::kHorizontalTb, WritingMode::kVerticalLr, icb_size.height);

  EXPECT_EQ(space.AvailableSize().inline_size, icb_size.height);
  EXPECT_EQ(space.PercentageResolutionInlineSize(), icb_size.height);
}

// Asserts that indefinite inline length becomes initial containing
// block height for vertical-lr inside horizontal document.
TEST(ConstraintSpaceBuilderTest, AvailableSizeFromVerticalICB) {
  const PhysicalSize icb_size{LayoutUnit(51), kIndefiniteSize};
  const ConstraintSpace space = OrthogonalSpace(
      WritingMode::kVerticalLr, WritingMode::kHorizontalTb, icb_size.width);

  EXPECT_EQ(space.AvailableSize().inline_size, icb_size.width);
  EXPECT_EQ(space.PercentageResolutionInlineSize(), icb_size.width);
}

}  // namespace

}  // namespace mitto
