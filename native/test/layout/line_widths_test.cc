// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of how wide the score line breaker takes each line of a block to
// be, beside its leading floats. Blink's lines are of Ahem, ten pixels high;
// those here are as high as Consolas makes them, and the floats that Blink
// makes taller than one line of Ahem are taller than one of these.
//
// Upstream: third_party/blink/renderer/core/layout/inline/line_widths_test.cc

#include "mitto/layout/inline/line_widths.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/box_fragment_builder.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/exclusions/exclusion_space.h"
#include "mitto/layout/exclusions/layout_opportunity.h"
#include "mitto/layout/geometry/bfc_offset.h"
#include "mitto/layout/inline/inline_child_layout_context.h"
#include "mitto/layout/inline/inline_layout_algorithm.h"
#include "mitto/layout/inline/inline_node.h"
#include "mitto/layout/inline/leading_floats.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/style/computed_style.h"
#include "mitto/test/layout/inline_tree_for_test.h"
#include "mitto/test/layout/monospace_for_test.h"
#include "mitto/test/unit_test.h"

namespace mitto {

// What `InlineLayoutAlgorithm` lets read the places of its leading floats.
class LineWidthsTest {
 public:
  static std::optional<LineWidths> ComputeLineWidths(
      const InlineTreeForTest& tree) {
    LayoutBlockFlow& block = tree.Block();
    const InlineNode node(&block);
    const LayoutUnit width = FragmentWidth(block);
    const ConstraintSpace space = ConstraintSpaceForAvailableSize(width);
    const ComputedStyle& style = node.Style();
    BoxFragmentBuilder container_builder(BlockNode(&block), &style, space,
                                         style.GetWritingDirection(),
                                         /*previous_break_token=*/nullptr);
    SimpleInlineChildLayoutContext context(node, &container_builder);
    InlineLayoutAlgorithm algorithm(node, space, /*break_token=*/nullptr,
                                    /*column_spanner_path=*/nullptr, &context);
    ExclusionSpace exclusion_space(space.GetExclusionSpace());
    LeadingFloats leading_floats;
    algorithm.PositionLeadingFloats(exclusion_space, leading_floats);
    const LayoutOpportunityVector opportunities =
        exclusion_space.AllLayoutOpportunities(
            {space.GetBfcOffset().line_offset,
             /*bfc_block_offset=*/LayoutUnit()},
            space.AvailableSize().inline_size, space.Direction());
    LineWidths line_width;
    if (line_width.Set(node, opportunities)) {
      return line_width;
    }
    return std::nullopt;
  }
};

namespace {

// A float of Blink's `.left` or `.right`, `height` pixels high.
std::u16string Float(std::u16string_view side, std::u16string_view height) {
  return base::StrCat({u"<div style='float: ", side, u"; width: 30px; height: ",
                       height, u"'></div>"});
}

TEST(LineWidthsTest, Data) {
  // The height of a line of the block, and a float a little higher.
  const InlineTreeForTest plain(
      base::StrCat({u"<div style='", kMonospace, u"'>0</div>"}));
  const LayoutUnit line_height =
      plain.Block().Style().ComputedLineHeightAsFixed();
  const std::u16string one_line =
      base::StrCat({base::NumberToString16(line_height.ToDouble()), u"px"});
  const std::u16string over_one_line =
      base::StrCat({base::NumberToString16(line_height.ToDouble() + 1), u"px"});
  const std::u16string left = Float(u"left", one_line);
  const std::u16string right = Float(u"right", one_line);

  struct LineWidthsData {
    std::vector<int> widths;
    std::u16string html;
    std::u16string_view target_style = {};
  };
  const LineWidthsData line_widths_data[] = {
      // It should be computable if no floats.
      {{100, 100}, u"0123 5678"},
      {{100, 100}, u"0123 <b>5</b>678"},
      // Single left/right leading float should be computable.
      {{70, 100}, base::StrCat({left, u" 0123 5678 "})},
      {{70, 100}, base::StrCat({right, u" 0123 5678 "})},
      // Non-leading floats are not computable.
      {{}, base::StrCat({u" 0123 5678 ", left})},
      // Even when the float is taller than the font, it's computable as long
      // as it fits in the leading.
      {{70, 100},
       base::StrCat({Float(u"left", u"11px"), u" 0123 5678 "}),
       u"line-height: 15px"},
      // The 2nd line is also narrow if the float is taller than one line.
      {{70, 70, 100},
       base::StrCat({Float(u"left", over_one_line), u" 0123 5678 "})},
      {{70, 70, 100},
       base::StrCat({Float(u"left", u"16px"), u" 0123 5678 "}),
       u"line-height: 15px"},
      // "46.25 / 23" needs more precision than `LayoutUnit`.
      {{70, 70, 70, 100},
       base::StrCat({Float(u"left", u"46.25px"), u" 0123 5678 "}),
       u"line-height: 23px"},
      // Multiple floats are computable if they produce single exclusion.
      {{40, 100}, base::StrCat({left, left, u" 0123 5678 "})},
      // ...but not computable if they produce multiple exclusions.
      {{}, base::StrCat({Float(u"left", over_one_line), left, u" 0123 5678 "})},
      // Different `vertical-align` is not computable.
      {{},
       base::StrCat({left,
                     u" 0123 5678 <span style='vertical-align: top'>0"
                     u"</span>123 5678 "})},
      // When it uses multiple fonts, it's computable if all its
      // ascent/descent fit to the strut (and therefore the line height is the
      // same as the single font case,) but not so otherwise. Blink's `<small>`
      // and `<big>` are a size smaller and larger.
      {{70, 100},
       base::StrCat({left,
                     u" 0123 5678 <span style='font-size: 13px'>0123"
                     u"</span> 5678 "})},
      {{},
       base::StrCat({left,
                     u" 0123 5678 <span style='font-size: 19px'>0123"
                     u"</span> 5678 "})},
      // Atomic inlines are not computable if there are leading floats.
      {{100, 100}, u" 0123 <span style='display: inline-block'></span> 5678 "},
      {{},
       base::StrCat({left,
                     u" 0123 <span style='display: inline-block'>"
                     u"</span> 5678 "})},
  };
  for (const LineWidthsData& data : line_widths_data) {
    SCOPED_TRACE(base::StrCat({data.target_style, u" ", data.html}));
    const InlineTreeForTest tree(
        base::StrCat({u"<div style='", kMonospace, u"; width: 100px; ",
                      data.target_style, u"'>", data.html, u"</div>"}));
    tree.Update();
    const std::optional<LineWidths> line_widths =
        LineWidthsTest::ComputeLineWidths(tree);
    std::vector<int> actual_widths;
    if (line_widths) {
      const size_t size = data.widths.size() ? data.widths.size() : 3;
      for (uint32_t i = 0; i < size; ++i) {
        actual_widths.push_back((*line_widths)[i].ToInt());
      }
    }
    EXPECT_EQ(actual_widths, data.widths);
  }
}

}  // namespace
}  // namespace mitto
