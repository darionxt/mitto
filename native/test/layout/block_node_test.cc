// Copyright 2019 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of the block node: Blink's of which children layout sees, and ours
// of what a layout leaves on the boxes.
//
// Upstream: third_party/blink/renderer/core/layout/block_node_test.cc

#include "mitto/layout/block_node.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/inline/inline_node.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_input_node.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/layout_text.h"
#include "mitto/layout/length_utils.h"
#include "mitto/layout/min_max_sizes.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/length.h"
#include "mitto/test/layout/box_tree_for_test.h"
#include "mitto/test/layout/geometry_for_test.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

void FloatLeft(ComputedStyleBuilder& builder) {
  builder.SetFloating(EFloat::kLeft);
}

void Absolute(ComputedStyleBuilder& builder) {
  builder.SetPosition(EPosition::kAbsolute);
}

BlockNode NodeOf(LayoutObject* object) {
  return BlockNode(To<LayoutBox>(object));
}

// The space of a formatting context in 300px by 200px.
ConstraintSpace Space(WritingMode writing_mode = WritingMode::kHorizontalTb) {
  ConstraintSpaceBuilder builder(writing_mode,
                                 {writing_mode, TextDirection::kLtr},
                                 /*is_new_fc=*/true);
  const LogicalSize size(300, 200);
  builder.SetAvailableSize(size);
  builder.SetPercentageResolutionSize(size);
  builder.SetInlineAutoBehavior(AutoSizeBehavior::kStretchImplicit);
  return builder.ToConstraintSpace();
}

MinMaxSizes MinMaxOf(const BlockNode& node) {
  return node
      .ComputeMinMaxSizes(WritingMode::kHorizontalTb, SizeType::kContent,
                          Space(), MinMaxSizesInput::Unconstrained())
      .sizes;
}

TEST(BlockNodeTest, IsFloatingForOutOfFlowFloating) {
  BoxTreeForTest tree;
  const BlockNode container = NodeOf(tree.Add(
      &tree.View(), EDisplay::kBlock, [](ComputedStyleBuilder& builder) {
        FloatLeft(builder);
        Absolute(builder);
      }));
  EXPECT_FALSE(container.IsFloating());
}

TEST(BlockNodeTest, ChildInlineAndBlock) {
  BoxTreeForTest tree;
  LayoutObject* const container = tree.Add(&tree.View(), EDisplay::kBlock);
  tree.AddText(container);
  tree.Add(container, EDisplay::kBlock);
  const LayoutInputNode child1 = NodeOf(container).FirstChild();
  EXPECT_TRUE(child1 && child1.IsBlock());
  const LayoutInputNode child2 = child1.NextSibling();
  EXPECT_TRUE(child2 && child2.IsBlock());
  EXPECT_FALSE(child2.NextSibling());
}

TEST(BlockNodeTest, ChildBlockAndInline) {
  BoxTreeForTest tree;
  LayoutObject* const container = tree.Add(&tree.View(), EDisplay::kBlock);
  tree.Add(container, EDisplay::kBlock);
  tree.AddText(container);
  const LayoutInputNode child1 = NodeOf(container).FirstChild();
  EXPECT_TRUE(child1 && child1.IsBlock());
  const LayoutInputNode child2 = child1.NextSibling();
  EXPECT_TRUE(child2 && child2.IsBlock());
  EXPECT_FALSE(child2.NextSibling());
}

TEST(BlockNodeTest, ChildFloatBeforeBlock) {
  BoxTreeForTest tree;
  LayoutObject* const container = tree.Add(&tree.View(), EDisplay::kBlock);
  tree.Add(container, EDisplay::kBlock, FloatLeft);
  tree.Add(container, EDisplay::kBlock);
  const LayoutInputNode child1 = NodeOf(container).FirstChild();
  EXPECT_TRUE(child1 && child1.IsBlock());
  const LayoutInputNode child2 = child1.NextSibling();
  EXPECT_TRUE(child2 && child2.IsBlock());
  EXPECT_FALSE(child2.NextSibling());
}

TEST(BlockNodeTest, ChildFloatBeforeInline) {
  BoxTreeForTest tree;
  LayoutObject* const container = tree.Add(&tree.View(), EDisplay::kBlock);
  tree.Add(container, EDisplay::kBlock, FloatLeft);
  tree.AddText(container);
  const LayoutInputNode child1 = NodeOf(container).FirstChild();
  EXPECT_TRUE(child1 && child1.IsInline());
  EXPECT_FALSE(child1.NextSibling());
}

TEST(BlockNodeTest, ChildFloatAfterInline) {
  BoxTreeForTest tree;
  LayoutObject* const container = tree.Add(&tree.View(), EDisplay::kBlock);
  tree.AddText(container);
  tree.Add(container, EDisplay::kBlock, FloatLeft);
  const LayoutInputNode child1 = NodeOf(container).FirstChild();
  EXPECT_TRUE(child1 && child1.IsInline());
  EXPECT_FALSE(child1.NextSibling());
}

TEST(BlockNodeTest, ChildFloatOnly) {
  BoxTreeForTest tree;
  LayoutObject* const container = tree.Add(&tree.View(), EDisplay::kBlock);
  tree.Add(container, EDisplay::kBlock, FloatLeft);
  const LayoutInputNode child1 = NodeOf(container).FirstChild();
  EXPECT_TRUE(child1 && child1.IsBlock());
  EXPECT_FALSE(child1.NextSibling());
}

TEST(BlockNodeTest, ChildFloatWithSpaces) {
  BoxTreeForTest tree;
  LayoutObject* const container = tree.Add(&tree.View(), EDisplay::kBlock);
  tree.AddText(container, u"\n      ");
  tree.Add(container, EDisplay::kBlock, FloatLeft);
  tree.AddText(container, u"\n    ");
  const LayoutInputNode child1 = NodeOf(container).FirstChild();
  EXPECT_TRUE(child1 && child1.IsBlock());
  EXPECT_FALSE(child1.NextSibling());
}

TEST(BlockNodeTest, ChildOofBeforeInline) {
  BoxTreeForTest tree;
  LayoutObject* const container = tree.Add(&tree.View(), EDisplay::kBlock);
  tree.Add(container, EDisplay::kBlock, Absolute);
  tree.AddText(container);
  const LayoutInputNode child1 = NodeOf(container).FirstChild();
  EXPECT_TRUE(child1 && child1.IsInline());
  EXPECT_FALSE(child1.NextSibling());
}

TEST(BlockNodeTest, ChildOofAfterInline) {
  BoxTreeForTest tree;
  LayoutObject* const container = tree.Add(&tree.View(), EDisplay::kBlock);
  tree.AddText(container);
  tree.Add(container, EDisplay::kBlock, Absolute);
  const LayoutInputNode child1 = NodeOf(container).FirstChild();
  EXPECT_TRUE(child1 && child1.IsInline());
  EXPECT_FALSE(child1.NextSibling());
}

TEST(BlockNodeTest, LayoutSizesAndPlacesBoxes) {
  BoxTreeForTest tree;
  auto* const container = To<LayoutBox>(tree.Add(
      &tree.View(), EDisplay::kFlowRoot, [](ComputedStyleBuilder& builder) {
        builder.SetPaddingTop(Length::Fixed(3));
        builder.SetPaddingLeft(Length::Fixed(5));
      }));
  auto* const first = To<LayoutBox>(
      tree.Add(container, EDisplay::kBlock, [](ComputedStyleBuilder& builder) {
        builder.SetHeight(Length::Fixed(10));
      }));
  auto* const second = To<LayoutBox>(
      tree.Add(container, EDisplay::kBlock, [](ComputedStyleBuilder& builder) {
        builder.SetWidth(Length::Percent(20));
        builder.SetHeight(Length::Percent(50));
      }));

  const LayoutResult* const result = BlockNode(container).Layout(Space());
  EXPECT_EQ(result->Status(), LayoutResult::kSuccess);
  EXPECT_EQ(result, container->GetSingleCachedLayoutResult());
  EXPECT_EQ(
      To<PhysicalBoxFragment>(result->GetPhysicalFragment()).Children().size(),
      2u);

  // The percentage of the second one's height has nothing to be of.
  EXPECT_TRUE(container->StitchedSize() == PhysicalSize(300, 13));
  EXPECT_TRUE(first->StitchedSize() == PhysicalSize(295, 10));
  EXPECT_TRUE(second->StitchedSize() == PhysicalSize(59, 0));
  EXPECT_TRUE(first->PhysicalLocation() == PhysicalOffset(5, 3));
  EXPECT_TRUE(second->PhysicalLocation() == PhysicalOffset(5, 13));
  EXPECT_FALSE(container->NeedsLayout());
  EXPECT_FALSE(first->NeedsLayout());
}

TEST(BlockNodeTest, LayoutInVerticalWritingMode) {
  BoxTreeForTest tree;
  const auto vertical = [](ComputedStyleBuilder& builder) {
    builder.SetWritingMode(WritingMode::kVerticalRl);
    builder.SetWidth(Length::Fixed(10));
  };
  auto* const container = To<LayoutBox>(tree.Add(
      &tree.View(), EDisplay::kBlock, [](ComputedStyleBuilder& builder) {
        builder.SetWritingMode(WritingMode::kVerticalRl);
      }));
  auto* const first =
      To<LayoutBox>(tree.Add(container, EDisplay::kBlock, vertical));
  auto* const second =
      To<LayoutBox>(tree.Add(container, EDisplay::kBlock, vertical));
  BlockNode(container).Layout(Space(WritingMode::kVerticalRl));

  EXPECT_TRUE(container->StitchedSize() == PhysicalSize(20, 300));
  EXPECT_TRUE(first->StitchedSize() == PhysicalSize(10, 300));
  EXPECT_TRUE(first->PhysicalLocation() == PhysicalOffset(10, 0));
  EXPECT_TRUE(second->PhysicalLocation() == PhysicalOffset(0, 0));
}

TEST(BlockNodeTest, LayoutAgainKeepsWhatIsNotMarked) {
  BoxTreeForTest tree;
  auto* const container =
      To<LayoutBox>(tree.Add(&tree.View(), EDisplay::kFlowRoot));
  auto* const first = To<LayoutBox>(tree.Add(container, EDisplay::kBlock));
  auto* const second = To<LayoutBox>(tree.Add(container, EDisplay::kBlock));
  BlockNode(container).Layout(Space());
  const LayoutResult* const container_result =
      container->GetSingleCachedLayoutResult();
  const LayoutResult* const first_result = first->GetSingleCachedLayoutResult();
  const LayoutResult* const second_result =
      second->GetSingleCachedLayoutResult();

  EXPECT_EQ(BlockNode(container).Layout(Space()), container_result);

  second->SetNeedsLayout();
  EXPECT_NE(BlockNode(container).Layout(Space()), container_result);
  EXPECT_EQ(first->GetSingleCachedLayoutResult(), first_result);
  EXPECT_NE(second->GetSingleCachedLayoutResult(), second_result);
}

TEST(BlockNodeTest, MinMaxSizesAreKeptUntilMarked) {
  BoxTreeForTest tree;
  auto* const container = To<LayoutBox>(tree.Add(
      &tree.View(), EDisplay::kBlock, [](ComputedStyleBuilder& builder) {
        builder.SetPaddingLeft(Length::Fixed(5));
      }));
  LayoutObject* const child =
      tree.Add(container, EDisplay::kBlock, [](ComputedStyleBuilder& builder) {
        builder.SetWidth(Length::Fixed(70));
      });
  EXPECT_TRUE(container->IntrinsicLogicalWidthsDirty());
  const BlockNode node(container);
  EXPECT_TRUE((MinMaxOf(node) == MinMaxSizes{LayoutUnit(75), LayoutUnit(75)}));
  EXPECT_FALSE(container->IntrinsicLogicalWidthsDirty());
  EXPECT_TRUE((MinMaxOf(node) == MinMaxSizes{LayoutUnit(75), LayoutUnit(75)}));

  child->SetStyle(BoxTreeForTest::Style(EDisplay::kBlock,
                                        [](ComputedStyleBuilder& builder) {
                                          builder.SetWidth(Length::Fixed(40));
                                        }));
  EXPECT_TRUE(container->IntrinsicLogicalWidthsDirty());
  EXPECT_TRUE((MinMaxOf(node) == MinMaxSizes{LayoutUnit(45), LayoutUnit(45)}));
}

TEST(BlockNodeTest, HiddenContentIsNotLaidOut) {
  BoxTreeForTest tree;
  auto* const container = To<LayoutBox>(tree.Add(
      &tree.View(), EDisplay::kBlock, [](ComputedStyleBuilder& builder) {
        builder.SetContentVisibility(EContentVisibility::kHidden);
      }));
  auto* const child = To<LayoutBox>(
      tree.Add(container, EDisplay::kBlock, [](ComputedStyleBuilder& builder) {
        builder.SetHeight(Length::Fixed(10));
      }));
  const BlockNode node(container);
  EXPECT_FALSE(node.FirstChild());
  node.Layout(Space());
  EXPECT_TRUE(container->StitchedSize() == PhysicalSize(300, 0));
  EXPECT_FALSE(child->GetSingleCachedLayoutResult());
  EXPECT_TRUE(child->NeedsLayout());
}

// Blink locks the display of a cell too, whose size no containment reaches.
TEST(BlockNodeTest, HiddenContentOfTableCellIsNotLaidOut) {
  BoxTreeForTest tree;
  const auto hide = [](ComputedStyleBuilder& builder) {
    builder.SetContentVisibility(EContentVisibility::kHidden);
  };
  LayoutObject* const cell = tree.Add(&tree.View(), EDisplay::kTableCell, hide);
  tree.Add(cell, EDisplay::kBlock);
  EXPECT_FALSE(NodeOf(cell).FirstChild());

  LayoutObject* const table = tree.Add(&tree.View(), EDisplay::kTable, hide);
  tree.Add(table, EDisplay::kTableRow);
  EXPECT_TRUE(NodeOf(table).FirstChild());
}

TEST(BlockNodeTest, PaddingOfTableRowTakesNoSpace) {
  BoxTreeForTest tree;
  LayoutObject* const table = tree.Add(&tree.View(), EDisplay::kTable);
  auto* const row = To<LayoutBox>(
      tree.Add(table, EDisplay::kTableRow, [](ComputedStyleBuilder& builder) {
        builder.SetPaddingTop(Length::Fixed(10));
      }));
  NodeOf(table).Layout(Space());
  EXPECT_EQ(row->StitchedSize().height, LayoutUnit());
}

TEST(BlockNodeTest, TextMarksItsBlockEachTime) {
  BoxTreeForTest tree;
  LayoutObject* const container = tree.Add(&tree.View(), EDisplay::kFlowRoot);
  LayoutObject* const inline_box = tree.Add(container, EDisplay::kInline);
  auto* const text = To<LayoutText>(tree.AddText(inline_box, u"text"));
  for (const char16_t* const data : {u"other text", u" "}) {
    NodeOf(container).Layout(Space());
    EXPECT_FALSE(container->NeedsLayout());
    text->SetText(data);
    EXPECT_TRUE(container->NeedsLayout());
  }
}

TEST(BlockNodeTest, BreakIsNoWhiteSpace) {
  BoxTreeForTest tree;
  auto* const spaces =
      To<LayoutBlockFlow>(tree.Add(&tree.View(), EDisplay::kBlock));
  tree.AddText(spaces, u" ");
  EXPECT_TRUE(InlineNode(spaces).IsBlockLevel());

  // A block that was never laid out keeps the text it collected when a child
  // comes in, so the break goes in a block of its own.
  auto* const container =
      To<LayoutBlockFlow>(tree.Add(&tree.View(), EDisplay::kBlock));
  tree.AddText(container, u" ");
  auto* const line_break =
      bindings::MakeGarbageCollected<LayoutBR>(&tree.CreateElement(u"br"));
  line_break->SetStyle(BoxTreeForTest::Style(EDisplay::kInline));
  container->AddChild(line_break);
  EXPECT_FALSE(InlineNode(container).IsBlockLevel());
}

}  // namespace

}  // namespace mitto
