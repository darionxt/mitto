// The containers of a box, and the marks that go up them.

#include "mitto/layout/layout_object.h"

#include <string>

#include "mitto/layout/casting.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/layout/layout_text.h"
#include "mitto/layout/layout_view.h"
#include "mitto/style/computed_style.h"
#include "mitto/test/layout/box_tree_for_test.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

void Relative(ComputedStyleBuilder& builder) {
  builder.SetPosition(EPosition::kRelative);
}

void Absolute(ComputedStyleBuilder& builder) {
  builder.SetPosition(EPosition::kAbsolute);
}

void Fixed(ComputedStyleBuilder& builder) {
  builder.SetPosition(EPosition::kFixed);
}

TEST(LayoutObjectTest, Casts) {
  BoxTreeForTest tree;
  LayoutObject* const block = tree.Add(&tree.View(), EDisplay::kBlock);
  LayoutObject* const text = tree.AddText(block);
  EXPECT_TRUE(IsA<LayoutBlockFlow>(block));
  EXPECT_TRUE(IsA<LayoutBox>(*block));
  EXPECT_FALSE(IsA<LayoutView>(block));
  EXPECT_FALSE(IsA<LayoutBox>(text));
  EXPECT_TRUE(DynamicTo<LayoutText>(text) == text);
  EXPECT_FALSE(DynamicTo<LayoutInline>(text));
  LayoutObject* const none = nullptr;
  EXPECT_FALSE(IsA<LayoutBox>(none));
  EXPECT_FALSE(DynamicTo<LayoutBox>(none));
  EXPECT_FALSE(To<LayoutBox>(none));
}

TEST(LayoutObjectTest, PreOrder) {
  BoxTreeForTest tree;
  LayoutObject* const block = tree.Add(&tree.View(), EDisplay::kBlock);
  LayoutObject* const box = tree.Add(block, EDisplay::kInline);
  LayoutObject* const inner = tree.AddText(box);
  LayoutObject* const outer = tree.AddText(block);
  EXPECT_TRUE(block->NextInPreOrder() == box);
  EXPECT_TRUE(box->NextInPreOrder() == inner);
  EXPECT_TRUE(inner->NextInPreOrder() == outer);
  EXPECT_FALSE(inner->NextInPreOrder(box));
  EXPECT_TRUE(box->NextInPreOrderAfterChildren() == outer);
  EXPECT_FALSE(outer->NextInPreOrder());
  EXPECT_TRUE(outer->PreviousInPreOrder() == inner);
  EXPECT_TRUE(box->PreviousInPreOrder() == block);
  EXPECT_TRUE(inner->IsDescendantOf(block));
  EXPECT_FALSE(outer->IsDescendantOf(box));
}

TEST(LayoutObjectTest, ContainersOfPositionedBoxes) {
  BoxTreeForTest tree;
  LayoutObject* const relative =
      tree.Add(&tree.View(), EDisplay::kBlock, Relative);
  LayoutObject* const middle = tree.Add(relative, EDisplay::kBlock);
  LayoutObject* const child = tree.Add(middle, EDisplay::kBlock);
  LayoutObject* const absolute = tree.Add(middle, EDisplay::kBlock, Absolute);
  LayoutObject* const fixed = tree.Add(absolute, EDisplay::kBlock, Fixed);
  EXPECT_TRUE(child->Container() == middle);
  EXPECT_TRUE(absolute->Container() == relative);
  EXPECT_TRUE(absolute->ContainingBlock() == relative);
  EXPECT_TRUE(fixed->Container() == &tree.View());
  EXPECT_FALSE(tree.View().Container());

  // The containers change with the styles.
  relative->SetStyle(BoxTreeForTest::Style(EDisplay::kBlock));
  EXPECT_TRUE(absolute->Container() == &tree.View());
  middle->SetStyle(BoxTreeForTest::Style(
      EDisplay::kBlock,
      [](ComputedStyleBuilder& builder) { builder.SetPerspective(100); }));
  EXPECT_TRUE(absolute->Container() == middle);
  EXPECT_TRUE(fixed->Container() == middle);
}

TEST(LayoutObjectTest, InlineContainer) {
  BoxTreeForTest tree;
  LayoutObject* const block = tree.Add(&tree.View(), EDisplay::kBlock);
  LayoutObject* const box = tree.Add(block, EDisplay::kInline, Relative);
  LayoutObject* const absolute = tree.Add(box, EDisplay::kBlock, Absolute);
  EXPECT_TRUE(absolute->Container() == box);
  EXPECT_TRUE(absolute->ContainingBlock() == block);
  EXPECT_TRUE(box->EnclosingBox() == block);
  EXPECT_TRUE(absolute->EnclosingBox() == absolute);
}

TEST(LayoutObjectTest, MarksGoUpToTheView) {
  BoxTreeForTest tree;
  LayoutObject* const block = tree.Add(&tree.View(), EDisplay::kBlock);
  LayoutObject* const inner = tree.Add(block, EDisplay::kBlock);
  LayoutObject* const other = tree.Add(&tree.View(), EDisplay::kBlock);
  LayoutObject* const text = tree.AddText(inner);
  EXPECT_TRUE(tree.View().NeedsLayout());

  ClearMarks(tree.View());
  static_cast<LayoutText*>(text)->SetText(u"text");
  EXPECT_FALSE(tree.View().NeedsLayout());
  static_cast<LayoutText*>(text)->SetText(u"more text");
  EXPECT_TRUE(text->SelfNeedsFullLayout());
  EXPECT_TRUE(inner->ChildNeedsFullLayout());
  EXPECT_FALSE(inner->SelfNeedsFullLayout());
  EXPECT_TRUE(inner->IntrinsicLogicalWidthsDirty());
  EXPECT_TRUE(inner->NeedsCollectInlines());
  EXPECT_TRUE(block->ChildNeedsFullLayout());
  EXPECT_FALSE(block->NeedsCollectInlines());
  EXPECT_TRUE(tree.View().ChildNeedsFullLayout());
  EXPECT_TRUE(tree.View().IntrinsicLogicalWidthsDirty());
  EXPECT_FALSE(other->NeedsLayout());
}

TEST(LayoutObjectTest, PositionedBoxNeedsSimplifiedLayout) {
  BoxTreeForTest tree;
  LayoutObject* const relative =
      tree.Add(&tree.View(), EDisplay::kBlock, Relative);
  LayoutObject* const middle = tree.Add(relative, EDisplay::kBlock);
  LayoutObject* const absolute = tree.Add(middle, EDisplay::kBlock, Absolute);
  LayoutObject* const inner = tree.Add(absolute, EDisplay::kBlock);
  ClearMarks(tree.View());

  inner->SetNeedsLayoutAndIntrinsicWidthsRecalc();
  EXPECT_TRUE(absolute->ChildNeedsFullLayout());
  EXPECT_TRUE(absolute->IntrinsicLogicalWidthsDirty());
  EXPECT_FALSE(middle->NeedsLayout());
  EXPECT_TRUE(relative->NeedsSimplifiedLayoutOnly());
  EXPECT_FALSE(relative->IntrinsicLogicalWidthsDirty());
  EXPECT_TRUE(tree.View().NeedsSimplifiedLayoutOnly());
}

TEST(LayoutObjectTest, ChangeOfPositionMarksBothContainers) {
  BoxTreeForTest tree;
  LayoutObject* const outer =
      tree.Add(&tree.View(), EDisplay::kBlock, Relative);
  LayoutObject* const middle = tree.Add(outer, EDisplay::kBlock);
  LayoutObject* const box = tree.Add(middle, EDisplay::kBlock, Absolute);
  ClearMarks(tree.View());
  box->SetStyle(BoxTreeForTest::Style(EDisplay::kBlock));
  EXPECT_TRUE(outer->NeedsSimplifiedLayout());
  EXPECT_TRUE(middle->ChildNeedsFullLayout());
  EXPECT_TRUE(box->SelfNeedsFullLayout());
}

TEST(LayoutObjectTest, ChangeOfPositionMarksFromABoxWithItsMark) {
  BoxTreeForTest tree;
  LayoutObject* const outer =
      tree.Add(&tree.View(), EDisplay::kBlock, Relative);
  LayoutObject* const middle = tree.Add(outer, EDisplay::kBlock);
  LayoutObject* const box = tree.Add(middle, EDisplay::kBlock, Fixed);
  ClearMarks(tree.View());
  box->SetNeedsLayout();
  EXPECT_FALSE(outer->NeedsLayout());
  box->SetStyle(BoxTreeForTest::Style(EDisplay::kBlock, Absolute));
  EXPECT_TRUE(outer->NeedsSimplifiedLayout());
  EXPECT_FALSE(middle->NeedsLayout());
}

TEST(LayoutObjectTest, SameStyleMarksNothing) {
  BoxTreeForTest tree;
  LayoutObject* const block =
      tree.Add(&tree.View(), EDisplay::kBlock, Relative);
  ClearMarks(tree.View());
  block->SetStyle(BoxTreeForTest::Style(EDisplay::kBlock, Relative));
  EXPECT_FALSE(tree.View().NeedsLayout());
  block->SetStyle(BoxTreeForTest::Style(EDisplay::kBlock));
  EXPECT_TRUE(block->SelfNeedsFullLayout());
}

TEST(LayoutObjectTest, RemovedBoxMarksItsContainers) {
  BoxTreeForTest tree;
  LayoutObject* const block = tree.Add(&tree.View(), EDisplay::kBlock);
  LayoutObject* const child = tree.Add(block, EDisplay::kBlock);
  tree.Add(block, EDisplay::kBlock);
  ClearMarks(tree.View());
  child->Destroy();
  EXPECT_TRUE(block->ChildNeedsFullLayout());
  EXPECT_TRUE(block->IntrinsicLogicalWidthsDirty());
  EXPECT_TRUE(tree.View().ChildNeedsFullLayout());
}

}  // namespace

}  // namespace mitto
