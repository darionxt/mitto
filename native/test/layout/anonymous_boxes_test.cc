// The anonymous boxes that a box makes as children come, and takes away as
// they go.

#include <string>

#include "mitto/dom/document.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_object.h"
#include "mitto/style/computed_style.h"
#include "mitto/test/layout/box_tree_for_test.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

void Float(ComputedStyleBuilder& builder) {
  builder.SetFloating(EFloat::kLeft);
}

void Absolute(ComputedStyleBuilder& builder) {
  builder.SetPosition(EPosition::kAbsolute);
}

TEST(AnonymousBoxesTest, InlineChildrenNeedNone) {
  BoxTreeForTest tree;
  LayoutObject* const block = tree.Add(&tree.View(), EDisplay::kBlock);
  tree.AddText(block);
  tree.Add(block, EDisplay::kInline);
  tree.Add(block, EDisplay::kInlineBlock);
  tree.Add(block, EDisplay::kBlock, Float);
  EXPECT_EQ(Dump(*block), "BlockFlow(Text Inline BlockFlow BlockFlow)");
  EXPECT_TRUE(block->ChildrenInline());
}

TEST(AnonymousBoxesTest, BlockAmongInlines) {
  BoxTreeForTest tree;
  LayoutObject* const block = tree.Add(&tree.View(), EDisplay::kBlock);
  tree.AddText(block);
  LayoutObject* const last = tree.AddText(block);
  LayoutObject* const child = tree.Box(EDisplay::kBlock);
  block->AddChild(child, last);
  EXPECT_EQ(Dump(*block),
            "BlockFlow(*BlockFlow(Text) BlockFlow *BlockFlow(Text))");
  EXPECT_FALSE(block->ChildrenInline());
  EXPECT_TRUE(last->Parent()->IsAnonymousBlockFlow());
  EXPECT_TRUE(last->Parent()->ChildrenInline());

  // Without it, the lines are one again.
  child->Destroy();
  EXPECT_EQ(Dump(*block), "BlockFlow(Text Text)");
  EXPECT_TRUE(block->ChildrenInline());
}

TEST(AnonymousBoxesTest, InlineAmongBlocks) {
  BoxTreeForTest tree;
  LayoutObject* const block = tree.Add(&tree.View(), EDisplay::kBlock);
  tree.Add(block, EDisplay::kBlock);
  LayoutObject* const second = tree.Add(block, EDisplay::kBlock);
  LayoutObject* const text = tree.Text();
  block->AddChild(text, second);
  EXPECT_EQ(Dump(*block), "BlockFlow(BlockFlow *BlockFlow(Text) BlockFlow)");

  // What goes in right behind it joins it, and what goes in before it too.
  LayoutObject* const behind = tree.Text();
  block->AddChild(behind, second);
  LayoutObject* const before = tree.Box(EDisplay::kInline);
  block->AddChild(before, text);
  EXPECT_EQ(Dump(*block),
            "BlockFlow(BlockFlow *BlockFlow(Inline Text Text) BlockFlow)");

  text->Destroy();
  behind->Destroy();
  EXPECT_EQ(Dump(*block), "BlockFlow(BlockFlow *BlockFlow(Inline) BlockFlow)");
  before->DestroyAndCleanupAnonymousWrappers();
  EXPECT_EQ(Dump(*block), "BlockFlow(BlockFlow BlockFlow)");
}

TEST(AnonymousBoxesTest, EmptyAnonymousBlockGoes) {
  BoxTreeForTest tree;
  LayoutObject* const block = tree.Add(&tree.View(), EDisplay::kBlock);
  tree.Add(block, EDisplay::kBlock);
  LayoutObject* const text = tree.AddText(block);
  tree.Add(block, EDisplay::kBlock);
  text->Destroy();
  EXPECT_EQ(Dump(*block), "BlockFlow(BlockFlow BlockFlow)");
}

TEST(AnonymousBoxesTest, BlockInsideAnonymousBlockSplitsIt) {
  BoxTreeForTest tree;
  LayoutObject* const block = tree.Add(&tree.View(), EDisplay::kBlock);
  tree.Add(block, EDisplay::kBlock);
  tree.AddText(block);
  LayoutObject* const last = tree.AddText(block);
  block->AddChild(tree.Box(EDisplay::kBlock), last);
  EXPECT_EQ(Dump(*block),
            "BlockFlow(BlockFlow *BlockFlow(Text) BlockFlow *BlockFlow(Text))");
}

TEST(AnonymousBoxesTest, FloatsAndPositionedBoxesGoWithTheLines) {
  BoxTreeForTest tree;
  LayoutObject* const block = tree.Add(&tree.View(), EDisplay::kBlock);
  tree.AddText(block);
  tree.Add(block, EDisplay::kBlock, Float);
  tree.Add(block, EDisplay::kBlock, Absolute);
  tree.Add(block, EDisplay::kBlock);
  EXPECT_EQ(Dump(*block),
            "BlockFlow(*BlockFlow(Text BlockFlow BlockFlow) BlockFlow)");
  // One that follows a block is beside it, until a text comes.
  tree.Add(block, EDisplay::kBlock, Float);
  EXPECT_EQ(
      Dump(*block),
      "BlockFlow(*BlockFlow(Text BlockFlow BlockFlow) BlockFlow BlockFlow)");
  tree.AddText(block);
  EXPECT_EQ(Dump(*block),
            "BlockFlow(*BlockFlow(Text BlockFlow BlockFlow) BlockFlow "
            "*BlockFlow(BlockFlow Text))");
}

TEST(AnonymousBoxesTest, FloatsAloneNeedNone) {
  BoxTreeForTest tree;
  LayoutObject* const block = tree.Add(&tree.View(), EDisplay::kBlock);
  tree.Add(block, EDisplay::kBlock, Float);
  EXPECT_TRUE(block->ChildrenInline());
  tree.Add(block, EDisplay::kBlock);
  EXPECT_EQ(Dump(*block), "BlockFlow(BlockFlow BlockFlow)");
  EXPECT_FALSE(block->ChildrenInline());
}

TEST(AnonymousBoxesTest, BlockInInline) {
  BoxTreeForTest tree;
  LayoutObject* const block = tree.Add(
      &tree.View(), EDisplay::kBlock, [](ComputedStyleBuilder& builder) {
        builder.SetDirection(TextDirection::kRtl);
      });
  LayoutObject* const box = tree.Add(block, EDisplay::kInline);
  tree.AddText(box);
  LayoutObject* const first = tree.Add(box, EDisplay::kBlock);
  LayoutObject* const second = tree.Add(box, EDisplay::kBlock);
  tree.AddText(box);
  EXPECT_EQ(Dump(*block),
            "BlockFlow(Inline(Text *BlockFlow(BlockFlow BlockFlow) Text))");
  // The lines of the outer block go around the inner one.
  EXPECT_TRUE(block->ChildrenInline());
  EXPECT_TRUE(first->Parent()->IsBlockInInline());
  EXPECT_FALSE(first->Parent()->ChildrenInline());
  EXPECT_TRUE(first->Parent()->Style().Direction() == TextDirection::kRtl);

  // A text between the two splits their block.
  LayoutObject* const text = tree.Text();
  box->AddChild(text, second);
  EXPECT_EQ(Dump(*box),
            "Inline(Text *BlockFlow(BlockFlow) Text *BlockFlow(BlockFlow) "
            "Text)");
  text->Destroy();
  EXPECT_EQ(Dump(*box), "Inline(Text *BlockFlow(BlockFlow BlockFlow) Text)");
}

TEST(AnonymousBoxesTest, FlexItems) {
  BoxTreeForTest tree;
  LayoutObject* const flex = tree.Add(&tree.View(), EDisplay::kFlex);
  tree.AddText(flex);
  LayoutObject* const last = tree.AddText(flex);
  EXPECT_EQ(Dump(*flex), "FlexibleBox(*BlockFlow(Text Text))");
  LayoutObject* const item = tree.Box(EDisplay::kBlock);
  flex->AddChild(item, last);
  EXPECT_EQ(Dump(*flex),
            "FlexibleBox(*BlockFlow(Text) BlockFlow *BlockFlow(Text))");
  item->Destroy();
  EXPECT_EQ(Dump(*flex), "FlexibleBox(*BlockFlow(Text Text))");
}

TEST(AnonymousBoxesTest, CellOutsideTable) {
  BoxTreeForTest tree;
  LayoutObject* const block = tree.Add(&tree.View(), EDisplay::kBlock);
  tree.Add(block, EDisplay::kBlock);
  LayoutObject* const cell = tree.Add(block, EDisplay::kTableCell);
  tree.Add(block, EDisplay::kTableCell);
  EXPECT_EQ(Dump(*block),
            "BlockFlow(BlockFlow "
            "*Table(*TableSection(*TableRow(TableCell TableCell))))");
  EXPECT_TRUE(block->SlowLastChild()->Style().Display() == EDisplay::kTable);

  // A block before the second cell splits all three.
  block->AddChild(tree.Box(EDisplay::kBlock), cell->NextSibling());
  EXPECT_EQ(Dump(*block),
            "BlockFlow(BlockFlow "
            "*Table(*TableSection(*TableRow(TableCell))) BlockFlow "
            "*Table(*TableSection(*TableRow(TableCell))))");
  cell->DestroyAndCleanupAnonymousWrappers();
  EXPECT_EQ(Dump(*block),
            "BlockFlow(BlockFlow BlockFlow "
            "*Table(*TableSection(*TableRow(TableCell))))");
}

TEST(AnonymousBoxesTest, RowInInlineMakesInlineTable) {
  BoxTreeForTest tree;
  LayoutObject* const block = tree.Add(&tree.View(), EDisplay::kBlock);
  LayoutObject* const box = tree.Add(block, EDisplay::kInline);
  LayoutObject* const row = tree.Add(box, EDisplay::kTableRow);
  EXPECT_EQ(Dump(*box), "Inline(*Table(*TableSection(TableRow)))");
  const LayoutObject* const table = row->Parent()->Parent();
  EXPECT_TRUE(table->Style().Display() == EDisplay::kInlineTable);
  EXPECT_TRUE(table->IsInline());
}

TEST(AnonymousBoxesTest, PartsOfTable) {
  BoxTreeForTest tree;
  LayoutObject* const table = tree.Add(&tree.View(), EDisplay::kTable);
  tree.Add(table, EDisplay::kTableCaption);
  LayoutObject* const group = tree.Add(table, EDisplay::kTableColumnGroup);
  tree.Add(group, EDisplay::kTableColumn);
  tree.Add(table, EDisplay::kTableColumn);
  LayoutObject* const section = tree.Add(table, EDisplay::kTableRowGroup);
  LayoutObject* const row = tree.Add(section, EDisplay::kTableRow);
  tree.AddText(row);
  tree.Add(row, EDisplay::kTableCell);
  tree.AddText(section);
  tree.AddText(table);
  EXPECT_EQ(Dump(*table),
            "Table(TableCaption TableColGroup(TableCol) TableCol "
            "TableSection(TableRow(*TableCell(Text) TableCell) "
            "*TableRow(*TableCell(Text))) "
            "*TableSection(*TableRow(*TableCell(Text))))");
}

TEST(AnonymousBoxesTest, StyleGoesToAnonymousChildren) {
  BoxTreeForTest tree;
  LayoutObject* const block = tree.Add(&tree.View(), EDisplay::kBlock);
  LayoutObject* const text = tree.AddText(block);
  tree.Add(block, EDisplay::kBlock);
  const LayoutObject* const anonymous = text->Parent();
  EXPECT_TRUE(anonymous->Style().Visibility() == EVisibility::kVisible);
  block->SetStyle(BoxTreeForTest::Style(
      EDisplay::kBlock, [](ComputedStyleBuilder& builder) {
        builder.SetVisibility(EVisibility::kHidden);
        // It does not inherit.
        builder.SetPosition(EPosition::kRelative);
      }));
  EXPECT_TRUE(anonymous->Style().Visibility() == EVisibility::kHidden);
  EXPECT_TRUE(anonymous->Style().Display() == EDisplay::kBlock);
  EXPECT_FALSE(anonymous->IsPositioned());
}

}  // namespace

}  // namespace mitto
