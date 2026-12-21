// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of what keeps `text-wrap: balance` from narrowing the lines of a
// block, and what keeps `pretty` from scoring them. Blink also tests that
// `::first-line` keeps a block from being scored and `initial-letter` from
// both, which mitto has neither of.
//
// Upstream: third_party/blink/renderer/core/layout/inline/paragraph_line_breaker_test.cc

#include "mitto/layout/inline/paragraph_line_breaker.h"

#include <optional>
#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/exclusions/line_layout_opportunity.h"
#include "mitto/layout/inline/inline_node.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/test/layout/inline_tree_for_test.h"
#include "mitto/test/layout/monospace_for_test.h"
#include "mitto/test/unit_test.h"

namespace mitto {
namespace {

std::optional<LayoutUnit> AttemptParagraphBalancing(
    const InlineTreeForTest& tree) {
  const InlineNode node(&tree.Block());
  const LayoutUnit width = FragmentWidth(tree.Block());
  const ConstraintSpace space = ConstraintSpaceForAvailableSize(width);
  const LineLayoutOpportunity line_opportunity(width);
  return ParagraphLineBreaker::AttemptParagraphBalancing(node, space,
                                                         line_opportunity);
}

// The block of Blink's tests, ten characters wide, around `html`.
std::u16string Target(std::u16string_view html,
                      std::u16string_view style = {}) {
  return base::StrCat({u"<div style='", kMonospace, u"; width: ", Chars(10),
                       u"; ", style, u"'>", html, u"</div>"});
}

TEST(ParagraphLineBreakerTest, IsDisabledByBlockInInline) {
  const InlineTreeForTest tree(
      Target(u"<span> 1234 6789 1234 6789 <div>block-in-inline</div>"
             u" 1234 6789 1234 6789 </span> "));
  tree.Update();
  const InlineNode target(&tree.Block());
  EXPECT_TRUE(target.IsBisectLineBreakDisabled());
  EXPECT_FALSE(target.IsScoreLineBreakDisabled());
  EXPECT_FALSE(AttemptParagraphBalancing(tree));
}

TEST(ParagraphLineBreakerTest, IsDisabledByFloatLeading) {
  const InlineTreeForTest tree(
      Target(u"<div style='float: left'>float</div> 1234 6789 1234 6789 "));
  tree.Update();
  const InlineNode target(&tree.Block());
  EXPECT_TRUE(target.IsBisectLineBreakDisabled());
  EXPECT_FALSE(target.IsScoreLineBreakDisabled());
  EXPECT_FALSE(AttemptParagraphBalancing(tree));
}

TEST(ParagraphLineBreakerTest, IsDisabledByFloat) {
  const InlineTreeForTest tree(
      Target(u" 1234 6789 <div style='float: left'>float</div> 1234 6789 "));
  tree.Update();
  const InlineNode target(&tree.Block());
  EXPECT_TRUE(target.IsBisectLineBreakDisabled());
  EXPECT_FALSE(target.IsScoreLineBreakDisabled());
  EXPECT_FALSE(AttemptParagraphBalancing(tree));
}

TEST(ParagraphLineBreakerTest, IsDisabledByForcedBreak) {
  const InlineTreeForTest tree(Target(u" 1234 6789 <br> 1234 6789 "));
  tree.Update();
  const InlineNode target(&tree.Block());
  EXPECT_TRUE(target.IsBisectLineBreakDisabled());
  EXPECT_FALSE(target.IsScoreLineBreakDisabled());
  EXPECT_FALSE(AttemptParagraphBalancing(tree));
}

// Blink takes over the items of a text that stays the same when one is added
// after it; mitto collects them all again, which must disable it as well.
TEST(ParagraphLineBreakerTest, IsDisabledByForcedBreakReusing) {
  InlineTreeForTest tree(Target(u"1234 6789\n1234\n    ", u"white-space: pre"));
  tree.Update();
  tree.Add(tree.Block(), u" 6789");
  tree.Update();
  const InlineNode target(&tree.Block());
  EXPECT_TRUE(target.IsBisectLineBreakDisabled());
  EXPECT_FALSE(target.IsScoreLineBreakDisabled());
  EXPECT_FALSE(AttemptParagraphBalancing(tree));
}

TEST(ParagraphLineBreakerTest, IsDisabledByTabulationCharacters) {
  const InlineTreeForTest tree(
      Target(u"1234 6789\t1234 6789", u"white-space: pre-wrap"));
  tree.Update();
  const InlineNode target(&tree.Block());
  EXPECT_FALSE(target.IsBisectLineBreakDisabled());
  EXPECT_TRUE(target.IsScoreLineBreakDisabled());
  EXPECT_TRUE(AttemptParagraphBalancing(tree));
}

// mitto's own. In a block 33,000,000px wide, four boxes of 10,000,000px take
// two lines. Blink's bisection stops at half of `LayoutUnit::Max()`, where each
// box takes a line, and never ends. Here it ends at the narrowest width that
// keeps two lines: two boxes and the space between them.
TEST(ParagraphLineBreakerTest, BisectsNearLayoutUnitMax) {
  constexpr std::u16string_view kBox =
      u"<span style='display: inline-block; width: 10000000px'></span>";
  const InlineTreeForTest tree(
      base::StrCat({u"<div style='", kMonospace, u"; width: 33000000px'>", kBox,
                    u" ", kBox, u" ", kBox, u" ", kBox, u"</div>"}));
  tree.Update();
  const std::optional<LayoutUnit> width = AttemptParagraphBalancing(tree);
  ASSERT_TRUE(width);
  const LayoutUnit two_boxes =
      LayoutUnit(20000000) + LayoutUnit::FromFloatRound(kCharWidth);
  EXPECT_TRUE(*width >= two_boxes);
  EXPECT_TRUE(*width < two_boxes + LayoutUnit(1));
}

}  // namespace
}  // namespace mitto
