// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/layout_text_combine_test.cc

#include "mitto/layout/layout_text_combine.h"

#include <stddef.h>

#include <string>
#include <string_view>
#include <utility>

#include "base/memory/scoped_refptr.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/inline/fragment_item.h"
#include "mitto/layout/inline/fragment_items.h"
#include "mitto/layout/inline/inline_cursor.h"
#include "mitto/layout/inline/inline_item.h"
#include "mitto/layout/inline/inline_node.h"
#include "mitto/layout/inline/inline_node_data.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_text.h"
#include "mitto/layout/min_max_sizes.h"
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

// The line breaks before and after the box where it would before and after
// its texts, as Blink's "fast/writing-mode/text-combine-line-break.html" says.
TEST(LayoutTextCombineTest, BreaksAsItsTexts) {
  {
    const InlineTreeForTest tree(
        u"<div style='writing-mode: vertical-rl'>ab"
        u"<span id=c style='text-combine-upright: all'>XY</span>de</div>");
    CombineChildren(tree.BoxOf(u"c"));
    const MinMaxSizes sizes = tree.ContentSizes();
    EXPECT_EQ(sizes.min_size, sizes.max_size);
  }
  {
    const InlineTreeForTest tree(
        u"<div style='writing-mode: vertical-rl'>ab "
        u"<span id=c style='text-combine-upright: all'>XY</span> de</div>");
    CombineChildren(tree.BoxOf(u"c"));
    const MinMaxSizes sizes = tree.ContentSizes();
    EXPECT_TRUE(sizes.min_size < sizes.max_size);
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
