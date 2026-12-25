// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of where a block's text may break for the score line breaker, and
// how wide the text is up to each place, with Consolas standing in for Ahem.
//
// Upstream: third_party/blink/renderer/core/layout/inline/line_break_candidate_test.cc

#include "mitto/layout/inline/line_break_candidate.h"

#include <initializer_list>
#include <sstream>
#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/exclusions/exclusion_space.h"
#include "mitto/layout/exclusions/line_layout_opportunity.h"
#include "mitto/layout/inline/inline_break_token.h"
#include "mitto/layout/inline/inline_item.h"
#include "mitto/layout/inline/inline_node.h"
#include "mitto/layout/inline/inline_node_data.h"
#include "mitto/layout/inline/leading_floats.h"
#include "mitto/layout/inline/line_breaker.h"
#include "mitto/layout/inline/line_info.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/test/layout/inline_tree_for_test.h"
#include "mitto/test/layout/monospace_for_test.h"
#include "mitto/test/unit_test.h"

namespace mitto {
namespace {

// Blink's widths of Ahem, ten pixels for each character, are written here as
// characters of Consolas.
constexpr float w = kCharWidth;

bool ComputeCandidates(const InlineNode& node,
                       LayoutUnit available_width,
                       LineBreakCandidates& candidates) {
  const ConstraintSpace space =
      ConstraintSpaceForAvailableSize(available_width);
  ExclusionSpace exclusion_space;
  LeadingFloats leading_floats;
  const LineLayoutOpportunity line_opportunity(available_width);
  const InlineBreakToken* break_token = nullptr;
  LineInfo line_info;
  LineBreakCandidateContext context(candidates);
  bool is_first = true;
  do {
    LineBreaker line_breaker(node, LineBreakerMode::kContent, space,
                             line_opportunity, leading_floats, break_token,
                             /*column_spanner_path=*/nullptr, &exclusion_space);
    line_breaker.NextLine(&line_info);
    if (is_first) {
      context.EnsureFirstSentinel(line_info);
      is_first = false;
    }
    if (!context.AppendLine(line_info, line_breaker)) {
      return false;
    }
    break_token = line_info.GetBreakToken();
  } while (break_token);
  context.EnsureLastSentinel(line_info);
  return true;
}

// The candidates, one to a line, with all a float's digits.
std::string Dump(const LineBreakCandidates& candidates) {
  std::ostringstream stream;
  stream.precision(9);
  for (const LineBreakCandidate& candidate : candidates) {
    stream << candidate << "\n";
  }
  return stream.str();
}

// Checks the candidates of the block's text at each width, in characters, as
// Blink's tests do at theirs.
void ExpectCandidates(std::u16string_view markup,
                      std::initializer_list<float> widths,
                      const LineBreakCandidates& expected) {
  const InlineTreeForTest tree(markup);
  tree.Update();
  const InlineNode node(&tree.Block());
  for (const float width : widths) {
    SCOPED_TRACE(base::StrCat({"Width=", base::NumberToString(width)}));
    LineBreakCandidates candidates;
    EXPECT_TRUE(ComputeCandidates(node, LayoutUnit::FromFloatRound(width * w),
                                  candidates));
    EXPECT_EQ(Dump(candidates), Dump(expected));
  }
}

// The block of Blink's tests, around `html`. Chrome makes no box for white
// space at the start of a block, after a `<br>` or after text that ends in
// white space, and the test tree makes one for all text, so `html` leaves that
// out.
std::u16string Target(std::u16string_view html) {
  return base::StrCat({u"<div style='", kMonospace, u"'>", html, u"</div>"});
}

// An inline-block of Blink's tests, one em wide: the width of a character.
std::u16string InlineBlock() {
  return base::StrCat(
      {u"<span style='display: inline-block; width: ", Chars(1), u"'></span>"});
}

// Consolas is as wide for each character as the tests below take it to be.
TEST(LineBreakCandidateTest, CharWidth) {
  const InlineTreeForTest tree(Target(u"0 a-"));
  tree.Update();
  const InlineNodeData& data = *tree.Block().GetInlineNodeData();
  ASSERT_EQ(data.items.size(), 1u);
  EXPECT_EQ(data.items[0]->TextShapeResult()->data.Width(), 4 * w);
}

TEST(LineBreakCandidateTest, Text) {
  ExpectCandidates(Target(u"01 345"), {80, 5, 1},
                   {LineBreakCandidate({0, 0}, 0),
                    LineBreakCandidate({0, 3}, {0, 2}, 3 * w, 2 * w),
                    LineBreakCandidate({0, 6}, 6 * w)});
}

TEST(LineBreakCandidateTest, SoftHyphen) {
  ExpectCandidates(Target(u"01\u00AD345\u00AD7890\u00AD"), {80, 7, 6, 5, 1},
                   {LineBreakCandidate({0, 0}, 0),
                    LineBreakCandidate({0, 3}, {0, 3}, 2 * w, 3 * w, 0, true),
                    LineBreakCandidate({0, 7}, {0, 7}, 5 * w, 6 * w, 0, true),
                    LineBreakCandidate({0, 12}, 9 * w)});
}

TEST(LineBreakCandidateTest, SoftHyphenDisabled) {
  ExpectCandidates(
      base::StrCat({u"<div style='", kMonospace,
                    u"; hyphens: none'>01\u00AD345\u00AD7890</div>"}),
      {80, 6, 1},
      {LineBreakCandidate({0, 0}, 0), LineBreakCandidate({0, 11}, 9 * w)});
}

TEST(LineBreakCandidateTest, Span) {
  ExpectCandidates(Target(u"01 <span>345</span> 7890"), {80, 6, 5, 1},
                   {LineBreakCandidate({0, 0}, 0),
                    LineBreakCandidate({0, 3}, {0, 2}, 3 * w, 2 * w),
                    LineBreakCandidate({4, 7}, {2, 6}, 7 * w, 6 * w),
                    LineBreakCandidate({4, 11}, 11 * w)});
}

TEST(LineBreakCandidateTest, SpanMidWord) {
  ExpectCandidates(Target(u"0<span>12</span>345 7890"), {80, 8, 1},
                   {LineBreakCandidate({0, 0}, 0),
                    LineBreakCandidate({4, 7}, {4, 6}, 7 * w, 6 * w),
                    LineBreakCandidate({4, 11}, 11 * w)});
}

TEST(LineBreakCandidateTest, SpanCloseAfterSpace) {
  ExpectCandidates(Target(u"01 <span>345 </span>7890"), {80, 5, 1},
                   {LineBreakCandidate({0, 0}, 0),
                    LineBreakCandidate({0, 3}, {0, 2}, 3 * w, 2 * w),
                    LineBreakCandidate({4, 7}, {2, 6}, 7 * w, 6 * w),
                    LineBreakCandidate({4, 11}, 11 * w)});
}

TEST(LineBreakCandidateTest, TrailingSpacesCollapsed) {
  const std::u16string markup =
      Target(u"012 <span style='font-size: 32px'> </span>456");
  // TODO(kojii): There shouldn't be a break opportunity before `<span>`, but
  // `item_results[0].can_break_after` is set.
  ExpectCandidates(markup, {5, 1},
                   {LineBreakCandidate({0, 0}, 0),
                    LineBreakCandidate({0, 4}, {0, 3}, 4 * w, 3 * w),
                    LineBreakCandidate({4, 4}, {0, 3}, 4 * w, 3 * w),
                    LineBreakCandidate({4, 7}, 7 * w)});
  ExpectCandidates(markup, {80},
                   {LineBreakCandidate({0, 0}, 0),
                    LineBreakCandidate({0, 4}, {0, 3}, 4 * w, 3 * w),
                    LineBreakCandidate({4, 7}, 7 * w)});
}

TEST(LineBreakCandidateTest, AtomicInline) {
  ExpectCandidates(
      Target(base::StrCat({InlineBlock(), InlineBlock()})), {80, 1},
      {LineBreakCandidate({0, 0}, 0), LineBreakCandidate({1, 1}, w),
       LineBreakCandidate({2, 2}, 2 * w)});
}

// fast/borders/border-image-border-radius.html
TEST(LineBreakCandidateTest, AtomicInlineBr) {
  ExpectCandidates(Target(base::StrCat({InlineBlock(), u" <br>"})), {80, 1},
                   {LineBreakCandidate({0, 0}, 0),
                    LineBreakCandidate({2, 2}, {1, 1}, w, w)});
}

// All/VisualRectMappingTest.LayoutTextContainerFlippedWritingMode/6
TEST(LineBreakCandidateTest, AtomicInlineTrailingSpaces) {
  ExpectCandidates(Target(base::StrCat({u"<span>", InlineBlock(),
                                        u"</span> <span>23</span> "})),
                   {80, 1},
                   {LineBreakCandidate({0, 0}, 0),
                    // TODO(kojii): {3,2} should be {4,2}.
                    LineBreakCandidate({3, 2}, {2, 1}, 2 * w, w),
                    LineBreakCandidate({7, 4}, {5, 4}, 4 * w, 4 * w)});
}

TEST(LineBreakCandidateTest, ForcedBreak) {
  ExpectCandidates(Target(u" 01 345<br> 01 3456 <br>"), {80, 4, 1},
                   {LineBreakCandidate({0, 0}, 0),
                    LineBreakCandidate({0, 3}, {0, 2}, 3 * w, 2 * w),
                    LineBreakCandidate({1, 7}, {0, 6}, 6 * w, 6 * w),
                    LineBreakCandidate({2, 10}, {2, 9}, 9 * w, 8 * w),
                    LineBreakCandidate({3, 15}, {2, 14}, 13 * w, 13 * w)});
}

TEST(LineBreakCandidateTest, OutOfFlowPositioned) {
  ExpectCandidates(Target(u" 012 456 89 012 456 89 01 "
                          u"<span style='position: absolute'></span>"),
                   {80, 4, 1},
                   {LineBreakCandidate({0, 0}, 0),
                    LineBreakCandidate({0, 4}, {0, 3}, 4 * w, 3 * w),
                    LineBreakCandidate({0, 8}, {0, 7}, 8 * w, 7 * w),
                    LineBreakCandidate({0, 11}, {0, 10}, 11 * w, 10 * w),
                    LineBreakCandidate({0, 15}, {0, 14}, 15 * w, 14 * w),
                    LineBreakCandidate({0, 19}, {0, 18}, 19 * w, 18 * w),
                    LineBreakCandidate({0, 22}, {0, 21}, 22 * w, 21 * w),
                    LineBreakCandidate({0, 24}, {0, 24}, 24 * w, 24 * w)});
}

}  // namespace
}  // namespace mitto
