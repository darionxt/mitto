// The tests of `text-align: justify`: which lines take the space left on them,
// and how their text and boxes share it.

#include "mitto/layout/inline/justification_utils.h"

#include <string>
#include <string_view>
#include <vector>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/inline/fragment_item.h"
#include "mitto/layout/inline/fragment_items.h"
#include "mitto/layout/inline/physical_line_box_fragment.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/physical_fragment_link.h"
#include "mitto/test/layout/box_tree_for_test.h"
#include "mitto/test/layout/inline_tree_for_test.h"
#include "mitto/test/unit_test.h"

namespace mitto {
namespace {

// A line box of a block, with its place in the block.
struct Line {
  LayoutUnit left;
  LayoutUnit width;
};

// The line boxes of the block that hold something, in their order.
std::vector<Line> LinesOf(const LayoutBlockFlow& block) {
  std::vector<Line> lines;
  for (const PhysicalFragmentLink& child :
       block.GetPhysicalFragment(0)->Children()) {
    const auto* line = DynamicTo<PhysicalLineBoxFragment>(child.get());
    if (!line || line->IsEmptyLineBox()) {
      continue;
    }
    lines.push_back({child.offset.left, line->Size().width});
  }
  return lines;
}

// The width that the text of a block takes on one line.
LayoutUnit WidthOf(std::u16string_view markup) {
  const InlineTreeForTest tree(markup);
  LayOut(&tree.Block(), 800);
  const std::vector<Line> lines = LinesOf(tree.Block());
  CHECK_EQ(lines.size(), 1u);
  return lines[0].width;
}

constexpr std::u16string_view kWords =
    u"Lorem ipsum dolor sit amet consectetur adipiscing elit sed do";

// Every line but the last fills the block, and the last one keeps to the
// start, as `text-align-last: auto` has it.
TEST(JustificationUtilsTest, JustifiesAllButTheLastLine) {
  const InlineTreeForTest tree(
      base::StrCat({u"<div style='text-align: justify'>", kWords, u"</div>"}));
  LayOut(&tree.Block(), 150);
  const std::vector<Line> lines = LinesOf(tree.Block());
  ASSERT_TRUE(lines.size() >= 3u);
  for (size_t i = 0; i + 1 < lines.size(); ++i) {
    SCOPED_TRACE(base::NumberToString(i));
    EXPECT_EQ(lines[i].left, LayoutUnit());
    EXPECT_EQ(lines[i].width, LayoutUnit(150));
  }
  EXPECT_EQ(lines.back().left, LayoutUnit());
  EXPECT_TRUE(lines.back().width < LayoutUnit(150));
}

// The space goes into the glyphs of the text, so its fragment item is as wide
// as the line.
TEST(JustificationUtilsTest, TextTakesTheSpace) {
  const InlineTreeForTest tree(
      u"<div style='text-align: justify; text-align-last: justify'>"
      u"Hello world</div>");
  LayOut(&tree.Block(), 200);
  const FragmentItems* items = tree.Block().GetPhysicalFragment(0)->Items();
  ASSERT_TRUE(items);
  ASSERT_EQ(items->Size(), 2u);
  EXPECT_EQ((*items)[0].Type(), FragmentItem::kLine);
  EXPECT_EQ((*items)[1].Type(), FragmentItem::kText);
  EXPECT_EQ((*items)[1].Size().width, LayoutUnit(200));
}

// A line that a forced break ends is a last line, as is the block's last.
TEST(JustificationUtilsTest, ForcedBreakEndsALastLine) {
  const LayoutUnit width = WidthOf(u"<div>Hello world</div>");
  const InlineTreeForTest tree(
      u"<div style='text-align: justify'>Hello world<br>Hello world</div>");
  LayOut(&tree.Block(), 200);
  const std::vector<Line> lines = LinesOf(tree.Block());
  ASSERT_EQ(lines.size(), 2u);
  EXPECT_EQ(lines[0].width, width);
  EXPECT_EQ(lines[1].width, width);
}

// `text-align-last: justify` justifies the last line too.
TEST(JustificationUtilsTest, TextAlignLast) {
  const InlineTreeForTest tree(
      u"<div style='text-align-last: justify'>Hello world</div>");
  LayOut(&tree.Block(), 200);
  const std::vector<Line> lines = LinesOf(tree.Block());
  ASSERT_EQ(lines.size(), 1u);
  EXPECT_EQ(lines[0].width, LayoutUnit(200));
}

// More space than 32 bits hold in the units of a glyph's advance, which are
// 1/65536 of a pixel. Its shares are small enough for them.
TEST(JustificationUtilsTest, FillsAVeryWideLine) {
  const InlineTreeForTest tree(base::StrCat(
      {u"<div style='text-align-last: justify'>", kWords, u"</div>"}));
  LayOut(&tree.Block(), 40000);
  const std::vector<Line> lines = LinesOf(tree.Block());
  ASSERT_EQ(lines.size(), 1u);
  // The glyphs' advances add up in floats.
  EXPECT_TRUE(lines[0].width > LayoutUnit(39999));
  EXPECT_TRUE(lines[0].width < LayoutUnit(40001));
}

// A line with no place to share the space at aligns to its start, which is on
// the right in right-to-left text.
TEST(JustificationUtilsTest, NoOpportunityAlignsToTheStart) {
  const LayoutUnit width = WidthOf(u"<div>שלום</div>");
  const InlineTreeForTest tree(
      u"<div style='direction: rtl; text-align-last: justify'>שלום</div>");
  LayOut(&tree.Block(), 200);
  const std::vector<Line> lines = LinesOf(tree.Block());
  ASSERT_EQ(lines.size(), 1u);
  EXPECT_EQ(lines[0].width, width);
  EXPECT_EQ(lines[0].left, LayoutUnit(200) - width);
}

// A line wider than its block takes no space, and keeps to the start.
TEST(JustificationUtilsTest, OverflowingLineAlignsToTheStart) {
  const LayoutUnit width = WidthOf(u"<div>Incomprehensibilities</div>");
  const InlineTreeForTest tree(
      u"<div style='direction: rtl; text-align-last: justify'>"
      u"Incomprehensibilities</div>");
  LayOut(&tree.Block(), 50);
  const std::vector<Line> lines = LinesOf(tree.Block());
  ASSERT_EQ(lines.size(), 1u);
  EXPECT_EQ(lines[0].width, width);
  EXPECT_EQ(lines[0].left, LayoutUnit(50) - width);
}

// An inline-block takes space as a character of its own where `text-justify:
// inter-character` asks for it. With `auto` it is no opportunity, as U+FFFC
// is not a CJK ideograph or symbol, so the line keeps to the start.
TEST(JustificationUtilsTest, AtomicInlineTakesSpaceBetweenCharacters) {
  constexpr std::u16string_view kContent =
      u"a<span style='display: inline-block; width: 10px; height: "
      u"10px'></span>b</div>";
  const InlineTreeForTest inter_character(
      base::StrCat({u"<div style='text-align-last: justify; text-justify: "
                    u"inter-character'>",
                    kContent}));
  LayOut(&inter_character.Block(), 200);
  const std::vector<Line> spaced = LinesOf(inter_character.Block());
  ASSERT_EQ(spaced.size(), 1u);
  EXPECT_EQ(spaced[0].width, LayoutUnit(200));

  const InlineTreeForTest automatic(
      base::StrCat({u"<div style='text-align-last: justify'>", kContent}));
  LayOut(&automatic.Block(), 200);
  const std::vector<Line> unspaced = LinesOf(automatic.Block());
  ASSERT_EQ(unspaced.size(), 1u);
  EXPECT_EQ(unspaced[0].left, LayoutUnit());
  EXPECT_TRUE(unspaced[0].width < LayoutUnit(200));
}

}  // namespace
}  // namespace mitto
