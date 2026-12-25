// Copyright 2021 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/layout_text_combine_test.cc
// Upstream: third_party/blink/renderer/core/layout/inline/line_breaker_test.cc

#include "mitto/layout/layout_text_combine.h"

#include <stddef.h>

#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/font_platform_data.h"
#include "mitto/fonts/font_width_variant.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/exclusions/exclusion_space.h"
#include "mitto/layout/exclusions/line_layout_opportunity.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/inline/fragment_item.h"
#include "mitto/layout/inline/fragment_items.h"
#include "mitto/layout/inline/inline_break_token.h"
#include "mitto/layout/inline/inline_cursor.h"
#include "mitto/layout/inline/inline_item.h"
#include "mitto/layout/inline/inline_item_result.h"
#include "mitto/layout/inline/inline_node.h"
#include "mitto/layout/inline/inline_node_data.h"
#include "mitto/layout/inline/leading_floats.h"
#include "mitto/layout/inline/line_breaker.h"
#include "mitto/layout/inline/line_info.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_text.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/length.h"
#include "mitto/style/style_font.h"
#include "mitto/test/layout/box_tree_for_test.h"
#include "mitto/test/layout/geometry_for_test.h"
#include "mitto/test/layout/inline_tree_for_test.h"
#include "mitto/test/layout/monospace_for_test.h"
#include "mitto/test/unit_test.h"

namespace mitto {
namespace {

// Puts the texts in `box` in a LayoutTextCombine, as Blink's
// LayoutObject::AddChild() does in vertical writing for the texts of
// `text-combine-upright: all`, which the box tree here does not do yet. All of
// them take the box's style.
LayoutTextCombine& CombineChildren(LayoutObject& box) {
  LayoutObject* const first = box.SlowFirstChild();
  CHECK(first);
  first->Remove();
  LayoutTextCombine* const combine =
      LayoutTextCombine::CreateAnonymous(To<LayoutText>(first));
  while (LayoutObject* const text = box.SlowFirstChild()) {
    CHECK(LayoutTextCombine::ShouldBeParentOf(*text));
    text->Remove();
    text->SetStyle(base::WrapRefCounted(&combine->Style()));
    combine->AddChild(text);
  }
  box.AddChild(combine);
  return *combine;
}

// The width that the text of a block takes on its one line.
LayoutUnit WidthOf(std::u16string_view markup) {
  const InlineTreeForTest tree(markup);
  LayOut(&tree.Block(), 800);
  const FragmentItems* const items =
      tree.Block().GetPhysicalFragment(0)->Items();
  CHECK(items);
  CHECK_EQ((*items)[0].Type(), FragmentItem::kLine);
  return (*items)[0].Size().width;
}

// The text of each line of a block that is `available_width` wide, as the
// BreakLines() of Blink's tests gives it.
std::vector<std::u16string> BreakLines(LayoutBlockFlow& block,
                                       LayoutUnit available_width) {
  const InlineNode node(&block);
  const std::u16string_view text =
      node.ItemsData(/*is_first_line=*/false).text_content;
  const ConstraintSpace space =
      ConstraintSpaceForAvailableSize(available_width);
  const LineLayoutOpportunity line_opportunity(available_width);
  ExclusionSpace exclusion_space;
  LeadingFloats leading_floats;
  LineInfo line_info;
  const InlineBreakToken* break_token = nullptr;
  std::vector<std::u16string> lines;
  do {
    LineBreaker line_breaker(node, LineBreakerMode::kContent, space,
                             line_opportunity, leading_floats, break_token,
                             /*column_spanner_path=*/nullptr, &exclusion_space);
    line_breaker.NextLine(&line_info);
    if (line_info.Results().empty()) {
      break;
    }
    std::u16string line;
    for (const InlineItemResult& result : line_info.Results()) {
      line += text.substr(result.StartOffset(), result.Length());
    }
    lines.push_back(std::move(line));
    break_token = line_info.GetBreakToken();
  } while (break_token);
  return lines;
}

// The texts of `text-combine-upright: all` go in a box of their own in
// vertical writing, and in none in horizontal writing, as Blink's InHorizontal
// and InVertical say.
TEST(LayoutTextCombineTest, ShouldBeParentOf) {
  {
    const InlineTreeForTest tree(
        u"<div style='writing-mode: vertical-rl'>"
        u"<span id=i style='text-combine-upright: all'>ab</span></div>");
    const LayoutObject& box = tree.BoxOf(u"i");
    EXPECT_FALSE(LayoutTextCombine::ShouldBeParentOf(box));
    EXPECT_TRUE(LayoutTextCombine::ShouldBeParentOf(*box.SlowFirstChild()));
  }
  for (const std::u16string_view markup : {
           u"<div><span id=i style='text-combine-upright: all'>ab</span></div>",
           u"<div style='writing-mode: vertical-rl'><span id=i>ab</span></div>",
       }) {
    SCOPED_TRACE(base::UTF16ToUTF8(markup));
    const InlineTreeForTest tree(markup);
    EXPECT_FALSE(LayoutTextCombine::ShouldBeParentOf(
        *tree.BoxOf(u"i").SlowFirstChild()));
  }
}

// The lines around such a text are not Chrome's until the text is in its box.
TEST(LayoutTextCombineTest, StandInLayoutUntilCombined) {
  for (const std::u16string_view text : {u"12", u"<br>"}) {
    SCOPED_TRACE(base::UTF16ToUTF8(text));
    const InlineTreeForTest tree(
        base::StrCat({u"<div style='writing-mode: vertical-rl'>a<span id=c "
                      u"style='text-combine-upright: all'>",
                      text, u"</span></div>"}));
    const InlineNode node(&tree.Block());
    EXPECT_TRUE(node.HasStandInLayout());
    const InlineNode combine(&CombineChildren(tree.BoxOf(u"c")));
    EXPECT_FALSE(node.HasStandInLayout());
    EXPECT_FALSE(combine.HasStandInLayout());
  }
  const InlineTreeForTest tree(
      u"<div>a<span style='text-combine-upright: all'>12</span></div>");
  EXPECT_FALSE(InlineNode(&tree.Block()).HasStandInLayout());
}

// The box is an inline block an em high and as wide as the font's line, and
// its texts are laid out across it, centered, with none of the spacing, the
// indent or the decorations of the vertical text.
TEST(LayoutTextCombineTest, Style) {
  const InlineTreeForTest tree(
      u"<div style='writing-mode: vertical-rl; font-size: 20px; "
      u"letter-spacing: 3px; word-spacing: 4px; text-indent: 5px'>"
      u"<span id=i style='text-combine-upright: all'>ab</span></div>");
  const LayoutTextCombine& combine = CombineChildren(tree.BoxOf(u"i"));
  const ComputedStyle& style = combine.Style();
  EXPECT_EQ(style.Display(), EDisplay::kInlineBlock);
  EXPECT_EQ(style.GetWritingMode(), WritingMode::kHorizontalTb);
  EXPECT_FALSE(style.HasTextCombine());
  EXPECT_EQ(style.GetTextAlign(), ETextAlign::kCenter);
  EXPECT_EQ(style.VerticalAlign(), EVerticalAlign::kMiddle);
  EXPECT_EQ(style.WordBreak(), EWordBreak::kKeepAll);
  EXPECT_TRUE(style.TextIndent() == Length::Fixed());
  EXPECT_TRUE(style.GetFontDescription().letter_spacing == Length::Fixed());
  EXPECT_TRUE(style.GetFontDescription().word_spacing == Length::Fixed());
  const Length one_em = Length::Fixed(20);
  const Length line =
      Length::Fixed(style.GetFontHeight().LineHeight().ToFloat());
  EXPECT_TRUE(style.Height() == one_em);
  EXPECT_TRUE(style.LineHeight() == one_em);
  EXPECT_TRUE(style.Width() == line);
  EXPECT_EQ(&combine.FirstChild()->Style(), &style);
}

// `font-size-adjust` changes the font that shapes the texts, but not the em
// that they go in.
TEST(LayoutTextCombineTest, AdjustedFontSize) {
  const InlineTreeForTest tree(
      u"<div style='writing-mode: vertical-rl; font-family: Consolas; "
      u"font-size: 20px; font-size-adjust: 1'>"
      u"<span id=c style='text-combine-upright: all'>ab</span></div>");
  const LayoutTextCombine& combine = CombineChildren(tree.BoxOf(u"c"));
  const ComputedStyle& style = combine.Style();
  ASSERT_TRUE(style.GetFont()->GetFont().PrimaryFont().platform_data().size() >
              30);
  EXPECT_TRUE(style.Height() == Length::Fixed(20));
  EXPECT_EQ(combine.DesiredWidth(), 20 * 1.1f);
  tree.Update();
  InlineCursor cursor;
  cursor.MoveTo(*combine.FirstChild());
  ASSERT_TRUE(cursor);
  EXPECT_EQ(cursor.Current().RectInContainerFragment().size.height,
            LayoutUnit(20));
}

// A text of `text-combine-upright: all` breaks no line: a <wbr> gives a zero
// width space, and a <br> or a kept newline a space.
TEST(LayoutTextCombineTest, ItemsBreakNoLine) {
  for (const auto& [markup, text] : {
           std::pair<std::u16string_view, std::u16string_view>{
               u"<div style='writing-mode: vertical-rl'>ab"
               u"<span id=c style='text-combine-upright: "
               u"all'>XY<wbr>Z<br>W</span>"
               u"de</div>",
               u"XY\u200BZ W"},
           {u"<div style='writing-mode: vertical-rl'>ab"
            u"<span id=c style='text-combine-upright: all; white-space: pre'>"
            u"X\nY</span>de</div>",
            u"X Y"},
           {u"<div style='writing-mode: vertical-rl'>ab"
            u"<span id=c style='text-combine-upright: all; white-space: "
            u"pre-line'>"
            u"X\nY</span>de</div>",
            u"X Y"},
       }) {
    SCOPED_TRACE(base::UTF16ToUTF8(markup));
    const InlineTreeForTest tree(markup);
    LayoutTextCombine& combine = CombineChildren(tree.BoxOf(u"c"));
    const InlineNodeData& data = InlineNode(&combine).EnsureData();
    EXPECT_EQ(data.text_content, text);
    for (size_t i = 0; i < data.items.size(); ++i) {
      EXPECT_EQ(data.items[i]->Type(), InlineItem::kText);
    }
  }
}

// A line breaks before and after the box where it would before and after its
// texts, whatever the `white-space` of the box: Blink's TextCombineCloseTag,
// TextCombineBreak, TextCombineNoBreak and TextCombineNoBreakWithSpace, and
// last a box with a space on both sides.
TEST(LayoutTextCombineTest, BreaksAsItsTexts) {
  struct Case {
    std::u16string_view content;
    // In characters.
    float width;
    std::vector<std::u16string> lines;
  };
  const Case cases[] = {
      {u"abc<span id=c style='text-combine-upright: all; white-space: pre'>"
       u"XYZ</span>def",
       3,
       {u"abc\uFFFCdef"}},
      {u"abc<span id=c style='text-combine-upright: all'>-</span>def",
       3,
       {u"abc\uFFFC", u"def"}},
      {u"abc<span id=c style='text-combine-upright: all'>XYZ</span>def",
       3,
       {u"abc\uFFFCdef"}},
      {u"abc<span id=c style='text-combine-upright: all'>X Z</span>def",
       3,
       {u"abc\uFFFCdef"}},
      {u"abc <span id=c style='text-combine-upright: all'>XY</span> de",
       4,
       {u"abc", u"\uFFFC", u"de"}},
  };
  for (const Case& test : cases) {
    SCOPED_TRACE(base::UTF16ToUTF8(test.content));
    const InlineTreeForTest tree(
        base::StrCat({u"<div style='writing-mode: vertical-lr; ", kMonospace,
                      u"'>", test.content, u"</div>"}));
    CombineChildren(tree.BoxOf(u"c"));
    tree.Update();
    EXPECT_EQ(BreakLines(tree.Block(),
                         LayoutUnit::FromFloatRound(test.width * kCharWidth)),
              test.lines);
  }
}

// Texts wider than an em and a tenth take the scale that makes them fit, where
// no narrower font fits them. Their rects are of the scale too.
TEST(LayoutTextCombineTest, ScaleX) {
  const auto tree_of = [](std::u16string_view text) {
    return base::StrCat({u"<div style='writing-mode: vertical-rl; ", kMonospace,
                         u"'><span id=c style='text-combine-upright: ",
                         u"all'>", text, u"</span></div>"});
  };
  {
    const InlineTreeForTest tree(tree_of(u"1"));
    const LayoutTextCombine& combine = CombineChildren(tree.BoxOf(u"c"));
    tree.Update();
    EXPECT_FALSE(combine.UsesScaleX());
    EXPECT_FALSE(combine.CompressedFont());
    EXPECT_EQ(combine.AdjustRectForBoundingBox(PhysicalRect(1, 2, 30, 16)),
              PhysicalRect(1, 2, 30, 16));
  }
  const InlineTreeForTest tree(tree_of(u"123"));
  const LayoutTextCombine& combine = CombineChildren(tree.BoxOf(u"c"));
  tree.Update();
  EXPECT_TRUE(combine.UsesScaleX());
  EXPECT_FALSE(combine.CompressedFont());
  const float scale = combine.DesiredWidth() / (3 * kCharWidth);
  const PhysicalRect rect =
      combine.AdjustRectForBoundingBox(PhysicalRect(0, 2, 30, 16));
  EXPECT_EQ(rect.offset.top, LayoutUnit(2));
  EXPECT_EQ(rect.size.width, LayoutUnit(LayoutUnit(30) * scale));
  EXPECT_EQ(rect.size.height, LayoutUnit(16));
}

// Texts wider than an em and a tenth take the first of the font's half-, third-
// and quarter-width glyphs that fit, and a scale of its regular ones where none
// do. A digit of Yu Gothic is 1139 of its 2048 units wide, and 1024, 682 and
// 512 in those.
TEST(LayoutTextCombineTest, CompressedFont) {
  struct Case {
    std::u16string_view text;
    fonts::FontWidthVariant width_variant;
  };
  for (const Case& test :
       {Case{u"1", fonts::FontWidthVariant::kRegularWidth},
        Case{u"12", fonts::FontWidthVariant::kHalfWidth},
        Case{u"123", fonts::FontWidthVariant::kThirdWidth},
        Case{u"1234", fonts::FontWidthVariant::kQuarterWidth},
        Case{u"12345", fonts::FontWidthVariant::kRegularWidth}}) {
    SCOPED_TRACE(base::UTF16ToUTF8(test.text));
    const InlineTreeForTest tree(base::StrCat(
        {u"<div style='writing-mode: vertical-rl; font-family: ",
         u"Yu Gothic; font-size: 64px'><span id=c style='",
         u"text-combine-upright: all'>", test.text, u"</span></div>"}));
    const LayoutTextCombine& combine = CombineChildren(tree.BoxOf(u"c"));
    tree.Update();
    if (test.width_variant == fonts::FontWidthVariant::kRegularWidth) {
      EXPECT_FALSE(combine.CompressedFont());
      EXPECT_EQ(combine.UsesScaleX(), test.text.size() > 1u);
      continue;
    }
    EXPECT_FALSE(combine.UsesScaleX());
    ASSERT_TRUE(combine.CompressedFont());
    EXPECT_TRUE(combine.CompressedFont()->description().width_variant ==
                test.width_variant);
  }
}

// The texts of the box cause no scrollable overflow, as they fit in an em by a
// narrower font or by the scale.
TEST(LayoutTextCombineTest, ScrollableOverflow) {
  const InlineTreeForTest tree(
      u"<div style='writing-mode: vertical-lr; font-family: Consolas; "
      u"font-size: 100px; line-height: 150px'>"
      u"<span id=c style='text-combine-upright: all'>abcefgh</span>X</div>");
  CombineChildren(tree.BoxOf(u"c"));
  tree.Update();
  const PhysicalBoxFragment& fragment = *tree.Block().GetPhysicalFragment(0);
  EXPECT_EQ(fragment.ScrollableOverflow(),
            PhysicalRect(PhysicalOffset(), fragment.Size()));
}

// The block's text-indent leaves the texts in the box where they are, at the
// start of its line and an em high.
TEST(LayoutTextCombineTest, WithTextIndent) {
  const InlineTreeForTest tree(
      u"<div style='writing-mode: vertical-rl; font-family: Consolas; "
      u"font-size: 20px; line-height: 30px; text-indent: 100px'>ab"
      u"<span id=c style='text-combine-upright: all'>XYZ</span>de</div>");
  const LayoutTextCombine& combine = CombineChildren(tree.BoxOf(u"c"));
  tree.Update();
  InlineCursor cursor;
  cursor.MoveTo(*combine.FirstChild());
  ASSERT_TRUE(cursor);
  const LayoutUnit width =
      WidthOf(u"<div style='font-family: Consolas; font-size: 20px'>XYZ</div>");
  EXPECT_EQ(
      cursor.Current().RectInContainerFragment(),
      PhysicalRect(PhysicalOffset(), PhysicalSize(width, LayoutUnit(20))));
}

}  // namespace
}  // namespace mitto
