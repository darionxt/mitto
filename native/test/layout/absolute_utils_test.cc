// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of the sizes and insets of absolutely positioned boxes, which are
// Blink's, with boxes made by hand in place of their markup.
//
// Upstream: third_party/blink/renderer/core/layout/absolute_utils_test.cc

#include "mitto/layout/absolute_utils.h"

#include <optional>
#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/logical_offset.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/geometry/static_position.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/length_utils.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/writing_direction_mode.h"
#include "mitto/test/layout/box_tree_for_test.h"
#include "mitto/test/unit_test.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

namespace {

const WritingDirectionMode kLtr = {WritingMode::kHorizontalTb,
                                   TextDirection::kLtr};
const WritingDirectionMode kRtl = {WritingMode::kHorizontalTb,
                                   TextDirection::kRtl};
const WritingDirectionMode kVerticalLr = {WritingMode::kVerticalLr,
                                          TextDirection::kLtr};
const WritingDirectionMode kVerticalRl = {WritingMode::kVerticalRl,
                                          TextDirection::kLtr};

constexpr std::string_view kTargetStyle =
    "position: absolute; border-width: 9px 17px 17px 9px;"
    "padding: 11px 19px 19px 11px;";

ConstraintSpace CreateConstraintSpace(WritingDirectionMode writing_direction) {
  ConstraintSpaceBuilder builder(WritingMode::kHorizontalTb, writing_direction,
                                 /*is_new_fc=*/true);
  builder.SetAvailableSize({LayoutUnit(200), LayoutUnit(300)});
  return builder.ToConstraintSpace();
}

AutoSizeBehavior ToAutoSizeBehavior(bool has_auto_inset) {
  return has_auto_inset ? AutoSizeBehavior::kFitContent
                        : AutoSizeBehavior::kStretchImplicit;
}

// A box in a containing block of 200px by 300px.
class Target {
 public:
  explicit Target(std::string_view style = "")
      : style_(base::StrCat({kTargetStyle, style})),
        box_(tree_.AddBox(&tree_.View(), style_)) {}

  // Puts a box of 60px by 4px in it.
  void AddContent() { tree_.AddBox(box_, "width: 60px; height: 4px"); }
  void AddFloats() {
    tree_.AddBox(box_, "float: left; width: 30px; height: 47px");
    tree_.AddBox(box_, "float: left; width: 30px; height: 47px");
  }

  void SetHorizontalStyle(std::string_view left,
                          std::string_view margin_left,
                          std::string_view width,
                          std::string_view margin_right,
                          std::string_view right,
                          std::string_view writing_mode = "horizontal-tb",
                          bool is_border_box = true) {
    SetStyle(
        base::StrCat({"left: ", left, "; margin-left: ", margin_left,
                      "; width: ", width, "; margin-right: ", margin_right,
                      "; right: ", right, "; writing-mode: ", writing_mode}),
        is_border_box);
  }

  void SetVerticalStyle(std::string_view top,
                        std::string_view margin_top,
                        std::string_view height,
                        std::string_view margin_bottom,
                        std::string_view bottom,
                        std::string_view writing_mode = "horizontal-tb") {
    SetStyle(
        base::StrCat({"top: ", top, "; margin-top: ", margin_top,
                      "; height: ", height, "; margin-bottom: ", margin_bottom,
                      "; bottom: ", bottom, "; writing-mode: ", writing_mode}),
        /*is_border_box=*/true);
  }

  // The box has `writing_direction`, and the containing block another.
  void ComputeInline(WritingDirectionMode writing_direction,
                     const LogicalStaticPosition& static_position = {},
                     WritingDirectionMode container_writing_direction = kLtr,
                     bool has_border_padding = true) {
    const BlockNode node(box_);
    const ConstraintSpace space = CreateConstraintSpace(writing_direction);
    const InsetModifiedContainingBlock imcb = ContainingBlockOf(
        node, space, static_position, container_writing_direction);
    ComputeOofInlineDimensions(
        node, node.Style(), space, imcb, LogicalAnchorCenterPosition(),
        has_border_padding ? BorderPadding(node, space) : BoxStrut(),
        /*replaced_size=*/std::nullopt, /*container_insets=*/BoxStrut(),
        ToAutoSizeBehavior(imcb.has_auto_inline_inset),
        ToAutoSizeBehavior(imcb.has_auto_block_inset),
        container_writing_direction, &dimensions);
  }

  void ComputeBlock(WritingDirectionMode writing_direction,
                    const LogicalStaticPosition& static_position = {},
                    bool has_border_padding = true) {
    const BlockNode node(box_);
    const ConstraintSpace space = CreateConstraintSpace(writing_direction);
    const InsetModifiedContainingBlock imcb =
        ContainingBlockOf(node, space, static_position, kLtr);
    ComputeOofBlockDimensions(
        node, node.Style(), space, imcb, LogicalAnchorCenterPosition(),
        has_border_padding ? BorderPadding(node, space) : BoxStrut(),
        /*replaced_size=*/std::nullopt, /*container_insets=*/BoxStrut(),
        ToAutoSizeBehavior(imcb.has_auto_block_inset), kLtr, &dimensions);
  }

  LogicalOofDimensions dimensions;

 private:
  static BoxStrut BorderPadding(const BlockNode& node,
                                const ConstraintSpace& space) {
    return ComputeBorders(space, node) + ComputePadding(space, node.Style());
  }

  static InsetModifiedContainingBlock ContainingBlockOf(
      const BlockNode& node,
      const ConstraintSpace& space,
      const LogicalStaticPosition& static_position,
      WritingDirectionMode container_writing_direction) {
    return ComputeInsetModifiedContainingBlock(
        node, space.AvailableSize(), LogicalAlignment(),
        ComputeOutOfFlowInsets(node.Style(), space.AvailableSize(),
                               LogicalAlignment()),
        static_position, container_writing_direction,
        node.Style().GetWritingDirection());
  }

  void SetStyle(std::string_view declarations, bool is_border_box) {
    BoxTreeForTest::SetStyle(
        box_, base::StrCat({style_,
                            is_border_box ? "box-sizing: border-box;"
                                          : "box-sizing: content-box;",
                            declarations}));
  }

  BoxTreeForTest tree_;
  const std::string style_;
  const cppgc::Persistent<LayoutBox> box_;
};

TEST(AbsoluteUtilsTest, Horizontal) {
  Target target;
  target.AddContent();
  LogicalOofDimensions& dimensions = target.dimensions;

  LogicalStaticPosition static_position_inline_end;
  static_position_inline_end.inline_edge = LogicalStaticPosition::kInlineEnd;

  // All auto => width is content, left is 0.
  target.SetHorizontalStyle("auto", "auto", "auto", "auto", "auto");
  target.ComputeInline(kLtr);
  EXPECT_EQ(116, dimensions.size.inline_size);
  EXPECT_EQ(0, dimensions.inset.inline_start);

  // All auto => width is content, static_position is right
  target.ComputeInline(kLtr, static_position_inline_end);
  EXPECT_EQ(116, dimensions.size.inline_size);
  EXPECT_EQ(200, dimensions.inset.inline_end);

  // All auto + RTL.
  target.ComputeInline(kRtl);
  EXPECT_EQ(116, dimensions.size.inline_size);
  // 200 = 0 + 0 + 116 + 84 + 0
  EXPECT_EQ(84, dimensions.inset.inline_end);

  // left, right, and left are known, compute margins.
  target.SetHorizontalStyle("5px", "auto", "160px", "auto", "13px");
  target.ComputeInline(kLtr);
  // 200 = 5 + 11 + 160 + 11 + 13
  EXPECT_EQ(16, dimensions.inset.inline_start);
  EXPECT_EQ(24, dimensions.inset.inline_end);

  // left, right, and left are known, compute margins, writing mode vertical_lr.
  target.SetHorizontalStyle("5px", "auto", "160px", "auto", "13px",
                            "vertical-lr");
  target.ComputeBlock(kVerticalLr);
  EXPECT_EQ(16, dimensions.inset.block_start);
  EXPECT_EQ(24, dimensions.inset.block_end);

  // left, right, and left are known, compute margins, writing mode vertical_rl.
  target.SetHorizontalStyle("5px", "auto", "160px", "auto", "13px",
                            "vertical-rl");
  target.ComputeBlock(kVerticalRl);
  EXPECT_EQ(16, dimensions.inset.block_end);
  EXPECT_EQ(24, dimensions.inset.block_start);

  // left, right, and width are known, not enough space for margins LTR.
  target.SetHorizontalStyle("5px", "auto", "200px", "auto", "13px");
  target.ComputeInline(kLtr);
  EXPECT_EQ(5, dimensions.inset.inline_start);
  EXPECT_EQ(-5, dimensions.inset.inline_end);

  // left, right, and left are known, not enough space for margins RTL.
  target.ComputeInline(kRtl, {}, kRtl);
  EXPECT_EQ(-13, dimensions.inset.inline_start);
  EXPECT_EQ(13, dimensions.inset.inline_end);

  // Rule 1 left and width are auto.
  target.SetHorizontalStyle("auto", "7px", "auto", "15px", "13px");
  target.ComputeInline(kLtr);
  EXPECT_EQ(116, dimensions.size.inline_size);

  // Rule 2 left and right are auto LTR.
  target.SetHorizontalStyle("auto", "7px", "160px", "15px", "auto");
  target.ComputeInline(kLtr);
  // 200 = 0 + 7 + 160 + 15 + 18
  EXPECT_EQ(0 + 7, dimensions.inset.inline_start);
  EXPECT_EQ(15 + 18, dimensions.inset.inline_end);

  // Rule 2 left and right are auto RTL.
  target.ComputeInline(kRtl, {}, kRtl);
  // 200 = 0 + 7 + 160 + 15 + 18
  EXPECT_EQ(0 + 7, dimensions.inset.inline_start);
  EXPECT_EQ(15 + 18, dimensions.inset.inline_end);

  // Rule 3 width and right are auto.
  target.SetHorizontalStyle("5px", "7px", "auto", "15px", "auto");
  target.ComputeInline(kLtr);
  // 200 = 5 + 7 + 116 + 15 + 57
  EXPECT_EQ(116, dimensions.size.inline_size);
  EXPECT_EQ(15 + 57, dimensions.inset.inline_end);

  // Rule 4: left is auto.
  target.SetHorizontalStyle("auto", "7px", "160px", "15px", "13px");
  target.ComputeInline(kLtr);
  // 200 = 5 + 7 + 160 + 15 + 13
  EXPECT_EQ(5 + 7, dimensions.inset.inline_start);

  // Rule 4: left is auto, "box-sizing: content-box".
  target.SetHorizontalStyle("auto", "7px", "104px", "15px", "13px",
                            "horizontal-tb", /*is_border_box=*/false);
  target.ComputeInline(kLtr);
  // 200 = 5 + 7 + 160 + 15 + 13
  EXPECT_EQ(5 + 7, dimensions.inset.inline_start);

  // Rule 5: right is auto.
  target.SetHorizontalStyle("5px", "7px", "160px", "15px", "auto");
  target.ComputeInline(kLtr);
  // 200 = 5 + 7 + 160 + 15 + 13
  EXPECT_EQ(15 + 13, dimensions.inset.inline_end);

  // Rule 6: width is auto.
  target.SetHorizontalStyle("5px", "7px", "auto", "15px", "13px");
  target.ComputeInline(kLtr);
  // 200 = 5 + 7 + 160 + 15 + 13
  EXPECT_EQ(160, dimensions.size.inline_size);
}

TEST(AbsoluteUtilsTest, Vertical) {
  Target target;
  target.AddContent();
  LogicalOofDimensions& dimensions = target.dimensions;

  LogicalStaticPosition static_position_block_end;
  static_position_block_end.block_edge = LogicalStaticPosition::kBlockEnd;

  // Set inline-dimensions in-case any block dimensions require it.
  target.ComputeInline(kLtr);

  // All auto, compute margins.
  target.SetVerticalStyle("auto", "auto", "auto", "auto", "auto");
  target.ComputeBlock(kLtr);
  EXPECT_EQ(60, dimensions.size.block_size);
  EXPECT_EQ(0, dimensions.inset.block_start);

  // All auto, static position bottom.
  target.ComputeBlock(kLtr, static_position_block_end);
  EXPECT_EQ(300, dimensions.inset.block_end);

  // If top, bottom, and height are known, compute margins.
  target.SetVerticalStyle("5px", "auto", "260px", "auto", "13px");
  target.ComputeBlock(kLtr);
  // 300 = 5 + 11 + 260 + 11 + 13
  EXPECT_EQ(5 + 11, dimensions.inset.block_start);
  EXPECT_EQ(11 + 13, dimensions.inset.block_end);

  // If top, bottom, and height are known, "writing-mode: vertical-lr".
  target.SetVerticalStyle("5px", "auto", "260px", "auto", "13px",
                          "vertical-lr");
  target.ComputeInline(kVerticalLr);
  // 300 = 5 + 11 + 260 + 11 + 13
  EXPECT_EQ(5 + 11, dimensions.inset.inline_start);
  EXPECT_EQ(11 + 13, dimensions.inset.inline_end);

  // If top, bottom, and height are known, "writing-mode: vertical-rl".
  target.SetVerticalStyle("5px", "auto", "260px", "auto", "13px",
                          "vertical-rl");
  target.ComputeInline(kVerticalRl);
  // 300 = 5 + 11 + 260 + 11 + 13
  EXPECT_EQ(5 + 11, dimensions.inset.inline_start);
  EXPECT_EQ(11 + 13, dimensions.inset.inline_end);

  // If top, bottom, and height are known, negative auto margins.
  target.SetVerticalStyle("5px", "auto", "300px", "auto", "13px");
  target.ComputeBlock(kLtr);
  // 300 = 5 + (-9) + 300 + (-9) + 13
  EXPECT_EQ(5 - 9, dimensions.inset.block_start);
  EXPECT_EQ(-9 + 13, dimensions.inset.block_end);

  // Rule 1: top and height are unknown.
  target.SetVerticalStyle("auto", "7px", "auto", "15px", "13px");
  target.ComputeBlock(kLtr);
  EXPECT_EQ(60, dimensions.size.block_size);

  // Rule 2: top and bottom are unknown.
  target.SetVerticalStyle("auto", "7px", "260px", "15px", "auto");
  target.ComputeBlock(kLtr);
  // 300 = 0 + 7 + 260 + 15 + 18
  EXPECT_EQ(0 + 7, dimensions.inset.block_start);
  EXPECT_EQ(15 + 18, dimensions.inset.block_end);

  // Rule 3: height and bottom are unknown.
  target.SetVerticalStyle("5px", "7px", "auto", "15px", "auto");
  target.ComputeBlock(kLtr);
  EXPECT_EQ(60, dimensions.size.block_size);

  // Rule 4: top is unknown.
  target.SetVerticalStyle("auto", "7px", "260px", "15px", "13px");
  target.ComputeBlock(kLtr);
  // 300 = 5 + 7 + 260 + 15 + 13
  EXPECT_EQ(5 + 7, dimensions.inset.block_start);

  // Rule 5: bottom is unknown.
  target.SetVerticalStyle("5px", "7px", "260px", "15px", "auto");
  target.ComputeBlock(kLtr);
  EXPECT_EQ(260, dimensions.size.block_size);
}

TEST(AbsoluteUtilsTest, CenterStaticPosition) {
  Target target;
  // They fit in the 100px that the box can have only below each other.
  target.AddFloats();
  LogicalOofDimensions& dimensions = target.dimensions;

  LogicalStaticPosition static_position(
      LogicalOffset(LayoutUnit(150), LayoutUnit(200)));
  static_position.inline_edge = LogicalStaticPosition::kInlineCenter;
  static_position.block_edge = LogicalStaticPosition::kBlockCenter;

  target.SetVerticalStyle("auto", "auto", "auto", "auto", "auto");

  target.ComputeInline(kLtr, static_position, kLtr,
                       /*has_border_padding=*/false);
  EXPECT_EQ(100, dimensions.size.inline_size);
  EXPECT_EQ(100, dimensions.inset.inline_start);
  EXPECT_EQ(0, dimensions.inset.inline_end);

  target.ComputeInline(kLtr, static_position, kRtl,
                       /*has_border_padding=*/false);
  EXPECT_EQ(100, dimensions.size.inline_size);
  EXPECT_EQ(100, dimensions.inset.inline_start);
  EXPECT_EQ(0, dimensions.inset.inline_end);

  target.ComputeBlock(kLtr, static_position, /*has_border_padding=*/false);
  EXPECT_EQ(150, dimensions.size.block_size);
  EXPECT_EQ(125, dimensions.inset.block_start);
  EXPECT_EQ(25, dimensions.inset.block_end);
}

TEST(AbsoluteUtilsTest, MinMax) {
  Target target(
      "min-width: 70px; max-width: 150px; min-height: 70px;"
      "max-height: 150px;");
  LogicalOofDimensions& dimensions = target.dimensions;

  // width < min gets set to min.
  target.SetHorizontalStyle("auto", "auto", "5px", "auto", "auto");
  target.ComputeInline(kLtr);
  EXPECT_EQ(70, dimensions.size.inline_size);

  // width > max gets set to max.
  target.SetHorizontalStyle("auto", "auto", "200px", "auto", "auto");
  target.ComputeInline(kLtr);
  EXPECT_EQ(150, dimensions.size.inline_size);

  // Unspecified width becomes min_max, gets clamped to min.
  target.SetHorizontalStyle("auto", "auto", "auto", "auto", "auto");
  target.ComputeInline(kLtr);
  EXPECT_EQ(70, dimensions.size.inline_size);

  // height < min gets set to min.
  target.SetVerticalStyle("auto", "auto", "5px", "auto", "auto");
  target.ComputeBlock(kLtr);
  EXPECT_EQ(70, dimensions.size.block_size);

  // height > max gets set to max.
  target.SetVerticalStyle("auto", "auto", "200px", "auto", "auto");
  target.ComputeBlock(kLtr);
  EXPECT_EQ(150, dimensions.size.block_size);

  // Unspecified height becomes estimated, gets clamped to min.
  target.SetVerticalStyle("auto", "auto", "auto", "auto", "auto");
  target.ComputeBlock(kLtr);
  EXPECT_EQ(70, dimensions.size.block_size);
}

}  // namespace

}  // namespace mitto
