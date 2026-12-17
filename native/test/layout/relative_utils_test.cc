// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of relative positions, which are Blink's.
//
// Upstream: third_party/blink/renderer/core/layout/relative_utils_test.cc

#include "mitto/layout/relative_utils.h"

#include "base/memory/scoped_refptr.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/geometry/logical_offset.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/length.h"
#include "mitto/style/writing_direction_mode.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

const LayoutUnit kLeft{3};
const LayoutUnit kRight{5};
const LayoutUnit kTop{7};
const LayoutUnit kBottom{9};
const LayoutUnit kAuto{-1};
const LayoutUnit kZero{0};

Length LengthOf(LayoutUnit inset) {
  return inset == kAuto ? Length::Auto() : Length::Fixed(inset.ToInt());
}

scoped_refptr<const ComputedStyle> CreateStyle(LayoutUnit top,
                                               LayoutUnit right,
                                               LayoutUnit bottom,
                                               LayoutUnit left) {
  ComputedStyleBuilder builder(ComputedStyle::Initial());
  builder.SetPosition(EPosition::kRelative);
  builder.SetTop(LengthOf(top));
  builder.SetRight(LengthOf(right));
  builder.SetBottom(LengthOf(bottom));
  builder.SetLeft(LengthOf(left));
  return builder.BuildStyle();
}

LogicalOffset OffsetOf(const ComputedStyle& style,
                       WritingMode writing_mode,
                       TextDirection direction) {
  return ComputeRelativeOffset(style, {writing_mode, direction}, LogicalSize());
}

TEST(RelativeUtilsTest, HorizontalTB) {
  // Everything auto defaults to kZero,kZero
  scoped_refptr<const ComputedStyle> style =
      CreateStyle(kAuto, kAuto, kAuto, kAuto);
  LogicalOffset offset =
      OffsetOf(*style, WritingMode::kHorizontalTb, TextDirection::kLtr);
  EXPECT_EQ(offset.inline_offset, kZero);
  EXPECT_EQ(offset.block_offset, kZero);

  // Set all sides
  style = CreateStyle(kTop, kRight, kBottom, kLeft);

  offset = OffsetOf(*style, WritingMode::kHorizontalTb, TextDirection::kLtr);
  EXPECT_EQ(offset.inline_offset, kLeft);
  EXPECT_EQ(offset.block_offset, kTop);

  offset = OffsetOf(*style, WritingMode::kHorizontalTb, TextDirection::kRtl);
  EXPECT_EQ(offset.inline_offset, kRight);
  EXPECT_EQ(offset.block_offset, kTop);

  // Set only non-default sides
  style = CreateStyle(kAuto, kRight, kBottom, kAuto);
  offset = OffsetOf(*style, WritingMode::kHorizontalTb, TextDirection::kLtr);
  EXPECT_EQ(offset.inline_offset, -kRight);
  EXPECT_EQ(offset.block_offset, -kBottom);
}

TEST(RelativeUtilsTest, VerticalRightLeft) {
  // Set all sides
  scoped_refptr<const ComputedStyle> style =
      CreateStyle(kTop, kRight, kBottom, kLeft);

  LogicalOffset offset =
      OffsetOf(*style, WritingMode::kVerticalRl, TextDirection::kLtr);
  EXPECT_EQ(offset.inline_offset, kTop);
  EXPECT_EQ(offset.block_offset, kRight);

  offset = OffsetOf(*style, WritingMode::kVerticalRl, TextDirection::kRtl);
  EXPECT_EQ(offset.inline_offset, kBottom);
  EXPECT_EQ(offset.block_offset, kRight);

  // Set only non-default sides
  style = CreateStyle(kAuto, kAuto, kBottom, kLeft);
  offset = OffsetOf(*style, WritingMode::kVerticalRl, TextDirection::kLtr);
  EXPECT_EQ(offset.inline_offset, -kBottom);
  EXPECT_EQ(offset.block_offset, -kLeft);
}

TEST(RelativeUtilsTest, VerticalLeftRight) {
  // Set all sides
  scoped_refptr<const ComputedStyle> style =
      CreateStyle(kTop, kRight, kBottom, kLeft);

  LogicalOffset offset =
      OffsetOf(*style, WritingMode::kVerticalLr, TextDirection::kLtr);
  EXPECT_EQ(offset.inline_offset, kTop);
  EXPECT_EQ(offset.block_offset, kLeft);

  offset = OffsetOf(*style, WritingMode::kVerticalLr, TextDirection::kRtl);
  EXPECT_EQ(offset.inline_offset, kBottom);
  EXPECT_EQ(offset.block_offset, kLeft);

  // Set only non-default sides
  style = CreateStyle(kAuto, kRight, kBottom, kAuto);
  offset = OffsetOf(*style, WritingMode::kVerticalLr, TextDirection::kLtr);
  EXPECT_EQ(offset.inline_offset, -kBottom);
  EXPECT_EQ(offset.block_offset, -kRight);
}

}  // namespace

}  // namespace mitto
