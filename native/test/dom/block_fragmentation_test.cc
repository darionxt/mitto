// Copyright 2016 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Blink's tests of blocks, floats and lines in columns that need no layout of
// columns: a flow is laid out here piece by piece, each as high as a column
// would be. What a piece holds is what Blink's tests find in the column.
//
// Upstream: third_party/blink/renderer/core/layout/column_layout_algorithm_test.cc
// Upstream: third_party/blink/renderer/core/layout/block_layout_algorithm_test.cc
// Upstream: third_party/blink/renderer/core/layout/layout_result_caching_test.cc

#include "mitto/layout/fragmentation_utils.h"

#include <optional>
#include <string>
#include <string_view>

#include "base/check.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/style_engine.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/block_break_token.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/geometry/fragment_geometry.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/layout_utils.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/physical_fragment.h"
#include "mitto/layout/physical_fragment_link.h"
#include "mitto/test/dom/styled_document.h"
#include "mitto/test/unit_test.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

namespace {

// How wide each column is.
constexpr int kColumnWidth = 100;

// Blink's tests run in standards mode. A flow is a formatting context of its
// own, as what holds columns is.
constexpr std::u16string_view kStart =
    u"<!DOCTYPE html><style>[id*=flow] { display: flow-root }</style>";

std::string ToText(LayoutUnit value) {
  return base::NumberToString(value.ToDouble());
}

// What a fragment holds, as Blink's tests write it down.
void AppendContent(const PhysicalBoxFragment& fragment,
                   const std::string& indent,
                   std::string& text) {
  for (const PhysicalFragmentLink& link : fragment.Children()) {
    const PhysicalOffset offset = link.Offset();
    const PhysicalSize size = link->Size();
    base::StrAppend(
        &text, {indent, "offset:", ToText(offset.left), ",", ToText(offset.top),
                " size:", ToText(size.width), "x", ToText(size.height), "\n"});
    if (const auto* const box = DynamicTo<PhysicalBoxFragment>(link.get())) {
      AppendContent(*box, indent + "  ", text);
    }
  }
}

// A document with flows that a test breaks.
class DocumentWithFlows {
 public:
  explicit DocumentWithFlows(std::u16string_view markup)
      : document_(base::StrCat({kStart, markup})),
        tree_(bindings::MakeGarbageCollected<BoxTree>(*document_,
                                                      document_.Engine())) {
    tree_->Update();
    tree_->Layout(document_.Engine().InitialContainingBlockSize());
  }

  LayoutBox& Box(std::u16string_view id) const {
    return *To<LayoutBox>(document_.ById(id).GetLayoutObject());
  }

  // Lays out a flow in as many columns of `height` as it needs, and gives what
  // is in each.
  std::string Break(std::u16string_view id, LayoutUnit height) const {
    const BlockNode flow(&Box(id));
    ConstraintSpaceBuilder builder(flow.Style().GetWritingMode(),
                                   flow.Style().GetWritingDirection(),
                                   /*is_new_fc=*/true);
    const LogicalSize size(LayoutUnit(kColumnWidth), height);
    builder.SetAvailableSize(size);
    builder.SetPercentageResolutionSize(size);
    builder.SetInlineAutoBehavior(AutoSizeBehavior::kStretchImplicit);
    builder.SetFragmentationType(kFragmentColumn);
    builder.SetShouldPropagateChildBreakValues();
    builder.SetFragmentainerBlockSize(height);
    builder.SetIsInColumnBfc();
    const ConstraintSpace space = builder.ToConstraintSpace();

    std::string text;
    const BlockBreakToken* break_token = nullptr;
    do {
      const LayoutResult& result = *flow.Layout(space, break_token);
      CHECK_EQ(result.Status(), LayoutResult::kSuccess);
      const auto& fragment =
          To<PhysicalBoxFragment>(result.GetPhysicalFragment());
      text += "\ncolumn\n";
      AppendContent(fragment, "  ", text);
      break_token = fragment.GetBreakToken();
      // A flow that never ends would fill the heap.
      CHECK_LT(text.size(), 10000u) << text;
    } while (break_token);
    return text;
  }

  // How large a box is in each column that Break() laid it out in. It finds a
  // float in a line too, which is no child of a fragment.
  std::string SizesInColumns(std::u16string_view id) const {
    const LayoutBox& box = Box(id);
    std::string text;
    for (size_t i = 0; i < box.PhysicalFragmentCount(); ++i) {
      const PhysicalSize size = box.GetPhysicalFragment(i)->Size();
      base::StrAppend(
          &text, {i ? " " : "", ToText(size.width), "x", ToText(size.height)});
    }
    return text;
  }

  // Whether a box keeps its result where another one was laid out.
  bool Keeps(std::u16string_view id, std::u16string_view other_id) const {
    return Keeps(id, *Box(other_id).GetSingleCachedLayoutResult(),
                 /*break_token=*/nullptr);
  }
  bool Keeps(std::u16string_view id,
             const LayoutResult& other,
             const BlockBreakToken* break_token) const {
    std::optional<FragmentGeometry> fragment_geometry;
    LayoutCacheStatus status;
    return Box(id).CachedLayoutResult(
        other.GetConstraintSpaceForCaching(), break_token,
        /*early_break=*/nullptr, /*column_spanner_path=*/nullptr,
        &fragment_geometry, &status);
  }

 private:
  const StyledDocument document_;
  const cppgc::Persistent<BoxTree> tree_;
};

std::string Break(int height, std::u16string_view markup) {
  return DocumentWithFlows(markup).Break(u"flow", LayoutUnit(height));
}

TEST(BlockFragmentationTest, ZeroHeightBlockAtFragmentainerBoundary) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="width:33px; height:200px;"></div>
      <div style="width:44px;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:33x100

column
  offset:0,0 size:33x100
  offset:0,100 size:44x0
)");
}

TEST(BlockFragmentationTest, BlockInTwoColumns) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div id="child" style="width:75%; height:150px"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:75x100

column
  offset:0,0 size:75x50
)");
}

TEST(BlockFragmentationTest, BlockInThreeColumns) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div id="child" style="width:75%; height:250px;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:75x100

column
  offset:0,0 size:75x100

column
  offset:0,0 size:75x50
)");
}

TEST(BlockFragmentationTest, ActualColumnCountGreaterThanSpecified) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div id="child" style="width:1px; height:250px;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:1x100

column
  offset:0,0 size:1x100

column
  offset:0,0 size:1x50
)");
}

TEST(BlockFragmentationTest, TwoBlocksInTwoColumns) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div id="child1" style="width:75%; height:60px;"></div>
      <div id="child2" style="width:85%; height:60px;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:75x60
  offset:0,60 size:85x40

column
  offset:0,0 size:85x20
)");
}

TEST(BlockFragmentationTest, OverflowedBlock) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div id="child1" style="width:75%; height:60px;">
        <div id="grandchild1" style="width:50px; height:120px;"></div>
        <div id="grandchild2" style="width:40px; height:20px;"></div>
      </div>
      <div id="child2" style="width:85%; height:10px;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:75x60
    offset:0,0 size:50x100
  offset:0,60 size:85x10

column
  offset:0,0 size:75x0
    offset:0,0 size:50x20
    offset:0,20 size:40x20
)");
}

TEST(BlockFragmentationTest, OverflowedBlock2) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="width:75%; height:10px;">
        <div style="width:50px; height:220px;"></div>
      </div>
      <div style="width:85%; height:10px;"></div>
      <div style="width:65%; height:10px;">
        <div style="width:51px; height:220px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:75x10
    offset:0,0 size:50x100
  offset:0,10 size:85x10
  offset:0,20 size:65x10
    offset:0,0 size:51x80

column
  offset:0,0 size:75x0
    offset:0,0 size:50x100
  offset:0,0 size:65x0
    offset:0,0 size:51x100

column
  offset:0,0 size:75x0
    offset:0,0 size:50x20
  offset:0,0 size:65x0
    offset:0,0 size:51x40
)");
}

TEST(BlockFragmentationTest, OverflowedBlock3) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="width:75%; height:60px;">
        <div style="width:50px; height:220px;"></div>
      </div>
      <div style="width:85%; height:10px;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:75x60
    offset:0,0 size:50x100
  offset:0,60 size:85x10

column
  offset:0,0 size:75x0
    offset:0,0 size:50x100

column
  offset:0,0 size:75x0
    offset:0,0 size:50x20
)");
}

TEST(BlockFragmentationTest, UnusedSpaceInBlock) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="height:300px;">
        <div style="width:20px; height:20px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:100x100
    offset:0,0 size:20x20

column
  offset:0,0 size:100x100

column
  offset:0,0 size:100x100
)");
}

TEST(BlockFragmentationTest, FloatInOneColumn) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div id="child" style="float:left; width:75%; height:100px;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:75x100
)");
}

TEST(BlockFragmentationTest, TwoFloatsInOneColumn) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div id="child1" style="float:left; width:15%; height:100px;"></div>
      <div id="child2" style="float:right; width:16%; height:100px;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:15x100
  offset:84,0 size:16x100
)");
}

TEST(BlockFragmentationTest, TwoFloatsInTwoColumns) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div id="child1" style="float:left; width:15%; height:150px;"></div>
      <div id="child2" style="float:right; width:16%; height:150px;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:15x100
  offset:84,0 size:16x100

column
  offset:0,0 size:15x50
  offset:84,0 size:16x50
)");
}

TEST(BlockFragmentationTest, FloatWithForcedBreak) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="height:50px;"></div>
      <div style="float:left; width:77px;">
         <div style="width:66px; height:30px;"></div>
         <div style="break-before:column; width:55px; height:30px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:100x50
  offset:0,50 size:77x50
    offset:0,0 size:66x30

column
  offset:0,0 size:77x30
    offset:0,0 size:55x30
)");
}

TEST(BlockFragmentationTest, FloatWithMargin) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="float:left; width:77px; margin-top:10px; height:140px;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,10 size:77x90

column
  offset:0,0 size:77x50
)");
}

TEST(BlockFragmentationTest, FloatWithMarginBelowFloat) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="float:left; width:66px; height:40px;"></div>
      <div style="float:left; width:77px; margin-top:10px; height:70px;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:66x40
  offset:0,50 size:77x50

column
  offset:0,0 size:77x20
)");
}

TEST(BlockFragmentationTest, FloatWithLastResortBreak) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow" style="line-height: 20px; orphans: 1; widows: 1">
      <div style="width:99px; height:90px;"></div>
      <div style="float:left; width:88px;">
        <br>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:99x90

column
  offset:0,0 size:88x20
    offset:0,0 size:0x20
)");
}

TEST(BlockFragmentationTest, FloatWithAvoidBreak) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <style>
      .content { break-inside:avoid; height:20px; }
    </style>
    <div id="flow">
      <div style="width:99px; height:90px;"></div>
      <div style="float:left; width:88px;">
        <div class="content" style="width:77px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:99x90

column
  offset:0,0 size:88x20
    offset:0,0 size:77x20
)");
}

TEST(BlockFragmentationTest, FloatWithMarginAndAvoidBreak) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <style>
      .content { break-inside:avoid; height:20px; }
    </style>
    <div id="flow">
      <div style="width:99px; height:90px;"></div>
      <div style="float:left; width:88px; margin-top:5px;">
        <div class="content" style="width:77px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:99x90

column
  offset:0,5 size:88x20
    offset:0,0 size:77x20
)");
}

TEST(BlockFragmentationTest, UnbreakableFloatBeforeBreakable) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <style>
      .content { break-inside:avoid; height:20px; }
    </style>
    <div id="flow">
      <div style="width:99px; height:90px;"></div>
      <div style="float:left; width:22px; height:50px;">
        <div class="content" style="width:11px;"></div>
      </div>
      <div style="float:left; width:33px; height:50px;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:99x90

column
  offset:0,0 size:22x50
    offset:0,0 size:11x20
  offset:22,0 size:33x50
)");
}

TEST(BlockFragmentationTest, BlockWithTopMarginInThreeColumns) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="width:50px; height:70px;"></div>
      <div style="margin-top:10px; width:60px; height:150px;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:50x70
  offset:0,80 size:60x20

column
  offset:0,0 size:60x100

column
  offset:0,0 size:60x30
)");
}

TEST(BlockFragmentationTest, BlockStartAtColumnBoundary) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="width:50px; height:100px;"></div>
      <div style="width:60px; height:100px;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:50x100

column
  offset:0,0 size:60x100
)");
}

TEST(BlockFragmentationTest, NestedBlockAfterBlock) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="height:10px;"></div>
      <div>
        <div style="width:60px; height:120px;"></div>
        <div style="width:50px; height:20px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:100x10
  offset:0,10 size:100x90
    offset:0,0 size:60x90

column
  offset:0,0 size:100x50
    offset:0,0 size:60x30
    offset:0,30 size:50x20
)");
}

TEST(BlockFragmentationTest, BreakInsideAvoid) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="width:10px; height:50px;"></div>
      <div style="break-inside:avoid; width:20px; height:70px;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:10x50

column
  offset:0,0 size:20x70
)");
}

TEST(BlockFragmentationTest, BreakInsideAvoidColumn) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="width:10px; height:50px;"></div>
      <div style="break-inside:avoid-column; width:20px; height:70px;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:10x50

column
  offset:0,0 size:20x70
)");
}

TEST(BlockFragmentationTest, BreakInsideAvoidPage) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="width:10px; height:50px;"></div>
      <div style="break-inside:avoid-page; width:20px; height:70px;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:10x50
  offset:0,50 size:20x50

column
  offset:0,0 size:20x20
)");
}

TEST(BlockFragmentationTest, BreakInsideAvoidTallBlock) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="width:10px; height:50px;"></div>
      <div style="break-inside:avoid; width:20px; height:170px;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:10x50

column
  offset:0,0 size:20x100

column
  offset:0,0 size:20x70
)");
}

TEST(BlockFragmentationTest, NestedBreakInsideAvoid) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="width:10px; height:50px;"></div>
      <div style="break-inside:avoid; width:30px;">
        <div style="break-inside:avoid; width:21px; height:30px;"></div>
        <div style="break-inside:avoid; width:22px; height:30px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:10x50

column
  offset:0,0 size:30x60
    offset:0,0 size:21x30
    offset:0,30 size:22x30
)");
}

TEST(BlockFragmentationTest, NestedBreakInsideAvoidTall) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="width:10px; height:50px;"></div>
      <div style="break-inside:avoid; width:30px;">
        <div style="width:21px; height:30px;"></div>
        <div style="break-inside:avoid; width:22px; height:80px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:10x50

column
  offset:0,0 size:30x100
    offset:0,0 size:21x30

column
  offset:0,0 size:30x80
    offset:0,0 size:22x80
)");
}

TEST(BlockFragmentationTest, BreakInsideAvoidAtColumnBoundary) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="height:90px;"></div>
      <div>
        <div style="break-inside:avoid; width:20px; height:20px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:100x90

column
  offset:0,0 size:100x20
    offset:0,0 size:20x20
)");
}

TEST(BlockFragmentationTest, MarginTopPastEndOfFragmentainer) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="height:90px;"></div>
      <div style="margin-top:20px; width:20px; height:20px;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:100x90

column
  offset:0,0 size:20x20
)");
}

TEST(BlockFragmentationTest, MarginBottomPastEndOfFragmentainer) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="margin-bottom:20px; height:90px;"></div>
      <div style="width:20px; height:20px;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:100x90

column
  offset:0,0 size:20x20
)");
}

TEST(BlockFragmentationTest, MarginTopAtEndOfFragmentainer) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="height:90px;"></div>
      <div style="margin-top:10px; width:20px; height:20px;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:100x90

column
  offset:0,0 size:20x20
)");
}

TEST(BlockFragmentationTest, MarginBottomAtEndOfFragmentainer) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="margin-bottom:10px; height:90px;"></div>
      <div style="width:20px; height:20px;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:100x90

column
  offset:0,0 size:20x20
)");
}

TEST(BlockFragmentationTest, LinesInMulticolExtraSpace) {
  EXPECT_EQ(Break(50,
                  uR"HTML(
    <div id="flow" style="line-height: 20px; orphans: 1; widows: 1">
      <div>
        <br>
        <br>
        <br>
        <br>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:100x50
    offset:0,0 size:0x20
    offset:0,20 size:0x20

column
  offset:0,0 size:100x40
    offset:0,0 size:0x20
    offset:0,20 size:0x20
)");
}

TEST(BlockFragmentationTest, LinesInMulticolExactFit) {
  EXPECT_EQ(Break(40,
                  uR"HTML(
    <div id="flow" style="line-height: 20px; orphans: 1; widows: 1">
      <div>
        <br>
        <br>
        <br>
        <br>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:100x40
    offset:0,0 size:0x20
    offset:0,20 size:0x20

column
  offset:0,0 size:100x40
    offset:0,0 size:0x20
    offset:0,20 size:0x20
)");
}

TEST(BlockFragmentationTest, LinesInMulticolChildExtraSpace) {
  EXPECT_EQ(Break(50,
                  uR"HTML(
    <div id="flow" style="line-height: 20px; orphans: 1; widows: 1">
      <div style="width:77px;">
        <br>
        <br>
        <br>
        <br>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:77x50
    offset:0,0 size:0x20
    offset:0,20 size:0x20

column
  offset:0,0 size:77x40
    offset:0,0 size:0x20
    offset:0,20 size:0x20
)");
}

TEST(BlockFragmentationTest, LinesInMulticolChildExactFit) {
  EXPECT_EQ(Break(40,
                  uR"HTML(
    <div id="flow" style="line-height: 20px; orphans: 1; widows: 1">
      <div style="width:77px;">
        <br>
        <br>
        <br>
        <br>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:77x40
    offset:0,0 size:0x20
    offset:0,20 size:0x20

column
  offset:0,0 size:77x40
    offset:0,0 size:0x20
    offset:0,20 size:0x20
)");
}

TEST(BlockFragmentationTest, LinesInMulticolChildNoSpaceForFirst) {
  EXPECT_EQ(Break(50,
                  uR"HTML(
    <div id="flow" style="line-height: 20px; orphans: 1; widows: 1">
      <div style="height:50px;"></div>
      <div style="width:77px;">
        <br>
        <br>
        <br>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:100x50

column
  offset:0,0 size:77x50
    offset:0,0 size:0x20
    offset:0,20 size:0x20

column
  offset:0,0 size:77x20
    offset:0,0 size:0x20
)");
}

TEST(BlockFragmentationTest, LinesInMulticolChildInsufficientSpaceForFirst) {
  EXPECT_EQ(Break(50,
                  uR"HTML(
    <div id="flow" style="line-height: 20px; orphans: 1; widows: 1">
      <div style="height:40px;"></div>
      <div style="width:77px;">
        <br>
        <br>
        <br>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:100x40

column
  offset:0,0 size:77x50
    offset:0,0 size:0x20
    offset:0,20 size:0x20

column
  offset:0,0 size:77x20
    offset:0,0 size:0x20
)");
}

TEST(BlockFragmentationTest, LineAtColumnBoundaryInFirstBlock) {
  EXPECT_EQ(Break(50,
                  uR"HTML(
    <div id="flow" style="line-height: 20px; orphans: 1; widows: 1">
      <div style="width:66px; padding-top:40px;">
        <br>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:66x50

column
  offset:0,0 size:66x20
    offset:0,0 size:0x20
)");
}

TEST(BlockFragmentationTest, LinesAndFloatsMulticol) {
  EXPECT_EQ(Break(70,
                  uR"HTML(
    <div id="flow" style="line-height: 20px; orphans: 1; widows: 1">
      <div>
        <br>
        <div style="float:left; width:10px; height:120px;"></div>
        <br>
        <div style="float:left; width:11px; height:120px;"></div>
        <br>
        <br>
        <br>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:100x70
    offset:0,0 size:0x20
    offset:10,20 size:0x20
    offset:21,40 size:0x20

column
  offset:0,0 size:100x40
    offset:0,0 size:0x0
    offset:0,0 size:0x0
    offset:21,0 size:0x20
    offset:21,20 size:0x20

column
  offset:0,0 size:100x0
    offset:0,0 size:0x0
)");
}

// A <br> that clears a float which goes on in the next columns waits for the
// column where the float ends, wherever the float is. The places are those of
// Chrome 157.0.8103.79.
TEST(BlockFragmentationTest, BrClearsPastFragmentedFloat) {
  constexpr std::u16string_view kFloat =
      u"<div id='float' style='float:left; width:10px; height:350px'></div>";
  constexpr std::u16string_view kContent =
      u"<span style='display:inline-block; width:5px; height:20px;"
      u"vertical-align:top'></span>";
  for (const std::u16string& block : {
           base::StrCat({kFloat, u"<div id='block'>", kContent}),
           base::StrCat({u"<div id='block'>", kContent, kFloat}),
           base::StrCat({u"<div id='block'>", kFloat, kContent}),
       }) {
    const DocumentWithFlows document(base::StrCat(
        {u"<div id='flow' style='font-size:10px; line-height:20px'>", block,
         u"<br clear='all'></div><div style='height:50px'></div></div>"}));
    const std::string columns = document.Break(u"flow", LayoutUnit(100));
    EXPECT_EQ(document.SizesInColumns(u"float"), "10x100 10x100 10x100 10x50");
    EXPECT_EQ(document.SizesInColumns(u"block"),
              "100x100 100x100 100x100 100x50");
    EXPECT_TRUE(columns.ends_with("\n  offset:0,50 size:100x50\n"));
    // The line before it doesn't wait.
    const std::string first = columns.substr(0, columns.find("\ncolumn", 1));
    EXPECT_TRUE(first.contains("\n    offset:10,0 size:5x20\n"));
  }
}

// A logical `clear` goes by the direction of the inline box around the <br>
// when the line breaks before it, and by that of the block for the room after
// it. So a <br> that clears nothing gets a line of its own, as in Chrome
// 157.0.8103.79.
TEST(BlockFragmentationTest, BrClearsByDirectionOfInlineBox) {
  struct {
    std::u16string_view direction;
    std::string_view sizes;
    std::string_view lines;
  } const kCases[] = {
      {u"rtl", "100x60 100x0 100x0 100x0",
       "\n    offset:0,0 size:5x20\n    offset:0,20 size:0x20"
       "\n    offset:0,40 size:5x20"},
      {u"ltr", "100x40 100x0 100x0 100x0",
       "\n    offset:0,0 size:5x20\n    offset:0,20 size:5x20"},
  };
  for (const auto& [direction, sizes, lines] : kCases) {
    constexpr std::u16string_view kContent =
        u"<span style='display:inline-block; width:5px; height:20px;"
        u"vertical-align:top'></span>";
    const DocumentWithFlows document(base::StrCat(
        {u"<div id='flow' style='font-size:10px; line-height:20px'>"
         u"<div id='block'><div style='float:right; width:10px; height:350px'>"
         u"</div><span style='direction:",
         direction, u"'>", kContent, u"<br style='clear:inline-start'>",
         kContent, u"</span></div></div>"}));
    const std::string columns = document.Break(u"flow", LayoutUnit(100));
    EXPECT_EQ(document.SizesInColumns(u"block"), sizes);
    EXPECT_TRUE(columns.contains(lines));
  }
}

// Without `clear` the block ends in the first column, beside the float.
TEST(BlockFragmentationTest, BrBesideFragmentedFloat) {
  const DocumentWithFlows document(
      uR"HTML(
    <div id="flow" style="font-size:10px; line-height:20px">
      <div id="block"><div id="float"
          style="float:left; width:10px; height:350px"></div><span
          style="display:inline-block; width:5px"></span><br></div>
      <div id="after" style="height:50px"></div>
    </div>
  )HTML");
  document.Break(u"flow", LayoutUnit(100));
  EXPECT_EQ(document.SizesInColumns(u"float"), "10x100 10x100 10x100 10x50");
  EXPECT_EQ(document.SizesInColumns(u"block"), "100x20 100x0 100x0 100x0");
  EXPECT_EQ(document.SizesInColumns(u"after"), "100x50");
}

TEST(BlockFragmentationTest, FloatBelowLastLineInColumn) {
  EXPECT_EQ(Break(70,
                  uR"HTML(
    <div id="flow" style="line-height: 20px; orphans: 1; widows: 1">
      <div>
        <br>
        <br>
        <br>
        <div style="float:left; width:11px; height:120px;"></div>
        <br>
        <br>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:100x70
    offset:0,0 size:0x20
    offset:0,20 size:0x20
    offset:0,40 size:0x20

column
  offset:0,0 size:100x40
    offset:11,0 size:0x20
    offset:11,20 size:0x20

column
  offset:0,0 size:100x0
    offset:0,0 size:0x0
)");
}

TEST(BlockFragmentationTest, Orphans) {
  EXPECT_EQ(Break(90,
                  uR"HTML(
    <div id="flow" style="line-height: 20px; orphans: 3; widows: 1">
      <div style="height:40px;"></div>
      <div style="width:77px;">
        <br>
        <br>
        <br>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:100x40

column
  offset:0,0 size:77x60
    offset:0,0 size:0x20
    offset:0,20 size:0x20
    offset:0,40 size:0x20
)");
}

TEST(BlockFragmentationTest, OrphansUnsatisfiable) {
  EXPECT_EQ(Break(90,
                  uR"HTML(
    <div id="flow" style="line-height: 20px; orphans: 100; widows: 1">
      <div>
        <br>
        <br>
        <br>
        <br>
        <br>
        <br>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:100x90
    offset:0,0 size:0x20
    offset:0,20 size:0x20
    offset:0,40 size:0x20
    offset:0,60 size:0x20

column
  offset:0,0 size:100x40
    offset:0,0 size:0x20
    offset:0,20 size:0x20
)");
}

TEST(BlockFragmentationTest, Widows) {
  EXPECT_EQ(Break(110,
                  uR"HTML(
    <div id="flow" style="line-height: 20px; orphans: 1; widows: 3">
      <div>
        <br>
        <br>
        <br>
        <br>
        <br>
        <br>
        <br>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:100x110
    offset:0,0 size:0x20
    offset:0,20 size:0x20
    offset:0,40 size:0x20
    offset:0,60 size:0x20

column
  offset:0,0 size:100x60
    offset:0,0 size:0x20
    offset:0,20 size:0x20
    offset:0,40 size:0x20
)");
}

TEST(BlockFragmentationTest, WidowsUnsatisfiable) {
  EXPECT_EQ(Break(90,
                  uR"HTML(
    <div id="flow" style="line-height: 20px; orphans: 1; widows: 100">
      <div>
        <br>
        <br>
        <br>
        <br>
        <br>
        <br>
        <br>
        <br>
        <br>
        <br>
        <br>
        <br>
        <br>
        <br>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:100x90
    offset:0,0 size:0x20

column
  offset:0,0 size:100x90
    offset:0,0 size:0x20
    offset:0,20 size:0x20
    offset:0,40 size:0x20
    offset:0,60 size:0x20

column
  offset:0,0 size:100x90
    offset:0,0 size:0x20
    offset:0,20 size:0x20
    offset:0,40 size:0x20
    offset:0,60 size:0x20

column
  offset:0,0 size:100x90
    offset:0,0 size:0x20
    offset:0,20 size:0x20
    offset:0,40 size:0x20
    offset:0,60 size:0x20

column
  offset:0,0 size:100x20
    offset:0,0 size:0x20
)");
}

TEST(BlockFragmentationTest, OrphansAndUnsatisfiableWidows) {
  EXPECT_EQ(Break(70,
                  uR"HTML(
    <div id="flow" style="line-height: 20px; orphans: 2; widows: 3">
      <div>
        <br>
        <br>
        <br>
        <br>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:100x70
    offset:0,0 size:0x20
    offset:0,20 size:0x20

column
  offset:0,0 size:100x40
    offset:0,0 size:0x20
    offset:0,20 size:0x20
)");
}

TEST(BlockFragmentationTest, UnsatisfiableOrphansAndWidows) {
  EXPECT_EQ(Break(70,
                  uR"HTML(
    <div id="flow" style="line-height: 20px; orphans: 4; widows: 4">
      <div>
        <br>
        <br>
        <br>
        <br>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:100x70
    offset:0,0 size:0x20
    offset:0,20 size:0x20
    offset:0,40 size:0x20

column
  offset:0,0 size:100x20
    offset:0,0 size:0x20
)");
}

TEST(BlockFragmentationTest, BreakBetweenLinesNotBefore) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow" style="line-height: 20px; orphans: 2; widows: 2">
      <div style="width:44px; height:60px;"></div>
      <div style="width:55px;">
        <br>
        <br>
        <br>
        <br>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:44x60
  offset:0,60 size:55x40
    offset:0,0 size:0x20
    offset:0,20 size:0x20

column
  offset:0,0 size:55x40
    offset:0,0 size:0x20
    offset:0,20 size:0x20
)");
}

TEST(BlockFragmentationTest, BreakBetweenLinesNotBefore2) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow" style="line-height: 20px; orphans: 2; widows: 1">
      <div style="width:44px; height:80px;"></div>
      <div style="break-before:avoid; width:55px;">
        <br>
        <br>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:44x80
  offset:0,80 size:55x20
    offset:0,0 size:0x20

column
  offset:0,0 size:55x20
    offset:0,0 size:0x20
)");
}

TEST(BlockFragmentationTest, BreakBetweenLinesNotBefore3) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow" style="line-height: 20px; orphans: 1; widows: 2">
      <div style="width:44px; height:80px;"></div>
      <div style="break-before:avoid; width:55px;">
        <br>
        <br>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:44x80
  offset:0,80 size:55x20
    offset:0,0 size:0x20

column
  offset:0,0 size:55x20
    offset:0,0 size:0x20
)");
}

TEST(BlockFragmentationTest, FloatInBlockMovedByOrphans) {
  EXPECT_EQ(Break(70,
                  uR"HTML(
    <div id="flow" style="line-height: 20px; orphans: 2; widows: 1">
      <div style="width:11px; height:40px;"></div>
      <div style="width:77px;">
        <br>
        <div style="float:left; width:10px; height:10px;"></div>
        <br>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:11x40

column
  offset:0,0 size:77x40
    offset:0,0 size:0x20
    offset:10,20 size:0x20
)");
}

TEST(BlockFragmentationTest, FloatMovedWithWidows) {
  EXPECT_EQ(Break(90,
                  uR"HTML(
    <div id="flow" style="line-height: 20px; orphans: 1; widows: 4">
      <div>
        <br>
        <br>
        <br>
        <div style="float:left; width:10px; height:10px;"></div>
        <br>
        <br>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:100x90
    offset:0,0 size:0x20

column
  offset:0,0 size:100x80
    offset:0,0 size:0x20
    offset:0,20 size:0x20
    offset:10,40 size:0x20
    offset:0,60 size:0x20
)");
}

TEST(BlockFragmentationTest, BreakInsideWithBorder) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="height:85px;"></div>
      <div style="border:10px solid;">
        <div style="height:10px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:100x85
  offset:0,85 size:100x15
    offset:10,10 size:80x5

column
  offset:0,0 size:100x15
    offset:10,0 size:80x5
)");
}

TEST(BlockFragmentationTest, ForcedBreaks) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="float:left; width:1px; height:1px;"></div>
      <div style="break-before:column; break-after:column;">
        <div style="float:left; width:1px; height:1px;"></div>
        <div style="break-after:column; width:50px; height:10px;"></div>
        <div style="break-before:column; width:60px; height:10px;"></div>
        <div>
          <div>
            <div style="break-after:column; width:70px; height:10px;"></div>
          </div>
        </div>
        <div style="width:80px; height:10px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:1x1
  offset:0,0 size:100x100
    offset:1,0 size:1x1
    offset:0,0 size:50x10

column
  offset:0,0 size:100x100
    offset:0,0 size:60x10
    offset:0,10 size:100x10
      offset:0,0 size:100x10
        offset:0,0 size:70x10

column
  offset:0,0 size:100x10
    offset:0,0 size:80x10
)");
}

TEST(BlockFragmentationTest, ForcedBreakInSecondChild) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="width:33px; height:20px;"></div>
      <div style="width:34px;">
        <div style="width:35px; height:20px;"></div>
        <div style="break-before:column; width:36px; height:20px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:33x20
  offset:0,20 size:34x80
    offset:0,0 size:35x20

column
  offset:0,0 size:34x20
    offset:0,0 size:36x20
)");
}

TEST(BlockFragmentationTest, ForcedAndUnforcedBreaksAtSameBoundary) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
       <div id="blockchildifier"></div>
       <div style="float:left; width:33px;">
         <div style="width:10px; height:70px;"></div>
         <div style="break-before:column; margin-top:50px; width:20px; height:20px;"></div>
      </div>
      <div style="float:left; width:34px;">
        <div style="width:10px; height:70px;"></div>
       <div style="margin-top:50px; width:20px; height:20px;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:100x0
  offset:0,0 size:33x100
    offset:0,0 size:10x70
  offset:33,0 size:34x100
    offset:0,0 size:10x70

column
  offset:0,0 size:33x70
    offset:0,50 size:20x20
  offset:33,0 size:34x20
    offset:0,0 size:20x20
)");
}

TEST(BlockFragmentationTest, ResumeInsideFormattingContextRoot) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="display:flow-root; width:33px;">
        <div style="width:10px; height:70px;"></div>
        <div style="margin-top:50px; width:20px; height:20px;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:33x100
    offset:0,0 size:10x70

column
  offset:0,0 size:33x20
    offset:0,0 size:20x20
)");
}

TEST(BlockFragmentationTest, NewFcAtColumnBoundary) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="width:22px; height:100px;"></div>
      <div style="display:flow-root; width:33px; height:50px;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:22x100

column
  offset:0,0 size:33x50
)");
}

TEST(BlockFragmentationTest, NewFcWithMargin) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="width:22px; height:50px;"></div>
      <div style="display:flow-root; margin-top:30px; width:33px; height:50px;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:22x50
  offset:0,80 size:33x20

column
  offset:0,0 size:33x30
)");
}

TEST(BlockFragmentationTest, NewFcBelowFloat) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="float:left; width:22px; height:50px;"></div>
      <div style="display:flow-root; margin-top:40px; width:88px; height:70px;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:22x50
  offset:0,50 size:88x50

column
  offset:0,0 size:88x20
)");
}

TEST(BlockFragmentationTest, NewFcWithMarginPastColumnBoundary) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="width:22px; height:80px;"></div>
      <div style="display:flow-root; margin-top:30px; width:33px; height:50px;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:22x80

column
  offset:0,0 size:33x50
)");
}

TEST(BlockFragmentationTest, ClassCBreakPointBeforeBfc) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="width:50px; height:50px;"></div>
      <div style="float:left; width:100%; height:40px;"></div>
      <div style="width:55px;">
        <div style="display:flow-root; break-inside:avoid; width:44px; height:60px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:50x50
  offset:0,50 size:100x40
  offset:0,50 size:55x50

column
  offset:0,0 size:55x60
    offset:0,0 size:44x60
)");
}

TEST(BlockFragmentationTest, NoClassCBreakPointBeforeBfc) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="width:50px; height:50px;"></div>
      <div style="float:left; width:100%; height:40px;"></div>
      <div id="container" style="clear:both; width:55px;">
        <div style="display:flow-root; break-inside:avoid; width:44px; height:60px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:50x50
  offset:0,50 size:100x40

column
  offset:0,0 size:55x60
    offset:0,0 size:44x60
)");
}

TEST(BlockFragmentationTest, ClassCBreakPointBeforeBfcWithClearance) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="width:50px; height:50px;"></div>
      <div style="float:left; width:1px; height:40px;"></div>
      <div style="width:55px;">
        <div style="clear:both; display:flow-root; break-inside:avoid; width:44px; height:60px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:50x50
  offset:0,50 size:1x40
  offset:0,50 size:55x50

column
  offset:0,0 size:55x60
    offset:0,0 size:44x60
)");
}

TEST(BlockFragmentationTest, ClassCBreakPointBeforeBfcWithMargin) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="width:50px; height:50px;"></div>
      <div style="float:left; width:100%; height:40px;"></div>
      <div style="width:55px;">
        <div style="margin-top:39px; display:flow-root; break-inside:avoid; width:44px; height:60px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:50x50
  offset:0,50 size:100x40
  offset:0,50 size:55x50

column
  offset:0,0 size:55x60
    offset:0,0 size:44x60
)");
}

TEST(BlockFragmentationTest, ClassCBreakPointBeforeBlockMarginCollapsing) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="width:50px; height:70px;"></div>
      <div style="float:left; width:100%; height:20px;"></div>
      <div style="border:1px solid; width:55px;">
        <div style="clear:left; width:44px; margin-top:10px;">
          <div style="margin-top:18px; break-inside:avoid; width:33px; height:20px;"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:50x70
  offset:0,70 size:100x20
  offset:0,70 size:57x30

column
  offset:0,0 size:57x21
    offset:1,0 size:44x20
      offset:0,0 size:33x20
)");
}

TEST(BlockFragmentationTest, NoClassCBreakPointBeforeBlockMarginCollapsing) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="width:50px; height:70px;"></div>
      <div style="float:left; width:100%; height:20px;"></div>
      <div style="border:1px solid; width:55px;">
        <div style="clear:left; width:44px; margin-top:10px;">
          <div style="margin-top:19px; break-inside:avoid; width:33px; height:20px;"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:50x70
  offset:0,70 size:100x20

column
  offset:0,0 size:57x41
    offset:1,20 size:44x20
      offset:0,0 size:33x20
)");
}

TEST(BlockFragmentationTest, ClassCBreakPointBeforeLine) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow" style="line-height: 20px">
      <div style="width:50px; height:70px;"></div>
      <div style="float:left; width:100%; height:20px;"></div>
      <div style="width:55px;">
        <div style="display:inline-block; width:33px; height:11px; vertical-align:top;"></div>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:50x70
  offset:0,70 size:100x20
  offset:0,70 size:55x30

column
  offset:0,0 size:55x20
    offset:0,0 size:33x20
)");
}

TEST(BlockFragmentationTest, ForcedBreakAtClassCBreakPoint) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="width:50px; height:50px;"></div>
      <div style="float:left; width:100%; height:40px;"></div>
      <div style="width:55px;">
        <div style="display:flow-root; break-before:column; width:44px; height:20px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:50x50
  offset:0,50 size:100x40
  offset:0,50 size:55x50

column
  offset:0,0 size:55x20
    offset:0,0 size:44x20
)");
}

TEST(BlockFragmentationTest, AvoidBreakBetween) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <style>
      .content { break-inside:avoid; height:30px; }
    </style>
    <div id="flow">
      <div class="content" style="width:81px;"></div>
      <div class="content" style="width:82px;"></div>
      <div class="content" style="width:83px;"></div>
      <div class="content" style="width:84px; break-before:avoid;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:81x30
  offset:0,30 size:82x30

column
  offset:0,0 size:83x30
  offset:0,30 size:84x30
)");
}

TEST(BlockFragmentationTest, AvoidAndForceBreakBetween) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <style>
      .content { break-inside:avoid; height:30px; }
    </style>
    <div id="flow">
      <div class="content" style="width:81px;"></div>
      <div class="content" style="width:82px;"></div>
      <div class="content" style="width:83px; break-after:column;"></div>
      <div class="content" style="width:84px; break-before:avoid;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:81x30
  offset:0,30 size:82x30
  offset:0,60 size:83x30

column
  offset:0,0 size:84x30
)");
}

// A box that stays whole takes no part in fragmentation, and passes no break
// values of its children on. Its own ones and its siblings' still count.
TEST(BlockFragmentationTest, ForcedBreakBesideMonolithicContent) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="break-after:column; width:10px; height:10px;"></div>
      <div style="contain:size; width:20px; height:20px;"></div>
      <div style="break-before:column; width:30px; height:30px;"></div>
      <div style="contain:size; break-before:column; width:40px; height:40px;"></div>
      <div style="overflow:hidden; break-after:column; width:50px; height:50px;"></div>
      <div style="width:60px; height:60px;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:10x10

column
  offset:0,0 size:20x20

column
  offset:0,0 size:30x30

column
  offset:0,0 size:40x40
  offset:0,40 size:50x50

column
  offset:0,0 size:60x60
)");
}

// LayoutReplaced::IsMonolithic(): it is whole whatever it shows.
TEST(BlockFragmentationTest, ReplacedContentStaysWhole) {
  for (const std::u16string_view tag : {u"img", u"svg", u"video"}) {
    SCOPED_TRACE(base::UTF16ToUTF8(tag));
    const std::u16string markup = base::StrCat(
        {u"<div id=flow><div style='width:10px; height:60px'></div><", tag,
         u" style='display:block; width:20px; height:60px'></", tag,
         u"></div>"});
    EXPECT_EQ(Break(100, markup), R"(
column
  offset:0,0 size:10x60

column
  offset:0,0 size:20x60
)");
  }
}

TEST(BlockFragmentationTest, AvoidBreakBetweenInFloat) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <style>
      .content { break-inside:avoid; height:30px; }
    </style>
    <div id="flow">
      <div style="float:left; width:100%;">
        <div class="content" style="width:81px;"></div>
        <div class="content" style="width:82px;"></div>
        <div class="content" style="width:83px;"></div>
        <div class="content" style="width:84px; break-before:avoid;"></div>
      </div>
      <div style="height:150px;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:100x100
    offset:0,0 size:81x30
    offset:0,30 size:82x30
  offset:0,0 size:100x100

column
  offset:0,0 size:100x60
    offset:0,0 size:83x30
    offset:0,30 size:84x30
  offset:0,0 size:100x50
)");
}

TEST(BlockFragmentationTest, IgnoreBreakInsideAvoidBecauseBreakBetweenAvoid) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <style>
      .content { break-inside:avoid; height:30px; }
    </style>
    <div id="flow">
      <div class="content" style="width:81px;"></div>
      <div class="content" style="width:82px; break-before:avoid;"></div>
      <div class="content" style="width:83px; break-before:avoid;"></div>
      <div class="content" style="width:84px; break-before:avoid;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:81x30
  offset:0,30 size:82x30
  offset:0,60 size:83x30
  offset:0,90 size:84x10

column
  offset:0,0 size:84x20
)");
}

TEST(BlockFragmentationTest, AvoidBreakBetweenAndInsideIgnoreInside) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <style>
      .content { break-inside:avoid; height:30px; }
    </style>
    <div id="flow">
      <div style="break-inside:avoid;">
        <div style="width:80px; height:20px;"></div>
        <div class="content" style="width:81px;"></div>
        <div class="content" style="width:82px;"></div>
        <div class="content" style="width:83px; break-before:avoid;"></div>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:100x100
    offset:0,0 size:80x20
    offset:0,20 size:81x30

column
  offset:0,0 size:100x60
    offset:0,0 size:82x30
    offset:0,30 size:83x30
)");
}

TEST(BlockFragmentationTest, AvoidBreakBetweenAndInside) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <style>
      .content { break-inside:avoid; height:20px; }
    </style>
    <div id="flow">
      <div class="content" style="width:32px;"></div>
      <div id="middle" style="break-inside:avoid; break-after:avoid;">
        <div class="content" style="width:33px;"></div>
        <div class="content" style="width:34px;"></div>
        <div class="content" style="width:35px;"></div>
        <div class="content" style="width:36px;"></div>
      </div>
      <div class="content" style="width:37px;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:32x20

column
  offset:0,0 size:100x80
    offset:0,0 size:33x20
    offset:0,20 size:34x20
    offset:0,40 size:35x20
    offset:0,60 size:36x20
  offset:0,80 size:37x20
)");
}

TEST(BlockFragmentationTest, AvoidBreakBetweenInsideBreakableParent) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <style>
      .content { break-inside:avoid; height:20px; }
    </style>
    <div id="flow">
      <div id="#first">
        <div class="content" style="width:33px;"></div>
        <div class="content" style="width:34px;"></div>
      </div>
      <div id="#second">
        <div class="content" style="width:35px;"></div>
        <div class="content" style="width:36px; break-before:avoid;"></div>
        <div class="content" style="width:37px; break-before:avoid;"></div>
        <div class="content" style="width:38px; break-before:avoid;"></div>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:100x40
    offset:0,0 size:33x20
    offset:0,20 size:34x20

column
  offset:0,0 size:100x80
    offset:0,0 size:35x20
    offset:0,20 size:36x20
    offset:0,40 size:37x20
    offset:0,60 size:38x20
)");
}

TEST(BlockFragmentationTest, AvoidBreakBetweenAfterBreakableSibling) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <style>
      .content { break-inside:avoid; height:20px; }
    </style>
    <div id="flow">
      <div style="break-after:avoid;">
        <div class="content" style="width:33px;"></div>
        <div class="content" style="width:34px;"></div>
        <div class="content" style="width:35px;"></div>
        <div class="content" style="width:36px; break-before:avoid;"></div>
      </div>
      <div>
        <div class="content" style="width:37px;"></div>
        <div class="content" style="width:38px; break-before:avoid;"></div>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:100x100
    offset:0,0 size:33x20
    offset:0,20 size:34x20

column
  offset:0,0 size:100x40
    offset:0,0 size:35x20
    offset:0,20 size:36x20
  offset:0,40 size:100x40
    offset:0,0 size:37x20
    offset:0,20 size:38x20
)");
}

TEST(BlockFragmentationTest, AvoidBreakBetweenBreakInsidePreviousSibling) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <style>
      .content { break-inside:avoid; height:20px; }
    </style>
    <div id="flow">
      <div class="content" style="width:32px;"></div>
      <div style="break-after:avoid;">
        <div class="content" style="width:33px;"></div>
        <div class="content" style="width:34px;"></div>
        <div class="content" style="width:35px;"></div>
        <div class="content" style="width:36px;"></div>
      </div>
      <div class="content" style="width:37px;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:32x20
  offset:0,20 size:100x80
    offset:0,0 size:33x20
    offset:0,20 size:34x20
    offset:0,40 size:35x20

column
  offset:0,0 size:100x20
    offset:0,0 size:36x20
  offset:0,20 size:37x20
)");
}

TEST(BlockFragmentationTest, AvoidBreakBetweenHonorOrphansWidows) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <style>
      .content { break-inside:avoid; height:30px; }
    </style>
    <div id="flow" style="line-height: 20px; orphans: 2; widows: 2">
      <br>
      <br>
      <br>
      <br>
      <div class="content" style="break-before:avoid;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:100x100
    offset:0,0 size:0x20
    offset:0,20 size:0x20

column
  offset:0,0 size:100x40
    offset:0,0 size:0x20
    offset:0,20 size:0x20
  offset:0,40 size:100x30
)");
}

TEST(BlockFragmentationTest, AvoidBreakBetweenHonorOrphansWidows2) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <style>
      .content { break-inside:avoid; height:30px; }
    </style>
    <div id="flow" style="line-height: 20px; orphans: 2; widows: 2">
      <div style="height:40px;"></div>
      <br>
      <br>
      <div class="content" style="break-before:avoid;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:100x40

column
  offset:0,0 size:100x40
    offset:0,0 size:0x20
    offset:0,20 size:0x20
  offset:0,40 size:100x30
)");
}

TEST(BlockFragmentationTest, AvoidBreakBetweenHonorOrphansWidows3) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow" style="line-height: 20px; orphans: 2; widows: 2">
      <div>
        <br>
        <br>
        <br>
        <br>
      </div>
      <div style="break-before:avoid;">
        <br>
        <br>
        <br>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:100x100
    offset:0,0 size:0x20
    offset:0,20 size:0x20

column
  offset:0,0 size:100x40
    offset:0,0 size:0x20
    offset:0,20 size:0x20
  offset:0,40 size:100x60
    offset:0,0 size:0x20
    offset:0,20 size:0x20
    offset:0,40 size:0x20
)");
}

TEST(BlockFragmentationTest, AvoidBreakBetweenIgnoreOrphansWidows) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <style>
      .content { break-inside:avoid; height:30px; }
    </style>
    <div id="flow" style="line-height: 20px; orphans: 2; widows: 2">
      <div style="height:40px; break-after:avoid;"></div>
      <br>
      <br>
      <div class="content" style="break-before:avoid;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:100x40
  offset:0,40 size:100x60
    offset:0,0 size:0x20

column
  offset:0,0 size:100x20
    offset:0,0 size:0x20
  offset:0,20 size:100x30
)");
}

TEST(BlockFragmentationTest, AvoidBreakBetweenLinesInsideBreakAvoid) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <style>
      .content { break-inside:avoid; height:20px; }
    </style>
    <div id="flow" style="line-height: 20px; orphans: 1; widows: 1">
      <div class="content" style="width:33px;"></div>
      <div class="content" style="width:34px;"></div>
      <div style="break-inside:avoid; width:35px;">
        <br>
        <br>
      </div>
      <div class="content" style="break-before:avoid; width:36px; height:30px;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:33x20
  offset:0,20 size:34x20

column
  offset:0,0 size:35x40
    offset:0,0 size:0x20
    offset:0,20 size:0x20
  offset:0,40 size:36x30
)");
}

TEST(BlockFragmentationTest, AvoidBreakBetweenBreakAtEarlyClassC) {
  EXPECT_EQ(Break(100,
                  uR"HTML(
    <div id="flow">
      <div style="width:22px;">
        <div style="float:left; width:100%; width:33px; height:20px;"></div>
        <div style="display:flow-root; width:44px; height:20px;"></div>
      </div>
      <div style="break-before:avoid; break-inside:avoid; width:55px; height:70px;"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:22x100
    offset:0,0 size:33x20

column
  offset:0,0 size:22x20
    offset:0,0 size:44x20
  offset:0,20 size:55x70
)");
}

// Tests that a block won't fragment if it doesn't reach the fragmentation line.
TEST(BlockFragmentationTest, NoFragmentation) {
  EXPECT_EQ(Break(200,
                  uR"HTML(
    <div id="flow">
      <div style="width: 150px; height: 200px"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:150x200
)");
}

// Tests that a block will fragment if it reaches the fragmentation line.
TEST(BlockFragmentationTest, SimpleFragmentation) {
  EXPECT_EQ(Break(200,
                  uR"HTML(
    <div id="flow">
      <div style="width: 150px; height: 300px"></div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:150x200

column
  offset:0,0 size:150x100
)");
}

// Tests that children inside the same block formatting context fragment when
// reaching a fragmentation line.
TEST(BlockFragmentationTest, InnerChildrenFragmentation) {
  EXPECT_EQ(Break(200,
                  uR"HTML(
    <div id="flow">
      <div style="width: 150px; padding-top: 20px">
        <div style="height: 200px; margin-bottom: 20px"></div>
        <div style="height: 100px; margin-top: 20px"></div>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:150x200
    offset:0,20 size:150x180

column
  offset:0,0 size:150x140
    offset:0,0 size:150x20
    offset:0,40 size:150x100
)");
}

// Tests that children which establish new formatting contexts fragment
// correctly.
TEST(BlockFragmentationTest, InnerFormattingContextChildrenFragmentation) {
  EXPECT_EQ(Break(200,
                  uR"HTML(
    <div id="flow">
      <div style="width: 150px; padding-top: 20px">
        <div style="contain: paint; height: 200px; margin-bottom: 20px"></div>
        <div style="contain: paint; height: 100px; margin-top: 20px"></div>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:150x200
    offset:0,20 size:150x180

column
  offset:0,0 size:150x140
    offset:0,0 size:150x20
    offset:0,40 size:150x100
)");
}

// Tests that children inside a block container will fragment if the container
// doesn't reach the fragmentation line.
TEST(BlockFragmentationTest, InnerChildrenFragmentationSmallHeight) {
  EXPECT_EQ(Break(200,
                  uR"HTML(
    <div id="flow">
      <div style="width: 150px; padding-top: 20px; height: 50px">
        <div style="height: 200px; margin-bottom: 20px"></div>
        <div style="height: 100px; margin-top: 20px"></div>
      </div>
    </div>
  )HTML"),
            R"(
column
  offset:0,0 size:150x70
    offset:0,20 size:150x180

column
  offset:0,0 size:150x0
    offset:0,0 size:150x20
    offset:0,40 size:150x100
)");
}

TEST(BlockFragmentationTest, FragmentainerSizeChange) {
  const DocumentWithFlows document(
      uR"HTML(
    <div id="test-flow"><div id="test" style="height: 120px"></div></div>
    <div id="src-flow"><div id="src" style="height: 120px"></div></div>
  )HTML");
  document.Break(u"test-flow", LayoutUnit(50));
  document.Break(u"src-flow", LayoutUnit(51));

  const BlockBreakToken* test_token = nullptr;
  const BlockBreakToken* src_token = nullptr;
  for (int i = 0; i < 3; ++i) {
    const LayoutResult* const test_result =
        document.Box(u"test").GetCachedLayoutResult(test_token);
    const LayoutResult* const src_result =
        document.Box(u"src").GetCachedLayoutResult(src_token);
    ASSERT_TRUE(test_result);
    ASSERT_TRUE(src_result);
    // If the extrinsic constraints are unchanged, hit the cache, even if
    // fragmented:
    EXPECT_TRUE(document.Keeps(u"src", *src_result, src_token));
    // If the fragmentainer size changes, though, miss the cache:
    EXPECT_FALSE(document.Keeps(u"src", *test_result, test_token));
    test_token = To<PhysicalBoxFragment>(test_result->GetPhysicalFragment())
                     .GetBreakToken();
    src_token = To<PhysicalBoxFragment>(src_result->GetPhysicalFragment())
                    .GetBreakToken();
    EXPECT_EQ(test_token != nullptr, i < 2);
    EXPECT_EQ(src_token != nullptr, i < 2);
  }
}

TEST(BlockFragmentationTest, BlockOffsetChangeInFragmentainer) {
  for (const std::u16string_view style : {u"", u"display: flow-root"}) {
    std::u16string markup;
    const auto add_flow = [&](std::u16string_view id, std::u16string_view top) {
      for (const std::u16string_view part :
           {std::u16string_view(u"<div id='flow-"), id,
            std::u16string_view(u"'><div style='height: "), top,
            std::u16string_view(u"px'></div><div id='"), id,
            std::u16string_view(u"' style='height: 80px; "), style,
            std::u16string_view(u"'></div></div>")}) {
        markup += part;
      }
    };
    add_flow(u"test1", u"19");
    add_flow(u"test2", u"20");
    add_flow(u"test3", u"21");
    add_flow(u"src", u"10");
    const DocumentWithFlows document(markup);
    for (const std::u16string_view flow :
         {u"flow-test1", u"flow-test2", u"flow-test3", u"flow-src"}) {
      document.Break(flow, LayoutUnit(100));
    }
    // The element is one pixel above the fragmentation line. Still unbroken. We
    // can hit the cache.
    EXPECT_TRUE(document.Keeps(u"src", u"test1"));
    // The element ends exactly at the fragmentation line. Still unbroken. We
    // can hit the cache.
    EXPECT_TRUE(document.Keeps(u"src", u"test2"));
    // The element crosses the fragmentation line by one pixel, so it needs to
    // break. We need to miss the cache.
    EXPECT_FALSE(document.Keeps(
        u"src", *document.Box(u"test3").GetCachedLayoutResult(nullptr),
        /*break_token=*/nullptr));
  }
}

TEST(BlockFragmentationTest, HitBlockOffsetUnchangedInFragmentainer) {
  const DocumentWithFlows document(
      uR"HTML(
    <div id="test-flow">
      <div style="height: 10px"></div>
      <div style="height: 20px"></div>
      <div id="test" style="height: 50px"></div>
    </div>
    <div id="src-flow">
      <div style="height: 20px"></div>
      <div style="height: 10px"></div>
      <div id="src" style="height: 50px"></div>
    </div>
  )HTML");
  document.Break(u"test-flow", LayoutUnit(100));
  document.Break(u"src-flow", LayoutUnit(100));
  EXPECT_TRUE(document.Keeps(u"test", u"src"));
}

// The pass in which columns are balanced finds out how high the content is.
TEST(BlockFragmentationTest, HitNewFormattingContextInFragmentainer) {
  const DocumentWithFlows document(
      uR"HTML(
    <div id="test-flow">
      <div id="test" style="display: flow-root; height: 50px"></div>
      <div style="height: 100px"></div>
    </div>
    <div id="src-flow">
      <div id="src" style="display: flow-root; height: 50px"></div>
      <div style="height: 90px"></div>
    </div>
  )HTML");
  document.Break(u"test-flow", kIndefiniteSize);
  document.Break(u"src-flow", kIndefiniteSize);
  EXPECT_TRUE(document.Box(u"src")
                  .GetSingleCachedLayoutResult()
                  ->GetConstraintSpaceForCaching()
                  .IsInitialColumnBalancingPass());
  EXPECT_TRUE(document.Keeps(u"test", u"src"));
}

TEST(BlockFragmentationTest, MissMonolithicChangeInFragmentainer) {
  const DocumentWithFlows document(
      uR"HTML(
    <div id="test-flow">
      <div style="height: 150px">
        <div id="test" style="height: 150px"></div>
      </div>
    </div>
    <div id="src-flow">
      <div style="height: 150px; contain: size">
        <div id="src" style="height: 150px"></div>
      </div>
    </div>
  )HTML");
  document.Break(u"test-flow", LayoutUnit(100));
  document.Break(u"src-flow", LayoutUnit(100));
  const LayoutResult& test =
      *document.Box(u"test").GetCachedLayoutResult(nullptr);
  const LayoutResult& src =
      *document.Box(u"src").GetCachedLayoutResult(nullptr);
  EXPECT_FALSE(document.Keeps(u"src", test, /*break_token=*/nullptr));
  EXPECT_FALSE(document.Keeps(u"test", src, /*break_token=*/nullptr));
}

}  // namespace

}  // namespace mitto
