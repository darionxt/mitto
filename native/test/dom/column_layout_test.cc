// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Blink's tests of columns: their rows and spanners, how they are balanced, and
// columns in columns. block_fragmentation_test.cc has those of what breaks in a
// column.
//
// Upstream: third_party/blink/renderer/core/layout/column_layout_algorithm_test.cc

#include "mitto/layout/column_layout_algorithm.h"

#include <string>
#include <string_view>
#include <vector>

#include "base/check.h"
#include "base/check_op.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/style_engine.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/hit_test_location.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/length_utils.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/min_max_sizes.h"
#include "mitto/layout/paint_layer.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/physical_fragment.h"
#include "mitto/layout/physical_fragment_link.h"
#include "mitto/test/dom/styled_document.h"
#include "mitto/test/unit_test.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/quad_f.h"
#include "ui/gfx/geometry/rect_f.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

namespace {

// Blink's tests run in standards mode.
constexpr std::u16string_view kStart = u"<!DOCTYPE html>";

// How wide the space is that Blink's tests give the container.
constexpr int kContainerWidth = 1000;

std::string ToText(LayoutUnit value) {
  return base::NumberToString(value.ToDouble());
}

std::string ToText(const PhysicalSize& size) {
  return base::StrCat({ToText(size.width), "x", ToText(size.height)});
}

// What a fragment holds, as Blink's tests write it down.
void AppendContent(const PhysicalBoxFragment& fragment,
                   const std::string& indent,
                   std::string& text) {
  for (const PhysicalFragmentLink& link : fragment.Children()) {
    const PhysicalOffset offset = link.Offset();
    base::StrAppend(
        &text, {indent, "offset:", ToText(offset.left), ",", ToText(offset.top),
                " size:", ToText(link->Size()), "\n"});
    if (const auto* const box = DynamicTo<PhysicalBoxFragment>(link.get())) {
      AppendContent(*box, indent + "  ", text);
    }
  }
}

// A document laid out in its page.
class DocumentWithColumns {
 public:
  explicit DocumentWithColumns(std::u16string_view markup)
      : document_(base::StrCat({kStart, markup})),
        tree_(bindings::MakeGarbageCollected<BoxTree>(*document_,
                                                      document_.Engine())) {
    tree_->Update();
    tree_->Layout(document_.Engine().InitialContainingBlockSize());
  }

  LayoutBox& Box(std::u16string_view id) const {
    return *To<LayoutBox>(document_.ById(id).GetLayoutObject());
  }
  const LayoutView& View() const { return tree_->View(); }

  // The sizes of the fragments of a box.
  std::string Fragments(std::u16string_view id) const {
    const LayoutBox& box = Box(id);
    std::vector<std::string> sizes;
    for (size_t i = 0; i < box.PhysicalFragmentCount(); ++i) {
      sizes.push_back(ToText(box.GetPhysicalFragment(i)->Size()));
    }
    return base::JoinString(sizes, " ");
  }

  // The rects of the quads of a box in the page.
  std::string Rects(std::u16string_view id) const {
    std::vector<gfx::QuadF> quads;
    AbsoluteQuads(Box(id), quads);
    std::vector<std::string> rects;
    for (const gfx::QuadF& quad : quads) {
      rects.push_back(quad.BoundingBox().ToString());
    }
    return base::JoinString(rects, "; ");
  }

  // The element that a hit test of the page at `x`, `y` hits.
  std::string HitTest(float x, float y) const {
    const HitTestLocation location(gfx::PointF(x, y));
    HitTestResult result(
        HitTestRequest(HitTestRequest::kReadOnly | HitTestRequest::kActive),
        location);
    HitTestView(View(), location, result);
    const Element* const element = result.InnerElement();
    if (!element) {
      return "null";
    }
    return base::UTF16ToUTF8(
        element->GetAttribute(u"id").value_or(element->LocalName()));
  }

 private:
  const StyledDocument document_;
  const cppgc::Persistent<BoxTree> tree_;
};

ConstraintSpace SpaceFor(const BlockNode& node) {
  ConstraintSpaceBuilder builder(node.Style().GetWritingMode(),
                                 node.Style().GetWritingDirection(),
                                 /*is_new_fc=*/true);
  const LogicalSize size(LayoutUnit(kContainerWidth), kIndefiniteSize);
  builder.SetAvailableSize(size);
  builder.SetPercentageResolutionSize(size);
  builder.SetInlineAutoBehavior(AutoSizeBehavior::kStretchImplicit);
  return builder.ToConstraintSpace();
}

// The size of the element "container" and what it has in it, once it is laid
// out by itself.
std::string Columns(std::u16string_view markup) {
  const DocumentWithColumns document(markup);
  const BlockNode node(&document.Box(u"container"));
  const LayoutResult& result = *node.Layout(SpaceFor(node));
  CHECK_EQ(result.Status(), LayoutResult::kSuccess);
  const auto& fragment = To<PhysicalBoxFragment>(result.GetPhysicalFragment());
  std::string text = base::StrCat({"\nsize:", ToText(fragment.Size()), "\n"});
  AppendContent(fragment, "  ", text);
  return text;
}

}  // namespace

// A multicol container will always create at least one fragmentainer.
TEST(ColumnLayoutTest, EmptyMulticol) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 2;
        column-fill: auto;
        column-gap: 10px;
        height: 100px;
        width: 210px;
      }
    </style>
    <div id="container">
      <div id="parent"></div>
    </div>
  )HTML"),
            R"(
size:1000x100
  offset:0,0 size:210x100
    offset:0,0 size:100x100
)");
}

TEST(ColumnLayoutTest, ZeroHeight) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-fill: auto;
        column-gap: 10px;
        height: 0;
        width: 320px;
      }
    </style>
    <div id="container">
      <div id="parent"></div>
    </div>
  )HTML"),
            R"(
size:1000x0
  offset:0,0 size:320x0
    offset:0,0 size:100x0
)");
}

TEST(ColumnLayoutTest, ZeroHeightWithContent) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-fill: auto;
        column-gap: 10px;
        height: 0;
        width: 320px;
      }
    </style>
    <div id="container">
      <div id="parent">
        <div style="width:20px; height:5px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x0
  offset:0,0 size:320x0
    offset:0,0 size:100x0
      offset:0,0 size:20x1
    offset:110,0 size:100x0
      offset:0,0 size:20x1
    offset:220,0 size:100x0
      offset:0,0 size:20x1
    offset:330,0 size:100x0
      offset:0,0 size:20x1
    offset:440,0 size:100x0
      offset:0,0 size:20x1
)");
}

TEST(ColumnLayoutTest, WidowsAndAbspos) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-fill: auto;
        column-gap: 10px;
        width: 320px;
        height: 70px;
        line-height: 20px;
        orphans: 1;
        widows: 3;
      }
    </style>
    <div id="container">
      <div id="parent">
        <div style="position:relative;">
          <br>
          <br>
          <br>
          <br>
          <div style="position:absolute; width:33px; height:33px;"></div>
          <br>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x70
  offset:0,0 size:320x70
    offset:0,0 size:100x70
      offset:0,0 size:100x70
        offset:0,0 size:0x20
        offset:0,20 size:0x20
    offset:110,0 size:100x70
      offset:0,0 size:100x60
        offset:0,0 size:0x20
        offset:0,20 size:0x20
        offset:0,40 size:0x20
      offset:0,40 size:33x30
    offset:220,0 size:100x70
      offset:0,0 size:33x3
)");
}

TEST(ColumnLayoutTest, BorderAndPadding) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-fill: auto;
        column-gap: 10px;
        width: 320px;
        height: 100px;
      }
    </style>
    <div id="container">
      <div id="parent" style="border:3px solid; padding:2px;">
        <div style="width:30px; height:150px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x110
  offset:0,0 size:330x110
    offset:5,5 size:100x100
      offset:0,0 size:30x100
    offset:115,5 size:100x100
      offset:0,0 size:30x50
)");
}

TEST(ColumnLayoutTest, ColumnBalancing) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        width: 320px;
      }
    </style>
    <div id="container">
      <div id="parent" style="border:3px solid; padding:2px;">
        <div style="width:30px; height:150px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x60
  offset:0,0 size:330x60
    offset:5,5 size:100x50
      offset:0,0 size:30x50
    offset:115,5 size:100x50
      offset:0,0 size:30x50
    offset:225,5 size:100x50
      offset:0,0 size:30x50
)");
}

TEST(ColumnLayoutTest, ColumnBalancingFixedHeightExactMatch) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        width: 320px;
        height: 50px;
      }
    </style>
    <div id="container">
      <div id="parent" style="border:3px solid; padding:2px;">
        <div style="width:30px; height:150px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x60
  offset:0,0 size:330x60
    offset:5,5 size:100x50
      offset:0,0 size:30x50
    offset:115,5 size:100x50
      offset:0,0 size:30x50
    offset:225,5 size:100x50
      offset:0,0 size:30x50
)");
}

TEST(ColumnLayoutTest, ColumnBalancingFixedHeightLessContent) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        width: 320px;
        height: 100px;
      }
    </style>
    <div id="container">
      <div id="parent" style="border:3px solid; padding:2px;">
        <div style="width:30px; height:150px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x110
  offset:0,0 size:330x110
    offset:5,5 size:100x50
      offset:0,0 size:30x50
    offset:115,5 size:100x50
      offset:0,0 size:30x50
    offset:225,5 size:100x50
      offset:0,0 size:30x50
)");
}

TEST(ColumnLayoutTest, ColumnBalancingFixedHeightOverflowingContent) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        width: 320px;
        height: 35px;
      }
    </style>
    <div id="container">
      <div id="parent" style="border:3px solid; padding:2px;">
        <div style="width:30px; height:150px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x45
  offset:0,0 size:330x45
    offset:5,5 size:100x35
      offset:0,0 size:30x35
    offset:115,5 size:100x35
      offset:0,0 size:30x35
    offset:225,5 size:100x35
      offset:0,0 size:30x35
    offset:335,5 size:100x35
      offset:0,0 size:30x35
    offset:445,5 size:100x35
      offset:0,0 size:30x10
)");
}

TEST(ColumnLayoutTest, ColumnBalancingMinHeight) {
  // Min-height has no effect on the columns, only on the multicol
  // container. Balanced columns should never be taller than they have to be.
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        width: 320px;
        min-height:70px;
      }
    </style>
    <div id="container">
      <div id="parent" style="border:3px solid; padding:2px;">
        <div style="width:30px; height:150px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x80
  offset:0,0 size:330x80
    offset:5,5 size:100x50
      offset:0,0 size:30x50
    offset:115,5 size:100x50
      offset:0,0 size:30x50
    offset:225,5 size:100x50
      offset:0,0 size:30x50
)");
}

TEST(ColumnLayoutTest, ColumnBalancingMaxHeight) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        width: 320px;
        max-height:40px;
      }
    </style>
    <div id="container">
      <div id="parent" style="border:3px solid; padding:2px;">
        <div style="width:30px; height:150px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x50
  offset:0,0 size:330x50
    offset:5,5 size:100x40
      offset:0,0 size:30x40
    offset:115,5 size:100x40
      offset:0,0 size:30x40
    offset:225,5 size:100x40
      offset:0,0 size:30x40
    offset:335,5 size:100x40
      offset:0,0 size:30x30
)");
}

TEST(ColumnLayoutTest, ColumnBalancingMinHeightLargerThanMaxHeight) {
  // Min-height has no effect on the columns, only on the multicol
  // container. Balanced columns should never be taller than they have to be.
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        width: 320px;
        min-height:70px;
        max-height:50px;
      }
    </style>
    <div id="container">
      <div id="parent" style="border:3px solid; padding:2px;">
        <div style="width:30px; height:150px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x80
  offset:0,0 size:330x80
    offset:5,5 size:100x50
      offset:0,0 size:30x50
    offset:115,5 size:100x50
      offset:0,0 size:30x50
    offset:225,5 size:100x50
      offset:0,0 size:30x50
)");
}

TEST(ColumnLayoutTest, ColumnBalancingFixedHeightMinHeight) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        width: 320px;
        height:40px;
        max-height:30px;
      }
    </style>
    <div id="container">
      <div id="parent" style="border:3px solid; padding:2px;">
        <div style="width:30px; height:150px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x40
  offset:0,0 size:330x40
    offset:5,5 size:100x30
      offset:0,0 size:30x30
    offset:115,5 size:100x30
      offset:0,0 size:30x30
    offset:225,5 size:100x30
      offset:0,0 size:30x30
    offset:335,5 size:100x30
      offset:0,0 size:30x30
    offset:445,5 size:100x30
      offset:0,0 size:30x30
)");
}

TEST(ColumnLayoutTest, ColumnBalancingEmpty) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        width: 320px;
      }
    </style>
    <div id="container">
      <div id="parent"></div>
    </div>
  )HTML"),
            R"(
size:1000x0
  offset:0,0 size:320x0
    offset:0,0 size:100x0
)");
}

TEST(ColumnLayoutTest, ColumnBalancingEmptyBlock) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        width: 320px;
      }
    </style>
    <div id="container">
      <div id="parent">
        <div style="width:20px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x0
  offset:0,0 size:320x0
    offset:0,0 size:100x0
      offset:0,0 size:20x0
)");
}

TEST(ColumnLayoutTest, ColumnBalancingSingleLine) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        width: 320px;
        line-height: 20px;
      }
    </style>
    <div id="container">
      <div id="parent">
        <br>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x20
  offset:0,0 size:320x20
    offset:0,0 size:100x20
      offset:0,0 size:100x20
        offset:0,0 size:0x20
)");
}

TEST(ColumnLayoutTest, ColumnBalancingSingleLineInNested) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        width: 320px;
        line-height: 20px;
      }
    </style>
    <div id="container">
      <div id="parent">
        <div style="columns:2; column-gap:10px;">
          <br>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x20
  offset:0,0 size:320x20
    offset:0,0 size:100x20
      offset:0,0 size:100x20
        offset:0,0 size:45x20
          offset:0,0 size:45x20
            offset:0,0 size:0x20
)");
}

TEST(ColumnLayoutTest, ColumnBalancingSingleLineInNestedSpanner) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        width: 320px;
        line-height: 20px;
      }
    </style>
    <div id="container">
      <div id="parent">
        <div style="columns:2; column-gap:0;">
          <div style="column-span:all;">
            <br>
          </div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x20
  offset:0,0 size:320x20
    offset:0,0 size:100x20
      offset:0,0 size:100x20
        offset:0,0 size:50x0
        offset:0,0 size:100x20
          offset:0,0 size:0x20
)");
}

TEST(ColumnLayoutTest, ColumnBalancingOverflow) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        width: 320px;
      }
    </style>
    <div id="container">
      <div id="parent">
        <div style="width:30px; height:20px;">
          <div style="width:33px; height:300px;"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x100
  offset:0,0 size:320x100
    offset:0,0 size:100x100
      offset:0,0 size:30x20
        offset:0,0 size:33x100
    offset:110,0 size:100x100
      offset:0,0 size:30x0
        offset:0,0 size:33x100
    offset:220,0 size:100x100
      offset:0,0 size:30x0
        offset:0,0 size:33x100
)");
}

TEST(ColumnLayoutTest, ColumnBalancingLines) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        width: 320px;
        line-height: 20px;
        orphans: 1;
        widows: 1;
      }
    </style>
    <div id="container">
      <div id="parent">
        <br><br><br><br><br>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x40
  offset:0,0 size:320x40
    offset:0,0 size:100x40
      offset:0,0 size:100x40
        offset:0,0 size:0x20
        offset:0,20 size:0x20
    offset:110,0 size:100x40
      offset:0,0 size:100x40
        offset:0,0 size:0x20
        offset:0,20 size:0x20
    offset:220,0 size:100x40
      offset:0,0 size:100x20
        offset:0,0 size:0x20
)");
}

TEST(ColumnLayoutTest, ColumnBalancingLinesOrphans) {
  // We have 6 lines and 3 columns. If we make the columns tall enough to hold 2
  // lines each, it should all fit. But then there's an orphans request that 3
  // lines be placed together in the same column...
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        width: 320px;
        line-height: 20px;
        orphans: 1;
        widows: 1;
      }
    </style>
    <div id="container">
      <div id="parent">
        <br>
        <div style="orphans:3;">
           <br><br><br>
        </div>
        <br><br>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x60
  offset:0,0 size:320x60
    offset:0,0 size:100x60
      offset:0,0 size:100x20
        offset:0,0 size:0x20
    offset:110,0 size:100x60
      offset:0,0 size:100x60
        offset:0,0 size:0x20
        offset:0,20 size:0x20
        offset:0,40 size:0x20
    offset:220,0 size:100x60
      offset:0,0 size:100x40
        offset:0,0 size:0x20
        offset:0,20 size:0x20
)");
}

TEST(ColumnLayoutTest, ColumnBalancingLinesForcedBreak) {
  // We have 6 lines and 3 columns. If we make the columns tall enough to hold 2
  // lines each, it should all fit. But then there's a forced break after the
  // first line, so that the remaining 5 lines have to be distributed into the 2
  // remaining columns...
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        width: 320px;
        line-height: 20px;
        orphans: 1;
        widows: 1;
      }
    </style>
    <div id="container">
      <div id="parent">
        <br>
        <div style="break-before:column;">
           <br><br><br><br><br>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x60
  offset:0,0 size:320x60
    offset:0,0 size:100x60
      offset:0,0 size:100x20
        offset:0,0 size:0x20
    offset:110,0 size:100x60
      offset:0,0 size:100x60
        offset:0,0 size:0x20
        offset:0,20 size:0x20
        offset:0,40 size:0x20
    offset:220,0 size:100x60
      offset:0,0 size:100x40
        offset:0,0 size:0x20
        offset:0,20 size:0x20
)");
}

TEST(ColumnLayoutTest, ColumnBalancingLinesForcedBreak2) {
  // We have 7+5 lines and 3 columns. There's a forced break after 7 lines, then
  // 5 more lines. There will be another implicit break among the first 7 lines,
  // while the columns will have to fit 5 lines, because of the 5 lines after
  // the forced break. The first column will have 5 lines. The second one will
  // have 2. The third one (after the break) will have 5.
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        width: 320px;
        line-height: 20px;
        orphans: 1;
        widows: 1;
      }
    </style>
    <div id="container">
      <div id="parent">
        <br><br><br><br><br><br><br>
        <div style="width:99px; break-before:column;"></div>
        <br><br><br><br><br>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x100
  offset:0,0 size:320x100
    offset:0,0 size:100x100
      offset:0,0 size:100x100
        offset:0,0 size:0x20
        offset:0,20 size:0x20
        offset:0,40 size:0x20
        offset:0,60 size:0x20
        offset:0,80 size:0x20
    offset:110,0 size:100x100
      offset:0,0 size:100x40
        offset:0,0 size:0x20
        offset:0,20 size:0x20
    offset:220,0 size:100x100
      offset:0,0 size:99x0
      offset:0,0 size:100x100
        offset:0,0 size:0x20
        offset:0,20 size:0x20
        offset:0,40 size:0x20
        offset:0,60 size:0x20
        offset:0,80 size:0x20
)");
}

TEST(ColumnLayoutTest, ColumnBalancingLinesForcedBreak3) {
  // We have 7+5 lines and 3 columns. There's a forced break after 7 lines, then
  // 5 more lines. There will be another implicit break among the first 7 lines,
  // while the columns will have to fit 5 lines, because of the 5 lines after
  // the forced break. The first column will have 5 lines. The second one will
  // have 2. The third one (after the break) will have 5. The lines are wrapped
  // inside a block child of the multicol container.
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        width: 320px;
        line-height: 20px;
        orphans: 1;
        widows: 1;
      }
    </style>
    <div id="container">
      <div id="parent">
        <div style="width:66px;">
          <br><br><br><br><br><br><br>
          <div style="width:99px; break-before:column;"></div>
          <br><br><br><br><br>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x100
  offset:0,0 size:320x100
    offset:0,0 size:100x100
      offset:0,0 size:66x100
        offset:0,0 size:66x100
          offset:0,0 size:0x20
          offset:0,20 size:0x20
          offset:0,40 size:0x20
          offset:0,60 size:0x20
          offset:0,80 size:0x20
    offset:110,0 size:100x100
      offset:0,0 size:66x100
        offset:0,0 size:66x40
          offset:0,0 size:0x20
          offset:0,20 size:0x20
    offset:220,0 size:100x100
      offset:0,0 size:66x100
        offset:0,0 size:99x0
        offset:0,0 size:66x100
          offset:0,0 size:0x20
          offset:0,20 size:0x20
          offset:0,40 size:0x20
          offset:0,60 size:0x20
          offset:0,80 size:0x20
)");
}

TEST(ColumnLayoutTest, ColumnBalancingLinesAvoidBreakInside) {
  // We have 6 lines and 3 columns. If we make the columns tall enough to hold 2
  // lines each, it should all fit. But then there's a block with 3 lines and
  // break-inside:avoid...
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        width: 320px;
        line-height: 20px;
        orphans: 1;
        widows: 1;
      }
    </style>
    <div id="container">
      <div id="parent">
        <br>
        <div style="break-inside:avoid;">
           <br><br><br>
        </div>
        <br><br>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x60
  offset:0,0 size:320x60
    offset:0,0 size:100x60
      offset:0,0 size:100x20
        offset:0,0 size:0x20
    offset:110,0 size:100x60
      offset:0,0 size:100x60
        offset:0,0 size:0x20
        offset:0,20 size:0x20
        offset:0,40 size:0x20
    offset:220,0 size:100x60
      offset:0,0 size:100x40
        offset:0,0 size:0x20
        offset:0,20 size:0x20
)");
}

TEST(ColumnLayoutTest, ColumnBalancingLinesAvoidBreakInside2) {
  // We have 5 lines and 3 columns. If we make the columns tall enough to hold 2
  // lines each, it should all fit. But then there's a block with 3 lines and
  // break-inside:avoid...
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        width: 320px;
        line-height: 20px;
        orphans: 1;
        widows: 1;
      }
    </style>
    <div id="container">
      <div id="parent">
        <br>
        <div style="break-inside:avoid;">
           <br><br><br>
        </div>
        <br>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x60
  offset:0,0 size:320x60
    offset:0,0 size:100x60
      offset:0,0 size:100x20
        offset:0,0 size:0x20
    offset:110,0 size:100x60
      offset:0,0 size:100x60
        offset:0,0 size:0x20
        offset:0,20 size:0x20
        offset:0,40 size:0x20
    offset:220,0 size:100x60
      offset:0,0 size:100x20
        offset:0,0 size:0x20
)");
}

TEST(ColumnLayoutTest, ColumnBalancingUnderflow) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        width: 320px;
      }
    </style>
    <div id="container">
      <div id="parent">
        <div style="break-inside:avoid; margin-top:-100px; width:55px; height:110px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x10
  offset:0,0 size:320x10
    offset:0,0 size:100x10
      offset:0,-100 size:55x110
)");
}

TEST(ColumnLayoutTest, Nested) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      .outer { columns:3; height:50px; column-fill:auto; width:320px; }
      .inner { columns:2; height:100px; column-fill:auto; padding:1px; }
      .outer, .inner { column-gap:10px; }
      .content { break-inside:avoid; height:20px; }
    </style>
    <div id="container">
      <div class="outer">
        <div class="content" style="width:5px;"></div>
        <div class="inner">
          <div class="content" style="width:10px;"></div>
          <div class="content" style="width:20px;"></div>
          <div class="content" style="width:30px;"></div>
          <div class="content" style="width:40px;"></div>
          <div class="content" style="width:50px;"></div>
          <div class="content" style="width:60px;"></div>
          <div class="content" style="width:70px;"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x50
  offset:0,0 size:320x50
    offset:0,0 size:100x50
      offset:0,0 size:5x20
      offset:0,20 size:100x30
        offset:1,1 size:44x29
          offset:0,0 size:10x20
        offset:55,1 size:44x29
          offset:0,0 size:20x20
    offset:110,0 size:100x50
      offset:0,0 size:100x50
        offset:1,0 size:44x50
          offset:0,0 size:30x20
          offset:0,20 size:40x20
        offset:55,0 size:44x50
          offset:0,0 size:50x20
          offset:0,20 size:60x20
    offset:220,0 size:100x50
      offset:0,0 size:100x22
        offset:1,0 size:44x21
          offset:0,0 size:70x20
)");
}

TEST(ColumnLayoutTest, NestedWithEdibleMargin) {
  // There's a block-start margin after an unforced break. It should be eaten by
  // the fragmentainer boundary.
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      .outer { columns:3; height:50px; column-fill:auto; width:320px; }
      .inner { columns:2; height:100px; column-fill:auto; }
      .outer, .inner { column-gap:10px; }
    </style>
    <div id="container">
      <div class="outer">
        <div class="inner">
          <div style="width:5px; height:80px;"></div>
          <div style="break-inside:avoid; margin-top:30px; width:10px; height:10px;"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x50
  offset:0,0 size:320x50
    offset:0,0 size:100x50
      offset:0,0 size:100x50
        offset:0,0 size:45x50
          offset:0,0 size:5x50
        offset:55,0 size:45x50
          offset:0,0 size:5x30
    offset:110,0 size:100x50
      offset:0,0 size:100x50
        offset:0,0 size:45x50
          offset:0,0 size:10x10
)");
}

TEST(ColumnLayoutTest, NestedNoInnerContent) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      .outer { columns:3; height:50px; column-fill:auto; width:320px; }
      .inner { columns:2; height:100px; column-fill:auto; padding:1px; }
      .outer, .inner { column-gap:10px; }
      .content { break-inside:avoid; height:20px; }
    </style>
    <div id="container">
      <div class="outer">
        <div class="content" style="width:5px;"></div>
        <div class="inner"></div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x50
  offset:0,0 size:320x50
    offset:0,0 size:100x50
      offset:0,0 size:5x20
      offset:0,20 size:100x30
        offset:1,1 size:44x29
    offset:110,0 size:100x50
      offset:0,0 size:100x50
    offset:220,0 size:100x50
      offset:0,0 size:100x22
)");
}

TEST(ColumnLayoutTest, NestedSomeInnerContent) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      .outer { columns:3; height:50px; column-fill:auto; width:320px; }
      .inner { columns:2; height:100px; column-fill:auto; padding:1px; }
      .outer, .inner { column-gap:10px; }
      .content { break-inside:avoid; height:20px; }
    </style>
    <div id="container">
      <div class="outer">
        <div class="content" style="width:5px;"></div>
        <div class="inner">
          <div class="content" style="width:6px;"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x50
  offset:0,0 size:320x50
    offset:0,0 size:100x50
      offset:0,0 size:5x20
      offset:0,20 size:100x30
        offset:1,1 size:44x29
          offset:0,0 size:6x20
    offset:110,0 size:100x50
      offset:0,0 size:100x50
    offset:220,0 size:100x50
      offset:0,0 size:100x22
)");
}

TEST(ColumnLayoutTest, NestedLimitedHeight) {
  // This tests that we don't advance to the next outer fragmentainer when we've
  // reached the bottom of an inner multicol container. We should create inner
  // columns that overflow in the inline direction in that case.
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      .outer { columns:2; height:50px; column-fill:auto; width:210px; }
      .inner { columns:2; height:80px; column-fill:auto; }
      .outer, .inner { column-gap:10px; }
      .content { break-inside:avoid; height:20px; }
    </style>
    <div id="container">
      <div class="outer">
        <div class="content" style="width:5px;"></div>
        <div class="inner">
          <div class="content" style="width:10px;"></div>
          <div class="content" style="width:20px;"></div>
          <div class="content" style="width:30px;"></div>
          <div class="content" style="width:40px;"></div>
          <div class="content" style="width:50px;"></div>
          <div class="content" style="width:60px;"></div>
          <div class="content" style="width:70px;"></div>
          <div class="content" style="width:80px;"></div>
          <div class="content" style="width:90px;"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x50
  offset:0,0 size:210x50
    offset:0,0 size:100x50
      offset:0,0 size:5x20
      offset:0,20 size:100x30
        offset:0,0 size:45x30
          offset:0,0 size:10x20
        offset:55,0 size:45x30
          offset:0,0 size:20x20
    offset:110,0 size:100x50
      offset:0,0 size:100x50
        offset:0,0 size:45x50
          offset:0,0 size:30x20
          offset:0,20 size:40x20
        offset:55,0 size:45x50
          offset:0,0 size:50x20
          offset:0,20 size:60x20
        offset:110,0 size:45x50
          offset:0,0 size:70x20
          offset:0,20 size:80x20
        offset:165,0 size:45x50
          offset:0,0 size:90x20
)");
}

TEST(ColumnLayoutTest, NestedLimitedHeightWithPadding) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      .outer { columns:3; width:320px; height:100px; }
      .inner { columns:2; height:100px; padding-top:50px; }
      .outer, .inner { column-gap:10px; column-fill:auto; }
    </style>
    <div id="container">
      <div class="outer">
        <div class="inner">
          <div style="width:22px; height:200px;"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x100
  offset:0,0 size:320x100
    offset:0,0 size:100x100
      offset:0,0 size:100x100
        offset:0,50 size:45x50
          offset:0,0 size:22x50
        offset:55,50 size:45x50
          offset:0,0 size:22x50
    offset:110,0 size:100x100
      offset:0,0 size:100x50
        offset:0,0 size:45x50
          offset:0,0 size:22x50
        offset:55,0 size:45x50
          offset:0,0 size:22x50
)");
}

TEST(ColumnLayoutTest, NestedUnbalancedInnerAutoHeight) {
  // The fragments generated by an inner multicol are block-size constrained by
  // the outer multicol, so if column-fill is auto, we shouldn't forcefully
  // balance.
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      .outer { columns:2; height:50px; column-fill:auto; width:210px; }
      .inner { columns:2; column-fill:auto; }
      .outer, .inner { column-gap:10px; }
      .content { break-inside:avoid; height:20px; }
    </style>
    <div id="container">
      <div class="outer">
        <div class="inner">
          <div class="content"></div>
          <div class="content"></div>
          <div class="content"></div>
          <div class="content"></div>
          <div class="content"></div>
          <div class="content"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x50
  offset:0,0 size:210x50
    offset:0,0 size:100x50
      offset:0,0 size:100x50
        offset:0,0 size:45x50
          offset:0,0 size:45x20
          offset:0,20 size:45x20
        offset:55,0 size:45x50
          offset:0,0 size:45x20
          offset:0,20 size:45x20
    offset:110,0 size:100x50
      offset:0,0 size:100x40
        offset:0,0 size:45x50
          offset:0,0 size:45x20
          offset:0,20 size:45x20
)");
}

TEST(ColumnLayoutTest, NestedAtOuterBoundary) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      .outer { columns:3; height:100px; width:320px; }
      .inner { columns:2; height:50px; }
      .outer, .inner { column-gap:10px; column-fill:auto; }
    </style>
    <div id="container">
      <div class="outer">
        <div style="width:11px; height:100px;"></div>
        <div class="inner">
          <div style="width:22px; height:70px;"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x100
  offset:0,0 size:320x100
    offset:0,0 size:100x100
      offset:0,0 size:11x100
    offset:110,0 size:100x100
      offset:0,0 size:100x50
        offset:0,0 size:45x50
          offset:0,0 size:22x50
        offset:55,0 size:45x50
          offset:0,0 size:22x20
)");
}

TEST(ColumnLayoutTest, NestedZeroHeightAtOuterBoundary) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      .outer { columns:3; height:100px; width:320px; }
      .inner { columns:2; }
      .outer, .inner { column-gap:10px; column-fill:auto; }
    </style>
    <div id="container">
      <div class="outer">
        <div style="width:11px; height:100px;"></div>
        <div class="inner">
          <div style="width:22px;"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x100
  offset:0,0 size:320x100
    offset:0,0 size:100x100
      offset:0,0 size:11x100
      offset:0,100 size:100x0
        offset:0,0 size:45x0
          offset:0,0 size:22x0
)");
}

TEST(ColumnLayoutTest, NestedWithMarginAtOuterBoundary) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      .outer { columns:3; height:100px; width:320px; }
      .inner { columns:2; height:50px; margin-top:20px; }
      .outer, .inner { column-gap:10px; column-fill:auto; }
    </style>
    <div id="container">
      <div class="outer">
        <div style="width:11px; height:90px;"></div>
        <div class="inner">
          <div style="width:22px; height:70px;"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x100
  offset:0,0 size:320x100
    offset:0,0 size:100x100
      offset:0,0 size:11x90
    offset:110,0 size:100x100
      offset:0,0 size:100x50
        offset:0,0 size:45x50
          offset:0,0 size:22x50
        offset:55,0 size:45x50
          offset:0,0 size:22x20
)");
}

TEST(ColumnLayoutTest, NestedWithTallBorder) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      .outer { columns:3; height:100px; width:320px; }
      .inner { columns:2; height:50px; border-top:100px solid; }
      .outer, .inner { column-gap:10px; column-fill:auto; }
    </style>
    <div id="container">
      <div class="outer">
        <div class="inner">
          <div style="width:22px; height:70px;"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x100
  offset:0,0 size:320x100
    offset:0,0 size:100x100
      offset:0,0 size:100x100
    offset:110,0 size:100x100
      offset:0,0 size:100x50
        offset:0,0 size:45x50
          offset:0,0 size:22x50
        offset:55,0 size:45x50
          offset:0,0 size:22x20
)");
}

TEST(ColumnLayoutTest, NestedWithTallSpanner) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      .outer { columns:3; height:100px; width:320px; column-fill:auto; }
      .inner { columns:2; }
      .outer, .inner { column-gap:10px; }
    </style>
    <div id="container">
      <div class="outer">
        <div class="inner">
          <div style="column-span:all; width:22px; height:100px;"></div>
          <div style="width:22px; height:70px;"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x100
  offset:0,0 size:320x100
    offset:0,0 size:100x100
      offset:0,0 size:100x100
        offset:0,0 size:45x0
        offset:0,0 size:22x100
    offset:110,0 size:100x100
      offset:0,0 size:100x35
        offset:0,0 size:45x35
          offset:0,0 size:22x35
        offset:55,0 size:45x35
          offset:0,0 size:22x35
)");
}

TEST(ColumnLayoutTest, AbsposFitsInOneColumn) {
  EXPECT_EQ(Columns(uR"HTML(
    <div id="container">
      <div style="columns:3; width:320px; height:100px; column-gap:10px; column-fill:auto;">
        <div style="position:relative; width:222px; height:250px;">
          <div style="position:absolute; width:111px; height:50px;"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x100
  offset:0,0 size:320x100
    offset:0,0 size:100x100
      offset:0,0 size:222x100
      offset:0,0 size:111x50
    offset:110,0 size:100x100
      offset:0,0 size:222x100
    offset:220,0 size:100x100
      offset:0,0 size:222x50
)");
}

TEST(ColumnLayoutTest, Spanner) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        width: 320px;
        border: 1px solid;
      }
      .content { break-inside:avoid; height:20px; }
    </style>
    <div id="container">
      <div id="parent">
        <div class="content"></div>
        <div class="content"></div>
        <div class="content"></div>
        <div class="content"></div>
        <div class="content"></div>
        <div style="column-span:all; height:44px;"></div>
        <div class="content"></div>
        <div class="content"></div>
        <div class="content"></div>
        <div class="content"></div>
        <div class="content"></div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x126
  offset:0,0 size:322x126
    offset:1,1 size:100x40
      offset:0,0 size:100x20
      offset:0,20 size:100x20
    offset:111,1 size:100x40
      offset:0,0 size:100x20
      offset:0,20 size:100x20
    offset:221,1 size:100x40
      offset:0,0 size:100x20
    offset:1,41 size:320x44
    offset:1,85 size:100x40
      offset:0,0 size:100x20
      offset:0,20 size:100x20
    offset:111,85 size:100x40
      offset:0,0 size:100x20
      offset:0,20 size:100x20
    offset:221,85 size:100x40
      offset:0,0 size:100x20
)");
}

TEST(ColumnLayoutTest, SpannerWithContent) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        width: 320px;
        border: 1px solid;
      }
      .content { break-inside:avoid; height:20px; }
    </style>
    <div id="container">
      <div id="parent">
        <div class="content"></div>
        <div class="content"></div>
        <div class="content"></div>
        <div class="content"></div>
        <div class="content"></div>
        <div style="column-span:all; padding:1px;">
          <div class="content"></div>
          <div class="content"></div>
          <div class="content"></div>
        </div>
        <div class="content"></div>
        <div class="content"></div>
        <div class="content"></div>
        <div class="content"></div>
        <div class="content"></div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x144
  offset:0,0 size:322x144
    offset:1,1 size:100x40
      offset:0,0 size:100x20
      offset:0,20 size:100x20
    offset:111,1 size:100x40
      offset:0,0 size:100x20
      offset:0,20 size:100x20
    offset:221,1 size:100x40
      offset:0,0 size:100x20
    offset:1,41 size:320x62
      offset:1,1 size:318x20
      offset:1,21 size:318x20
      offset:1,41 size:318x20
    offset:1,103 size:100x40
      offset:0,0 size:100x20
      offset:0,20 size:100x20
    offset:111,103 size:100x40
      offset:0,0 size:100x20
      offset:0,20 size:100x20
    offset:221,103 size:100x40
      offset:0,0 size:100x20
)");
}

TEST(ColumnLayoutTest, TwoSpannersPercentWidth) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        width: 320px;
        border: 1px solid;
      }
      .content { break-inside:avoid; height:20px; }
    </style>
    <div id="container">
      <div id="parent">
        <div class="content"></div>
        <div class="content"></div>
        <div class="content"></div>
        <div class="content"></div>
        <div class="content"></div>
        <div style="column-span:all; width:50%; height:44px;"></div>
        <div style="column-span:all; width:50%; height:1px;"></div>
        <div class="content"></div>
        <div class="content"></div>
        <div class="content"></div>
        <div class="content"></div>
        <div class="content"></div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x127
  offset:0,0 size:322x127
    offset:1,1 size:100x40
      offset:0,0 size:100x20
      offset:0,20 size:100x20
    offset:111,1 size:100x40
      offset:0,0 size:100x20
      offset:0,20 size:100x20
    offset:221,1 size:100x40
      offset:0,0 size:100x20
    offset:1,41 size:160x44
    offset:1,85 size:160x1
    offset:1,86 size:100x40
      offset:0,0 size:100x20
      offset:0,20 size:100x20
    offset:111,86 size:100x40
      offset:0,0 size:100x20
      offset:0,20 size:100x20
    offset:221,86 size:100x40
      offset:0,0 size:100x20
)");
}

TEST(ColumnLayoutTest, SpannerNoBalancing) {
  // Even if column-fill is auto and block-size is restricted, we have to
  // balance column contents in front of a spanner (but not after).
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        column-fill: auto;
        height: 200px;
        width: 320px;
        border: 1px solid;
      }
      .content { break-inside:avoid; height:20px; }
    </style>
    <div id="container">
      <div id="parent">
        <div class="content"></div>
        <div class="content"></div>
        <div class="content"></div>
        <div class="content"></div>
        <div class="content"></div>
        <div style="column-span:all; height:44px;"></div>
        <div class="content"></div>
        <div class="content"></div>
        <div class="content"></div>
        <div class="content"></div>
        <div class="content"></div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x202
  offset:0,0 size:322x202
    offset:1,1 size:100x40
      offset:0,0 size:100x20
      offset:0,20 size:100x20
    offset:111,1 size:100x40
      offset:0,0 size:100x20
      offset:0,20 size:100x20
    offset:221,1 size:100x40
      offset:0,0 size:100x20
    offset:1,41 size:320x44
    offset:1,85 size:100x116
      offset:0,0 size:100x20
      offset:0,20 size:100x20
      offset:0,40 size:100x20
      offset:0,60 size:100x20
      offset:0,80 size:100x20
)");
}

TEST(ColumnLayoutTest, SpannerAtStart) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        width: 320px;
        border: 1px solid;
      }
      .content { break-inside:avoid; height:20px; }
    </style>
    <div id="container">
      <div id="parent">
        <div style="column-span:all; height:44px;"></div>
        <div class="content"></div>
        <div class="content"></div>
        <div class="content"></div>
        <div class="content"></div>
        <div class="content"></div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x86
  offset:0,0 size:322x86
    offset:1,1 size:100x0
    offset:1,1 size:320x44
    offset:1,45 size:100x40
      offset:0,0 size:100x20
      offset:0,20 size:100x20
    offset:111,45 size:100x40
      offset:0,0 size:100x20
      offset:0,20 size:100x20
    offset:221,45 size:100x40
      offset:0,0 size:100x20
)");
}

TEST(ColumnLayoutTest, SpannerAtEnd) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        width: 320px;
        border: 1px solid;
      }
      .content { break-inside:avoid; height:20px; }
    </style>
    <div id="container">
      <div id="parent">
        <div class="content"></div>
        <div class="content"></div>
        <div class="content"></div>
        <div class="content"></div>
        <div class="content"></div>
        <div style="column-span:all; height:44px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x86
  offset:0,0 size:322x86
    offset:1,1 size:100x40
      offset:0,0 size:100x20
      offset:0,20 size:100x20
    offset:111,1 size:100x40
      offset:0,0 size:100x20
      offset:0,20 size:100x20
    offset:221,1 size:100x40
      offset:0,0 size:100x20
    offset:1,41 size:320x44
)");
}

TEST(ColumnLayoutTest, SpannerAlone) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        width: 320px;
        border: 1px solid;
      }
    </style>
    <div id="container">
      <div id="parent">
        <div style="column-span:all; height:44px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x46
  offset:0,0 size:322x46
    offset:1,1 size:100x0
    offset:1,1 size:320x44
)");
}

TEST(ColumnLayoutTest, SpannerInBlock) {
  // Spanners don't have to be direct children of the multicol container, but
  // have to be defined in the same block formatting context as the one
  // established by the multicol container.
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        width: 320px;
        border: 1px solid;
      }
    </style>
    <div id="container">
      <div id="parent">
        <div style="width:11px;">
          <div style="column-span:all; height:44px;"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x46
  offset:0,0 size:322x46
    offset:1,1 size:100x0
      offset:0,0 size:11x0
    offset:1,1 size:320x44
    offset:1,45 size:100x0
      offset:0,0 size:11x0
)");
}

TEST(ColumnLayoutTest, SpannerWithSiblingsInBlock) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        width: 320px;
        border: 1px solid;
      }
      .content { break-inside:avoid; height:20px; }
    </style>
    <div id="container">
      <div id="parent">
        <div style="width:11px;">
          <div style="column-span:all; height:44px;"></div>
          <div class="content"></div>
          <div class="content"></div>
          <div class="content"></div>
          <div class="content"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x86
  offset:0,0 size:322x86
    offset:1,1 size:100x0
      offset:0,0 size:11x0
    offset:1,1 size:320x44
    offset:1,45 size:100x40
      offset:0,0 size:11x40
        offset:0,0 size:11x20
        offset:0,20 size:11x20
    offset:111,45 size:100x40
      offset:0,0 size:11x40
        offset:0,0 size:11x20
        offset:0,20 size:11x20
)");
}

TEST(ColumnLayoutTest, SpannerInBlockWithSiblings) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        width: 320px;
        border: 1px solid;
      }
      .content { break-inside:avoid; height:20px; }
    </style>
    <div id="container">
      <div id="parent">
        <div style="width:11px;">
          <div style="column-span:all; height:44px;"></div>
        </div>
        <div class="content"></div>
        <div class="content"></div>
        <div class="content"></div>
        <div class="content"></div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x86
  offset:0,0 size:322x86
    offset:1,1 size:100x0
      offset:0,0 size:11x0
    offset:1,1 size:320x44
    offset:1,45 size:100x40
      offset:0,0 size:11x0
      offset:0,0 size:100x20
      offset:0,20 size:100x20
    offset:111,45 size:100x40
      offset:0,0 size:100x20
      offset:0,20 size:100x20
)");
}

TEST(ColumnLayoutTest, SpannerMargins) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        width: 320px;
      }
      .content { break-inside:avoid; height:20px; }
    </style>
    <div id="container">
      <div id="parent">
        <div style="column-span:all; margin:10px; width:33px; height:10px;"></div>
        <div class="content"></div>
        <div style="column-span:all; margin:10px auto; width:44px; height:10px;"></div>
        <div style="column-span:all; margin:20px; width:55px;"></div>
        <div style="column-span:all; margin:10px; width:66px; height:10px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x130
  offset:0,0 size:320x130
    offset:0,0 size:100x0
    offset:10,10 size:33x10
    offset:0,30 size:100x20
      offset:0,0 size:100x20
    offset:138,60 size:44x10
    offset:20,90 size:55x0
    offset:10,110 size:66x10
)");
}

TEST(ColumnLayoutTest, SpannerMarginsRtl) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        width: 320px;
        direction: rtl;
      }
      .content { break-inside:avoid; height:20px; }
    </style>
    <div id="container">
      <div id="parent">
        <div style="column-span:all; margin:10px; width:33px; height:10px;"></div>
        <div class="content"></div>
        <div style="column-span:all; margin:10px auto; width:44px; height:10px;"></div>
        <div style="column-span:all; margin:20px; width:55px;"></div>
        <div style="column-span:all; margin:10px; width:66px; height:10px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x130
  offset:0,0 size:320x130
    offset:220,0 size:100x0
    offset:277,10 size:33x10
    offset:220,30 size:100x20
      offset:0,0 size:100x20
    offset:138,60 size:44x10
    offset:245,90 size:55x0
    offset:244,110 size:66x10
)");
}

TEST(ColumnLayoutTest, FixedSizeMulticolWithSpanner) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        column-fill: auto;
        width: 320px;
        height: 300px;
      }
    </style>
    <div id="container">
      <div id="parent">
        <div style="width:33px; height:300px;"></div>
        <div style="column-span:all; width:44px; height:50px;"></div>
        <div style="width:55px; height:450px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x300
  offset:0,0 size:320x300
    offset:0,0 size:100x100
      offset:0,0 size:33x100
    offset:110,0 size:100x100
      offset:0,0 size:33x100
    offset:220,0 size:100x100
      offset:0,0 size:33x100
    offset:0,100 size:44x50
    offset:0,150 size:100x150
      offset:0,0 size:55x150
    offset:110,150 size:100x150
      offset:0,0 size:55x150
    offset:220,150 size:100x150
      offset:0,0 size:55x150
)");
}

TEST(ColumnLayoutTest, MarginAndBorderTopWithSpanner) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        width: 320px;
      }
    </style>
    <div id="container">
      <div id="parent">
        <div style="width:22px; margin-top:200px; border-top:100px solid;">
          <div style="column-span:all; width:33px; height:100px;"></div>
          <div style="width:44px; height:300px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x500
  offset:0,0 size:320x500
    offset:0,0 size:100x300
      offset:0,200 size:22x100
    offset:0,300 size:33x100
    offset:0,400 size:100x100
      offset:0,0 size:22x100
        offset:0,0 size:44x100
    offset:110,400 size:100x100
      offset:0,0 size:22x100
        offset:0,0 size:44x100
    offset:220,400 size:100x100
      offset:0,0 size:22x100
        offset:0,0 size:44x100
)");
}

TEST(ColumnLayoutTest, BreakInsideSpannerWithMargins) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        width: 320px;
        column-fill: auto;
        height: 100px;
      }
    </style>
    <div id="container">
      <div id="parent">
        <div style="columns:2; column-gap:0;">
          <div style="column-span:all; margin-top:10px; margin-bottom:20px; width:33px; height:100px;"></div>
          <div style="column-span:all; width:44px; height:10px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x100
  offset:0,0 size:320x100
    offset:0,0 size:100x100
      offset:0,0 size:100x100
        offset:0,0 size:50x0
        offset:0,10 size:33x90
    offset:110,0 size:100x100
      offset:0,0 size:100x40
        offset:0,0 size:33x10
        offset:0,30 size:44x10
)");
}

TEST(ColumnLayoutTest, InvalidSpanners) {
  // Spanners cannot exist inside new formatting context roots. They will just
  // be treated as normal column content then.
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #parent {
        columns: 3;
        column-gap: 10px;
        width: 320px;
        border: 1px solid;
      }
    </style>
    <div id="container">
      <div id="parent">
        <div style="float:left; width:10px;">
          <div style="column-span:all; height:30px;"></div>
        </div>
        <div style="display:flow-root;">
          <div style="column-span:all; height:30px;"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x12
  offset:0,0 size:322x12
    offset:1,1 size:100x10
      offset:0,0 size:10x10
        offset:0,0 size:10x10
      offset:10,0 size:90x10
        offset:0,0 size:90x10
    offset:111,1 size:100x10
      offset:0,0 size:10x10
        offset:0,0 size:10x10
      offset:10,0 size:90x10
        offset:0,0 size:90x10
    offset:221,1 size:100x10
      offset:0,0 size:10x10
        offset:0,0 size:10x10
      offset:10,0 size:90x10
        offset:0,0 size:90x10
)");
}

TEST(ColumnLayoutTest, BreakInsideSpanner) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      .outer { columns:3; height:50px; column-fill:auto; width:320px; }
      .inner { columns:2; height:100px; column-fill:auto; padding:1px; }
      .outer, .inner { column-gap:10px; }
      .content { break-inside:avoid; height:20px; }
    </style>
    <div id="container">
      <div class="outer">
        <div class="content"></div>
        <div class="inner">
          <div class="content"></div>
          <div class="content"></div>
          <div style="column-span:all; height:35px;"></div>
          <div class="content" style="width:7px;"></div>
          <div class="content" style="width:8px;"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x50
  offset:0,0 size:320x50
    offset:0,0 size:100x50
      offset:0,0 size:100x20
      offset:0,20 size:100x30
        offset:1,1 size:44x20
          offset:0,0 size:44x20
        offset:55,1 size:44x20
          offset:0,0 size:44x20
        offset:1,21 size:98x9
    offset:110,0 size:100x50
      offset:0,0 size:100x50
        offset:1,0 size:98x26
        offset:1,26 size:44x24
          offset:0,0 size:7x20
        offset:55,26 size:44x24
          offset:0,0 size:8x20
    offset:220,0 size:100x50
      offset:0,0 size:100x22
)");
}

TEST(ColumnLayoutTest, BreakInsideSpannerTwice) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      .outer { columns:3; height:50px; column-fill:auto; width:320px; }
      .inner { columns:2; height:150px; column-fill:auto; padding:1px; }
      .outer, .inner { column-gap:10px; }
      .content { break-inside:avoid; height:20px; }
    </style>
    <div id="container">
      <div class="outer">
        <div class="content"></div>
        <div class="inner">
          <div class="content"></div>
          <div class="content"></div>
          <div style="column-span:all; height:85px;"></div>
          <div class="content" style="width:7px;"></div>
          <div class="content" style="width:8px;"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x50
  offset:0,0 size:320x50
    offset:0,0 size:100x50
      offset:0,0 size:100x20
      offset:0,20 size:100x30
        offset:1,1 size:44x20
          offset:0,0 size:44x20
        offset:55,1 size:44x20
          offset:0,0 size:44x20
        offset:1,21 size:98x9
    offset:110,0 size:100x50
      offset:0,0 size:100x50
        offset:1,0 size:98x50
    offset:220,0 size:100x50
      offset:0,0 size:100x50
        offset:1,0 size:98x26
        offset:1,26 size:44x24
          offset:0,0 size:7x20
        offset:55,26 size:44x24
          offset:0,0 size:8x20
    offset:330,0 size:100x50
      offset:0,0 size:100x22
)");
}

TEST(ColumnLayoutTest, BreakInsideSpannerWithContent) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      .outer { columns:3; height:50px; column-fill:auto; width:320px; }
      .inner { columns:2; height:98px; column-fill:auto; padding:1px; }
      .outer, .inner { column-gap:10px; }
      .content { break-inside:avoid; height:20px; }
    </style>
    <div id="container">
      <div class="outer">
        <div class="inner">
          <div class="content"></div>
          <div class="content"></div>
          <div style="column-span:all;">
            <div style="width:3px;" class="content"></div>
            <div style="width:4px;" class="content"></div>
          </div>
          <div class="content" style="width:7px;"></div>
          <div class="content" style="width:8px;"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x50
  offset:0,0 size:320x50
    offset:0,0 size:100x50
      offset:0,0 size:100x50
        offset:1,1 size:44x20
          offset:0,0 size:44x20
        offset:55,1 size:44x20
          offset:0,0 size:44x20
        offset:1,21 size:98x29
          offset:0,0 size:3x20
    offset:110,0 size:100x50
      offset:0,0 size:100x50
        offset:1,0 size:98x20
          offset:0,0 size:4x20
        offset:1,20 size:44x29
          offset:0,0 size:7x20
        offset:55,20 size:44x29
          offset:0,0 size:8x20
)");
}

TEST(ColumnLayoutTest, ForcedBreakBetweenSpanners) {
  // There are two spanners in a nested multicol. They could fit in the same
  // outer column, but there's a forced break between them.
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      .outer { columns:3; height:100px; column-fill:auto; column-gap:10px; width:320px; }
      .inner { columns:2; column-gap:0; }
    </style>
    <div id="container">
      <div class="outer">
        <div class="inner">
          <div style="column-span:all; break-inside:avoid; width:55px; height:40px;"></div>
          <div style="column-span:all; break-before:column; break-inside:avoid; width:66px; height:40px;"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x100
  offset:0,0 size:320x100
    offset:0,0 size:100x100
      offset:0,0 size:100x100
        offset:0,0 size:50x0
        offset:0,0 size:55x40
    offset:110,0 size:100x100
      offset:0,0 size:100x40
        offset:0,0 size:66x40
)");
}

TEST(ColumnLayoutTest, ForcedBreakBetweenSpanners2) {
  // There are two spanners in a nested multicol. They could fit in the same
  // outer column, but there's a forced break between them.
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      .outer { columns:3; height:100px; column-fill:auto; column-gap:10px; width:320px; }
      .inner { columns:2; column-gap:0; }
    </style>
    <div id="container">
      <div class="outer">
        <div class="inner">
          <div style="column-span:all; break-after:column; break-inside:avoid; width:55px; height:40px;"></div>
          <div style="column-span:all; break-inside:avoid; width:66px; height:40px;"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x100
  offset:0,0 size:320x100
    offset:0,0 size:100x100
      offset:0,0 size:100x100
        offset:0,0 size:50x0
        offset:0,0 size:55x40
    offset:110,0 size:100x100
      offset:0,0 size:100x40
        offset:0,0 size:66x40
)");
}

TEST(ColumnLayoutTest, ForcedBreakBetweenSpanners3) {
  // There are two spanners in a nested multicol. They could fit in the same
  // outer column, but there's a forced break after the last child of the first
  // spanner.
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      .outer { columns:3; height:100px; column-fill:auto; column-gap:10px; width:320px; }
      .inner { columns:2; column-gap:0; }
    </style>
    <div id="container">
      <div class="outer">
        <div class="inner">
          <div style="column-span:all; break-inside:avoid; width:55px; height:40px;">
            <div style="width:33px; height:10px;"></div>
            <div style="break-after:column; width:44px; height:10px;"></div>
          </div>
          <div style="column-span:all; break-inside:avoid; width:66px; height:40px;"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x100
  offset:0,0 size:320x100
    offset:0,0 size:100x100
      offset:0,0 size:100x100
        offset:0,0 size:50x0
        offset:0,0 size:55x40
          offset:0,0 size:33x10
          offset:0,10 size:44x10
    offset:110,0 size:100x100
      offset:0,0 size:100x40
        offset:0,0 size:66x40
)");
}

TEST(ColumnLayoutTest, ForcedBreakBetweenSpanners4) {
  // There are two spanners in a nested multicol. They could fit in the same
  // outer column, but there's a forced break before the first child of the
  // last spanner.
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      .outer { columns:3; height:100px; column-fill:auto; column-gap:10px; width:320px; }
      .inner { columns:2; column-gap:0; }
    </style>
    <div id="container">
      <div class="outer">
        <div class="inner">
          <div style="column-span:all; break-inside:avoid; width:55px; height:40px;"></div>
          <div style="column-span:all; break-inside:avoid; width:66px; height:40px;">
            <div style="break-before:column; width:33px; height:10px;"></div>
            <div style="width:44px; height:10px;"></div>
          </div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x100
  offset:0,0 size:320x100
    offset:0,0 size:100x100
      offset:0,0 size:100x100
        offset:0,0 size:50x0
        offset:0,0 size:55x40
    offset:110,0 size:100x100
      offset:0,0 size:100x40
        offset:0,0 size:66x40
          offset:0,0 size:33x10
          offset:0,10 size:44x10
)");
}

TEST(ColumnLayoutTest, ForcedBreakBetweenSpanners5) {
  // There are two spanners in a nested multicol. They could fit in the same
  // outer column, but there's a forced break between them. The second spanner
  // has a top margin, which should be retained, due to the forced break.
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      .outer { columns:3; height:100px; column-fill:auto; column-gap:10px; width:320px; }
      .inner { columns:2; column-gap:0; }
    </style>
    <div id="container">
      <div class="outer">
        <div class="inner">
          <div style="column-span:all; break-inside:avoid; width:55px; height:40px;"></div>
          <div style="column-span:all; break-before:column; break-inside:avoid; width:66px; height:40px; margin-top:10px;"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x100
  offset:0,0 size:320x100
    offset:0,0 size:100x100
      offset:0,0 size:100x100
        offset:0,0 size:50x0
        offset:0,0 size:55x40
    offset:110,0 size:100x100
      offset:0,0 size:100x50
        offset:0,10 size:66x40
)");
}

TEST(ColumnLayoutTest, SoftBreakBetweenSpanners) {
  // There are two spanners in a nested multicol. They won't fit in the same
  // outer column, and we don't want to break inside. So we should break between
  // them.
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      .outer { columns:3; height:100px; column-fill:auto; column-gap:10px; width:320px; }
      .inner { columns:2; column-gap:0; }
    </style>
    <div id="container">
      <div class="outer">
        <div class="inner">
          <div style="column-span:all; break-inside:avoid; width:55px; height:60px;"></div>
          <div style="column-span:all; break-inside:avoid; width:66px; height:60px;"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x100
  offset:0,0 size:320x100
    offset:0,0 size:100x100
      offset:0,0 size:100x100
        offset:0,0 size:50x0
        offset:0,0 size:55x60
    offset:110,0 size:100x100
      offset:0,0 size:100x60
        offset:0,0 size:66x60
)");
}

TEST(ColumnLayoutTest, SoftBreakBetweenSpanners2) {
  // There are two spanners in a nested multicol. They won't fit in the same
  // outer column, and we don't want to break inside. So we should break between
  // them. The second spanner has a top margin, but it should be truncated since
  // it's at a soft break.
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      .outer { columns:3; height:100px; column-fill:auto; column-gap:10px; width:320px; }
      .inner { columns:2; column-gap:0; }
    </style>
    <div id="container">
      <div class="outer">
        <div class="inner">
          <div style="column-span:all; break-inside:avoid; width:55px; height:60px;"></div>
          <div style="column-span:all; break-inside:avoid; width:66px; height:60px; margin-top:10px;"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x100
  offset:0,0 size:320x100
    offset:0,0 size:100x100
      offset:0,0 size:100x100
        offset:0,0 size:50x0
        offset:0,0 size:55x60
    offset:110,0 size:100x100
      offset:0,0 size:100x60
        offset:0,0 size:66x60
)");
}

TEST(ColumnLayoutTest, AvoidSoftBreakBetweenSpanners) {
  // There are three spanners in a nested multicol. The first two could fit in
  // the same outer column, but the third one is too tall, and we also don't
  // want to break before that one.So we should break between the two first
  // spanners.
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      .outer { columns:3; height:100px; column-fill:auto; column-gap:10px; width:320px; }
      .inner { columns:2; column-gap:0; }
    </style>
    <div id="container">
      <div class="outer">
        <div class="inner">
          <div style="column-span:all; break-inside:avoid; width:55px; height:40px;"></div>
          <div style="column-span:all; break-inside:avoid; width:66px; height:40px;"></div>
          <div style="column-span:all; break-inside:avoid; break-before:avoid; width:77px; height:60px;"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x100
  offset:0,0 size:320x100
    offset:0,0 size:100x100
      offset:0,0 size:100x100
        offset:0,0 size:50x0
        offset:0,0 size:55x40
    offset:110,0 size:100x100
      offset:0,0 size:100x100
        offset:0,0 size:66x40
        offset:0,40 size:77x60
)");
}

TEST(ColumnLayoutTest, AvoidSoftBreakBetweenSpanners2) {
  // There are two spanners in a nested multicol. They won't fit in the same
  // outer column, but we don't want to break inside the second one, and also
  // not between the spanners. The first spanner is breakable, so we should
  // break at the most appealing breakpoint there, i.e. before its last child.
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      .outer { columns:3; height:100px; column-fill:auto; column-gap:10px; width:320px; }
      .inner { columns:2; column-gap:0; }
      .content { break-inside:avoid; height:20px; }
    </style>
    <div id="container">
      <div class="outer">
        <div class="inner">
          <div style="column-span:all; width:11px;">
            <div class="content" style="width:22px;"></div>
            <div class="content" style="width:33px;"></div>
            <div class="content" style="width:44px;"></div>
          </div>
          <div style="column-span:all; break-inside:avoid; break-before:avoid; width:55px; height:60px;"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x100
  offset:0,0 size:320x100
    offset:0,0 size:100x100
      offset:0,0 size:100x100
        offset:0,0 size:50x0
        offset:0,0 size:11x100
          offset:0,0 size:22x20
          offset:0,20 size:33x20
    offset:110,0 size:100x100
      offset:0,0 size:100x80
        offset:0,0 size:11x20
          offset:0,0 size:44x20
        offset:0,20 size:55x60
)");
}

TEST(ColumnLayoutTest, AvoidSoftBreakBetweenSpanners3) {
  // Violate orphans and widows requests rather than break-between avoidance
  // requests.
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      .outer {
        columns:3;
        height:100px;
        column-fill:auto;
        column-gap:10px;
        width:320px;
        line-height: 20px;
        orphans: 3;
        widows: 3;
      }
      .inner { columns:2; column-gap:0; }
    </style>
    <div id="container">
      <div class="outer">
        <div class="inner">
          <div style="column-span:all; width:11px;">
            <br>
            <br>
            <br>
          </div>
          <div style="column-span:all; break-inside:avoid; break-before:avoid; width:55px; height:60px;"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x100
  offset:0,0 size:320x100
    offset:0,0 size:100x100
      offset:0,0 size:100x100
        offset:0,0 size:50x0
        offset:0,0 size:11x100
          offset:0,0 size:0x20
          offset:0,20 size:0x20
    offset:110,0 size:100x100
      offset:0,0 size:100x80
        offset:0,0 size:11x20
          offset:0,0 size:0x20
        offset:0,20 size:55x60
)");
}

TEST(ColumnLayoutTest, SoftBreakBetweenRowAndSpanner) {
  // We have a nested multicol with some column content, followed by a
  // spanner. Everything won't fit in the same outer column, and we don't want
  // to break inside the spanner. Break between the row of columns and the
  // spanner.
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      .outer {
        columns:3;
        height:100px;
        column-fill:auto;
        column-gap:10px;
        width:320px;
      }
      .inner { columns:2; column-gap:10px; }
      .content { break-inside:avoid; height:20px; }
    </style>
    <div id="container">
      <div class="outer">
        <div class="inner">
          <div class="content" style="width:11px;"></div>
          <div class="content" style="width:22px;"></div>
          <div class="content" style="width:33px;"></div>
          <div style="column-span:all; break-inside:avoid; width:44px; height:70px;"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x100
  offset:0,0 size:320x100
    offset:0,0 size:100x100
      offset:0,0 size:100x100
        offset:0,0 size:45x40
          offset:0,0 size:11x20
          offset:0,20 size:22x20
        offset:55,0 size:45x40
          offset:0,0 size:33x20
    offset:110,0 size:100x100
      offset:0,0 size:100x70
        offset:0,0 size:44x70
)");
}

TEST(ColumnLayoutTest, SpannerAsMulticol) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      .outer { columns:3; height:50px; column-fill:auto; width:320px; }
      .middle { columns:2; height:140px; column-fill:auto; }
      .inner { column-span:all; columns:2; height:80px; column-fill:auto; }
      .outer, .middle, .inner { column-gap:10px; }
      .content { break-inside:avoid; height:20px; }
    </style>
    <div id="container">
      <div class="outer">
        <div class="middle">
          <div class="inner">
            <div class="content" style="width:131px;"></div>
            <div class="content" style="width:132px;"></div>
            <div class="content" style="width:133px;"></div>
            <div class="content" style="width:134px;"></div>
            <div class="content" style="width:135px;"></div>
            <div class="content" style="width:136px;"></div>
          </div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x50
  offset:0,0 size:320x50
    offset:0,0 size:100x50
      offset:0,0 size:100x50
        offset:0,0 size:45x0
        offset:0,0 size:100x50
          offset:0,0 size:45x50
            offset:0,0 size:131x20
            offset:0,20 size:132x20
          offset:55,0 size:45x50
            offset:0,0 size:133x20
            offset:0,20 size:134x20
    offset:110,0 size:100x50
      offset:0,0 size:100x50
        offset:0,0 size:100x30
          offset:0,0 size:45x30
            offset:0,0 size:135x20
          offset:55,0 size:45x30
            offset:0,0 size:136x20
    offset:220,0 size:100x50
      offset:0,0 size:100x40
)");
}

// The multicol container here contains two inline-blocks with a line break
// opportunity between them. We'll test what min/max values we get for the
// multicol container when specifying both column-count and column-width, only
// column-count, and only column-width.
TEST(ColumnLayoutTest, MinMax) {
  const DocumentWithColumns document(
      uR"HTML(
    <style>
      .multicol {
        column-gap: 10px;
        width: fit-content;
      }
      span { display:inline-block; width:50px; height:50px; }
    </style>
    <div class="multicol" id="both" style="columns: 3 80px">
      <div>
        <span></span><wbr><span></span>
      </div>
    </div>
    <div class="multicol" id="count" style="columns: 3">
      <div>
        <span></span><wbr><span></span>
      </div>
    </div>
    <div class="multicol" id="width" style="columns: 80px">
      <div>
        <span></span><wbr><span></span>
      </div>
    </div>
  )HTML");
  const auto sizes = [&](std::u16string_view id) {
    const BlockNode node(&document.Box(id));
    const MinMaxSizes result =
        node.ComputeMinMaxSizes(WritingMode::kHorizontalTb, SizeType::kContent,
                                SpaceFor(node),
                                MinMaxSizesInput::Unconstrained())
            .sizes;
    return base::StrCat(
        {ToText(result.min_size), " ", ToText(result.max_size)});
  };

  // Both column-count and column-width set. See
  // https://www.w3.org/TR/2016/WD-css-sizing-3-20160510/#multicol-intrinsic
  // (which is the only thing resembling spec that we currently have); in
  // particular, if column-width is non-auto, we ignore column-count for min
  // inline-size, and also clamp it down to the specified column-width.
  EXPECT_EQ(sizes(u"both"), "50 320");
  // Only column-count set.
  EXPECT_EQ(sizes(u"count"), "170 320");
  // Only column-width set.
  EXPECT_EQ(sizes(u"width"), "50 100");
}

// Each fragment of a box has a quad of its own.
TEST(ColumnLayoutTest, RectsOfFragments) {
  const DocumentWithColumns document(
      uR"HTML(
    <style>
      body { margin: 0 }
      #multicol { columns: 3; column-gap: 10px; column-fill: auto;
                  width: 320px; height: 100px }
    </style>
    <div id="multicol">
      <div style="height: 60px"></div>
      <div id="broken" style="height: 150px"></div>
    </div>
  )HTML");
  EXPECT_EQ(document.Fragments(u"broken"), "100x40 100x100 100x10");
  EXPECT_EQ(document.Rects(u"broken"),
            "0,60 100x40; 110,0 100x100; 220,0 100x10");
}

// A hit test finds each fragment of a box in its own column, with a layer and
// without.
TEST(ColumnLayoutTest, HitTestFragments) {
  for (const std::u16string_view style :
       {u"", u"position: relative", u"overflow: hidden",
        u"position: relative; z-index: 1", u"transform: translate(0)"}) {
    const DocumentWithColumns document(
        base::StrCat({uR"HTML(
    <style>
      body { margin: 0 }
      #multicol { columns: 3; column-gap: 10px; column-fill: auto;
                  width: 320px; height: 100px }
    </style>
    <div id="multicol">
      <div id="first" style="height: 60px"></div>
      <div id="broken" style="height: 150px; )HTML",
                      style,
                      uR"HTML(">
        <div style="height: 100px"></div>
        <div id="inner" style="height: 50px"></div>
      </div>
    </div>
  )HTML"}));
    EXPECT_EQ(document.HitTest(50, 30), "first");
    EXPECT_EQ(document.HitTest(50, 80), "div");
    EXPECT_EQ(document.HitTest(105, 80), "multicol");
    EXPECT_EQ(document.HitTest(150, 30), "div");
    EXPECT_EQ(document.HitTest(150, 80), "inner");
    EXPECT_EQ(document.HitTest(250, 5), "inner");
    EXPECT_EQ(document.HitTest(250, 50), "multicol");
  }
}

// Chrome never finishes such a page, whose columns are 1px high.
TEST(ColumnLayoutTest, ColumnLimit) {
  const DocumentWithColumns document(
      uR"HTML(
    <style>
      #multicol { columns: 1px; column-gap: 0; column-fill: auto;
                  width: 100px; height: 1px }
    </style>
    <div id="multicol"><div id="tall" style="height: 10000000px"></div></div>
  )HTML");
  EXPECT_EQ(document.Box(u"tall").PhysicalFragmentCount(), 100000u);
  EXPECT_TRUE(document.View().HasStandInLayout());
}

}  // namespace mitto
