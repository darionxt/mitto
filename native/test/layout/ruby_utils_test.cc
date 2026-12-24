// Copyright 2024 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of where ruby annotations and emphasis marks go, with Consolas
// standing in for Ahem. A line of either is as high as its font's em, so that
// the texts here are apart by whole ems. Blink also tests how far from its text
// each mark is painted, which mitto does not keep.
//
// Upstream: third_party/blink/renderer/core/layout/inline/ruby_utils_test.cc
// Upstream: third_party/blink/renderer/core/layout/inline/inline_layout_algorithm_test.cc
// Upstream: third_party/blink/renderer/core/layout/inline/fragment_item_test.cc

#include "mitto/layout/inline/ruby_utils.h"

#include <stddef.h>

#include <algorithm>
#include <string>
#include <string_view>

#include "base/check.h"
#include "base/notreached.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/css/computed_style_base_constants.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/fonts/font_height.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/inline/fragment_item.h"
#include "mitto/layout/inline/fragment_items.h"
#include "mitto/layout/inline/inline_box_state.h"
#include "mitto/layout/inline/logical_line_item.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/style/computed_style.h"
#include "mitto/test/layout/box_tree_for_test.h"
#include "mitto/test/layout/inline_tree_for_test.h"
#include "mitto/test/layout/monospace_for_test.h"
#include "mitto/test/unit_test.h"
#include "v8/include/cppgc/member.h"

namespace mitto {
namespace {

using ColumnList = HeapValueVector<cppgc::Member<LogicalRubyColumn>>;
using RubyLevel = RubyBlockPositionCalculator::RubyLevel;

LogicalRubyColumn& AddColumn(ColumnList& column_list,
                             uint32_t start_index,
                             uint32_t size,
                             RubyPosition position = RubyPosition::kOver) {
  auto* const column = bindings::MakeGarbageCollected<LogicalRubyColumn>();
  column->start_index = start_index;
  column->size = size;
  column->ruby_position = position;
  column_list.push_back(column);
  return *column;
}

const FragmentItems& ItemsOf(const InlineTreeForTest& tree) {
  const FragmentItems* const items =
      tree.Block().GetPhysicalFragment(0)->Items();
  CHECK(items);
  return *items;
}

// The first piece of the block's lines whose text is `text`.
const FragmentItem& ItemOf(const InlineTreeForTest& tree,
                           std::u16string_view text) {
  const FragmentItems& items = ItemsOf(tree);
  for (size_t i = 0; i < items.Size(); ++i) {
    if (items[i].IsText() && items[i].Text(items) == text) {
      return items[i];
    }
  }
  NOTREACHED() << base::UTF16ToUTF8(text);
}

LayoutUnit LeftOf(const InlineTreeForTest& tree, std::u16string_view text) {
  return ItemOf(tree, text).OffsetInContainerFragment().left;
}

LayoutUnit TopOf(const InlineTreeForTest& tree, std::u16string_view text) {
  return ItemOf(tree, text).OffsetInContainerFragment().top;
}

LayoutUnit HeightOf(const InlineTreeForTest& tree) {
  return tree.Block().GetPhysicalFragment(0)->Size().height;
}

// `content` in a block of text whose characters are as wide as each other.
std::u16string Monospace(std::u16string_view content,
                         std::u16string_view style = {}) {
  return base::StrCat(
      {u"<div style='", kMonospace, u"; ", style, u"'>", content, u"</div>"});
}

LayoutUnit WidthOfChars(float count) {
  return LayoutUnit(kCharWidth * count);
}

// The room that `ruby-align` leaves before the characters of `text`. It is part
// of the first one's advance, so the text's box takes it in.
LayoutUnit RoomBefore(const InlineTreeForTest& tree, std::u16string_view text) {
  const FragmentItem& item = ItemOf(tree, text);
  return item.CaretInlinePositionForOffset(text, item.StartOffset() + 1) -
         WidthOfChars(1);
}

TEST(RubyBlockPositionCalculatorTest, GroupLinesEmpty) {
  const BoxTreeForTest tree;
  RubyBlockPositionCalculator calculator;
  calculator.GroupLines(ColumnList());
  ASSERT_EQ(1u, calculator.RubyLineListForTesting().size());
  EXPECT_TRUE(calculator.RubyLineListForTesting()[0]->IsBaseLevel());
}

TEST(RubyBlockPositionCalculatorTest, GroupLinesOneAnnotationLevel) {
  const BoxTreeForTest tree;
  ColumnList column_list;
  // Two LogicalRubyColumns with no overlaps.
  AddColumn(column_list, 1, 1);
  AddColumn(column_list, 10, 3);

  RubyBlockPositionCalculator calculator;
  calculator.GroupLines(column_list);
  ASSERT_EQ(2u, calculator.RubyLineListForTesting().size());
  EXPECT_TRUE(calculator.RubyLineListForTesting()[0]->IsBaseLevel());
  EXPECT_TRUE(calculator.RubyLineListForTesting()[1]->Level() == RubyLevel{1});
}

TEST(RubyBlockPositionCalculatorTest, GroupLinesNested) {
  const BoxTreeForTest tree;
  ColumnList column_list;
  // Two nested LogicalRubyColumns.
  AddColumn(column_list, 1, 10);
  AddColumn(column_list, 3, 4);

  RubyBlockPositionCalculator calculator;
  calculator.GroupLines(column_list);
  ASSERT_EQ(3u, calculator.RubyLineListForTesting().size());
  EXPECT_TRUE(calculator.RubyLineListForTesting()[0]->IsBaseLevel());
  EXPECT_TRUE(calculator.RubyLineListForTesting()[1]->Level() == RubyLevel{1});
  EXPECT_TRUE(calculator.RubyLineListForTesting()[2]->Level() == RubyLevel{2});
}

TEST(RubyBlockPositionCalculatorTest, GroupLinesBothSides) {
  const BoxTreeForTest tree;
  ColumnList column_list;
  AddColumn(column_list, 1, 10, RubyPosition::kOver);
  // Nested in the above, but on the opposite position.
  AddColumn(column_list, 2, 3, RubyPosition::kUnder);

  // Another nested pair.
  AddColumn(column_list, 20, 10, RubyPosition::kOver);
  // Nested in the above, but on the opposite position.
  AddColumn(column_list, 22, 3, RubyPosition::kUnder);

  RubyBlockPositionCalculator calculator;
  calculator.GroupLines(column_list);
  ASSERT_EQ(3u, calculator.RubyLineListForTesting().size());
  EXPECT_TRUE(calculator.RubyLineListForTesting()[0]->IsBaseLevel());

  const auto& under_line = *calculator.RubyLineListForTesting()[1];
  EXPECT_TRUE(under_line.Level() == RubyLevel{-1});
  EXPECT_EQ(2u, under_line.ColumnListForTesting().size());

  const auto& over_line = *calculator.RubyLineListForTesting()[2];
  EXPECT_TRUE(over_line.Level() == RubyLevel{1});
  EXPECT_EQ(2u, over_line.ColumnListForTesting().size());
}

TEST(RubyBlockPositionCalculatorTest, GroupLinesAnnotationForAnnotation) {
  const BoxTreeForTest tree;
  ColumnList column_list;
  LogicalRubyColumn& column =
      AddColumn(column_list, 1, 10, RubyPosition::kOver);
  // An annotation for the above annotation line.
  AddColumn(column.RubyColumnList(), 2, 3, RubyPosition::kUnder);

  RubyBlockPositionCalculator calculator;
  calculator.GroupLines(column_list);
  ASSERT_EQ(3u, calculator.RubyLineListForTesting().size());
  EXPECT_TRUE(calculator.RubyLineListForTesting()[0]->IsBaseLevel());
  EXPECT_TRUE(calculator.RubyLineListForTesting()[1]->Level() == RubyLevel{1});
  EXPECT_TRUE(calculator.RubyLineListForTesting()[2]->Level() ==
              (RubyLevel{1, -1}));
}

TEST(RubyBlockPositionCalculatorTest, PlaceLinesTreePlacement) {
  const BoxTreeForTest tree;
  ColumnList column_list;
  LogicalRubyColumn& column = AddColumn(column_list, 0, 0);
  column.annotation_items = bindings::MakeGarbageCollected<LogicalLineItems>();
  auto* const line_items = bindings::MakeGarbageCollected<LogicalLineItems>();

  RubyBlockPositionCalculator calculator;
  calculator.GroupLines(column_list);
  calculator.PlaceLines(*line_items, FontHeight(LayoutUnit(10), LayoutUnit(4)));
  EXPECT_EQ(2u, calculator.RubyLineListForTesting().size());
}

TEST(RubyBlockPositionCalculatorTest, PlaceLinesNestedRubyWithTextEmphasis) {
  const InlineTreeForTest tree(Monospace(
      u"before <ruby><ruby>base<rt>first1<ruby>first2"
      u"<rt style='text-emphasis-position: under'>nested anno</rt></ruby></rt>"
      u"</ruby><rt style='text-emphasis-position: under'>second anno</rt>"
      u"</ruby>after",
      u"font-size: 20px; line-height: 20px; text-emphasis-style: dot"));
  tree.Update();

  const LayoutUnit base_top = TopOf(tree, u"base");
  const LayoutUnit first_top = TopOf(tree, u"first2");
  const LayoutUnit nested_top = TopOf(tree, u"nested anno");
  const LayoutUnit second_top = TopOf(tree, u"second anno");

  // A line of text is 20 pixels high here, and its marks half of that.
  constexpr LayoutUnit kTextHeight(20);
  constexpr LayoutUnit kEmphasisHeight(10);

  // The texts beside each other are on one line.
  EXPECT_EQ(TopOf(tree, u"after"), base_top);
  EXPECT_EQ(TopOf(tree, u"first1"), first_top);
  // "base" and "first1first2" are touching.
  EXPECT_EQ(base_top - first_top, kTextHeight);
  // "first1first2" and the marks under "nested anno" are touching.
  EXPECT_EQ(first_top - nested_top, kEmphasisHeight + kTextHeight);
  // The marks over "first1first2" are on top of "nested anno", those under
  // "second anno" on top of them, and "second anno" on top of those.
  EXPECT_EQ(nested_top - second_top,
            kEmphasisHeight + kEmphasisHeight + kTextHeight);
}

// The places in NarrowAnnotation, WideAnnotation, Overhang and Vertical are
// Chrome 157's, which had a web font with the numbers of this one.

// The box of a narrower annotation is as wide as its base, and its characters
// are in the middle of that or at its start.
TEST(RubyLayoutTest, NarrowAnnotation) {
  const InlineTreeForTest tree(
      Monospace(u"<ruby style='ruby-align: center'>abcd<rt>ef</rt></ruby>"
                u"<ruby style='ruby-align: start'>ghij<rt>kl</rt></ruby>"));
  tree.Update();
  EXPECT_EQ(LeftOf(tree, u"abcd"), LayoutUnit());
  EXPECT_EQ(LeftOf(tree, u"ef"), LayoutUnit());
  EXPECT_EQ(ItemOf(tree, u"ef").Size().width, WidthOfChars(4));
  EXPECT_EQ(RoomBefore(tree, u"ef"), WidthOfChars(1));
  EXPECT_EQ(LeftOf(tree, u"ghij"), WidthOfChars(4));
  EXPECT_EQ(LeftOf(tree, u"kl"), WidthOfChars(4));
  EXPECT_EQ(ItemOf(tree, u"kl").Size().width, WidthOfChars(4));
  EXPECT_EQ(RoomBefore(tree, u"kl"), LayoutUnit());

  EXPECT_EQ(TopOf(tree, u"abcd"), TopOf(tree, u"ghij"));
  EXPECT_EQ(TopOf(tree, u"abcd") - TopOf(tree, u"ef"), LayoutUnit(16));
  EXPECT_EQ(TopOf(tree, u"kl"), TopOf(tree, u"ef"));
}

// A wider one makes room for itself around its base.
TEST(RubyLayoutTest, WideAnnotation) {
  const InlineTreeForTest tree(
      Monospace(u"<ruby style='ruby-align: center'>ab<rt>cdef</rt></ruby>"
                u"<ruby style='ruby-align: start'>gh<rt>ijkl</rt></ruby>"));
  tree.Update();
  EXPECT_EQ(LeftOf(tree, u"ab"), LayoutUnit());
  EXPECT_EQ(ItemOf(tree, u"ab").Size().width, WidthOfChars(4));
  EXPECT_EQ(RoomBefore(tree, u"ab"), WidthOfChars(1));
  EXPECT_EQ(LeftOf(tree, u"cdef"), LayoutUnit());
  EXPECT_EQ(LeftOf(tree, u"gh"), WidthOfChars(4));
  EXPECT_EQ(RoomBefore(tree, u"gh"), LayoutUnit());
  EXPECT_EQ(LeftOf(tree, u"ijkl"), WidthOfChars(4));
}

// It hangs over the text beside it, by at most half of its font's size.
TEST(RubyLayoutTest, Overhang) {
  const InlineTreeForTest tree(Monospace(
      u"abc<ruby style='ruby-align: center'>de<rt>fghijk</rt></ruby>lmn"));
  tree.Update();
  constexpr LayoutUnit kOverhang(8);
  EXPECT_EQ(LeftOf(tree, u"fghijk"), WidthOfChars(3) - kOverhang);
  EXPECT_EQ(LeftOf(tree, u"de"), WidthOfChars(3) - kOverhang);
  EXPECT_EQ(RoomBefore(tree, u"de"), WidthOfChars(2));
  EXPECT_EQ(LeftOf(tree, u"lmn"), WidthOfChars(9) - kOverhang * 2);
}

TEST(RubyLayoutTest, RightToLeft) {
  const InlineTreeForTest tree(Monospace(
      u"<span dir=rtl><ruby>\u05d0\u05d1\u05d2\u05d3"
      u"<rt style='ruby-align: start'>\u05d4\u05d5</rt></ruby></span>"));
  tree.Update();
  const FragmentItem& base = ItemOf(tree, u"\u05d0\u05d1\u05d2\u05d3");
  const FragmentItem& annotation = ItemOf(tree, u"\u05d4\u05d5");
  EXPECT_EQ(base.OffsetInContainerFragment().left, LayoutUnit());
  EXPECT_EQ(
      annotation.OffsetInContainerFragment().left + annotation.Size().width,
      base.Size().width);
}

TEST(RubyLayoutTest, AnnotationUnder) {
  const InlineTreeForTest tree(
      Monospace(u"<ruby style='ruby-position: under'>ab<rt>cd</rt></ruby>"
                u"<ruby>ef<rt>gh</rt></ruby>"));
  tree.Update();
  EXPECT_EQ(TopOf(tree, u"cd") - TopOf(tree, u"ab"), LayoutUnit(16));
  EXPECT_EQ(TopOf(tree, u"ef") - TopOf(tree, u"gh"), LayoutUnit(16));
}

// In vertical-rl an annotation over the base is on the right of it.
TEST(RubyLayoutTest, Vertical) {
  for (const std::u16string_view mode : {u"vertical-rl", u"vertical-lr"}) {
    SCOPED_TRACE(mode);
    const InlineTreeForTest tree(Monospace(
        u"<ruby style='ruby-align: center'>abcd<rt>ef</rt></ruby>",
        base::StrCat({u"text-orientation: sideways; writing-mode: ", mode})));
    tree.Update();
    EXPECT_EQ(LeftOf(tree, u"ef") - LeftOf(tree, u"abcd"), LayoutUnit(16));
    EXPECT_EQ(TopOf(tree, u"ef"), TopOf(tree, u"abcd"));
    EXPECT_EQ(RoomBefore(tree, u"ef"), WidthOfChars(1));
  }
}

// A line with no room over its text goes down by what its annotations lack, and
// one with room takes them in its own height.
TEST(RubyLayoutTest, RoomForTheAnnotation) {
  constexpr std::u16string_view kRuby = u"<ruby>ab<rt>cd</rt></ruby>";
  const InlineTreeForTest low(Monospace(kRuby, u"line-height: 16px"));
  low.Update();
  EXPECT_TRUE(HeightOf(low) > LayoutUnit(16));
  // The line itself is no higher.
  EXPECT_EQ(ItemsOf(low)[0].Size().height, LayoutUnit(16));
  EXPECT_EQ(ItemsOf(low)[0].OffsetInContainerFragment().top,
            HeightOf(low) - LayoutUnit(16));

  const InlineTreeForTest high(Monospace(kRuby, u"line-height: 60px"));
  high.Update();
  EXPECT_EQ(HeightOf(high), LayoutUnit(60));
  EXPECT_EQ(ItemsOf(high)[0].OffsetInContainerFragment().top, LayoutUnit());
}

// The room under a line is there for the annotations of the next one.
TEST(RubyLayoutTest, RoomOfTheLineBefore) {
  const auto top_of_second = [](std::u16string_view first_style) {
    const InlineTreeForTest tree(
        Monospace(base::StrCat({u"<span style='", first_style,
                                u"'>a</span><br><ruby>b<rt>c</rt></ruby>"}),
                  u"line-height: 16px"));
    tree.Update();
    return TopOf(tree, u"b") - TopOf(tree, u"a");
  };
  EXPECT_TRUE(top_of_second(u"line-height: 16px") > LayoutUnit(16));
  // Half of the 44 pixels that the first line adds to its text are under it.
  EXPECT_EQ(top_of_second(u"line-height: 60px"), LayoutUnit(16 + 22));
}

TEST(RubyLayoutTest, TextEmphasis) {
  constexpr std::u16string_view kLine = u"line-height: 16px";
  constexpr std::u16string_view kMarks =
      u"line-height: 16px; text-emphasis-style: dot";
  const InlineTreeForTest plain(Monospace(u"Hello", kLine));
  plain.Update();
  EXPECT_EQ(HeightOf(plain), LayoutUnit(16));

  // The line stays as high as its line-height says, and the block has room for
  // the marks.
  const InlineTreeForTest over(Monospace(u"Hello", kMarks));
  over.Update();
  EXPECT_EQ(ItemsOf(over)[0].Size().height, LayoutUnit(16));
  EXPECT_TRUE(HeightOf(over) > LayoutUnit(16));
  EXPECT_TRUE(ItemsOf(over)[0].OffsetInContainerFragment().top > LayoutUnit());

  const InlineTreeForTest under(Monospace(
      u"Hello", base::StrCat({kMarks, u"; text-emphasis-position: under"})));
  under.Update();
  EXPECT_EQ(ItemsOf(under)[0].Size().height, LayoutUnit(16));
  EXPECT_TRUE(HeightOf(under) > LayoutUnit(16));
  EXPECT_EQ(ItemsOf(under)[0].OffsetInContainerFragment().top, LayoutUnit());
}

// As Blink's RubyTextEmphasisHeight, whose Ahem makes marks and annotations as
// high as each other: a line is as high as the higher of them needs.
TEST(RubyLayoutTest, RubyBesideTextEmphasis) {
  constexpr std::u16string_view kRuby =
      u"<ruby>ruby<rt style='font-size: 8px'>x</rt></ruby>";
  constexpr std::u16string_view kMarks =
      u"<span style='text-emphasis-style: dot'>emp</span>";
  const auto height = [](std::u16string_view content) {
    const InlineTreeForTest tree(Monospace(content, u"line-height: 16px"));
    tree.Update();
    return HeightOf(tree);
  };
  EXPECT_EQ(height(base::StrCat({kRuby, kMarks})),
            std::max(height(kRuby), height(kMarks)));
}

// The line of an annotation is an item after those of its base's line.
TEST(FragmentItemTest, IsRubyAnnotationLine) {
  const InlineTreeForTest tree(u"<div><ruby>base<rt>anno</rt></ruby></div>");
  tree.Update();
  const FragmentItems& items = ItemsOf(tree);
  ASSERT_TRUE(items.Size() > 1u);
  EXPECT_EQ(items[0].Type(), FragmentItem::kLine);
  EXPECT_FALSE(items[0].IsRubyAnnotationLine());
  EXPECT_EQ(items[0].DescendantsCount(), items.Size());

  size_t annotation_lines = 0;
  for (size_t i = 1; i < items.Size(); ++i) {
    if (!items[i].IsRubyAnnotationLine()) {
      continue;
    }
    ++annotation_lines;
    EXPECT_EQ(items[i].Type(), FragmentItem::kLine);
    EXPECT_FALSE(items[i].LineBoxFragment());
    EXPECT_FALSE(items[i].GetInlineBreakToken());
    // Its last item is the end of the line's.
    EXPECT_EQ(i + items[i].DescendantsCount(), items.Size());
  }
  EXPECT_EQ(annotation_lines, 1u);
}

}  // namespace
}  // namespace mitto
