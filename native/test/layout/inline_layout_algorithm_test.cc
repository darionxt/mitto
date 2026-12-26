// The tests of how text breaks into lines, what the lines are and how wide they
// can be, with the widths and heights of Windows' fonts measured rather than
// written down.

#include "mitto/layout/inline/inline_layout_algorithm.h"

#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/check_op.h"
#include "base/functional/function_ref.h"
#include "base/notreached.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/shape_result.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/box_fragment_builder.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/geometry/bfc_offset.h"
#include "mitto/layout/inline/inline_child_layout_context.h"
#include "mitto/layout/inline/inline_cursor.h"
#include "mitto/layout/inline/inline_item.h"
#include "mitto/layout/inline/inline_node.h"
#include "mitto/layout/inline/inline_node_data.h"
#include "mitto/layout/inline/physical_line_box_fragment.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/layout_text.h"
#include "mitto/layout/min_max_sizes.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/physical_fragment_link.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/style_font.h"
#include "mitto/test/layout/box_tree_for_test.h"
#include "mitto/test/layout/inline_tree_for_test.h"
#include "mitto/test/unit_test.h"

namespace mitto {
namespace {

std::string Number(LayoutUnit value) {
  return base::NumberToString(value.ToDouble());
}

// A line box of a block, with its place in the block.
struct Line {
  LayoutUnit left;
  LayoutUnit top;
  LayoutUnit width;
  LayoutUnit height;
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
    lines.push_back({child.offset.left, child.offset.top, line->Size().width,
                     line->Size().height});
  }
  return lines;
}

// The places of the lines, such as "0,0 0,18".
std::string Places(const LayoutBlockFlow& block) {
  std::vector<std::string> places;
  for (const Line& line : LinesOf(block)) {
    places.push_back(base::StrCat({Number(line.left), ",", Number(line.top)}));
  }
  return base::JoinString(places, " ");
}

// The height of a line of the block's text, which its style gives.
LayoutUnit LineHeight(const LayoutBlockFlow& block) {
  return block.Style().ComputedLineHeightAsFixed();
}

// The width that the text of a block takes on one line.
LayoutUnit WidthOf(std::u16string_view markup) {
  const InlineTreeForTest tree(markup);
  LayOut(&tree.Block(), 800);
  const std::vector<Line> lines = LinesOf(tree.Block());
  CHECK_EQ(lines.size(), 1u);
  return lines[0].width;
}

// The width of a word of the block's text as the min-content width of lines
// takes it, as Blink's ShapeResult::CachedWidth() gives it: from the places of
// its characters in the text it is shaped with, each rounded up to a layout
// unit. Laid out alone, the word can be a layout unit wider.
LayoutUnit WordWidth(std::u16string_view markup, std::u16string_view word) {
  const InlineTreeForTest tree(markup);
  const InlineNodeData& data = tree.Data();
  const size_t start = data.text_content.find(word);
  CHECK_NE(start, std::u16string::npos);
  const size_t end = start + word.size();
  for (size_t i = 0; i < data.items.size(); ++i) {
    const InlineItem& item = *data.items[i];
    if (item.Type() == InlineItem::kText && item.StartOffset() <= start &&
        end <= item.EndOffset()) {
      const fonts::ShapeResult& shape_result = item.TextShapeResult()->data;
      shape_result.EnsurePositionData();
      return LayoutUnit::FromRawValue(shape_result.CachedWidth(
          static_cast<uint32_t>(start), static_cast<uint32_t>(end)));
    }
  }
  NOTREACHED();
}

// Lays the block out, after which no text or inline box in it may keep a mark
// of layout: one that stayed would keep the next change to it from marking the
// block. Changes the first text to see that.
void ExpectLayoutLeavesNoMarks(const InlineTreeForTest& tree,
                               bool is_block_level) {
  LayOut(&tree.Block(), 800);
  EXPECT_EQ(InlineNode(&tree.Block()).IsBlockLevel(), is_block_level);
  EXPECT_FALSE(tree.Block().NeedsLayout());
  LayoutText* first_text = nullptr;
  for (LayoutObject* object = tree.Block().FirstChild(); object;
       object = object->NextInPreOrder(&tree.Block())) {
    EXPECT_FALSE(object->NeedsLayout()) << Dump(*object);
    if (!first_text) {
      first_text = DynamicTo<LayoutText>(object);
    }
  }
  ASSERT_TRUE(first_text);
  first_text->SetText(u"other");
  EXPECT_TRUE(tree.Block().NeedsLayout());
}

TEST(InlineLayoutAlgorithmTest, OneLine) {
  const InlineTreeForTest tree(u"<div>Hello world</div>");
  LayOut(&tree.Block(), 800);
  const std::vector<Line> lines = LinesOf(tree.Block());
  ASSERT_EQ(lines.size(), 1u);
  EXPECT_EQ(lines[0].height, LineHeight(tree.Block()));
  EXPECT_EQ(Places(tree.Block()), "0,0");
  EXPECT_EQ(tree.Block().StitchedSize().height, LineHeight(tree.Block()));
  EXPECT_TRUE(lines[0].width > LayoutUnit());
}

// A line breaks at the space before a word that does not fit, and the space
// takes no room at the end of the line.
TEST(InlineLayoutAlgorithmTest, BreaksAtSpaces) {
  const LayoutUnit hello = WidthOf(u"<div>Hello</div>");
  const LayoutUnit world = WidthOf(u"<div>world</div>");
  const InlineTreeForTest tree(u"<div>Hello world</div>");
  LayOut(&tree.Block(), hello.ToInt() + 1);
  const std::vector<Line> lines = LinesOf(tree.Block());
  ASSERT_EQ(lines.size(), 2u);
  EXPECT_EQ(lines[0].width, hello);
  EXPECT_EQ(lines[1].width, world);
  const LayoutUnit line_height = LineHeight(tree.Block());
  EXPECT_EQ(lines[1].top, line_height);
  EXPECT_EQ(tree.Block().StitchedSize().height, line_height * 2);
}

// A word wider than the line overflows it rather than break inside.
TEST(InlineLayoutAlgorithmTest, LongWordOverflows) {
  const LayoutUnit word = WidthOf(u"<div>Unbreakable</div>");
  const InlineTreeForTest tree(u"<div>Unbreakable</div>");
  LayOut(&tree.Block(), 10);
  const std::vector<Line> lines = LinesOf(tree.Block());
  ASSERT_EQ(lines.size(), 1u);
  EXPECT_EQ(lines[0].width, word);
}

TEST(InlineLayoutAlgorithmTest, NoWrap) {
  const InlineTreeForTest tree(
      u"<div style='white-space: nowrap'>Hello world again</div>");
  LayOut(&tree.Block(), 10);
  EXPECT_EQ(LinesOf(tree.Block()).size(), 1u);
}

// An empty span that keeps its text on one line ends where the text begins, so
// no character stands before its end.
TEST(InlineLayoutAlgorithmTest, EmptyNoWrapSpanBeforeText) {
  const InlineTreeForTest tree(
      u"<div><span style='white-space: nowrap'></span>Hello world</div>");
  LayOut(&tree.Block(), 10);
  EXPECT_EQ(LinesOf(tree.Block()).size(), 2u);
}

TEST(InlineLayoutAlgorithmTest, ForcedBreak) {
  const InlineTreeForTest tree(u"<div>Hello<br>world</div>");
  LayOut(&tree.Block(), 800);
  const LayoutUnit line_height = LineHeight(tree.Block());
  EXPECT_EQ(Places(tree.Block()),
            base::StrCat({"0,0 0,", Number(line_height)}));
}

TEST(InlineLayoutAlgorithmTest, PreservedNewline) {
  const InlineTreeForTest tree(
      u"<div style='white-space: pre'>Hello\nworld\nagain</div>");
  LayOut(&tree.Block(), 800);
  EXPECT_EQ(LinesOf(tree.Block()).size(), 3u);
}

TEST(InlineLayoutAlgorithmTest, FixedLineHeight) {
  const InlineTreeForTest tree(
      u"<div style='line-height: 40px'>Hello<br>world</div>");
  LayOut(&tree.Block(), 800);
  const std::vector<Line> lines = LinesOf(tree.Block());
  ASSERT_EQ(lines.size(), 2u);
  EXPECT_EQ(lines[0].height, LayoutUnit(40));
  EXPECT_EQ(Places(tree.Block()), "0,0 0,40");
  EXPECT_EQ(tree.Block().StitchedSize().height, LayoutUnit(80));
}

// A taller font in a span makes the line taller than the block's own.
TEST(InlineLayoutAlgorithmTest, TallerSpan) {
  const InlineTreeForTest tree(
      u"<div>Hello <span id=span style='font-size: 40px'>world</span></div>");
  LayOut(&tree.Block(), 800);
  const std::vector<Line> lines = LinesOf(tree.Block());
  ASSERT_EQ(lines.size(), 1u);
  EXPECT_TRUE(lines[0].height > LineHeight(tree.Block()));
  EXPECT_TRUE(lines[0].height >=
              tree.BoxOf(u"span").Style().ComputedLineHeightAsFixed());
}

// An inline-block sits on the baseline with the bottom of its margin box, as
// it holds no line.
TEST(InlineLayoutAlgorithmTest, InlineBlockOnTheBaseline) {
  const InlineTreeForTest tree(
      u"<div>Hello<span style='display: inline-block; width: 10px; "
      u"height: 100px'></span></div>");
  LayOut(&tree.Block(), 800);
  const std::vector<Line> lines = LinesOf(tree.Block());
  ASSERT_EQ(lines.size(), 1u);
  EXPECT_TRUE(lines[0].height > LayoutUnit(100));
  EXPECT_TRUE(lines[0].height < LayoutUnit(100) + LineHeight(tree.Block()));
  EXPECT_EQ(tree.Block().StitchedSize().height, lines[0].height);
}

TEST(InlineLayoutAlgorithmTest, VerticalAlignTopAndBottom) {
  const InlineTreeForTest top(
      u"<div>Hello<span style='display: inline-block; width: 10px; "
      u"height: 100px; vertical-align: top'></span></div>");
  LayOut(&top.Block(), 800);
  ASSERT_EQ(LinesOf(top.Block()).size(), 1u);
  EXPECT_EQ(LinesOf(top.Block())[0].height, LayoutUnit(100));

  const InlineTreeForTest bottom(
      u"<div>Hello<span style='display: inline-block; width: 10px; "
      u"height: 100px; vertical-align: bottom'></span></div>");
  LayOut(&bottom.Block(), 800);
  ASSERT_EQ(LinesOf(bottom.Block()).size(), 1u);
  EXPECT_EQ(LinesOf(bottom.Block())[0].height, LayoutUnit(100));
}

// `super` raises a text by a third of its parent's em and a pixel, and `sub`
// lowers it by a fifth and a pixel, whatever size `font-size-adjust` gives the
// font.
TEST(InlineLayoutAlgorithmTest, VerticalAlignSuperAndSub) {
  for (const std::u16string_view adjust : {u"", u"; font-size-adjust: 1"}) {
    for (const auto& [align, shift] : {
             std::pair<std::u16string_view, int>{u"super", -11},
             {u"sub", 7},
         }) {
      SCOPED_TRACE(base::UTF16ToUTF8(base::StrCat({align, adjust})));
      const InlineTreeForTest tree(
          base::StrCat({u"<div style='font-size: 30px", adjust,
                        u"'>a<span id=span style='vertical-align: ", align,
                        u"'>a</span></div>"}));
      LayOut(&tree.Block(), 800);
      InlineCursor text;
      text.MoveTo(*tree.Block().FirstChild());
      ASSERT_TRUE(text);
      InlineCursor shifted;
      shifted.MoveTo(*tree.BoxOf(u"span").SlowFirstChild());
      ASSERT_TRUE(shifted);
      EXPECT_EQ(shifted.Current().RectInContainerFragment().offset.top -
                    text.Current().RectInContainerFragment().offset.top,
                LayoutUnit(shift));
    }
  }
}

TEST(InlineLayoutAlgorithmTest, TextAlign) {
  const LayoutUnit hello = WidthOf(u"<div>Hello</div>");

  const InlineTreeForTest right(u"<div style='text-align: right'>Hello</div>");
  LayOut(&right.Block(), 200);
  EXPECT_EQ(Places(right.Block()),
            base::StrCat({Number(LayoutUnit(200) - hello), ",0"}));

  const InlineTreeForTest center(
      u"<div style='text-align: center'>Hello</div>");
  LayOut(&center.Block(), 200);
  EXPECT_EQ(Places(center.Block()),
            base::StrCat({Number((LayoutUnit(200) - hello) / 2), ",0"}));
}

// The start of a line of right-to-left text is on the right.
TEST(InlineLayoutAlgorithmTest, RightToLeft) {
  const LayoutUnit width = WidthOf(u"<div>שלום</div>");
  const InlineTreeForTest tree(u"<div style='direction: rtl'>שלום</div>");
  LayOut(&tree.Block(), 200);
  EXPECT_EQ(Places(tree.Block()),
            base::StrCat({Number(LayoutUnit(200) - width), ",0"}));
}

// Only the first line is indented.
TEST(InlineLayoutAlgorithmTest, TextIndent) {
  const InlineTreeForTest tree(
      u"<div style='text-indent: 20px'>Hello<br>world</div>");
  LayOut(&tree.Block(), 800);
  const LayoutUnit line_height = LineHeight(tree.Block());
  EXPECT_EQ(Places(tree.Block()),
            base::StrCat({"20,0 0,", Number(line_height)}));
}

TEST(InlineLayoutAlgorithmTest, WordSpacing) {
  const LayoutUnit normal = WidthOf(u"<div>a b c</div>");
  const LayoutUnit spaced =
      WidthOf(u"<div style='word-spacing: 10px'>a b c</div>");
  EXPECT_EQ(spaced, normal + LayoutUnit(20));
}

TEST(InlineLayoutAlgorithmTest, LetterSpacing) {
  const LayoutUnit normal = WidthOf(u"<div>abc</div>");
  const LayoutUnit spaced =
      WidthOf(u"<div style='letter-spacing: 5px'>abc</div>");
  EXPECT_EQ(spaced, normal + LayoutUnit(15));
}

// A float at the start of the text pushes the line to its side.
TEST(InlineLayoutAlgorithmTest, LeadingFloat) {
  const InlineTreeForTest tree(
      u"<div><span style='float: left; width: 50px; height: 10px'></span>"
      u"Hello</div>");
  LayOut(&tree.Block(), 800);
  EXPECT_EQ(Places(tree.Block()), "50,0");
}

// A line that does not fit beside a float goes below it.
TEST(InlineLayoutAlgorithmTest, LineBelowFloat) {
  const LayoutUnit hello = WidthOf(u"<div>Hello</div>");
  const InlineTreeForTest tree(
      u"<div><span style='float: left; width: 50px; height: 100px'></span>"
      u"Hello</div>");
  LayOut(&tree.Block(), 50 + hello.ToInt() / 2);
  EXPECT_EQ(Places(tree.Block()), "0,100");
}

// Padding, borders and margins of an inline box take room on the line.
TEST(InlineLayoutAlgorithmTest, InlineBoxEdges) {
  const LayoutUnit plain = WidthOf(u"<div>a<span>b</span>c</div>");
  const LayoutUnit boxed = WidthOf(
      u"<div>a<span style='padding: 0 3px; border-width: 2px; "
      u"margin: 0 5px'>b</span>c</div>");
  EXPECT_EQ(boxed, plain + LayoutUnit(2 * (3 + 2 + 5)));
}

// An inline box that bidi reordering splits into pieces has its padding once.
TEST(InlineLayoutAlgorithmTest, ReorderedInlineBoxEdgesOnce) {
  const LayoutUnit plain =
      WidthOf(u"<div><span>abc \u05D0\u05D1</span>\u05D2\u05D3</div>");
  const LayoutUnit padded = WidthOf(
      u"<div><span style='padding-left: 10px'>abc \u05D0\u05D1</span>"
      u"\u05D2\u05D3</div>");
  EXPECT_EQ(padded, plain + LayoutUnit(10));
}

TEST(InlineLayoutAlgorithmTest, LinesLeaveNoMarks) {
  ExpectLayoutLeavesNoMarks(InlineTreeForTest(u"<div>a<span>text</span></div>"),
                            /*is_block_level=*/false);
}

// Text that collapses to nothing takes no room on its line, which still clears
// its mark, as Blink's LineBreaker::HandleEmptyText() says.
TEST(InlineLayoutAlgorithmTest, CollapsedTextKeepsNoMark) {
  ExpectLayoutLeavesNoMarks(InlineTreeForTest(u"<div><span> </span></div>"),
                            /*is_block_level=*/false);
  ExpectLayoutLeavesNoMarks(
      InlineTreeForTest(
          u"<div><span> <div style='float: left'></div> </span></div>"),
      /*is_block_level=*/false);
}

// A block whose inline content is only floats and text that collapses lays out
// no line: BlockNode::FirstChild() and NextBlockSibling() clear the texts.
TEST(InlineLayoutAlgorithmTest, TextBesideFloatsKeepsNoMark) {
  ExpectLayoutLeavesNoMarks(InlineTreeForTest(u"<div> </div>"),
                            /*is_block_level=*/true);
  ExpectLayoutLeavesNoMarks(
      InlineTreeForTest(u"<div> <div style='float: left'></div> </div>"),
      /*is_block_level=*/true);
}

// The min-content width of lines is that of their widest word, and the
// max-content width that of all of their text on one line.
TEST(InlineLayoutAlgorithmTest, ContentSizesOfWords) {
  constexpr std::u16string_view kMarkup = u"<div>AB CDEFGH</div>";
  const MinMaxSizes sizes = InlineTreeForTest(kMarkup).ContentSizes();
  EXPECT_EQ(sizes.min_size, WordWidth(kMarkup, u"CDEFGH"));
  EXPECT_EQ(sizes.max_size, WidthOf(kMarkup));
}

// A forced break ends a line for the max-content width too.
TEST(InlineLayoutAlgorithmTest, ContentSizesWithForcedBreak) {
  constexpr std::u16string_view kMarkup =
      u"<div>AB CD<br>EFGHIJ KLMNOPQR</div>";
  const MinMaxSizes sizes = InlineTreeForTest(kMarkup).ContentSizes();
  EXPECT_EQ(sizes.min_size, WordWidth(kMarkup, u"KLMNOPQR"));
  EXPECT_EQ(sizes.max_size, WidthOf(u"<div>EFGHIJ KLMNOPQR</div>"));
}

// An inline-block takes its width and its margins in both.
TEST(InlineLayoutAlgorithmTest, ContentSizesWithInlineBlock) {
  constexpr std::u16string_view kMarkup =
      u"<div>AB <span style='display: inline-block; width: 300px; "
      u"margin-left: 10px'></span> CD</div>";
  const MinMaxSizes sizes = InlineTreeForTest(kMarkup).ContentSizes();
  EXPECT_EQ(sizes.min_size, LayoutUnit(310));
  EXPECT_EQ(sizes.max_size, WidthOf(kMarkup));
}

// A float counts with its own width, beside the line it is on in the
// max-content width. One that clears the float before it starts another line
// of floats, as Blink's FloatsMaxSize does.
TEST(InlineLayoutAlgorithmTest, ContentSizesWithFloats) {
  constexpr std::u16string_view kFloat =
      u"<div>AB <div style='float: left; width: 100px'></div> CD</div>";
  const MinMaxSizes sizes = InlineTreeForTest(kFloat).ContentSizes();
  EXPECT_EQ(sizes.min_size, LayoutUnit(100));
  EXPECT_EQ(sizes.max_size, WidthOf(kFloat) + LayoutUnit(100));

  constexpr std::u16string_view kClearance =
      u"<div>AB <div style='float: left; width: 40px'></div>"
      u"<div style='float: right; clear: left; width: 50px'></div>"
      u"<div style='float: left; width: 40px'></div> CD</div>";
  const MinMaxSizes cleared = InlineTreeForTest(kClearance).ContentSizes();
  EXPECT_EQ(cleared.min_size, LayoutUnit(50));
  EXPECT_EQ(cleared.max_size, WidthOf(kClearance) + LayoutUnit(90));
}

// Tabs reach the next stop from where they start, which the max-content width
// adds up as the line does.
TEST(InlineLayoutAlgorithmTest, ContentSizesWithTabs) {
  for (const std::u16string_view markup :
       {u"<div style='white-space: pre'>AB\tC</div>",
        u"<div style='white-space: pre'>AB\t\tC</div>"}) {
    const MinMaxSizes sizes = InlineTreeForTest(markup).ContentSizes();
    EXPECT_EQ(sizes.min_size, WidthOf(markup));
    EXPECT_EQ(sizes.max_size, WidthOf(markup));
  }
}

// The max-content width takes a ruby column as the line does, with an
// annotation that is wider than its base and hangs over the text around it, and
// with one that is not.
TEST(InlineLayoutAlgorithmTest, ContentSizesWithRuby) {
  for (const std::u16string_view markup : {
           u"<div>AB <ruby>C<rt>DEFGHIJ</rt></ruby> KL</div>",
           u"<div>AB<ruby>C<rt>DEFGHIJ</rt></ruby>KL</div>",
           u"<div>AB <ruby>CDEFGHIJ<rt>D</rt></ruby> KL</div>",
       }) {
    SCOPED_TRACE(markup);
    EXPECT_EQ(InlineTreeForTest(markup).ContentSizes().max_size,
              WidthOf(markup));
  }
}

// The first line takes text-indent in both. A negative one leaves the first
// line room for more words, as Blink breaks it without its fast path for
// min-content, and here room for all of them where it is wide enough.
TEST(InlineLayoutAlgorithmTest, ContentSizesWithTextIndent) {
  const MinMaxSizes sizes =
      InlineTreeForTest(u"<div style='text-indent: 100px'>AB CD</div>")
          .ContentSizes();
  EXPECT_EQ(sizes.min_size, WidthOf(u"<div>AB</div>") + LayoutUnit(100));
  EXPECT_EQ(sizes.max_size, WidthOf(u"<div>AB CD</div>") + LayoutUnit(100));

  constexpr std::u16string_view kNegative =
      u"<div style='text-indent: -10px'>AB CDEF</div>";
  const MinMaxSizes negative = InlineTreeForTest(kNegative).ContentSizes();
  EXPECT_EQ(negative.min_size, WordWidth(kNegative, u"CDEF"));
  EXPECT_EQ(negative.max_size, WidthOf(u"<div>AB CDEF</div>") - LayoutUnit(10));

  const MinMaxSizes all_in_indent =
      InlineTreeForTest(u"<div style='text-indent: -1000px'>AB CDEF</div>")
          .ContentSizes();
  EXPECT_EQ(all_in_indent.min_size, LayoutUnit());
  EXPECT_EQ(all_in_indent.max_size, LayoutUnit());
}

// A float shrinks to fit its lines: as wide as their text on one line where
// there is room, and as their widest word where there is none.
TEST(InlineLayoutAlgorithmTest, FloatShrinksToItsLines) {
  const InlineTreeForTest tree(
      u"<div><div id=float style='float: left'>AB CDEFGHIJ</div></div>");
  const auto& box = To<LayoutBox>(tree.BoxOf(u"float"));
  LayOut(&tree.Block(), 800);
  EXPECT_EQ(box.StitchedSize().width, WidthOf(u"<div>AB CDEFGHIJ</div>"));
  LayOut(&tree.Block(), 20);
  EXPECT_EQ(box.StitchedSize().width,
            WordWidth(u"<div>AB CDEFGHIJ</div>", u"CDEFGHIJ"));
}

// The result of the block's first line, laid out 800 pixels wide in the space
// that the block's layout would give its lines, and that `set` gives more.
const LayoutResult* LayOutFirstLine(
    const InlineTreeForTest& tree,
    base::FunctionRef<void(ConstraintSpaceBuilder&)> set) {
  LayoutBlockFlow& block = tree.Block();
  const WritingDirectionMode writing_direction =
      block.Style().GetWritingDirection();
  ConstraintSpaceBuilder builder(WritingMode::kHorizontalTb, writing_direction,
                                 /*is_new_fc=*/false);
  builder.SetAvailableSize({LayoutUnit(800), kIndefiniteSize});
  builder.SetPercentageResolutionSize({LayoutUnit(800), kIndefiniteSize});
  builder.SetBfcOffset(BfcOffset());
  builder.SetForcedBfcBlockOffset(LayoutUnit());
  set(builder);
  const ConstraintSpace space = builder.ToConstraintSpace();
  BoxFragmentBuilder container_builder(BlockNode(&block), &block.Style(), space,
                                       writing_direction,
                                       /*previous_break_token=*/nullptr);
  const InlineNode node(&block);
  SimpleInlineChildLayoutContext context(node, &container_builder);
  return node.Layout(space, /*break_token=*/nullptr,
                     /*column_spanner_path=*/nullptr, &context);
}

// The first line of a block that `text-box-trim` trims at its start rises by
// what is above its text's over edge, which the layout of the block asks for.
TEST(InlineLayoutAlgorithmTest, TextBoxTrimStart) {
  const InlineTreeForTest tree(
      u"<div style='line-height: 40px'>Hello<br>world</div>");
  const LayoutResult* plain =
      LayOutFirstLine(tree, [](ConstraintSpaceBuilder&) {});
  ASSERT_EQ(plain->Status(), LayoutResult::kSuccess);
  EXPECT_EQ(plain->LineBoxBfcBlockOffset(), LayoutUnit());

  const LayoutResult* trimmed =
      LayOutFirstLine(tree, [](ConstraintSpaceBuilder& builder) {
        builder.SetShouldTextBoxTrimNodeStart(true);
      });
  ASSERT_EQ(trimmed->Status(), LayoutResult::kSuccess);
  const auto& line =
      To<PhysicalLineBoxFragment>(trimmed->GetPhysicalFragment());
  const LayoutUnit text_ascent = tree.Block()
                                     .Style()
                                     .GetFont()
                                     ->GetFont()
                                     .PrimaryFont()
                                     .metrics()
                                     .FixedAscent();
  EXPECT_TRUE(text_ascent < line.Metrics().ascent);
  EXPECT_EQ(trimmed->LineBoxBfcBlockOffset(),
            text_ascent - line.Metrics().ascent);
}

// Trimming the end of the last line leaves its start where it is, and the
// layout of the block takes off its end, which is not here yet.
TEST(InlineLayoutAlgorithmTest, TextBoxTrimEndKeepsTheStart) {
  const InlineTreeForTest tree(u"<div style='line-height: 40px'>Hello</div>");
  const LayoutResult* trimmed =
      LayOutFirstLine(tree, [](ConstraintSpaceBuilder& builder) {
        builder.SetShouldTextBoxTrimNodeEnd(true);
      });
  ASSERT_EQ(trimmed->Status(), LayoutResult::kSuccess);
  EXPECT_EQ(trimmed->LineBoxBfcBlockOffset(), LayoutUnit());
}

}  // namespace
}  // namespace mitto
