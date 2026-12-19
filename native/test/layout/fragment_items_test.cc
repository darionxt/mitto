// The tests of the fragment items that a block keeps of its lines: what they
// are, where, of which boxes, and the places and overflow that they give.

#include "mitto/layout/inline/fragment_items.h"

#include <string>

#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/inline/fragment_item.h"
#include "mitto/layout/inline/physical_line_box_fragment.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/physical_fragment_link.h"
#include "mitto/test/layout/box_tree_for_test.h"
#include "mitto/test/layout/inline_tree_for_test.h"
#include "mitto/test/unit_test.h"

namespace mitto {
namespace {

const FragmentItems& ItemsOf(const LayoutBlockFlow& block) {
  const FragmentItems* items = block.GetPhysicalFragment(0)->Items();
  CHECK(items);
  return *items;
}

// The width that the text of a block takes on its one line.
LayoutUnit WidthOf(std::u16string_view markup) {
  const InlineTreeForTest tree(markup);
  LayOut(&tree.Block(), 800);
  const FragmentItems& items = ItemsOf(tree.Block());
  CHECK_EQ(items[0].Type(), FragmentItem::kLine);
  CHECK_EQ(items[0].DescendantsCount(), items.Size());
  return items[0].Size().width;
}

TEST(FragmentItemsTest, OneLine) {
  const InlineTreeForTest tree(u"<div>Hello</div>");
  LayOut(&tree.Block(), 800);
  const FragmentItems& items = ItemsOf(tree.Block());
  ASSERT_EQ(items.Size(), 2u);

  const FragmentItem& line = items[0];
  EXPECT_EQ(line.Type(), FragmentItem::kLine);
  EXPECT_EQ(line.DescendantsCount(), 2u);
  EXPECT_EQ(line.OffsetInContainerFragment(), PhysicalOffset());
  const PhysicalFragmentLink& line_link =
      tree.Block().GetPhysicalFragment(0)->Children()[0];
  EXPECT_EQ(line.LineBoxFragment(), line_link.get());
  EXPECT_EQ(line.Size(), line_link->Size());
  EXPECT_EQ(line.FragmentId(), FragmentItem::kInitialLineFragmentId);
  // A line belongs to the block that holds it.
  EXPECT_EQ(line.GetLayoutObject(), &tree.Block());
  EXPECT_FALSE(line.IsLayoutObjectDestroyedOrMoved());

  const FragmentItem& text = items[1];
  EXPECT_EQ(text.Type(), FragmentItem::kText);
  EXPECT_EQ(std::u16string(text.Text(items)), u"Hello");
  EXPECT_EQ(text.OffsetInContainerFragment().left, LayoutUnit());
  EXPECT_EQ(text.Size().width, line.Size().width);
  EXPECT_TRUE(text.IsFirstForNode());
  EXPECT_TRUE(text.IsLastForNode());

  const LayoutObject* layout_text = tree.Block().FirstChild();
  EXPECT_EQ(text.GetLayoutObject(), layout_text);
  // The index counts from 1.
  EXPECT_EQ(layout_text->FirstInlineFragmentItemIndex(), 2u);
  EXPECT_TRUE(layout_text->HasInlineFragments());
}

// A text over two lines has an item in each, which lead from one to the next.
TEST(FragmentItemsTest, TextOverTwoLines) {
  const LayoutUnit hello = WidthOf(u"<div>Hello</div>");
  const InlineTreeForTest tree(u"<div>Hello world</div>");
  LayOut(&tree.Block(), hello.ToInt() + 1);
  const FragmentItems& items = ItemsOf(tree.Block());
  ASSERT_EQ(items.Size(), 4u);

  EXPECT_EQ(items[0].Type(), FragmentItem::kLine);
  EXPECT_EQ(items[2].Type(), FragmentItem::kLine);
  EXPECT_EQ(items[2].FragmentId(), FragmentItem::kInitialLineFragmentId + 1);
  EXPECT_EQ(items[2].OffsetInContainerFragment().top, items[0].Size().height);

  const FragmentItem& first = items[1];
  const FragmentItem& second = items[3];
  EXPECT_EQ(std::u16string(first.Text(items)), u"Hello");
  EXPECT_EQ(std::u16string(second.Text(items)), u"world");
  // The text is in its line, below the half-leading.
  EXPECT_TRUE(second.OffsetInContainerFragment().top >=
              items[2].OffsetInContainerFragment().top);
  EXPECT_TRUE(second.RectInContainerFragment().Bottom() <=
              items[2].RectInContainerFragment().Bottom());

  EXPECT_EQ(first.DeltaToNextForSameLayoutObject(), 2u);
  EXPECT_EQ(second.DeltaToNextForSameLayoutObject(), 0u);
  EXPECT_EQ(first.FragmentId(), 0u);
  EXPECT_EQ(second.FragmentId(), 1u);
  EXPECT_FALSE(first.IsLastForNode());
  EXPECT_TRUE(second.IsLastForNode());
  EXPECT_EQ(tree.Block().FirstChild()->FirstInlineFragmentItemIndex(), 2u);
}

// An inline box that has a fragment of its own holds the items of its text.
TEST(FragmentItemsTest, InlineBox) {
  const InlineTreeForTest tree(
      u"<div>a<span id=s style='padding: 0 3px'>b</span>c</div>");
  LayOut(&tree.Block(), 800);
  const FragmentItems& items = ItemsOf(tree.Block());
  ASSERT_EQ(items.Size(), 5u);
  EXPECT_EQ(items[0].DescendantsCount(), 5u);

  const FragmentItem& box = items[2];
  EXPECT_EQ(box.Type(), FragmentItem::kBox);
  EXPECT_TRUE(box.IsInlineBox());
  EXPECT_EQ(box.DescendantsCount(), 2u);
  EXPECT_EQ(box.GetLayoutObject(), &tree.BoxOf(u"s"));
  EXPECT_EQ(tree.BoxOf(u"s").FirstInlineFragmentItemIndex(), 3u);

  // The text in the box starts after its padding.
  const FragmentItem& b = items[3];
  EXPECT_EQ(std::u16string(b.Text(items)), u"b");
  EXPECT_EQ(b.OffsetInContainerFragment().left,
            box.OffsetInContainerFragment().left + LayoutUnit(3));
  EXPECT_EQ(std::u16string(items[4].Text(items)), u"c");
}

// An inline-block's place in the block comes from its item.
TEST(FragmentItemsTest, AtomicInlineLocation) {
  const LayoutUnit hello = WidthOf(u"<div>Hello</div>");
  const InlineTreeForTest tree(
      u"<div>Hello<span id=b style='display: inline-block; width: 10px; "
      u"height: 100px; vertical-align: top'></span></div>");
  LayOut(&tree.Block(), 800);
  const FragmentItems& items = ItemsOf(tree.Block());
  ASSERT_EQ(items.Size(), 3u);
  EXPECT_TRUE(items[2].IsAtomicInline());

  const auto& box = To<LayoutBox>(tree.BoxOf(u"b"));
  EXPECT_EQ(box.PhysicalLocation(), PhysicalOffset(hello, LayoutUnit()));
  EXPECT_EQ(box.FirstInlineFragmentItemIndex(), 3u);
}

// So is a float's in the lines.
TEST(FragmentItemsTest, FloatLocation) {
  const InlineTreeForTest tree(
      u"<div><span id=f style='float: right; width: 50px; height: 10px'>"
      u"</span>Hello</div>");
  LayOut(&tree.Block(), 800);
  const auto& box = To<LayoutBox>(tree.BoxOf(u"f"));
  EXPECT_EQ(box.PhysicalLocation(),
            PhysicalOffset(LayoutUnit(750), LayoutUnit()));
}

// A block that comes among the lines puts them in anonymous blocks of their
// own. A float before them stays in the block, and keeps no item of its old
// lines, though the block's children are not inline any more when it is laid
// out again.
TEST(FragmentItemsTest, FloatLeavesItsItemsWhenABlockComes) {
  InlineTreeForTest tree(
      u"<div><span id=f style='float: left; width: 50px; height: 10px'>"
      u"</span>Hello</div>");
  LayOut(&tree.Block(), 800);
  auto& box = To<LayoutBox>(tree.BoxOf(u"f"));
  ASSERT_TRUE(box.HasInlineFragments());

  tree.Add(tree.Block(), u"<div>block</div>", box.NextSibling());
  ASSERT_EQ(box.Parent(), &tree.Block());
  ASSERT_FALSE(tree.Block().ChildrenInline());
  LayOut(&tree.Block(), 800);
  EXPECT_FALSE(tree.Block().GetPhysicalFragment(0)->HasItems());
  EXPECT_FALSE(box.HasInlineFragments());
}

// A line of text wider than its block overflows it.
TEST(FragmentItemsTest, ScrollableOverflowOfText) {
  const LayoutUnit width = WidthOf(u"<div>Hello world again</div>");
  const InlineTreeForTest tree(
      u"<div style='white-space: nowrap'>Hello world again</div>");
  LayOut(&tree.Block(), 10);
  EXPECT_EQ(tree.Block().GetPhysicalFragment(0)->ScrollableOverflow().Right(),
            width);
}

// Spaces that hang at the end of a line do not.
TEST(FragmentItemsTest, HangingSpacesDoNotOverflow) {
  const LayoutUnit hello = WidthOf(u"<div>Hello</div>");
  const InlineTreeForTest tree(
      u"<div style='white-space: pre-wrap'>Hello          </div>");
  LayOut(&tree.Block(), hello.ToInt() + 1);
  const PhysicalBoxFragment& fragment = *tree.Block().GetPhysicalFragment(0);
  EXPECT_EQ(fragment.ScrollableOverflow().Right(), fragment.Size().width);
}

}  // namespace
}  // namespace mitto
