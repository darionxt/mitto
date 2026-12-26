// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of where the text of a broken line ends.
//
// Upstream: third_party/blink/renderer/core/layout/inline/line_info_test.cc

#include "mitto/layout/inline/line_info.h"

#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/exclusions/exclusion_space.h"
#include "mitto/layout/exclusions/line_layout_opportunity.h"
#include "mitto/layout/inline/inline_item.h"
#include "mitto/layout/inline/inline_node.h"
#include "mitto/layout/inline/leading_floats.h"
#include "mitto/layout/inline/line_breaker.h"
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

TEST(LineInfoTest, InflowEndOffset) {
  const InlineTreeForTest tree(u"<div>abc<ruby>def<rt>rt</rt></ruby></div>");
  LineInfo line_info;
  BreakFirstLine(tree, LayoutUnit::Max(), &line_info);
  ASSERT_TRUE(line_info.Results().size() >= 3u);
  EXPECT_EQ(InlineItem::kOpenRubyColumn, line_info.Results()[2].item->Type());
  // InflowEndOffset() should return the end offset of a text in the ruby-base.
  // 7 == "abc" + kOpenRubyColumn + "def"
  EXPECT_EQ(7u, line_info.InflowEndOffset());
}

TEST(LineInfoTest, TrailingSpaceWidthInitialEmptyItem) {
  // This test checks that having a text or control item result whose end offset
  // is 0 in the trailing space width computation doesn't run into (D)CHECK
  // failures. 0x0D (carriage return) creates a control item with zero length,
  // and if it's at the start of the IFC, it will have end offset zero.
  // However, to reach it in ComputeTrailingSpaceWidth, it needs to be followed
  // by trailing spaces which hang (rather than collapse), which is why we use
  // `white-space: pre-wrap` and set the line width to zero.
  const InlineTreeForTest tree(
      u"<div style='white-space: pre-wrap; font-size: 10px'>&#x0D; </div>");
  LineInfo line_info;
  BreakFirstLine(tree, LayoutUnit(), &line_info);
  // Pass if no DCHECK failure
}

}  // namespace
}  // namespace mitto
