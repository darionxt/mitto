#include "mitto/layout/sticky_position.h"

#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/axis.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_box_model_object.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/scrollable_area.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/test/layout/box_tree_for_test.h"
#include "mitto/test/layout/geometry_for_test.h"
#include "mitto/test/layout/inline_tree_for_test.h"
#include "mitto/test/unit_test.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

namespace {

// What a Page does for the sticky boxes in `root` after a layout.
void UpdateStickyPositions(LayoutObject& root) {
  for (LayoutObject* object = &root; object;
       object = object->NextInPreOrder(&root)) {
    if (auto* const box = DynamicTo<LayoutBoxModelObject>(object)) {
      box->UpdateStickyPosition();
    }
  }
}

// A box of 100px by 100px that scrolls.
class Scroller {
 public:
  explicit Scroller(std::string_view style = "")
      : box_(tree_.AddBox(&tree_.View(),
                          base::StrCat({"overflow: hidden; width: 100px;"
                                        "height: 100px;",
                                        style}))) {}

  LayoutBox* Add(std::string_view style) { return AddTo(box_, style); }
  LayoutBox* AddTo(LayoutBox* parent, std::string_view style) {
    return tree_.AddBox(parent, style);
  }

  // After the layout.
  void ScrollTo(float x, float y) {
    box_->EnsureScrollableArea().SetProgrammaticScrollOffset(
        ScrollOffset(x, y), ScrollBehavior::kInstant);
    UpdateStickyPositions(tree_.View());
  }

  void LayOut() {
    tree_.LayOutView();
    UpdateStickyPositions(tree_.View());
  }

 private:
  BoxTreeForTest tree_;
  const cppgc::Persistent<LayoutBox> box_;
};

PhysicalOffset OffsetOf(const LayoutBox* box) {
  return box->GetStickyPosition()->Offset();
}

// How far "a" is from its place in the flow, such as "0,10", in a box of 100px
// by 100px that scrolls and holds `markup`. A star there is an inline-block of
// 30px by 10px, as no font decides a size.
std::string OffsetInLines(std::u16string_view markup) {
  std::u16string html = base::StrCat(
      {u"<div style='overflow: hidden; width: 100px; height: 100px;"
       u"font-size: 0; line-height: 0'>",
       markup, u"</div>"});
  base::ReplaceSubstringsAfterOffset(
      &html, 0, u"*",
      u"<i style='display: inline-block; vertical-align: top; width: 30px;"
      u"height: 10px'></i>");
  const InlineTreeForTest tree(html);
  tree.Update();
  UpdateStickyPositions(tree.Block());
  const PhysicalOffset offset =
      To<LayoutBoxModelObject>(tree.BoxOf(u"a")).GetStickyPosition()->Offset();
  return base::StrCat({base::NumberToString(offset.left.ToDouble()), ",",
                       base::NumberToString(offset.top.ToDouble())});
}

TEST(StickyPositionTest, WithinTheContainer) {
  Scroller scroller;
  LayoutBox* const top = scroller.Add("position: sticky; top: 0; height: 20px");
  LayoutBox* const pushed =
      scroller.Add("position: sticky; top: 30px; height: 20px");
  scroller.Add("height: 300px");
  LayoutBox* const bottom =
      scroller.Add("position: sticky; bottom: 0; height: 20px");
  LayoutBox* const none = scroller.Add("position: sticky; height: 20px");
  scroller.LayOut();
  EXPECT_EQ(OffsetOf(top), PhysicalOffset(0, 0));
  EXPECT_EQ(OffsetOf(pushed), PhysicalOffset(0, 10));
  // At 340px, it goes up to 80px.
  EXPECT_EQ(Place(bottom), "100x20@0,340");
  EXPECT_EQ(OffsetOf(bottom), PhysicalOffset(0, -260));
  EXPECT_TRUE(!none->GetStickyPosition());
}

TEST(StickyPositionTest, AfterAScroll) {
  Scroller scroller;
  LayoutBox* const top = scroller.Add("position: sticky; top: 0; height: 20px");
  LayoutBox* const block = scroller.Add("height: 60px");
  LayoutBox* const held =
      scroller.AddTo(block, "position: sticky; top: 20px; height: 20px");
  LayoutBox* const wide = scroller.Add("width: 250px; height: 300px");
  LayoutBox* const left = scroller.AddTo(
      wide, "position: sticky; left: 5px; width: 20px; height: 20px");
  LayoutBox* const bottom =
      scroller.Add("position: sticky; bottom: 0; height: 20px");
  scroller.LayOut();
  EXPECT_EQ(OffsetOf(bottom), PhysicalOffset(0, -300));

  scroller.ScrollTo(0, 30);
  EXPECT_EQ(OffsetOf(top), PhysicalOffset(0, 30));
  EXPECT_EQ(OffsetOf(held), PhysicalOffset(0, 30));
  EXPECT_EQ(OffsetOf(left), PhysicalOffset(5, 0));
  EXPECT_EQ(OffsetOf(bottom), PhysicalOffset(0, -270));
  // Its containing block goes on without it, and at the end of the content the
  // last one is where the flow has it.
  scroller.ScrollTo(100, 1000);
  EXPECT_EQ(OffsetOf(top), PhysicalOffset(0, 300));
  EXPECT_EQ(OffsetOf(held), PhysicalOffset(0, 40));
  EXPECT_EQ(OffsetOf(left), PhysicalOffset(105, 0));
  EXPECT_EQ(OffsetOf(bottom), PhysicalOffset(0, 0));
}

TEST(StickyPositionTest, ContainingBlockHoldsIt) {
  Scroller scroller;
  scroller.Add("height: 90px");
  LayoutBox* const block =
      scroller.Add("border-width: 2px; padding: 3px; height: 300px");
  scroller.AddTo(block, "height: 250px");
  LayoutBox* const box = scroller.AddTo(
      block, "position: sticky; bottom: 0; height: 20px; margin: 4px 0");
  scroller.LayOut();
  // The content starts at 95px, and the margin goes with the box.
  EXPECT_EQ(Place(box), "90x20@5,259");
  EXPECT_EQ(OffsetOf(box), PhysicalOffset(0, -250));
}

TEST(StickyPositionTest, BothInsets) {
  Scroller scroller;
  LayoutBox* const box = scroller.Add(
      "position: sticky; left: 20px; right: 20px; width: 90px; height: 5px");
  Scroller rtl_scroller("direction: rtl");
  LayoutBox* const rtl_box = rtl_scroller.Add(
      "position: sticky; left: 20px; right: 20px; width: 90px; height: 5px");
  scroller.LayOut();
  rtl_scroller.LayOut();
  // The inset at the start wins, as far as the containing block goes.
  EXPECT_EQ(OffsetOf(box), PhysicalOffset(10, 0));
  EXPECT_EQ(Place(rtl_box), "90x5@10,0");
  EXPECT_EQ(OffsetOf(rtl_box), PhysicalOffset(-10, 0));
  // A style has both as they are.
  const StickyPosition::Axis& axis =
      box->GetStickyPosition()->AxisData(PhysicalAxis::kHorizontal);
  EXPECT_TRUE(axis.min_inset == LayoutUnit(20));
  EXPECT_TRUE(axis.max_inset == LayoutUnit(20));
}

TEST(StickyPositionTest, OneInsideAnother) {
  Scroller scroller;
  LayoutBox* const outer =
      scroller.Add("position: sticky; top: 10px; height: 50px");
  LayoutBox* const inner =
      scroller.AddTo(outer, "position: sticky; top: 25%; height: 20px");
  scroller.Add("height: 300px");
  scroller.LayOut();
  EXPECT_EQ(OffsetOf(outer), PhysicalOffset(0, 10));
  // The outer one has moved it already.
  EXPECT_EQ(OffsetOf(inner), PhysicalOffset(0, 15));
  EXPECT_EQ(inner->GetStickyPosition()
                ->AxisData(PhysicalAxis::kVertical)
                .total_containing_block_offset,
            LayoutUnit(25));
}

TEST(StickyPositionTest, PastOneOfTheOtherAxis) {
  Scroller scroller;
  LayoutBox* const outer =
      scroller.Add("position: sticky; left: 10px; width: 80px; height: 50px");
  LayoutBox* const middle =
      scroller.AddTo(outer, "position: sticky; top: 5px; height: 40px");
  LayoutBox* const inner = scroller.AddTo(
      middle, "position: sticky; left: 25px; width: 20px; height: 20px");
  scroller.Add("height: 300px");
  scroller.LayOut();
  EXPECT_EQ(OffsetOf(outer), PhysicalOffset(10, 0));
  EXPECT_EQ(OffsetOf(middle), PhysicalOffset(0, 5));
  // The outer one has moved it by 10px already.
  EXPECT_EQ(OffsetOf(inner), PhysicalOffset(15, 0));
}

TEST(StickyPositionTest, NearestContainerOfEachAxis) {
  Scroller scroller;
  scroller.Add("height: 200px");
  // This one scrolls along one axis only.
  LayoutBox* const container = scroller.Add(
      "overflow-x: hidden; overflow-y: clip; width: 50px; height: 40px");
  LayoutBox* const box = scroller.AddTo(
      container,
      "position: sticky; right: 0; bottom: 0; width: 60px; height: 10px");
  scroller.LayOut();
  // Neither can go beyond the start of the containing block.
  EXPECT_EQ(OffsetOf(box), PhysicalOffset(0, 0));
  BoxTreeForTest::SetStyle(
      box, "position: sticky; left: 5px; bottom: 0; width: 20px; height: 10px");
  scroller.LayOut();
  EXPECT_EQ(OffsetOf(box), PhysicalOffset(5, 0));
}

// The offsets of Chrome 157 for the same markup.
TEST(StickyPositionTest, InlineBox) {
  // All of its lines move as one.
  EXPECT_EQ(
      OffsetInLines(u"<div style='height: 90px'><span id=a style='position:"
                    u"sticky; top: 30px'>*****</span></div>"),
      "0,30");
  EXPECT_EQ(
      OffsetInLines(u"<div style='height: 200px'></div><div style='height:"
                    u"90px'><span id=a style='position: sticky; bottom: 5px'>"
                    u"*****</span></div>"),
      "0,0");
  // The end of the containing block holds it.
  EXPECT_EQ(
      OffsetInLines(u"<div style='height: 32px'><span id=a style='position:"
                    u"sticky; top: 30px'>*****</span></div>"),
      "0,22");
  // Along the line.
  EXPECT_EQ(
      OffsetInLines(u"<div style='height: 90px'><span id=a style='position:"
                    u"sticky; left: 25px; margin-right: 5px'>*</span>*</div>"),
      "25,0");
  EXPECT_EQ(
      OffsetInLines(u"<div style='width: 200px'>***<span id=a style='position:"
                    u"sticky; right: 10%'>*</span></div>"),
      "-30,0");
}

TEST(StickyPositionTest, InlineBoxInAnother) {
  // The outer one moves it too, but not the containing block that they share.
  EXPECT_EQ(
      OffsetInLines(u"<div style='height: 90px'><span style='position: sticky;"
                    u"top: 10px'>*<span id=a style='position: sticky;"
                    u"top: 25px'>*</span></span></div>"),
      "0,15");
  EXPECT_EQ(
      OffsetInLines(u"<div style='height: 40px'><span style='position: sticky;"
                    u"top: 20px'>*<span id=a style='position: sticky;"
                    u"top: 80px'>*</span></span></div>"),
      "0,20");
}

TEST(StickyPositionTest, BoxInInlineBox) {
  // A block, whose containing block is around the inline box.
  EXPECT_EQ(
      OffsetInLines(u"<div style='height: 90px'><span style='position: sticky;"
                    u"top: 5px'><div id=a style='position: sticky; top: 12px;"
                    u"height: 10px'></div></span></div>"),
      "0,7");
  // One whose containing block is in the inline box, and moves with it.
  EXPECT_EQ(
      OffsetInLines(u"<div style='height: 90px'><span style='position: sticky;"
                    u"top: 5px'><div style='height: 30px'><div id=a"
                    u" style='position: sticky; top: 50px; height: 10px'></div>"
                    u"</div></span></div>"),
      "0,20");
}

}  // namespace

}  // namespace mitto
