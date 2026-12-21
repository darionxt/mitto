// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of how `text-wrap: pretty` and `balance` score where the lines of
// a block break, with Consolas standing in for Ahem. Blink also tests the use
// counters of `pretty` and `balance`, which mitto has none of.
//
// Upstream: third_party/blink/renderer/core/layout/inline/score_line_breaker_test.cc

#include "mitto/layout/inline/score_line_breaker.h"

#include <math.h>

#include <string>
#include <string_view>
#include <vector>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/exclusions/exclusion_space.h"
#include "mitto/layout/inline/fragment_item.h"
#include "mitto/layout/inline/inline_break_token.h"
#include "mitto/layout/inline/inline_cursor.h"
#include "mitto/layout/inline/inline_node.h"
#include "mitto/layout/inline/inline_node_data.h"
#include "mitto/layout/inline/leading_floats.h"
#include "mitto/layout/inline/line_break_point.h"
#include "mitto/layout/inline/line_info.h"
#include "mitto/layout/inline/line_info_list.h"
#include "mitto/layout/inline/line_widths.h"
#include "mitto/layout/inline/score_line_break_context.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/style/computed_style.h"
#include "mitto/test/layout/inline_tree_for_test.h"
#include "mitto/test/layout/monospace_for_test.h"
#include "mitto/test/unit_test.h"

namespace mitto {
namespace {

void TestLinesAreContiguous(const LineInfoList& line_info_list) {
  for (uint32_t i = 1; i < line_info_list.Size(); ++i) {
    EXPECT_EQ(line_info_list[i].Start(),
              line_info_list[i - 1].GetBreakToken()->Start());
  }
}

void RunUntilSuspended(ScoreLineBreaker& breaker,
                       ScoreLineBreakContext& context) {
  LineInfoList& line_info_list = context.GetLineInfoList();
  line_info_list.Clear();
  LineBreakPoints& break_points = context.GetLineBreakPoints();
  break_points.clear();
  context.DidCreateLine(/*is_end_paragraph=*/true);
  LeadingFloats empty_leading_floats;
  for (;;) {
    breaker.OptimalBreakPoints(empty_leading_floats, context);
    if (!context.IsActive() || !breaker.BreakToken() ||
        line_info_list.IsEmpty()) {
      break;
    }

    // Consume the first line in `line_info_list`.
    const LineInfo& line_info = line_info_list.Front();
    const bool is_end_paragraph = line_info.IsEndParagraph();
    line_info_list.RemoveFront();
    context.DidCreateLine(is_end_paragraph);
  }
}

std::vector<float> ComputeScores(const InlineTreeForTest& tree) {
  const InlineNode node(&tree.Block());
  const LayoutUnit width = FragmentWidth(tree.Block());
  const ConstraintSpace space = ConstraintSpaceForAvailableSize(width);
  const LineWidths line_widths(width);
  const InlineBreakToken* break_token = nullptr;
  ExclusionSpace exclusion_space;
  ScoreLineBreaker optimizer(node, space, line_widths, break_token,
                             &exclusion_space);
  std::vector<float> scores;
  optimizer.SetScoresOutForTesting(&scores);
  LeadingFloats empty_leading_floats;
  ScoreLineBreakContextOf<kMaxLinesForOptimal> context;
  optimizer.OptimalBreakPoints(empty_leading_floats, context);
  return scores;
}

// The block of Blink's tests, ten characters wide, around `html`.
std::u16string Target(std::u16string_view html,
                      std::u16string_view style = {}) {
  return base::StrCat({u"<div style='", kMonospace, u"; width: ", Chars(10),
                       u"; ", style, u"'>", html, u"</div>"});
}

TEST(ScoreLineBreakerTest, LastLines) {
  const InlineTreeForTest tree(
      Target(u" 1234 67 90 234 67 901 34 678 012 456 89 123 567 901 34"
             u" 678 012 45 "));
  tree.Update();
  const InlineNode node(&tree.Block());
  const LayoutUnit width = FragmentWidth(tree.Block());
  const ConstraintSpace space = ConstraintSpaceForAvailableSize(width);
  const LineWidths line_widths(width);
  ScoreLineBreakContextOf<kMaxLinesForOptimal> context;
  LineInfoList& line_info_list = context.GetLineInfoList();
  const InlineBreakToken* break_token = nullptr;
  ExclusionSpace exclusion_space;
  ScoreLineBreaker optimizer(node, space, line_widths, break_token,
                             &exclusion_space);

  // Run the optimizer from the beginning of the `target`. This should cache
  // `optimizer.MaxLines()` lines.
  LeadingFloats empty_leading_floats;
  optimizer.OptimalBreakPoints(empty_leading_floats, context);
  EXPECT_EQ(line_info_list.Size(), optimizer.MaxLines());
  TestLinesAreContiguous(line_info_list);

  // Then continue until `ScoreLineBreaker` consumes all lines in the block.
  uint32_t count = 0;
  for (; context.IsActive(); ++count) {
    // Consume the first line in `line_info_list`.
    bool is_cached = false;
    const LineInfo& line_info0 = line_info_list.Get(break_token, is_cached);
    EXPECT_TRUE(is_cached);
    EXPECT_EQ(line_info_list.Size(), optimizer.MaxLines() - 1);
    break_token = line_info0.GetBreakToken();
    // Running again should cache one more line.
    optimizer.OptimalBreakPoints(empty_leading_floats, context);
    EXPECT_EQ(line_info_list.Size(), optimizer.MaxLines());
    TestLinesAreContiguous(line_info_list);
  }
  // All is done. The `BreakToken` should be null, and there should be 6 lines.
  EXPECT_FALSE(line_info_list.Back().GetBreakToken());
  constexpr uint32_t target_num_lines = 6;
  EXPECT_EQ(count, target_num_lines - optimizer.MaxLines());
}

TEST(ScoreLineBreakerTest, BalanceMaxLinesExceeded) {
  std::u16string html;
  for (int i = 0; i < 5; ++i) {
    html += u" 123 56 89 123 56 89";
  }
  html += u" X ";
  const InlineTreeForTest tree(Target(html, u"text-wrap: balance"));
  tree.Update();
  InlineCursor cursor(tree.Block());
  cursor.MoveToLastLine();
  cursor.MoveToNext();
  // Neither `balance` nor `pretty` should be applied.
  ASSERT_TRUE(cursor.IsNotNull());
  EXPECT_EQ(cursor.CurrentItem()->Type(), FragmentItem::kText);
  EXPECT_EQ(cursor.CurrentItem()->TextLength(), 1u);
}

TEST(ScoreLineBreakerTest, BlockInInlineBeforeAfter) {
  for (int test_index = 0; test_index < 4; ++test_index) {
    SCOPED_TRACE(base::NumberToString(test_index));
    const bool has_before = test_index & 1;
    const bool has_after = test_index & 2;
    const InlineTreeForTest tree(Target(base::StrCat(
        {u"<span>",
         has_before ? u"Before 89 1234 6789 1234 6789 1234 6789 12" : u"",
         u"<div> Inside 89 1234 6789 1234 6789 1234 6789 12 </div>",
         has_after ? u"After 789 1234 6789 1234 6789 1234 6789 12" : u"",
         u"</span> "})));
    tree.Update();
    const InlineNode node(&tree.Block());
    const LayoutUnit width = FragmentWidth(tree.Block());
    const ConstraintSpace space = ConstraintSpaceForAvailableSize(width);
    const LineWidths line_widths(width);
    ScoreLineBreakContextOf<kMaxLinesForOptimal> context;
    LineInfoList& line_info_list = context.GetLineInfoList();
    LineBreakPoints& break_points = context.GetLineBreakPoints();
    ExclusionSpace exclusion_space;
    ScoreLineBreaker optimizer(node, space, line_widths,
                               /*break_token=*/nullptr, &exclusion_space);
    // The `ScoreLineBreaker` should suspend at before the block-in-inline.
    RunUntilSuspended(optimizer, context);
    if (has_before) {
      // The content before the block-in-inline should be optimized.
      EXPECT_NE(break_points.size(), 0u);
    } else {
      // The content before the block-in-inline is just a `<span>`.
      EXPECT_EQ(break_points.size(), 0u);
      EXPECT_EQ(line_info_list.Size(), 1u);
      EXPECT_TRUE(line_info_list[0].HasForcedBreak());
    }

    // Then the block-in-inline comes. Since it's like an atomic inline, it's
    // not optimized.
    RunUntilSuspended(optimizer, context);
    EXPECT_EQ(break_points.size(), 0u);
    EXPECT_EQ(line_info_list.Size(), 1u);
    EXPECT_TRUE(line_info_list[0].IsBlockInInline());
    EXPECT_TRUE(line_info_list[0].HasForcedBreak());

    // Then the content after the block-in-inline.
    RunUntilSuspended(optimizer, context);
    if (has_after) {
      EXPECT_NE(break_points.size(), 0u);
    } else {
      EXPECT_EQ(break_points.size(), 0u);
      EXPECT_EQ(line_info_list.Size(), 1u);
    }
  }
}

TEST(ScoreLineBreakerTest, ForcedBreak) {
  const InlineTreeForTest tree(
      Target(u" 1234 6789 12<br> 1234 6789 1234 6789 12 "));
  tree.Update();
  const InlineNode node(&tree.Block());
  const LayoutUnit width = FragmentWidth(tree.Block());
  const ConstraintSpace space = ConstraintSpaceForAvailableSize(width);
  const LineWidths line_widths(width);
  ScoreLineBreakContextOf<kMaxLinesForOptimal> context;
  LineInfoList& line_info_list = context.GetLineInfoList();
  LineBreakPoints& break_points = context.GetLineBreakPoints();
  const InlineBreakToken* break_token = nullptr;
  ExclusionSpace exclusion_space;
  ScoreLineBreaker optimizer(node, space, line_widths, break_token,
                             &exclusion_space);

  // Run the optimizer from the beginning of the `target`. This should stop at
  // `<br>` so that paragraphs separated by forced breaks are optimized
  // separately.
  //
  // Since the paragraphs has only 2 break candidates, it should return two
  // `LineInfo` without the optimization.
  LeadingFloats empty_leading_floats;
  optimizer.OptimalBreakPoints(empty_leading_floats, context);
  EXPECT_EQ(break_points.size(), 0u);
  EXPECT_EQ(line_info_list.Size(), 2u);

  // Pretend all the lines are consumed.
  EXPECT_TRUE(optimizer.BreakToken());
  line_info_list.Clear();
  context.DidCreateLine(/*is_end_paragraph=*/true);

  // Run the optimizer again to continue. This should run up to the end of
  // `target`. It has 4 break candidates so the optimization should apply.
  optimizer.OptimalBreakPoints(empty_leading_floats, context);
  EXPECT_EQ(break_points.size(), 3u);
  // `line_info_list` should be partially cleared, only after break points were
  // different.
  EXPECT_NE(line_info_list.Size(), 3u);
}

TEST(ScoreLineBreakerTest, DisabledByLineBreaker) {
  struct DisabledByLineBreakerData {
    bool disabled;
    std::u16string_view style;
    std::u16string_view html;
  };
  const DisabledByLineBreakerData disabled_by_line_breaker_data[] = {
      // Normal, should not be disabled.
      {false, u"", u" 0123 5678 1234 6789 234 67890 45 "},
      // Overflowing lines should disable.
      {true, u"", u" 0123 5678 123456789012 23 567 90 45 "},
      // `overflow-wrap` should be ok, except...
      {false, u"overflow-wrap: anywhere",
       u" 0123 5678 1234 6789 23 567 90 45 "},
      {false, u"overflow-wrap: break-word",
       u" 0123 5678 1234 6789 23 567 90 45 "},
      // ...when there're overflows.
      {true, u"overflow-wrap: anywhere",
       u" 0123 5678 123456789012 23 567 90 45 "},
      {true, u"overflow-wrap: break-word",
       u" 0123 5678 123456789012 23 567 90 45 "},
      // `break-sapces` is not supported.
      {true, u"white-space: break-spaces", u"0123 5678 1234 6789 23 567 90 45"},
      // `box-decoration-break: clone` is not supported.
      {true, u"",
       u" 0123 5678 1234 6789 23 <span style='box-decoration-break: clone'>"
       u"567</span> 90 45 "},
  };
  for (const DisabledByLineBreakerData& data : disabled_by_line_breaker_data) {
    SCOPED_TRACE(base::StrCat({data.style, u" ", data.html}));
    const InlineTreeForTest tree(
        Target(data.html, base::StrCat({u"text-wrap: pretty; ", data.style})));
    tree.Update();
    const InlineNode node(&tree.Block());
    const LayoutUnit width = FragmentWidth(tree.Block());
    const ConstraintSpace space = ConstraintSpaceForAvailableSize(width);
    const LineWidths line_widths(width);
    ScoreLineBreakContextOf<kMaxLinesForOptimal> context;
    const InlineBreakToken* break_token = nullptr;
    ExclusionSpace exclusion_space;
    ScoreLineBreaker optimizer(node, space, line_widths, break_token,
                               &exclusion_space);
    LeadingFloats empty_leading_floats;
    optimizer.OptimalBreakPoints(empty_leading_floats, context);
    EXPECT_FALSE(context.IsActive());
    if (data.disabled) {
      EXPECT_EQ(context.GetLineBreakPoints().size(), 0u);
    } else {
      EXPECT_NE(context.GetLineBreakPoints().size(), 0u);
    }
  }
}

// Test when `InlineLayoutAlgorithm::Layout` runs `LineBreaker` twice for
// the same line, to retry line breaking due to float placements.
TEST(ScoreLineBreakerTest, FloatRetry) {
  constexpr std::u16string_view kFloat =
      u"<div style='float: right; width: 50px; height: 50px'></div>";
  const InlineTreeForTest tree(base::StrCat(
      {u"<div style='font-size: 16px; text-wrap: pretty; width: 110px'>",
       kFloat, u" Blah. ", kFloat, u" Blah blah blah. </div>"}));
  tree.Update();
  // Test pass if it doesn't crash.
}

TEST(ScoreLineBreakerTest, Ruby) {
  const InlineTreeForTest tree(
      u"<div style='font-size: 16px; text-wrap: balance; width: 110px'>"
      u"<ruby>ruby<ruby> </ruby></ruby></div>");
  tree.Update();
  const InlineNodeData* inline_node_data = tree.Block().GetInlineNodeData();
  ASSERT_TRUE(inline_node_data);
  EXPECT_TRUE(inline_node_data->is_score_line_break_disabled);
}

// Blink zooms the page; here the block and its font are twice as large.
TEST(ScoreLineBreakerTest, Zoom) {
  constexpr std::u16string_view kText =
      u" 012 45 789 012 45 789 012 45 789 012 ";
  const InlineTreeForTest target(Target(kText));
  target.Update();
  const std::vector<float> scores = ComputeScores(target);

  constexpr float zoom = 2;
  const InlineTreeForTest zoomed(
      base::StrCat({u"<div style='", kMonospace, u"; font-size: 32px; width: ",
                    Chars(10 * zoom), u"'>", kText, u"</div>"}));
  ComputedStyleBuilder builder(zoomed.Block().Style());
  EXPECT_TRUE(builder.SetEffectiveZoom(zoom));
  zoomed.Block().SetStyle(builder.BuildStyle());
  zoomed.Update();
  const std::vector<float> scores2 = ComputeScores(zoomed);

  // The scores should be the same even when `EffectiveZoom()` are different.
  EXPECT_EQ(scores.size(), scores2.size());
  for (uint32_t i = 0; i < scores.size() && i < scores2.size(); ++i) {
    const float zoomed_score = scores[i] * zoom;
    if (fabs(zoomed_score - scores2[i]) < 3) {
      continue;  // Ignore floating point errors.
    }
    EXPECT_EQ(zoomed_score, scores2[i]) << i;
  }
}

TEST(ScoreLineBreakerTest, LineCountMismatchFallback) {
  // Construct a case where the optimal layout might prefer a different line
  // count than the greedy layout.
  const InlineTreeForTest tree(
      Target(u" 123 567\u00AD90 123 567 90 123\u00AD56 890 12 45 7890 ",
             u"text-align: justify; text-wrap: pretty"));
  tree.Update();
  const InlineNode node(&tree.Block());
  const LayoutUnit width = FragmentWidth(tree.Block());
  const ConstraintSpace space = ConstraintSpaceForAvailableSize(width);
  const LineWidths line_widths(width);
  ScoreLineBreakContextOf<kMaxLinesForOptimal> context;
  const InlineBreakToken* break_token = nullptr;
  ExclusionSpace exclusion_space;
  ScoreLineBreaker optimizer(node, space, line_widths, break_token,
                             &exclusion_space);
  LeadingFloats empty_leading_floats;
  optimizer.OptimalBreakPoints(empty_leading_floats, context);

  // If a mismatch was detected, it should have safely fallen back to greedy,
  // leaving the break points empty. If it succeeded, the sizes must match.
  if (!context.GetLineBreakPoints().empty()) {
    EXPECT_EQ(context.GetLineInfoList().Size(),
              context.GetLineBreakPoints().size());
  }
}

}  // namespace
}  // namespace mitto
