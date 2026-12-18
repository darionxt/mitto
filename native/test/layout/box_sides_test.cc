// Copyright 2021 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of axes and of the sides of a box, which are Blink's.
//
// Upstream: third_party/blink/renderer/core/layout/geometry/axis_test.cc
// Upstream: third_party/blink/renderer/core/layout/geometry/box_sides_test.cc
// Upstream: third_party/blink/renderer/core/layout/geometry/box_strut_test.cc

#include "mitto/layout/geometry/box_sides.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/geometry/axis.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/writing_direction_mode.h"
#include "mitto/test/unit_test.h"

namespace mitto {

TEST(AxisTest, LogicalAxesOperators) {
  // operator |
  EXPECT_EQ(kLogicalAxesNone, (kLogicalAxesNone | kLogicalAxesNone));
  EXPECT_EQ(kLogicalAxesInline, (kLogicalAxesNone | kLogicalAxesInline));
  EXPECT_EQ(kLogicalAxesBoth, (kLogicalAxesInline | kLogicalAxesBlock));

  // operator |=
  {
    LogicalAxes axes(kLogicalAxesNone);
    EXPECT_EQ(kLogicalAxesNone, axes);
    axes |= kLogicalAxesInline;
    EXPECT_EQ(kLogicalAxesInline, axes);
    axes |= kLogicalAxesBlock;
    EXPECT_EQ(kLogicalAxesBoth, axes);
  }

  // operator &
  EXPECT_EQ(kLogicalAxesNone, (kLogicalAxesBoth & kLogicalAxesNone));
  EXPECT_EQ(kLogicalAxesInline, (kLogicalAxesInline & kLogicalAxesInline));
  EXPECT_EQ(kLogicalAxesInline, (kLogicalAxesBoth & kLogicalAxesInline));
  EXPECT_EQ(kLogicalAxesNone, (kLogicalAxesBlock & kLogicalAxesInline));

  // operator &=
  {
    LogicalAxes axes(kLogicalAxesBoth);
    EXPECT_EQ(kLogicalAxesBoth, axes);
    axes &= kLogicalAxesInline;
    EXPECT_EQ(kLogicalAxesInline, axes);
    axes &= kLogicalAxesBlock;
    EXPECT_EQ(kLogicalAxesNone, axes);
  }

  // operator ^
  EXPECT_EQ(kLogicalAxesNone, (kLogicalAxesNone ^ kLogicalAxesNone));
  EXPECT_EQ(kLogicalAxesNone, (kLogicalAxesBoth ^ kLogicalAxesBoth));
  EXPECT_EQ(kLogicalAxesBoth, (kLogicalAxesInline ^ kLogicalAxesBlock));
  EXPECT_EQ(kLogicalAxesBlock, (kLogicalAxesBoth ^ kLogicalAxesInline));

  // operator ^=
  {
    LogicalAxes axes(kLogicalAxesNone);
    EXPECT_EQ(kLogicalAxesNone, axes);
    axes ^= kLogicalAxesInline;
    EXPECT_EQ(kLogicalAxesInline, axes);
    axes ^= kLogicalAxesBoth;
    EXPECT_EQ(kLogicalAxesBlock, axes);
  }

  // operator -
  EXPECT_EQ(kLogicalAxesNone, (kLogicalAxesNone - kLogicalAxesNone));
  EXPECT_EQ(kLogicalAxesNone, (kLogicalAxesInline - kLogicalAxesBoth));
  EXPECT_EQ(kLogicalAxesInline, (kLogicalAxesBoth - kLogicalAxesBlock));
  EXPECT_EQ(kLogicalAxesInline, (kLogicalAxesInline - kLogicalAxesBlock));

  // operator -=
  {
    LogicalAxes axes(kLogicalAxesBoth);
    EXPECT_EQ(kLogicalAxesBoth, axes);
    axes -= kLogicalAxesInline;
    EXPECT_EQ(kLogicalAxesBlock, axes);
    axes -= kLogicalAxesBlock;
    EXPECT_EQ(kLogicalAxesNone, axes);
  }
}

TEST(AxisTest, PhysicalAxesOperators) {
  // operator |
  EXPECT_EQ(kPhysicalAxesNone, (kPhysicalAxesNone | kPhysicalAxesNone));
  EXPECT_EQ(kPhysicalAxesHorizontal,
            (kPhysicalAxesNone | kPhysicalAxesHorizontal));
  EXPECT_EQ(kPhysicalAxesBoth,
            (kPhysicalAxesHorizontal | kPhysicalAxesVertical));

  // operator |=
  {
    PhysicalAxes axes(kPhysicalAxesNone);
    EXPECT_EQ(kPhysicalAxesNone, axes);
    axes |= kPhysicalAxesHorizontal;
    EXPECT_EQ(kPhysicalAxesHorizontal, axes);
    axes |= kPhysicalAxesVertical;
    EXPECT_EQ(kPhysicalAxesBoth, axes);
  }

  // operator &
  EXPECT_EQ(kPhysicalAxesNone, (kPhysicalAxesBoth & kPhysicalAxesNone));
  EXPECT_EQ(kPhysicalAxesHorizontal,
            (kPhysicalAxesHorizontal & kPhysicalAxesHorizontal));
  EXPECT_EQ(kPhysicalAxesHorizontal,
            (kPhysicalAxesBoth & kPhysicalAxesHorizontal));
  EXPECT_EQ(kPhysicalAxesNone,
            (kPhysicalAxesVertical & kPhysicalAxesHorizontal));

  // operator &=
  {
    PhysicalAxes axes(kPhysicalAxesBoth);
    EXPECT_EQ(kPhysicalAxesBoth, axes);
    axes &= kPhysicalAxesHorizontal;
    EXPECT_EQ(kPhysicalAxesHorizontal, axes);
    axes &= kPhysicalAxesVertical;
    EXPECT_EQ(kPhysicalAxesNone, axes);
  }

  // operator ^
  EXPECT_EQ(kPhysicalAxesNone, (kPhysicalAxesNone ^ kPhysicalAxesNone));
  EXPECT_EQ(kPhysicalAxesNone, (kPhysicalAxesBoth ^ kPhysicalAxesBoth));
  EXPECT_EQ(kPhysicalAxesBoth,
            (kPhysicalAxesHorizontal ^ kPhysicalAxesVertical));
  EXPECT_EQ(kPhysicalAxesVertical,
            (kPhysicalAxesBoth ^ kPhysicalAxesHorizontal));

  // operator ^=
  {
    PhysicalAxes axes(kPhysicalAxesNone);
    EXPECT_EQ(kPhysicalAxesNone, axes);
    axes ^= kPhysicalAxesHorizontal;
    EXPECT_EQ(kPhysicalAxesHorizontal, axes);
    axes ^= kPhysicalAxesBoth;
    EXPECT_EQ(kPhysicalAxesVertical, axes);
  }

  // operator -
  EXPECT_EQ(kPhysicalAxesNone, (kPhysicalAxesNone - kPhysicalAxesNone));
  EXPECT_EQ(kPhysicalAxesNone, (kPhysicalAxesHorizontal - kPhysicalAxesBoth));
  EXPECT_EQ(kPhysicalAxesHorizontal,
            (kPhysicalAxesBoth - kPhysicalAxesVertical));
  EXPECT_EQ(kPhysicalAxesHorizontal,
            (kPhysicalAxesHorizontal - kPhysicalAxesVertical));

  // operator -=
  {
    PhysicalAxes axes(kPhysicalAxesBoth);
    EXPECT_EQ(kPhysicalAxesBoth, axes);
    axes -= kPhysicalAxesHorizontal;
    EXPECT_EQ(kPhysicalAxesVertical, axes);
    axes -= kPhysicalAxesVertical;
    EXPECT_EQ(kPhysicalAxesNone, axes);
  }
}

TEST(AxisTest, ToPhysicalAxes) {
  ASSERT_TRUE(IsHorizontalWritingMode(WritingMode::kHorizontalTb));
  ASSERT_FALSE(IsHorizontalWritingMode(WritingMode::kVerticalRl));

  EXPECT_EQ(kPhysicalAxesNone,
            ToPhysicalAxes(kLogicalAxesNone, WritingMode::kHorizontalTb));
  EXPECT_EQ(kPhysicalAxesNone,
            ToPhysicalAxes(kLogicalAxesNone, WritingMode::kVerticalRl));

  EXPECT_EQ(kPhysicalAxesBoth,
            ToPhysicalAxes(kLogicalAxesBoth, WritingMode::kHorizontalTb));
  EXPECT_EQ(kPhysicalAxesBoth,
            ToPhysicalAxes(kLogicalAxesBoth, WritingMode::kVerticalRl));

  EXPECT_EQ(kPhysicalAxesHorizontal,
            ToPhysicalAxes(kLogicalAxesInline, WritingMode::kHorizontalTb));
  EXPECT_EQ(kPhysicalAxesVertical,
            ToPhysicalAxes(kLogicalAxesInline, WritingMode::kVerticalRl));

  EXPECT_EQ(kPhysicalAxesVertical,
            ToPhysicalAxes(kLogicalAxesBlock, WritingMode::kHorizontalTb));
  EXPECT_EQ(kPhysicalAxesHorizontal,
            ToPhysicalAxes(kLogicalAxesBlock, WritingMode::kVerticalRl));
}

TEST(AxisTest, ToLogicalAxes) {
  ASSERT_TRUE(IsHorizontalWritingMode(WritingMode::kHorizontalTb));
  ASSERT_FALSE(IsHorizontalWritingMode(WritingMode::kVerticalRl));

  EXPECT_EQ(kLogicalAxesNone,
            ToLogicalAxes(kPhysicalAxesNone, WritingMode::kHorizontalTb));
  EXPECT_EQ(kLogicalAxesNone,
            ToLogicalAxes(kPhysicalAxesNone, WritingMode::kVerticalRl));

  EXPECT_EQ(kLogicalAxesBoth,
            ToLogicalAxes(kPhysicalAxesBoth, WritingMode::kHorizontalTb));
  EXPECT_EQ(kLogicalAxesBoth,
            ToLogicalAxes(kPhysicalAxesBoth, WritingMode::kVerticalRl));

  EXPECT_EQ(kLogicalAxesInline,
            ToLogicalAxes(kPhysicalAxesHorizontal, WritingMode::kHorizontalTb));
  EXPECT_EQ(kLogicalAxesBlock,
            ToLogicalAxes(kPhysicalAxesHorizontal, WritingMode::kVerticalRl));

  EXPECT_EQ(kLogicalAxesBlock,
            ToLogicalAxes(kPhysicalAxesVertical, WritingMode::kHorizontalTb));
  EXPECT_EQ(kLogicalAxesInline,
            ToLogicalAxes(kPhysicalAxesVertical, WritingMode::kVerticalRl));
}

namespace {

TEST(GeometryUnitsTest, LogicalBoxSidesToLineLogical) {
  LogicalBoxSides sides;
  sides.block_start = false;
  sides.inline_start = false;

  {
    LineLogicalBoxSides result(sides, TextDirection::kRtl);
    EXPECT_FALSE(result.block_start);
    EXPECT_TRUE(result.block_end);
    EXPECT_TRUE(result.line_left);
    EXPECT_FALSE(result.line_right);
  }

  {
    LineLogicalBoxSides result(sides, TextDirection::kLtr);
    EXPECT_FALSE(result.block_start);
    EXPECT_TRUE(result.block_end);
    EXPECT_FALSE(result.line_left);
    EXPECT_TRUE(result.line_right);
  }
}

TEST(GeometryUnitsTest, PhysicalBoxSidesToLogical) {
  PhysicalBoxSides sides;
  sides.bottom = false;
  sides.left = false;

  {
    LogicalBoxSides result = sides.ToLogical(
        WritingDirectionMode(WritingMode::kVerticalRl, TextDirection::kRtl));
    EXPECT_TRUE(result.block_start);
    EXPECT_FALSE(result.block_end);
    EXPECT_FALSE(result.inline_start);
    EXPECT_TRUE(result.inline_end);
  }

  {
    LogicalBoxSides result = sides.ToLogical(
        WritingDirectionMode(WritingMode::kVerticalRl, TextDirection::kLtr));
    EXPECT_TRUE(result.block_start);
    EXPECT_FALSE(result.block_end);
    EXPECT_TRUE(result.inline_start);
    EXPECT_FALSE(result.inline_end);
  }

  {
    LogicalBoxSides result = sides.ToLogical(
        WritingDirectionMode(WritingMode::kVerticalLr, TextDirection::kRtl));
    EXPECT_FALSE(result.block_start);
    EXPECT_TRUE(result.block_end);
    EXPECT_FALSE(result.inline_start);
    EXPECT_TRUE(result.inline_end);
  }

  {
    LogicalBoxSides result = sides.ToLogical(
        WritingDirectionMode(WritingMode::kVerticalLr, TextDirection::kLtr));
    EXPECT_FALSE(result.block_start);
    EXPECT_TRUE(result.block_end);
    EXPECT_TRUE(result.inline_start);
    EXPECT_FALSE(result.inline_end);
  }

  {
    LogicalBoxSides result = sides.ToLogical(
        WritingDirectionMode(WritingMode::kSidewaysRl, TextDirection::kRtl));
    EXPECT_TRUE(result.block_start);
    EXPECT_FALSE(result.block_end);
    EXPECT_FALSE(result.inline_start);
    EXPECT_TRUE(result.inline_end);
  }

  {
    LogicalBoxSides result = sides.ToLogical(
        WritingDirectionMode(WritingMode::kSidewaysRl, TextDirection::kLtr));
    EXPECT_TRUE(result.block_start);
    EXPECT_FALSE(result.block_end);
    EXPECT_TRUE(result.inline_start);
    EXPECT_FALSE(result.inline_end);
  }

  {
    LogicalBoxSides result = sides.ToLogical(
        WritingDirectionMode(WritingMode::kSidewaysLr, TextDirection::kRtl));
    EXPECT_FALSE(result.block_start);
    EXPECT_TRUE(result.block_end);
    EXPECT_TRUE(result.inline_start);
    EXPECT_FALSE(result.inline_end);
  }

  {
    LogicalBoxSides result = sides.ToLogical(
        WritingDirectionMode(WritingMode::kSidewaysLr, TextDirection::kLtr));
    EXPECT_FALSE(result.block_start);
    EXPECT_TRUE(result.block_end);
    EXPECT_FALSE(result.inline_start);
    EXPECT_TRUE(result.inline_end);
  }

  {
    LogicalBoxSides result = sides.ToLogical(
        WritingDirectionMode(WritingMode::kHorizontalTb, TextDirection::kRtl));
    EXPECT_TRUE(result.block_start);
    EXPECT_FALSE(result.block_end);
    EXPECT_TRUE(result.inline_start);
    EXPECT_FALSE(result.inline_end);
  }

  {
    LogicalBoxSides result = sides.ToLogical(
        WritingDirectionMode(WritingMode::kHorizontalTb, TextDirection::kLtr));
    EXPECT_TRUE(result.block_start);
    EXPECT_FALSE(result.block_end);
    EXPECT_FALSE(result.inline_start);
    EXPECT_TRUE(result.inline_end);
  }
}

}  // namespace

namespace {

// Ideally, this would be tested by BoxStrut::ConvertToPhysical, but
// this has not been implemented yet.
TEST(GeometryUnitsTest, ConvertPhysicalStrutToLogical) {
  LayoutUnit left{5}, right{10}, top{15}, bottom{20};
  PhysicalBoxStrut physical{top, right, bottom, left};

  BoxStrut logical = physical.ConvertToLogical(
      {WritingMode::kHorizontalTb, TextDirection::kLtr});
  EXPECT_EQ(left, logical.inline_start);
  EXPECT_EQ(top, logical.block_start);

  logical = physical.ConvertToLogical(
      {WritingMode::kHorizontalTb, TextDirection::kRtl});
  EXPECT_EQ(right, logical.inline_start);
  EXPECT_EQ(top, logical.block_start);

  logical = physical.ConvertToLogical(
      {WritingMode::kVerticalLr, TextDirection::kLtr});
  EXPECT_EQ(top, logical.inline_start);
  EXPECT_EQ(left, logical.block_start);

  logical = physical.ConvertToLogical(
      {WritingMode::kVerticalLr, TextDirection::kRtl});
  EXPECT_EQ(bottom, logical.inline_start);
  EXPECT_EQ(left, logical.block_start);

  logical = physical.ConvertToLogical(
      {WritingMode::kVerticalRl, TextDirection::kLtr});
  EXPECT_EQ(top, logical.inline_start);
  EXPECT_EQ(right, logical.block_start);

  logical = physical.ConvertToLogical(
      {WritingMode::kVerticalRl, TextDirection::kRtl});
  EXPECT_EQ(bottom, logical.inline_start);
  EXPECT_EQ(right, logical.block_start);
}

TEST(GeometryUnitsTest, ConvertLogicalStrutToPhysical) {
  LayoutUnit left{5}, right{10}, top{15}, bottom{20};
  BoxStrut logical(left, right, top, bottom);
  BoxStrut converted =
      logical
          .ConvertToPhysical({WritingMode::kHorizontalTb, TextDirection::kLtr})
          .ConvertToLogical({WritingMode::kHorizontalTb, TextDirection::kLtr});
  EXPECT_EQ(logical, converted);
  converted =
      logical
          .ConvertToPhysical({WritingMode::kHorizontalTb, TextDirection::kRtl})
          .ConvertToLogical({WritingMode::kHorizontalTb, TextDirection::kRtl});
  EXPECT_EQ(logical, converted);
  converted =
      logical.ConvertToPhysical({WritingMode::kVerticalLr, TextDirection::kLtr})
          .ConvertToLogical({WritingMode::kVerticalLr, TextDirection::kLtr});
  EXPECT_EQ(logical, converted);
  converted =
      logical.ConvertToPhysical({WritingMode::kVerticalLr, TextDirection::kRtl})
          .ConvertToLogical({WritingMode::kVerticalLr, TextDirection::kRtl});
  EXPECT_EQ(logical, converted);
  converted =
      logical.ConvertToPhysical({WritingMode::kVerticalRl, TextDirection::kLtr})
          .ConvertToLogical({WritingMode::kVerticalRl, TextDirection::kLtr});
  EXPECT_EQ(logical, converted);
  converted =
      logical.ConvertToPhysical({WritingMode::kVerticalRl, TextDirection::kRtl})
          .ConvertToLogical({WritingMode::kVerticalRl, TextDirection::kRtl});
  EXPECT_EQ(logical, converted);
  converted =
      logical.ConvertToPhysical({WritingMode::kSidewaysRl, TextDirection::kLtr})
          .ConvertToLogical({WritingMode::kSidewaysRl, TextDirection::kLtr});
  EXPECT_EQ(logical, converted);
  converted =
      logical.ConvertToPhysical({WritingMode::kSidewaysRl, TextDirection::kRtl})
          .ConvertToLogical({WritingMode::kSidewaysRl, TextDirection::kRtl});
  EXPECT_EQ(logical, converted);
  converted =
      logical.ConvertToPhysical({WritingMode::kSidewaysLr, TextDirection::kLtr})
          .ConvertToLogical({WritingMode::kSidewaysLr, TextDirection::kLtr});
  EXPECT_EQ(logical, converted);
  converted =
      logical.ConvertToPhysical({WritingMode::kSidewaysLr, TextDirection::kRtl})
          .ConvertToLogical({WritingMode::kSidewaysLr, TextDirection::kRtl});
  EXPECT_EQ(logical, converted);
}

TEST(PhysicalBoxStrutTest, Constructors) {
  auto result = PhysicalBoxStrut::FromInts(0, std::numeric_limits<int>::max(),
                                           -1, std::numeric_limits<int>::min());
  EXPECT_EQ(LayoutUnit(), result.top);
  EXPECT_EQ(LayoutUnit::FromRawValue(LayoutUnit::kRawValueMax), result.right);
  EXPECT_EQ(LayoutUnit(-1), result.bottom);
  EXPECT_EQ(LayoutUnit::Min(), result.left);
}

TEST(PhysicalBoxStrutTest, Enclosing) {
  ASSERT_TRUE(0.01f < LayoutUnit::Epsilon());
  auto result = PhysicalBoxStrut::Enclosing(
      gfx::OutsetsF()
          .set_top(3.00f)
          .set_right(5.01f)
          .set_bottom(-7.001f)
          .set_left(LayoutUnit::Max().ToFloat() + 1));
  EXPECT_EQ(LayoutUnit(3), result.top);
  EXPECT_EQ(LayoutUnit(5 + LayoutUnit::Epsilon()), result.right);
  EXPECT_EQ(LayoutUnit(-7), result.bottom);
  EXPECT_EQ(LayoutUnit::Max(), result.left);
}

TEST(PhysicalBoxStrutTest, Unite) {
  PhysicalBoxStrut strut(LayoutUnit(10));
  strut.Unite(
      {LayoutUnit(10), LayoutUnit(11), LayoutUnit(0), LayoutUnit::Max()});
  EXPECT_EQ(LayoutUnit(10), strut.top);
  EXPECT_EQ(LayoutUnit(11), strut.right);
  EXPECT_EQ(LayoutUnit(10), strut.bottom);
  EXPECT_EQ(LayoutUnit::Max(), strut.left);
}

}  // namespace

}  // namespace mitto
