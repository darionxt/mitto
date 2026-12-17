// Copyright 2019 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of turning geometry along the lines of a box into that of its left
// and top, and back, which are Blink's.
//
// Upstream: third_party/blink/renderer/core/layout/geometry/static_position_test.cc
// Upstream: third_party/blink/renderer/core/layout/geometry/writing_mode_converter_test.cc

#include "mitto/layout/geometry/writing_mode_converter.h"

#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/geometry/logical_offset.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/geometry/static_position.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/test/layout/geometry_for_test.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

using InlineEdge = LogicalStaticPosition::InlineEdge;
using BlockEdge = LogicalStaticPosition::BlockEdge;
using HorizontalEdge = PhysicalStaticPosition::HorizontalEdge;
using VerticalEdge = PhysicalStaticPosition::VerticalEdge;
using LogicalAlignmentDirection =
    LogicalStaticPosition::LogicalAlignmentDirection;
using PhysicalAlignmentDirection =
    PhysicalStaticPosition::PhysicalAlignmentDirection;

struct StaticPositionTestData {
  LogicalStaticPosition logical;
  PhysicalStaticPosition physical;
  WritingMode writing_mode;
  TextDirection direction;
} kStaticPositionTestData[] = {
    // |WritingMode::kHorizontalTb|, |TextDirection::kLtr|
    {{LogicalOffset(20, 30), InlineEdge::kInlineStart, BlockEdge::kBlockStart,
      LogicalAlignmentDirection::kBlock},
     {PhysicalOffset(20, 30), HorizontalEdge::kLeft, VerticalEdge::kTop,
      PhysicalAlignmentDirection::kVertical},
     WritingMode::kHorizontalTb,
     TextDirection::kLtr},
    {{LogicalOffset(20, 30), InlineEdge::kInlineEnd, BlockEdge::kBlockStart,
      LogicalAlignmentDirection::kBlock},
     {PhysicalOffset(20, 30), HorizontalEdge::kRight, VerticalEdge::kTop,
      PhysicalAlignmentDirection::kVertical},
     WritingMode::kHorizontalTb,
     TextDirection::kLtr},
    {{LogicalOffset(20, 30), InlineEdge::kInlineStart, BlockEdge::kBlockEnd,
      LogicalAlignmentDirection::kBlock},
     {PhysicalOffset(20, 30), HorizontalEdge::kLeft, VerticalEdge::kBottom,
      PhysicalAlignmentDirection::kVertical},
     WritingMode::kHorizontalTb,
     TextDirection::kLtr},
    {{LogicalOffset(20, 30), InlineEdge::kInlineEnd, BlockEdge::kBlockEnd,
      LogicalAlignmentDirection::kInline},
     {PhysicalOffset(20, 30), HorizontalEdge::kRight, VerticalEdge::kBottom,
      PhysicalAlignmentDirection::kHorizontal},
     WritingMode::kHorizontalTb,
     TextDirection::kLtr},
    {{LogicalOffset(20, 30), InlineEdge::kInlineCenter, BlockEdge::kBlockStart,
      LogicalAlignmentDirection::kInline},
     {PhysicalOffset(20, 30), HorizontalEdge::kHorizontalCenter,
      VerticalEdge::kTop, PhysicalAlignmentDirection::kHorizontal},
     WritingMode::kHorizontalTb,
     TextDirection::kLtr},
    {{LogicalOffset(20, 30), InlineEdge::kInlineStart, BlockEdge::kBlockCenter,
      LogicalAlignmentDirection::kInline},
     {PhysicalOffset(20, 30), HorizontalEdge::kLeft,
      VerticalEdge::kVerticalCenter, PhysicalAlignmentDirection::kHorizontal},
     WritingMode::kHorizontalTb,
     TextDirection::kLtr},
    // |WritingMode::kHorizontalTb|, |TextDirection::kRtl|
    {{LogicalOffset(20, 30), InlineEdge::kInlineStart, BlockEdge::kBlockStart,
      LogicalAlignmentDirection::kBlock},
     {PhysicalOffset(80, 30), HorizontalEdge::kRight, VerticalEdge::kTop,
      PhysicalAlignmentDirection::kVertical},
     WritingMode::kHorizontalTb,
     TextDirection::kRtl},
    {{LogicalOffset(20, 30), InlineEdge::kInlineEnd, BlockEdge::kBlockStart,
      LogicalAlignmentDirection::kBlock},
     {PhysicalOffset(80, 30), HorizontalEdge::kLeft, VerticalEdge::kTop,
      PhysicalAlignmentDirection::kVertical},
     WritingMode::kHorizontalTb,
     TextDirection::kRtl},
    {{LogicalOffset(20, 30), InlineEdge::kInlineStart, BlockEdge::kBlockEnd,
      LogicalAlignmentDirection::kBlock},
     {PhysicalOffset(80, 30), HorizontalEdge::kRight, VerticalEdge::kBottom,
      PhysicalAlignmentDirection::kVertical},
     WritingMode::kHorizontalTb,
     TextDirection::kRtl},
    {{LogicalOffset(20, 30), InlineEdge::kInlineEnd, BlockEdge::kBlockEnd,
      LogicalAlignmentDirection::kInline},
     {PhysicalOffset(80, 30), HorizontalEdge::kLeft, VerticalEdge::kBottom,
      PhysicalAlignmentDirection::kHorizontal},
     WritingMode::kHorizontalTb,
     TextDirection::kRtl},
    {{LogicalOffset(20, 30), InlineEdge::kInlineCenter, BlockEdge::kBlockStart,
      LogicalAlignmentDirection::kInline},
     {PhysicalOffset(80, 30), HorizontalEdge::kHorizontalCenter,
      VerticalEdge::kTop, PhysicalAlignmentDirection::kHorizontal},
     WritingMode::kHorizontalTb,
     TextDirection::kRtl},
    {{LogicalOffset(20, 30), InlineEdge::kInlineStart, BlockEdge::kBlockCenter,
      LogicalAlignmentDirection::kInline},
     {PhysicalOffset(80, 30), HorizontalEdge::kRight,
      VerticalEdge::kVerticalCenter, PhysicalAlignmentDirection::kHorizontal},
     WritingMode::kHorizontalTb,
     TextDirection::kRtl},
    // |WritingMode::kVerticalRl|, |TextDirection::kLtr|
    {{LogicalOffset(20, 30), InlineEdge::kInlineStart, BlockEdge::kBlockStart,
      LogicalAlignmentDirection::kBlock},
     {PhysicalOffset(70, 20), HorizontalEdge::kRight, VerticalEdge::kTop,
      PhysicalAlignmentDirection::kHorizontal},
     WritingMode::kVerticalRl,
     TextDirection::kLtr},
    {{LogicalOffset(20, 30), InlineEdge::kInlineEnd, BlockEdge::kBlockStart,
      LogicalAlignmentDirection::kBlock},
     {PhysicalOffset(70, 20), HorizontalEdge::kRight, VerticalEdge::kBottom,
      PhysicalAlignmentDirection::kHorizontal},
     WritingMode::kVerticalRl,
     TextDirection::kLtr},
    {{LogicalOffset(20, 30), InlineEdge::kInlineStart, BlockEdge::kBlockEnd,
      LogicalAlignmentDirection::kBlock},
     {PhysicalOffset(70, 20), HorizontalEdge::kLeft, VerticalEdge::kTop,
      PhysicalAlignmentDirection::kHorizontal},
     WritingMode::kVerticalRl,
     TextDirection::kLtr},
    {{LogicalOffset(20, 30), InlineEdge::kInlineEnd, BlockEdge::kBlockEnd,
      LogicalAlignmentDirection::kInline},
     {PhysicalOffset(70, 20), HorizontalEdge::kLeft, VerticalEdge::kBottom,
      PhysicalAlignmentDirection::kVertical},
     WritingMode::kVerticalRl,
     TextDirection::kLtr},
    {{LogicalOffset(20, 30), InlineEdge::kInlineCenter, BlockEdge::kBlockStart,
      LogicalAlignmentDirection::kInline},
     {PhysicalOffset(70, 20), HorizontalEdge::kRight,
      VerticalEdge::kVerticalCenter, PhysicalAlignmentDirection::kVertical},
     WritingMode::kVerticalRl,
     TextDirection::kLtr},
    {{LogicalOffset(20, 30), InlineEdge::kInlineStart, BlockEdge::kBlockCenter,
      LogicalAlignmentDirection::kInline},
     {PhysicalOffset(70, 20), HorizontalEdge::kHorizontalCenter,
      VerticalEdge::kTop, PhysicalAlignmentDirection::kVertical},
     WritingMode::kVerticalRl,
     TextDirection::kLtr},
    // |WritingMode::kVerticalRl|, |TextDirection::kRtl|
    {{LogicalOffset(20, 30), InlineEdge::kInlineStart, BlockEdge::kBlockStart,
      LogicalAlignmentDirection::kBlock},
     {PhysicalOffset(70, 80), HorizontalEdge::kRight, VerticalEdge::kBottom,
      PhysicalAlignmentDirection::kHorizontal},
     WritingMode::kVerticalRl,
     TextDirection::kRtl},
    {{LogicalOffset(20, 30), InlineEdge::kInlineEnd, BlockEdge::kBlockStart,
      LogicalAlignmentDirection::kBlock},
     {PhysicalOffset(70, 80), HorizontalEdge::kRight, VerticalEdge::kTop,
      PhysicalAlignmentDirection::kHorizontal},
     WritingMode::kVerticalRl,
     TextDirection::kRtl},
    {{LogicalOffset(20, 30), InlineEdge::kInlineStart, BlockEdge::kBlockEnd,
      LogicalAlignmentDirection::kBlock},
     {PhysicalOffset(70, 80), HorizontalEdge::kLeft, VerticalEdge::kBottom,
      PhysicalAlignmentDirection::kHorizontal},
     WritingMode::kVerticalRl,
     TextDirection::kRtl},
    {{LogicalOffset(20, 30), InlineEdge::kInlineEnd, BlockEdge::kBlockEnd,
      LogicalAlignmentDirection::kInline},
     {PhysicalOffset(70, 80), HorizontalEdge::kLeft, VerticalEdge::kTop,
      PhysicalAlignmentDirection::kVertical},
     WritingMode::kVerticalRl,
     TextDirection::kRtl},
    {{LogicalOffset(20, 30), InlineEdge::kInlineCenter, BlockEdge::kBlockStart,
      LogicalAlignmentDirection::kInline},
     {PhysicalOffset(70, 80), HorizontalEdge::kRight,
      VerticalEdge::kVerticalCenter, PhysicalAlignmentDirection::kVertical},
     WritingMode::kVerticalRl,
     TextDirection::kRtl},
    {{LogicalOffset(20, 30), InlineEdge::kInlineStart, BlockEdge::kBlockCenter,
      LogicalAlignmentDirection::kInline},
     {PhysicalOffset(70, 80), HorizontalEdge::kHorizontalCenter,
      VerticalEdge::kBottom, PhysicalAlignmentDirection::kVertical},
     WritingMode::kVerticalRl,
     TextDirection::kRtl},
    // |WritingMode::kVerticalLr|, |TextDirection::kLtr|
    {{LogicalOffset(20, 30), InlineEdge::kInlineStart, BlockEdge::kBlockStart,
      LogicalAlignmentDirection::kBlock},
     {PhysicalOffset(30, 20), HorizontalEdge::kLeft, VerticalEdge::kTop,
      PhysicalAlignmentDirection::kHorizontal},
     WritingMode::kVerticalLr,
     TextDirection::kLtr},
    {{LogicalOffset(20, 30), InlineEdge::kInlineEnd, BlockEdge::kBlockStart,
      LogicalAlignmentDirection::kBlock},
     {PhysicalOffset(30, 20), HorizontalEdge::kLeft, VerticalEdge::kBottom,
      PhysicalAlignmentDirection::kHorizontal},
     WritingMode::kVerticalLr,
     TextDirection::kLtr},
    {{LogicalOffset(20, 30), InlineEdge::kInlineStart, BlockEdge::kBlockEnd,
      LogicalAlignmentDirection::kBlock},
     {PhysicalOffset(30, 20), HorizontalEdge::kRight, VerticalEdge::kTop,
      PhysicalAlignmentDirection::kHorizontal},
     WritingMode::kVerticalLr,
     TextDirection::kLtr},
    {{LogicalOffset(20, 30), InlineEdge::kInlineEnd, BlockEdge::kBlockEnd,
      LogicalAlignmentDirection::kInline},
     {PhysicalOffset(30, 20), HorizontalEdge::kRight, VerticalEdge::kBottom,
      PhysicalAlignmentDirection::kVertical},
     WritingMode::kVerticalLr,
     TextDirection::kLtr},
    {{LogicalOffset(20, 30), InlineEdge::kInlineCenter, BlockEdge::kBlockStart,
      LogicalAlignmentDirection::kInline},
     {PhysicalOffset(30, 20), HorizontalEdge::kLeft,
      VerticalEdge::kVerticalCenter, PhysicalAlignmentDirection::kVertical},
     WritingMode::kVerticalLr,
     TextDirection::kLtr},
    {{LogicalOffset(20, 30), InlineEdge::kInlineStart, BlockEdge::kBlockCenter,
      LogicalAlignmentDirection::kInline},
     {PhysicalOffset(30, 20), HorizontalEdge::kHorizontalCenter,
      VerticalEdge::kTop, PhysicalAlignmentDirection::kVertical},
     WritingMode::kVerticalLr,
     TextDirection::kLtr},
    // |WritingMode::kVerticalLr|, |TextDirection::kRtl|
    {{LogicalOffset(20, 30), InlineEdge::kInlineStart, BlockEdge::kBlockStart,
      LogicalAlignmentDirection::kBlock},
     {PhysicalOffset(30, 80), HorizontalEdge::kLeft, VerticalEdge::kBottom,
      PhysicalAlignmentDirection::kHorizontal},
     WritingMode::kVerticalLr,
     TextDirection::kRtl},
    {{LogicalOffset(20, 30), InlineEdge::kInlineEnd, BlockEdge::kBlockStart,
      LogicalAlignmentDirection::kBlock},
     {PhysicalOffset(30, 80), HorizontalEdge::kLeft, VerticalEdge::kTop,
      PhysicalAlignmentDirection::kHorizontal},
     WritingMode::kVerticalLr,
     TextDirection::kRtl},
    {{LogicalOffset(20, 30), InlineEdge::kInlineStart, BlockEdge::kBlockEnd,
      LogicalAlignmentDirection::kBlock},
     {PhysicalOffset(30, 80), HorizontalEdge::kRight, VerticalEdge::kBottom,
      PhysicalAlignmentDirection::kHorizontal},
     WritingMode::kVerticalLr,
     TextDirection::kRtl},
    {{LogicalOffset(20, 30), InlineEdge::kInlineEnd, BlockEdge::kBlockEnd,
      LogicalAlignmentDirection::kInline},
     {PhysicalOffset(30, 80), HorizontalEdge::kRight, VerticalEdge::kTop,
      PhysicalAlignmentDirection::kVertical},
     WritingMode::kVerticalLr,
     TextDirection::kRtl},
    {{LogicalOffset(20, 30), InlineEdge::kInlineCenter, BlockEdge::kBlockStart,
      LogicalAlignmentDirection::kInline},
     {PhysicalOffset(30, 80), HorizontalEdge::kLeft,
      VerticalEdge::kVerticalCenter, PhysicalAlignmentDirection::kVertical},
     WritingMode::kVerticalLr,
     TextDirection::kRtl},
    {{LogicalOffset(20, 30), InlineEdge::kInlineStart, BlockEdge::kBlockCenter,
      LogicalAlignmentDirection::kInline},
     {PhysicalOffset(30, 80), HorizontalEdge::kHorizontalCenter,
      VerticalEdge::kBottom, PhysicalAlignmentDirection::kVertical},
     WritingMode::kVerticalLr,
     TextDirection::kRtl},
    // |WritingMode::kSidewaysLr|, |TextDirection::kLtr|
    {{LogicalOffset(20, 30), InlineEdge::kInlineStart, BlockEdge::kBlockStart,
      LogicalAlignmentDirection::kBlock},
     {PhysicalOffset(30, 80), HorizontalEdge::kLeft, VerticalEdge::kBottom,
      PhysicalAlignmentDirection::kHorizontal},
     WritingMode::kSidewaysLr,
     TextDirection::kLtr},
    {{LogicalOffset(20, 30), InlineEdge::kInlineEnd, BlockEdge::kBlockStart,
      LogicalAlignmentDirection::kBlock},
     {PhysicalOffset(30, 80), HorizontalEdge::kLeft, VerticalEdge::kTop,
      PhysicalAlignmentDirection::kHorizontal},
     WritingMode::kSidewaysLr,
     TextDirection::kLtr},
    {{LogicalOffset(20, 30), InlineEdge::kInlineStart, BlockEdge::kBlockEnd,
      LogicalAlignmentDirection::kBlock},
     {PhysicalOffset(30, 80), HorizontalEdge::kRight, VerticalEdge::kBottom,
      PhysicalAlignmentDirection::kHorizontal},
     WritingMode::kSidewaysLr,
     TextDirection::kLtr},
    {{LogicalOffset(20, 30), InlineEdge::kInlineEnd, BlockEdge::kBlockEnd,
      LogicalAlignmentDirection::kInline},
     {PhysicalOffset(30, 80), HorizontalEdge::kRight, VerticalEdge::kTop,
      PhysicalAlignmentDirection::kVertical},
     WritingMode::kSidewaysLr,
     TextDirection::kLtr},
    {{LogicalOffset(20, 30), InlineEdge::kInlineCenter, BlockEdge::kBlockStart,
      LogicalAlignmentDirection::kInline},
     {PhysicalOffset(30, 80), HorizontalEdge::kLeft,
      VerticalEdge::kVerticalCenter, PhysicalAlignmentDirection::kVertical},
     WritingMode::kSidewaysLr,
     TextDirection::kLtr},
    {{LogicalOffset(20, 30), InlineEdge::kInlineStart, BlockEdge::kBlockCenter,
      LogicalAlignmentDirection::kInline},
     {PhysicalOffset(30, 80), HorizontalEdge::kHorizontalCenter,
      VerticalEdge::kBottom, PhysicalAlignmentDirection::kVertical},
     WritingMode::kSidewaysLr,
     TextDirection::kLtr},
    // |WritingMode::kSidewaysLr|, |TextDirection::kRtl|
    {{LogicalOffset(20, 30), InlineEdge::kInlineStart, BlockEdge::kBlockStart,
      LogicalAlignmentDirection::kBlock},
     {PhysicalOffset(30, 20), HorizontalEdge::kLeft, VerticalEdge::kTop,
      PhysicalAlignmentDirection::kHorizontal},
     WritingMode::kSidewaysLr,
     TextDirection::kRtl},
    {{LogicalOffset(20, 30), InlineEdge::kInlineEnd, BlockEdge::kBlockStart,
      LogicalAlignmentDirection::kBlock},
     {PhysicalOffset(30, 20), HorizontalEdge::kLeft, VerticalEdge::kBottom,
      PhysicalAlignmentDirection::kHorizontal},
     WritingMode::kSidewaysLr,
     TextDirection::kRtl},
    {{LogicalOffset(20, 30), InlineEdge::kInlineStart, BlockEdge::kBlockEnd,
      LogicalAlignmentDirection::kBlock},
     {PhysicalOffset(30, 20), HorizontalEdge::kRight, VerticalEdge::kTop,
      PhysicalAlignmentDirection::kHorizontal},
     WritingMode::kSidewaysLr,
     TextDirection::kRtl},
    {{LogicalOffset(20, 30), InlineEdge::kInlineEnd, BlockEdge::kBlockEnd,
      LogicalAlignmentDirection::kInline},
     {PhysicalOffset(30, 20), HorizontalEdge::kRight, VerticalEdge::kBottom,
      PhysicalAlignmentDirection::kVertical},
     WritingMode::kSidewaysLr,
     TextDirection::kRtl},
    {{LogicalOffset(20, 30), InlineEdge::kInlineCenter, BlockEdge::kBlockStart,
      LogicalAlignmentDirection::kInline},
     {PhysicalOffset(30, 20), HorizontalEdge::kLeft,
      VerticalEdge::kVerticalCenter, PhysicalAlignmentDirection::kVertical},
     WritingMode::kSidewaysLr,
     TextDirection::kRtl},
    {{LogicalOffset(20, 30), InlineEdge::kInlineStart, BlockEdge::kBlockCenter,
      LogicalAlignmentDirection::kInline},
     {PhysicalOffset(30, 20), HorizontalEdge::kHorizontalCenter,
      VerticalEdge::kTop, PhysicalAlignmentDirection::kVertical},
     WritingMode::kSidewaysLr,
     TextDirection::kRtl},
};

TEST(StaticPositionTest, Convert) {
  for (const StaticPositionTestData& data : kStaticPositionTestData) {
    // These tests take the logical static-position, and convert it to a
    // physical static-position with a 100x100 rect.
    //
    // It asserts that it is the same as the expected physical static-position,
    // then performs the same operation in reverse.

    const WritingModeConverter converter({data.writing_mode, data.direction},
                                         PhysicalSize(100, 100));
    PhysicalStaticPosition physical_result =
        data.logical.ConvertToPhysical(converter);
    EXPECT_EQ(physical_result.offset, data.physical.offset);
    EXPECT_EQ(physical_result.horizontal_edge, data.physical.horizontal_edge);
    EXPECT_EQ(physical_result.vertical_edge, data.physical.vertical_edge);
    EXPECT_EQ(physical_result.align_self_direction,
              data.physical.align_self_direction);

    LogicalStaticPosition logical_result =
        data.physical.ConvertToLogical(converter);
    EXPECT_EQ(logical_result.offset, data.logical.offset);
    EXPECT_EQ(logical_result.inline_edge, data.logical.inline_edge);
    EXPECT_EQ(logical_result.block_edge, data.logical.block_edge);
    EXPECT_EQ(logical_result.align_self_direction,
              data.logical.align_self_direction);
  }
}

TEST(WritingModeConverterTest, ConvertLogicalOffsetToPhysicalOffset) {
  LogicalOffset logical_offset(20, 30);
  PhysicalSize outer_size(300, 400);
  PhysicalSize inner_size(5, 65);
  PhysicalOffset offset;

  offset = WritingModeConverter(
               {WritingMode::kHorizontalTb, TextDirection::kLtr}, outer_size)
               .ToPhysical(logical_offset, inner_size);
  EXPECT_EQ(PhysicalOffset(20, 30), offset);

  offset = WritingModeConverter(
               {WritingMode::kHorizontalTb, TextDirection::kRtl}, outer_size)
               .ToPhysical(logical_offset, inner_size);
  EXPECT_EQ(PhysicalOffset(275, 30), offset);

  offset = WritingModeConverter({WritingMode::kVerticalRl, TextDirection::kLtr},
                                outer_size)
               .ToPhysical(logical_offset, inner_size);
  EXPECT_EQ(PhysicalOffset(265, 20), offset);

  offset = WritingModeConverter({WritingMode::kVerticalRl, TextDirection::kRtl},
                                outer_size)
               .ToPhysical(logical_offset, inner_size);
  EXPECT_EQ(PhysicalOffset(265, 315), offset);

  offset = WritingModeConverter({WritingMode::kSidewaysRl, TextDirection::kLtr},
                                outer_size)
               .ToPhysical(logical_offset, inner_size);
  EXPECT_EQ(PhysicalOffset(265, 20), offset);

  offset = WritingModeConverter({WritingMode::kSidewaysRl, TextDirection::kRtl},
                                outer_size)
               .ToPhysical(logical_offset, inner_size);
  EXPECT_EQ(PhysicalOffset(265, 315), offset);

  offset = WritingModeConverter({WritingMode::kVerticalLr, TextDirection::kLtr},
                                outer_size)
               .ToPhysical(logical_offset, inner_size);
  EXPECT_EQ(PhysicalOffset(30, 20), offset);

  offset = WritingModeConverter({WritingMode::kVerticalLr, TextDirection::kRtl},
                                outer_size)
               .ToPhysical(logical_offset, inner_size);
  EXPECT_EQ(PhysicalOffset(30, 315), offset);

  offset = WritingModeConverter({WritingMode::kSidewaysLr, TextDirection::kLtr},
                                outer_size)
               .ToPhysical(logical_offset, inner_size);
  EXPECT_EQ(PhysicalOffset(30, 315), offset);

  offset = WritingModeConverter({WritingMode::kSidewaysLr, TextDirection::kRtl},
                                outer_size)
               .ToPhysical(logical_offset, inner_size);
  EXPECT_EQ(PhysicalOffset(30, 20), offset);
}

TEST(WritingModeConverterTest, ConvertPhysicalOffsetToLogicalOffset) {
  PhysicalOffset physical_offset(20, 30);
  PhysicalSize outer_size(300, 400);
  PhysicalSize inner_size(5, 65);
  LogicalOffset offset;

  offset = WritingModeConverter(
               {WritingMode::kHorizontalTb, TextDirection::kLtr}, outer_size)
               .ToLogical(physical_offset, inner_size);
  EXPECT_EQ(LogicalOffset(20, 30), offset);

  offset = WritingModeConverter(
               {WritingMode::kHorizontalTb, TextDirection::kRtl}, outer_size)
               .ToLogical(physical_offset, inner_size);
  EXPECT_EQ(LogicalOffset(275, 30), offset);

  offset = WritingModeConverter({WritingMode::kVerticalRl, TextDirection::kLtr},
                                outer_size)
               .ToLogical(physical_offset, inner_size);
  EXPECT_EQ(LogicalOffset(30, 275), offset);

  offset = WritingModeConverter({WritingMode::kVerticalRl, TextDirection::kRtl},
                                outer_size)
               .ToLogical(physical_offset, inner_size);
  EXPECT_EQ(LogicalOffset(305, 275), offset);

  offset = WritingModeConverter({WritingMode::kSidewaysRl, TextDirection::kLtr},
                                outer_size)
               .ToLogical(physical_offset, inner_size);
  EXPECT_EQ(LogicalOffset(30, 275), offset);

  offset = WritingModeConverter({WritingMode::kSidewaysRl, TextDirection::kRtl},
                                outer_size)
               .ToLogical(physical_offset, inner_size);
  EXPECT_EQ(LogicalOffset(305, 275), offset);

  offset = WritingModeConverter({WritingMode::kVerticalLr, TextDirection::kLtr},
                                outer_size)
               .ToLogical(physical_offset, inner_size);
  EXPECT_EQ(LogicalOffset(30, 20), offset);

  offset = WritingModeConverter({WritingMode::kVerticalLr, TextDirection::kRtl},
                                outer_size)
               .ToLogical(physical_offset, inner_size);
  EXPECT_EQ(LogicalOffset(305, 20), offset);

  offset = WritingModeConverter({WritingMode::kSidewaysLr, TextDirection::kLtr},
                                outer_size)
               .ToLogical(physical_offset, inner_size);
  EXPECT_EQ(LogicalOffset(305, 20), offset);

  offset = WritingModeConverter({WritingMode::kSidewaysLr, TextDirection::kRtl},
                                outer_size)
               .ToLogical(physical_offset, inner_size);
  EXPECT_EQ(LogicalOffset(30, 20), offset);
}

}  // namespace

}  // namespace mitto
