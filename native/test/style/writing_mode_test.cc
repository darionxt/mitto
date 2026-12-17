// Copyright 2024 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of writing modes with their directions, which are Blink's.
//
// Upstream: third_party/blink/renderer/platform/text/writing_direction_mode_test.cc
// Upstream: third_party/blink/renderer/platform/text/writing_mode_utils_test.cc

#include "base/memory/stack_allocated.h"
#include "mitto/geometry/physical_direction.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/writing_direction_mode.h"
#include "mitto/style/writing_mode_utils.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

PhysicalDirection LineOver(WritingMode mode) {
  return WritingDirectionMode(mode, TextDirection::kLtr).LineOver();
}

PhysicalDirection LineUnder(WritingMode mode) {
  return WritingDirectionMode(mode, TextDirection::kLtr).LineUnder();
}

}  // namespace

TEST(WritingDirectionModeTest, LineOver) {
  EXPECT_EQ(PhysicalDirection::kUp, LineOver(WritingMode::kHorizontalTb));
  EXPECT_EQ(PhysicalDirection::kRight, LineOver(WritingMode::kVerticalRl));
  EXPECT_EQ(PhysicalDirection::kRight, LineOver(WritingMode::kVerticalLr));
  EXPECT_EQ(PhysicalDirection::kRight, LineOver(WritingMode::kSidewaysRl));
  EXPECT_EQ(PhysicalDirection::kLeft, LineOver(WritingMode::kSidewaysLr));
}

TEST(WritingDirectionModeTest, LineUnder) {
  EXPECT_EQ(PhysicalDirection::kDown, LineUnder(WritingMode::kHorizontalTb));
  EXPECT_EQ(PhysicalDirection::kLeft, LineUnder(WritingMode::kVerticalRl));
  EXPECT_EQ(PhysicalDirection::kLeft, LineUnder(WritingMode::kVerticalLr));
  EXPECT_EQ(PhysicalDirection::kLeft, LineUnder(WritingMode::kSidewaysRl));
  EXPECT_EQ(PhysicalDirection::kRight, LineUnder(WritingMode::kSidewaysLr));
}

TEST(WritingDirectionModeTest, IsFlippedXY) {
  struct TestData {
    WritingDirectionMode writing_direction;
    bool is_flipped_x;
    bool is_flipped_y;
  } test_data_list[] = {
      {{WritingMode::kHorizontalTb, TextDirection::kLtr}, false, false},
      {{WritingMode::kHorizontalTb, TextDirection::kRtl}, true, false},
      {{WritingMode::kVerticalRl, TextDirection::kLtr}, true, false},
      {{WritingMode::kVerticalRl, TextDirection::kRtl}, true, true},
      {{WritingMode::kVerticalLr, TextDirection::kLtr}, false, false},
      {{WritingMode::kVerticalLr, TextDirection::kRtl}, false, true},
      {{WritingMode::kSidewaysRl, TextDirection::kLtr}, true, false},
      {{WritingMode::kSidewaysRl, TextDirection::kRtl}, true, true},
      {{WritingMode::kSidewaysLr, TextDirection::kLtr}, false, true},
      {{WritingMode::kSidewaysLr, TextDirection::kRtl}, false, false},
  };
  for (const TestData& data : test_data_list) {
    EXPECT_EQ(data.writing_direction.IsFlippedX(), data.is_flipped_x)
        << static_cast<int>(data.writing_direction.GetWritingMode()) << ", "
        << static_cast<int>(data.writing_direction.Direction());
    EXPECT_EQ(data.writing_direction.IsFlippedY(), data.is_flipped_y)
        << static_cast<int>(data.writing_direction.GetWritingMode()) << ", "
        << static_cast<int>(data.writing_direction.Direction());
  }
}

namespace {

enum { kTop, kRight, kBottom, kLeft };

TEST(WritingModeUtilsTest, PhysicalToLogicalHorizontalLtr) {
  PhysicalToLogical<int> converter(
      {WritingMode::kHorizontalTb, TextDirection::kLtr}, kTop, kRight, kBottom,
      kLeft);
  EXPECT_EQ(kLeft, converter.InlineStart());
  EXPECT_EQ(kRight, converter.InlineEnd());
  EXPECT_EQ(kTop, converter.BlockStart());
  EXPECT_EQ(kBottom, converter.BlockEnd());
}

TEST(WritingModeUtilsTest, PhysicalToLogicalHorizontalRtl) {
  PhysicalToLogical<int> converter(
      {WritingMode::kHorizontalTb, TextDirection::kRtl}, kTop, kRight, kBottom,
      kLeft);
  EXPECT_EQ(kRight, converter.InlineStart());
  EXPECT_EQ(kLeft, converter.InlineEnd());
  EXPECT_EQ(kTop, converter.BlockStart());
  EXPECT_EQ(kBottom, converter.BlockEnd());
}

TEST(WritingModeUtilsTest, PhysicalToLogicalVlrLtr) {
  PhysicalToLogical<int> converter(
      {WritingMode::kVerticalLr, TextDirection::kLtr}, kTop, kRight, kBottom,
      kLeft);
  EXPECT_EQ(kTop, converter.InlineStart());
  EXPECT_EQ(kBottom, converter.InlineEnd());
  EXPECT_EQ(kLeft, converter.BlockStart());
  EXPECT_EQ(kRight, converter.BlockEnd());
}

TEST(WritingModeUtilsTest, PhysicalToLogicalVlrRtl) {
  PhysicalToLogical<int> converter(
      {WritingMode::kVerticalLr, TextDirection::kRtl}, kTop, kRight, kBottom,
      kLeft);
  EXPECT_EQ(kBottom, converter.InlineStart());
  EXPECT_EQ(kTop, converter.InlineEnd());
  EXPECT_EQ(kLeft, converter.BlockStart());
  EXPECT_EQ(kRight, converter.BlockEnd());
}

TEST(WritingModeUtilsTest, PhysicalToLogicalVrlLtr) {
  PhysicalToLogical<int> converter(
      {WritingMode::kVerticalRl, TextDirection::kLtr}, kTop, kRight, kBottom,
      kLeft);
  EXPECT_EQ(kTop, converter.InlineStart());
  EXPECT_EQ(kBottom, converter.InlineEnd());
  EXPECT_EQ(kRight, converter.BlockStart());
  EXPECT_EQ(kLeft, converter.BlockEnd());
}

TEST(WritingModeUtilsTest, PhysicalToLogicalVrlRtl) {
  PhysicalToLogical<int> converter(
      {WritingMode::kVerticalRl, TextDirection::kRtl}, kTop, kRight, kBottom,
      kLeft);
  EXPECT_EQ(kBottom, converter.InlineStart());
  EXPECT_EQ(kTop, converter.InlineEnd());
  EXPECT_EQ(kRight, converter.BlockStart());
  EXPECT_EQ(kLeft, converter.BlockEnd());
}

enum { kInlineStart = 1000, kInlineEnd, kBlockStart, kBlockEnd };

TEST(WritingModeUtilsTest, LogicalToPhysicalHorizontalLtr) {
  LogicalToPhysical<int> converter(
      {WritingMode::kHorizontalTb, TextDirection::kLtr}, kInlineStart,
      kInlineEnd, kBlockStart, kBlockEnd);
  EXPECT_EQ(kInlineStart, converter.Left());
  EXPECT_EQ(kInlineEnd, converter.Right());
  EXPECT_EQ(kBlockStart, converter.Top());
  EXPECT_EQ(kBlockEnd, converter.Bottom());
}

TEST(WritingModeUtilsTest, LogicalToPhysicalHorizontalRtl) {
  LogicalToPhysical<int> converter(
      {WritingMode::kHorizontalTb, TextDirection::kRtl}, kInlineStart,
      kInlineEnd, kBlockStart, kBlockEnd);
  EXPECT_EQ(kInlineEnd, converter.Left());
  EXPECT_EQ(kInlineStart, converter.Right());
  EXPECT_EQ(kBlockStart, converter.Top());
  EXPECT_EQ(kBlockEnd, converter.Bottom());
}

TEST(WritingModeUtilsTest, LogicalToPhysicalVlrLtr) {
  LogicalToPhysical<int> converter(
      {WritingMode::kVerticalLr, TextDirection::kLtr}, kInlineStart, kInlineEnd,
      kBlockStart, kBlockEnd);
  EXPECT_EQ(kBlockStart, converter.Left());
  EXPECT_EQ(kBlockEnd, converter.Right());
  EXPECT_EQ(kInlineStart, converter.Top());
  EXPECT_EQ(kInlineEnd, converter.Bottom());
}

TEST(WritingModeUtilsTest, LogicalToPhysicalVlrRtl) {
  LogicalToPhysical<int> converter(
      {WritingMode::kVerticalLr, TextDirection::kRtl}, kInlineStart, kInlineEnd,
      kBlockStart, kBlockEnd);
  EXPECT_EQ(kBlockStart, converter.Left());
  EXPECT_EQ(kBlockEnd, converter.Right());
  EXPECT_EQ(kInlineEnd, converter.Top());
  EXPECT_EQ(kInlineStart, converter.Bottom());
}

TEST(WritingModeUtilsTest, LogicalToPhysicalVrlLtr) {
  LogicalToPhysical<int> converter(
      {WritingMode::kVerticalRl, TextDirection::kLtr}, kInlineStart, kInlineEnd,
      kBlockStart, kBlockEnd);
  EXPECT_EQ(kBlockEnd, converter.Left());
  EXPECT_EQ(kBlockStart, converter.Right());
  EXPECT_EQ(kInlineStart, converter.Top());
  EXPECT_EQ(kInlineEnd, converter.Bottom());
}

TEST(WritingModeUtilsTest, LogicalToPhysicalVrlRtl) {
  LogicalToPhysical<int> converter(
      {WritingMode::kVerticalRl, TextDirection::kRtl}, kInlineStart, kInlineEnd,
      kBlockStart, kBlockEnd);
  EXPECT_EQ(kBlockEnd, converter.Left());
  EXPECT_EQ(kBlockStart, converter.Right());
  EXPECT_EQ(kInlineEnd, converter.Top());
  EXPECT_EQ(kInlineStart, converter.Bottom());
}

TEST(WritingModeUtilsTest, LogicalToPhysicalSlrLtr) {
  LogicalToPhysical<int> converter(
      {WritingMode::kSidewaysLr, TextDirection::kLtr}, kInlineStart, kInlineEnd,
      kBlockStart, kBlockEnd);
  EXPECT_EQ(kBlockStart, converter.Left());
  EXPECT_EQ(kBlockEnd, converter.Right());
  EXPECT_EQ(kInlineEnd, converter.Top());
  EXPECT_EQ(kInlineStart, converter.Bottom());
}

TEST(WritingModeUtilsTest, LogicalToPhysicalSlrRtl) {
  LogicalToPhysical<int> converter(
      {WritingMode::kSidewaysLr, TextDirection::kRtl}, kInlineStart, kInlineEnd,
      kBlockStart, kBlockEnd);
  EXPECT_EQ(kBlockStart, converter.Left());
  EXPECT_EQ(kBlockEnd, converter.Right());
  EXPECT_EQ(kInlineStart, converter.Top());
  EXPECT_EQ(kInlineEnd, converter.Bottom());
}

TEST(WritingModeUtilsTest, LogicalToPhysicalSrlLtr) {
  LogicalToPhysical<int> converter(
      {WritingMode::kSidewaysRl, TextDirection::kLtr}, kInlineStart, kInlineEnd,
      kBlockStart, kBlockEnd);
  EXPECT_EQ(kBlockEnd, converter.Left());
  EXPECT_EQ(kBlockStart, converter.Right());
  EXPECT_EQ(kInlineStart, converter.Top());
  EXPECT_EQ(kInlineEnd, converter.Bottom());
}

TEST(WritingModeUtilsTest, LogicalToPhysicalSrlRtl) {
  LogicalToPhysical<int> converter(
      {WritingMode::kSidewaysRl, TextDirection::kRtl}, kInlineStart, kInlineEnd,
      kBlockStart, kBlockEnd);
  EXPECT_EQ(kBlockEnd, converter.Left());
  EXPECT_EQ(kBlockStart, converter.Right());
  EXPECT_EQ(kInlineEnd, converter.Top());
  EXPECT_EQ(kInlineStart, converter.Bottom());
}

class PhysicalValues {
  STACK_ALLOCATED();

 public:
  int Top() const { return top_; }
  int Right() const { return right_; }
  int Bottom() const { return bottom_; }
  int Left() const { return left_; }
  void SetTop(int top) { top_ = top; }
  void SetRight(int right) { right_ = right; }
  void SetBottom(int bottom) { bottom_ = bottom; }
  void SetLeft(int left) { left_ = left; }

 private:
  int top_ = kTop;
  int right_ = kRight;
  int bottom_ = kBottom;
  int left_ = kLeft;
};

TEST(WritingModeUtilsTest, PhysicalToLogicalGetter) {
  PhysicalValues physical_values;
  PhysicalToLogicalGetter<int, PhysicalValues> getter(
      {WritingMode::kVerticalRl, TextDirection::kRtl}, physical_values,
      &PhysicalValues::Top, &PhysicalValues::Right, &PhysicalValues::Bottom,
      &PhysicalValues::Left);

  EXPECT_EQ(kBottom, getter.InlineStart());
  EXPECT_EQ(kTop, getter.InlineEnd());
  EXPECT_EQ(kRight, getter.BlockStart());
  EXPECT_EQ(kLeft, getter.BlockEnd());
}

}  // namespace

}  // namespace mitto
