// Copyright 2017 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Blink's tests of how the line breaker breaks ruby, whose bases and
// annotations it breaks as lines of their own. Those of plain text are in
// inline_layout_algorithm_test.cc.
//
// Upstream: third_party/blink/renderer/core/layout/inline/line_breaker_test.cc
// Upstream: third_party/blink/renderer/core/layout/inline/inline_node_test.cc
// Upstream: third_party/blink/renderer/core/layout/inline/inline_layout_algorithm_test.cc

#include "mitto/layout/inline/line_breaker.h"

#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/exclusions/exclusion_space.h"
#include "mitto/layout/exclusions/line_layout_opportunity.h"
#include "mitto/layout/inline/inline_item.h"
#include "mitto/layout/inline/inline_item_result.h"
#include "mitto/layout/inline/inline_item_result_ruby_column.h"
#include "mitto/layout/inline/inline_node.h"
#include "mitto/layout/inline/leading_floats.h"
#include "mitto/layout/inline/line_info.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/test/layout/inline_tree_for_test.h"
#include "mitto/test/layout/monospace_for_test.h"
#include "mitto/test/unit_test.h"

namespace mitto {
namespace {

// Breaks the first line of the block, `width` wide.
void BreakFirstLine(const InlineTreeForTest& tree,
                    LayoutUnit width,
                    LineInfo* line_info) {
  tree.Update();
  ExclusionSpace exclusion_space;
  LeadingFloats leading_floats;
  const ConstraintSpace space = ConstraintSpaceForAvailableSize(width);
  LineBreaker line_breaker(InlineNode(&tree.Block()), LineBreakerMode::kContent,
                           space, LineLayoutOpportunity(width), leading_floats,
                           /*break_token=*/nullptr,
                           /*column_spanner_path=*/nullptr, &exclusion_space);
  line_breaker.NextLine(line_info);
}

// We have a crash with content wider than LayoutUnit::Max() in a ruby.
// crbug.com/338437458
TEST(LineBreakerTest, WideContentInRuby) {
  const InlineTreeForTest tree(
      u"<div style='white-space: nowrap'>"
      u"<ruby><span style='display: inline-block; width: 109162843px; "
      u"margin-right: 1000px'></span><span style='display: inline-block'>a"
      u"</span><rt>a</rt></ruby></div>");
  LineInfo line_info;
  BreakFirstLine(tree, LayoutUnit::Max(), &line_info);
  ASSERT_TRUE(line_info.Results().size() >= 2u);
  ASSERT_TRUE(line_info.Results()[1].IsRubyColumn());
  // The base result should contain both boxes.
  const InlineItemResults& base_results =
      line_info.Results()[1].ruby_column->base_line.Results();
  ASSERT_TRUE(base_results.size() >= 3u);
  EXPECT_EQ(InlineItem::kAtomicInline, base_results[1].item->Type());
  EXPECT_EQ(InlineItem::kAtomicInline, base_results[2].item->Type());
}

TEST(LineBreakerTest, SetInputRange) {
  const InlineTreeForTest tree(u"<div>before<span>content</span>after</div>");
  tree.Update();
  ExclusionSpace exclusion_space;
  LeadingFloats leading_floats;
  const ConstraintSpace space =
      ConstraintSpaceForAvailableSize(LayoutUnit::Max());
  LineBreaker line_breaker(InlineNode(&tree.Block()), LineBreakerMode::kContent,
                           space, LineLayoutOpportunity(LayoutUnit::Max()),
                           leading_floats, /*break_token=*/nullptr,
                           /*column_spanner_path=*/nullptr, &exclusion_space);
  // <span> to just after </span>.
  line_breaker.SetInputRange({1, 6}, 4, LineBreaker::WhitespaceState::kLeading,
                             nullptr);
  LineInfo line_info;
  line_breaker.NextLine(&line_info);
  // The result should contain only <span>...</span>.
  ASSERT_EQ(3u, line_info.Results().size());
  EXPECT_EQ(InlineItem::kOpenTag, line_info.Results()[0].item->Type());
  EXPECT_EQ(InlineItem::kText, line_info.Results()[1].item->Type());
  EXPECT_EQ(InlineItem::kCloseTag, line_info.Results()[2].item->Type());
}

// crbug.com/338350369 Floats should not update available_width_ for
// sub-LineBreakers.
TEST(LineBreakerTest, CreateSubLineInfoAvailableWidth) {
  const InlineTreeForTest tree(
      u"<div style='font-size: 40px'><ruby style='white-space: nowrap'><b>"
      u"foo bar foo bar foo bar foo bar foo bar "
      u"foo bar foo bar foo bar foo bar foo bar "
      u"<span style='float: left'>f</span></b> <rt>annotation</rt></ruby>"
      u"</div>");
  LineInfo line_info;
  BreakFirstLine(tree, LayoutUnit(30), &line_info);
  // The line should contain the whole text.
  ASSERT_TRUE(line_info.Results().size() >= 2u);
  ASSERT_TRUE(line_info.Results()[1].IsRubyColumn());
  EXPECT_TRUE(line_info.Results()[1].ruby_column->base_line.EndTextOffset() >=
              79u);
}

// Blocks that crashed Blink as their widths were computed, or their lines
// broken. These tests pass if no CHECK fails.
TEST(LineBreakerTest, NoCrash) {
  const std::u16string long_word(80, u'A');
  for (const std::u16string& markup : {
           // RewindRubyColumn: crbug.com/1091359
           base::StrCat({u"<div><b style='overflow-wrap: break-word'>a "
                         u"<ruby dir=rtl> <rt> B ",
                         long_word,
                         u" <span style='display: inline-block'></span> <b> "
                         u"</b></rt></ruby> </b></div>"}),
           // GetOverhangCrash: crbug.com/1214232
           std::u16string(
               u"<div style='margin-right: -7%'><ruby style='margin-right: "
               u"-7%'><rb style='float: right; margin-right: -7%'>C c </rb>"
               u"<rt style='margin: 274877907056px'></rt></ruby></div>"),
           // OverflowingContinuationRuby: crbug.com/341142174
           base::StrCat({u"<div style='width: 1px'><ruby><q> AxBxC AxBxC </q> "
                         u"<rt>C b C ",
                         long_word, u" </rt></ruby></div>"}),
           // OverflowingContinuationRuby2: crbug.com/342027571
           base::StrCat(
               {u"<div style='writing-mode: vertical-rl; "
                u"overflow-wrap: break-word; font-size: 12px'><ruby>)S <rb "
                u"dir=rtl style='margin-bottom: -72px'>"
                u"<span style='display: inline-block'></span></rb> <rt>x ",
                std::u16string_view(long_word).substr(0, 39),
                u" </rt></ruby></div>"}),
           // MinMaxWithAtomicInlineInRuby
           std::u16string(
               u"<div><ruby><span style='display: inline-block'></span><rt>"
               u"</rt></ruby></div>"),
           // RemoveTrailingCollapsibleSpace: crbug.com/342801061
           base::StrCat(
               {u"<div style='font-size: 20px; word-spacing: 51399980px'>"
                u"<ruby dir=rtl> ",
                long_word, u" AxBxC <rt dir=ltr>a AxBxC</rt></ruby> </div>"}),
           // MinMaxWithEmptyRubyBase: crbug.com/350122891
           std::u16string(u"<div><ruby><rt><wbr>++P}A[X9e+52FuYyMsuADbOcYXMu73c"
                          u"i73uDMfYQsD</rt></ruby></div>"),
           // InlineNodeTest.NestedRubyMinMaxCrash: crbug.com/437612643
           std::u16string(
               u"<div>foo <ruby><ruby><span style='display: inline-block'>ib"
               u"</span><rt>test</rt></ruby> <rt>test</rt></ruby>bar</div>"),
           // InlineLayoutAlgorithmTest.BoxFragmentInRubyCrash:
           // crbug.com/341126037
           std::u16string(
               u"<div><ruby> <span style='display: inline-block'></span> "
               u"<span dir=rtl> </span> foo <rt> "
               u"<span style='display: "
               u"inline-block'></span></rt></ruby></div>"),
       }) {
    SCOPED_TRACE(markup);
    const InlineTreeForTest tree(markup);
    tree.ContentSizes();
    tree.Update();
  }
}

// A base that is too wide for the line breaks where its text may, and its
// annotation with it: the rest of both comes on the next line.
TEST(LineBreakerTest, BreaksInsideRuby) {
  const InlineTreeForTest tree(
      base::StrCat({u"<div style='", kMonospace, u"; width: ", Chars(5),
                    u"'><ruby>aa bb cc dd<rt>1 2 3 4</rt></ruby></div>"}));
  LineInfo line_info;
  BreakFirstLine(tree, LayoutUnit(kCharWidth * 5), &line_info);
  ASSERT_TRUE(line_info.Results().size() >= 2u);
  ASSERT_TRUE(line_info.Results()[1].IsRubyColumn());
  const InlineItemResultRubyColumn& column =
      *line_info.Results()[1].ruby_column;
  // "aa bb " after the character that opens the column.
  EXPECT_EQ(column.base_line.EndTextOffset(), 7u);
  EXPECT_EQ(line_info.Results()[1].inline_size, LayoutUnit(kCharWidth * 5));
  // The annotation takes its share of the line: "1 2" of "1 2 3 4".
  ASSERT_EQ(column.annotation_line_list.size(), 1u);
  EXPECT_EQ(column.annotation_line_list[0].Width(), LayoutUnit(kCharWidth * 3));
  EXPECT_FALSE(line_info.IsLastLine());
}

// A ruby that may not break stays whole, as wide as it is.
TEST(LineBreakerTest, KeepsRubyWhole) {
  const InlineTreeForTest tree(
      base::StrCat({u"<div style='", kMonospace, u"; width: ", Chars(5),
                    u"'><ruby style='white-space: nowrap'>aa bb cc dd"
                    u"<rt>1 2 3 4</rt></ruby></div>"}));
  LineInfo line_info;
  BreakFirstLine(tree, LayoutUnit(kCharWidth * 5), &line_info);
  ASSERT_TRUE(line_info.Results().size() >= 2u);
  ASSERT_TRUE(line_info.Results()[1].IsRubyColumn());
  EXPECT_EQ(line_info.Results()[1].inline_size, LayoutUnit(kCharWidth * 11));
  EXPECT_TRUE(line_info.IsLastLine());
}

}  // namespace
}  // namespace mitto
