#include "mitto/layout/scrollbars.h"

#include <array>
#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/layout_box.h"
#include "mitto/test/layout/box_tree_for_test.h"
#include "mitto/test/unit_test.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

namespace {

// Which scrollbars a box has: "both", "horizontal", "vertical" or "none".
std::string_view ScrollbarsOf(const LayoutBox* box) {
  const Scrollbars* const scrollbars = box->GetScrollbars();
  if (!scrollbars) {
    return "not a scroll container";
  }
  if (scrollbars->HasHorizontal()) {
    return scrollbars->HasVertical() ? "both" : "horizontal";
  }
  return scrollbars->HasVertical() ? "vertical" : "none";
}

// A box of 100px by 100px with one in it, laid out.
struct ScrollerForTest {
  explicit ScrollerForTest(std::string_view declarations,
                           std::string_view child_declarations)
      : box(tree.AddBox(
            &tree.View(),
            base::StrCat({"width: 100px; height: 100px; ", declarations}))),
        child(tree.AddBox(box, child_declarations)) {
    LayOut(box, 500);
  }

  BoxTreeForTest tree;
  const cppgc::Persistent<LayoutBox> box;
  const cppgc::Persistent<LayoutBox> child;
};

TEST(ScrollbarsTest, OverflowScroll) {
  const ScrollerForTest scroller("overflow: scroll; border-width: 2px",
                                 "height: 10px");
  EXPECT_EQ(ScrollbarsOf(scroller.box), "both");
  EXPECT_EQ(Place(scroller.box), "104x104@0,0");
  EXPECT_EQ(Place(scroller.child), "85x10@2,2");
}

TEST(ScrollbarsTest, OverflowWithoutScrollbars) {
  const ScrollerForTest visible("", "width: 200px; height: 200px");
  EXPECT_EQ(ScrollbarsOf(visible.box), "not a scroll container");
  const ScrollerForTest hidden("overflow: hidden",
                               "width: 200px; height: 200px");
  EXPECT_EQ(ScrollbarsOf(hidden.box), "none");
}

TEST(ScrollbarsTest, OverflowAuto) {
  // Content that fits needs none.
  const ScrollerForTest low("overflow: auto", "height: 100px");
  EXPECT_EQ(ScrollbarsOf(low.box), "none");
  EXPECT_EQ(Place(low.child), "100x100@0,0");

  // The scrollbar takes room from the content, which is laid out again.
  const ScrollerForTest high("overflow: auto", "height: 200px");
  EXPECT_EQ(ScrollbarsOf(high.box), "vertical");
  EXPECT_EQ(Place(high.child), "85x200@0,0");

  // The content would fit its width but for the other scrollbar.
  const ScrollerForTest both("overflow: auto", "width: 100px; height: 200px");
  EXPECT_EQ(ScrollbarsOf(both.box), "both");

  const ScrollerForTest wide("overflow: auto", "width: 200px; height: 50px");
  EXPECT_EQ(ScrollbarsOf(wide.box), "horizontal");
}

TEST(ScrollbarsTest, ScrollbarsThatAreThereBecauseOfEachOther) {
  ScrollerForTest scroller("overflow: auto", "width: 100px; height: 200px");
  EXPECT_EQ(ScrollbarsOf(scroller.box), "both");
  // The content fits now if neither is there, though not if one is.
  BoxTreeForTest::SetStyle(scroller.child, "width: 100px; height: 100px");
  LayOut(scroller.box, 500);
  EXPECT_EQ(ScrollbarsOf(scroller.box), "none");
}

TEST(ScrollbarsTest, ScrollbarThatMakesTheContentFit) {
  // The height of the content goes by its width, so it fits with a scrollbar
  // and not without one. The scrollbar stays.
  const ScrollerForTest scroller("overflow: auto", "padding-top: 110%");
  EXPECT_EQ(ScrollbarsOf(scroller.box), "vertical");
  EXPECT_EQ(scroller.child->StitchedSize().width, LayoutUnit(85));
}

TEST(ScrollbarsTest, ScrollbarsComeAndGoWithTheStyle) {
  ScrollerForTest scroller("", "height: 200px");
  for (const auto& [overflow, scrollbars, place] :
       {std::array<std::string_view, 3>{"auto", "vertical", "85x200@0,0"},
        {"hidden", "none", "100x200@0,0"},
        {"scroll", "both", "85x200@0,0"},
        {"visible", "not a scroll container", "100x200@0,0"}}) {
    SCOPED_TRACE(std::string(overflow));
    BoxTreeForTest::SetStyle(
        scroller.box,
        base::StrCat({"width: 100px; height: 100px; overflow: ", overflow}));
    LayOut(scroller.box, 500);
    EXPECT_EQ(ScrollbarsOf(scroller.box), scrollbars);
    EXPECT_EQ(Place(scroller.child), place);
  }
}

TEST(ScrollbarsTest, ScrollbarWidth) {
  const ScrollerForTest thin("overflow: scroll; scrollbar-width: thin",
                             "height: 10px");
  EXPECT_EQ(Place(thin.child), "90x10@0,0");
  const ScrollerForTest none("overflow: scroll; scrollbar-width: none",
                             "height: 10px");
  EXPECT_EQ(ScrollbarsOf(none.box), "none");
  EXPECT_EQ(Place(none.child), "100x10@0,0");
}

TEST(ScrollbarsTest, ScrollbarGutter) {
  const ScrollerForTest stable("overflow: auto; scrollbar-gutter: stable",
                               "height: 10px");
  EXPECT_EQ(ScrollbarsOf(stable.box), "none");
  EXPECT_EQ(Place(stable.child), "85x10@0,0");
  const ScrollerForTest hidden("overflow: hidden; scrollbar-gutter: stable",
                               "height: 10px");
  EXPECT_EQ(Place(hidden.child), "85x10@0,0");
  const ScrollerForTest both_edges(
      "overflow: auto; scrollbar-gutter: both-edges", "height: 10px");
  EXPECT_EQ(Place(both_edges.child), "70x10@15,0");
}

TEST(ScrollbarsTest, RightToLeft) {
  // The vertical one is on the left.
  const ScrollerForTest scroller("overflow: scroll; direction: rtl",
                                 "height: 10px");
  EXPECT_EQ(Place(scroller.child), "85x10@15,0");
}

TEST(ScrollbarsTest, VerticalWritingMode) {
  const ScrollerForTest scroller("overflow: scroll; writing-mode: vertical-rl",
                                 "width: 10px; writing-mode: vertical-rl");
  EXPECT_EQ(Place(scroller.child), "10x85@75,0");
}

TEST(ScrollbarsTest, SizesThatGoByTheContent) {
  BoxTreeForTest tree;
  LayoutBox* const container = tree.AddBox(&tree.View(), "");
  LayoutBox* const floating =
      tree.AddBox(container, "float: left; height: 50px; overflow: auto");
  LayoutBox* const child = tree.AddBox(floating, "width: 60px; height: 100px");
  LayoutBox* const wide = tree.AddBox(container,
                                      "width: 100px; overflow-x: scroll; "
                                      "overflow-y: hidden");
  tree.AddBox(wide, "width: 200px; height: 50px");
  LayOut(container, 500);
  // The width makes room for the scrollbar that the height brings.
  EXPECT_EQ(ScrollbarsOf(floating), "vertical");
  EXPECT_EQ(Place(floating), "75x50@0,0");
  EXPECT_EQ(Place(child), "60x100@0,0");
  // The height has the horizontal one below the content.
  EXPECT_EQ(Place(wide), "100x65@75,0");
}

}  // namespace

}  // namespace mitto
