// Copyright 2017 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Blink's tests of columns: their rows and spanners, how they are balanced,
// columns in columns, and positioned boxes in columns.
// block_fragmentation_test.cc has those of what breaks in the flow of a column.
//
// Upstream: third_party/blink/renderer/core/layout/column_layout_algorithm_test.cc
// Upstream: third_party/blink/renderer/core/layout/fragmentation_test.cc
// Upstream: third_party/blink/renderer/core/layout/layout_block_flow_test.cc
// Upstream: third_party/blink/renderer/core/layout/layout_box_test.cc
// Upstream: third_party/blink/renderer/core/layout/layout_object_test.cc
// Upstream: third_party/blink/renderer/core/layout/out_of_flow_layout_part_test.cc
// Upstream: third_party/blink/renderer/core/paint/paint_layer_test.cc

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
#include "mitto/layout/block_break_token.h"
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

  // The offsets of the fragments of a box from its first.
  std::string Offsets(std::u16string_view id) const {
    const LayoutBox& box = Box(id);
    std::vector<std::string> offsets;
    for (size_t i = 0; i < box.PhysicalFragmentCount(); ++i) {
      const PhysicalOffset offset =
          box.GetPhysicalFragment(i)->OffsetFromOwnerLayoutBox();
      offsets.push_back(
          base::StrCat({ToText(offset.left), ",", ToText(offset.top)}));
    }
    return base::JoinString(offsets, " ");
  }

  // The rects of the quads of a box in the page, or in the box `ancestor`.
  std::string Rects(std::u16string_view id,
                    std::u16string_view ancestor = {}) const {
    std::vector<gfx::QuadF> quads;
    QuadsInAncestor(Box(id), quads, ancestor.empty() ? nullptr : &Box(ancestor),
                    {});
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

  // How each child of a multicol container ends: the number of its break token,
  // the block-size used up to there, how many children go on, and whether a
  // spanner caused the break.
  std::string BreakTokens(std::u16string_view id) const {
    std::vector<std::string> tokens;
    for (const PhysicalFragmentLink& link :
         Box(id).GetPhysicalFragment(0)->Children()) {
      const auto& child = To<PhysicalBoxFragment>(*link);
      const BlockBreakToken* const token = child.GetBreakToken();
      if (child.IsColumnSpanAll()) {
        tokens.emplace_back("spanner");
      } else if (!token) {
        tokens.emplace_back("none");
      } else {
        const size_t children = token->ChildBreakTokens().size();
        tokens.push_back(base::StrCat(
            {base::NumberToString(token->SequenceNumber()), ": ",
             ToText(token->ConsumedBlockSize()), "px, ",
             base::NumberToString(children),
             children == 1 ? " child" : " children",
             token->IsCausedByColumnSpanner() ? ", spanner" : ""}));
      }
    }
    return base::JoinString(tokens, "; ");
  }

  // What the first fragment of a box has in it.
  std::string Content(std::u16string_view id) const {
    std::string text;
    AppendContent(*Box(id).GetPhysicalFragment(0), "", text);
    return text;
  }

  // Whether a column of `multicol` holds the positioned box itself.
  bool IsInColumn(std::u16string_view id, std::u16string_view multicol) const {
    for (const PhysicalFragmentLink& column :
         Box(multicol).GetPhysicalFragment(0)->Children()) {
      const auto& fragment = To<PhysicalBoxFragment>(*column);
      for (const PhysicalFragmentLink& child : fragment.Children()) {
        if (child->GetLayoutObject() == &Box(id)) {
          return fragment.HasOutOfFlowFragmentChild();
        }
      }
    }
    return false;
  }

  // Sets the `style` of an element and lays out again.
  void SetStyle(std::u16string_view id, std::u16string_view style) const {
    document_.ById(id).SetAttributeWithoutValidation(u"style",
                                                     std::u16string(style));
    tree_->Update();
    tree_->Layout(document_.Engine().InitialContainingBlockSize());
  }

 private:
  const StyledDocument document_;
  const cppgc::Persistent<BoxTree> tree_;
};

ConstraintSpace SpaceFor(const BlockNode& node) {
  ConstraintSpaceBuilder builder(node.Style().GetWritingMode(),
                                 node.Style().GetWritingDirection(),
                                 node.CreatesNewFormattingContext());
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

// Tests non-fragmented positioned nodes inside a multi-column.
TEST(ColumnLayoutTest, PositionedInMulticol) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #multicol {
        column-count: 2; height: 40px; column-fill: auto; column-gap: 16px;
      }
      .rel {
        position: relative;
      }
      .abs {
        position: absolute;
      }
    </style>
    <div id="container">
      <div id="multicol">
        <div style="width:100px; height:50px;"></div>
        <div class="rel" style="width:30px;">
          <div class="abs" style="width:5px; top:10px; height:5px;">
          </div>
          <div class="rel" style="width:35px; padding-top:8px;">
            <div class="abs" style="width:10px; top:20px; height:10px;">
            </div>
          </div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x40
  offset:0,0 size:1000x40
    offset:0,0 size:492x40
      offset:0,0 size:100x40
    offset:508,0 size:492x40
      offset:0,0 size:100x10
      offset:0,10 size:30x8
        offset:0,0 size:35x8
      offset:0,30 size:10x10
      offset:0,20 size:5x5
)");
}

// Tests that positioned nodes fragment correctly.
TEST(ColumnLayoutTest, SimplePositionedFragmentation) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #multicol {
        column-count:2; column-fill:auto; column-gap:16px; height:40px;
      }
      .rel {
        position: relative; width:30px;
      }
      .abs {
        position:absolute; top:0px; width:5px; height:50px;
        border:solid 2px; margin-top:5px; padding:5px;
      }
    </style>
    <div id="container">
      <div id="multicol">
        <div style="width:100px; height:50px;"></div>
        <div class="rel">
          <div class="abs"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x40
  offset:0,0 size:1000x40
    offset:0,0 size:492x40
      offset:0,0 size:100x40
    offset:508,0 size:492x40
      offset:0,0 size:100x10
      offset:0,10 size:30x0
      offset:0,15 size:19x25
    offset:1016,0 size:492x40
      offset:0,0 size:19x39
)");
}

// Tests fragmentation when a positioned node's child overflows.
TEST(ColumnLayoutTest, PositionedFragmentationWithOverflow) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #multicol {
        column-count:2; column-fill:auto; column-gap:16px; height:40px;
      }
      .rel {
        position: relative; width:30px;
      }
      .abs {
        position:absolute; top:10px; width:5px; height:10px;
      }
    </style>
    <div id="container">
      <div id="multicol">
        <div class="rel">
          <div class="abs">
            <div style="width:100px; height:50px;"></div>
          </div>
        </div>
        <div style="width:20px; height:100px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x40
  offset:0,0 size:1000x40
    offset:0,0 size:492x40
      offset:0,0 size:30x0
      offset:0,0 size:20x40
      offset:0,10 size:5x10
        offset:0,0 size:100x30
    offset:508,0 size:492x40
      offset:0,0 size:20x40
      offset:0,0 size:5x0
        offset:0,0 size:100x20
    offset:1016,0 size:492x40
      offset:0,0 size:20x20
)");
}

// Tests that new column fragments are added correctly if a positioned node
// fragments beyond the last fragmentainer in a context.
TEST(ColumnLayoutTest, PositionedFragmentationWithNewColumns) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #multicol {
        column-count:2; column-fill:auto; column-gap:16px; height:40px;
      }
      .rel {
        position: relative; width:30px;
      }
      .abs {
        position:absolute; width:5px; height:120px;
      }
    </style>
    <div id="container">
      <div id="multicol">
        <div class="rel">
          <div class="abs"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x40
  offset:0,0 size:1000x40
    offset:0,0 size:492x40
      offset:0,0 size:30x0
      offset:0,0 size:5x40
    offset:508,0 size:492x40
      offset:0,0 size:5x40
    offset:1016,0 size:492x40
      offset:0,0 size:5x40
)");
}

// Tests that empty column fragments are added if an OOF element begins layout
// in a fragmentainer that is more than one index beyond the last existing
// column fragmentainer.
TEST(ColumnLayoutTest, PositionedFragmentationWithNewEmptyColumns) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #multicol {
        column-count:2; column-fill:auto; column-gap:16px; height:40px;
      }
      .rel {
        position: relative; width:30px;
      }
      .abs {
        position:absolute; top:80px; width:5px; height:120px;
      }
    </style>
    <div id="container">
      <div id="multicol">
        <div class="rel">
          <div class="abs"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x40
  offset:0,0 size:1000x40
    offset:0,0 size:492x40
      offset:0,0 size:30x0
    offset:508,0 size:492x40
    offset:1016,0 size:492x40
      offset:0,0 size:5x40
    offset:1524,0 size:492x40
      offset:0,0 size:5x40
    offset:2032,0 size:492x40
      offset:0,0 size:5x40
)");
}

// Break-inside does not apply to absolute positioned elements.
TEST(ColumnLayoutTest, BreakInsideAvoid) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #multicol {
        column-count:2; column-fill:auto; column-gap:16px; height:40px;
      }
      .rel {
        position:relative;
      }
      .abs {
        position:absolute; break-inside:avoid;
      }
    </style>
    <div id="container">
      <div id="multicol">
        <div style="width:20px; height:10px;"></div>
        <div class="rel" style="width:30px;">
          <div class="abs" style="width:40px; height:40px;"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x40
  offset:0,0 size:1000x40
    offset:0,0 size:492x40
      offset:0,0 size:20x10
      offset:0,10 size:30x0
      offset:0,10 size:40x30
    offset:508,0 size:492x40
      offset:0,0 size:40x10
)");
}

// Break-before does not apply to absolute positioned elements.
TEST(ColumnLayoutTest, BreakBeforeColumn) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #multicol {
        column-count:2; column-fill:auto; column-gap:16px; height:40px;
      }
      .rel {
        position: relative;
      }
      .abs {
        position:absolute; break-before:column;
      }
    </style>
    <div id="container">
      <div id="multicol">
        <div style="width:10px; height:30px;"></div>
        <div class="rel" style="width:30px;">
          <div class="abs" style="width:40px; height:30px;"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x40
  offset:0,0 size:1000x40
    offset:0,0 size:492x40
      offset:0,0 size:10x30
      offset:0,30 size:30x0
      offset:0,30 size:40x10
    offset:508,0 size:492x40
      offset:0,0 size:40x20
)");
}

// Break-after does not apply to absolute positioned elements.
TEST(ColumnLayoutTest, BreakAfterColumn) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #multicol {
        column-count:2; column-fill:auto; column-gap:16px; height:40px;
      }
      .rel {
        position: relative;
      }
      .abs {
        position:absolute; break-after:column;
      }
    </style>
    <div id="container">
      <div id="multicol">
        <div style="width:10px; height:20px;"></div>
        <div class="rel" style="width:30px; height:10px;">
          <div class="abs" style="width:40px; height:10px;"></div>
        </div>
        <div style="width:20px; height:10px;"></div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x40
  offset:0,0 size:1000x40
    offset:0,0 size:492x40
      offset:0,0 size:10x20
      offset:0,20 size:30x10
      offset:0,30 size:20x10
      offset:0,20 size:40x10
)");
}

// Break-inside should still apply to children of absolute positioned elements.
TEST(ColumnLayoutTest, ChildBreakInsideAvoid) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #multicol {
        column-count:2; column-fill:auto; column-gap:16px; height:100px;
      }
      .rel {
        position: relative;
      }
      .abs {
        position:absolute;
      }
    </style>
    <div id="container">
      <div id="multicol">
        <div class="rel" style="width:30px;">
          <div class="abs" style="width:40px; height:150px;">
            <div style="width:15px; height:50px;"></div>
            <div style="break-inside:avoid; width:20px; height:100px;"></div>
          </div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x100
  offset:0,0 size:1000x100
    offset:0,0 size:492x100
      offset:0,0 size:30x0
      offset:0,0 size:40x100
        offset:0,0 size:15x50
    offset:508,0 size:492x100
      offset:0,0 size:40x50
        offset:0,0 size:20x100
)");
}

// Break-before should still apply to children of absolute positioned elements.
TEST(ColumnLayoutTest, ChildBreakBeforeAvoid) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #multicol {
        column-count:2; column-fill:auto; column-gap:16px; height:100px;
      }
      .rel {
        position: relative;
      }
      .abs {
        position:absolute;
      }
    </style>
    <div id="container">
      <div id="multicol">
        <div class="rel" style="width:30px;">
          <div class="abs" style="width:40px; height:150px;">
            <div style="width:15px; height:50px;"></div>
            <div style="width:20px; height:50px;"></div>
            <div style="break-before:avoid; width:10px; height:20px;"></div>
          </div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x100
  offset:0,0 size:1000x100
    offset:0,0 size:492x100
      offset:0,0 size:30x0
      offset:0,0 size:40x100
        offset:0,0 size:15x50
    offset:508,0 size:492x100
      offset:0,0 size:40x50
        offset:0,0 size:20x50
        offset:0,50 size:10x20
)");
}

// Break-after should still apply to children of absolute positioned elements.
TEST(ColumnLayoutTest, ChildBreakAfterAvoid) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #multicol {
        column-count:2; column-fill:auto; column-gap:16px; height:100px;
      }
      .rel {
        position: relative;
      }
      .abs {
        position:absolute;
      }
    </style>
    <div id="container">
      <div id="multicol">
        <div class="rel" style="width:30px;">
          <div class="abs" style="width:40px; height:150px;">
            <div style="width:15px; height:50px;"></div>
            <div style="break-after:avoid; width:20px; height:50px;"></div>
            <div style="width:10px; height:20px;"></div>
          </div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x100
  offset:0,0 size:1000x100
    offset:0,0 size:492x100
      offset:0,0 size:30x0
      offset:0,0 size:40x100
        offset:0,0 size:15x50
    offset:508,0 size:492x100
      offset:0,0 size:40x50
        offset:0,0 size:20x50
        offset:0,50 size:10x20
)");
}

// Tests that a positioned element with a negative top property moves the OOF
// node to the previous fragmentainer and spans 3 columns.
TEST(ColumnLayoutTest,
     PositionedFragmentationWithNegativeTopPropertyAndNewEmptyColumn) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #multicol {
        column-count:2; column-fill:auto; column-gap:16px; height:40px;
      }
      .rel {
        position: relative; width:30px;
      }
      .abs {
        position:absolute; top:-40px; width:5px; height:80px;
      }
    </style>
    <div id="container">
      <div id="multicol">
        <div style="height: 60px; width: 32px;"></div>
        <div class="rel">
          <div class="abs"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x40
  offset:0,0 size:1000x40
    offset:0,0 size:492x40
      offset:0,0 size:32x40
      offset:0,20 size:5x20
    offset:508,0 size:492x40
      offset:0,0 size:32x20
      offset:0,20 size:30x0
      offset:0,0 size:5x40
    offset:1016,0 size:492x40
      offset:0,0 size:5x20
)");
}

TEST(ColumnLayoutTest, PositionedFragmentationWithBottomProperty) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #multicol {
        column-count:2; column-fill:auto; column-gap:16px; height:40px;
      }
      .rel {
        position: relative;
      }
      .abs {
        position:absolute; bottom:10px; width:5px; height:40px;
      }
    </style>
    <div id="container">
      <div id="multicol">
        <div class="rel" style="height: 60px; width: 32px;">
          <div class="abs"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x40
  offset:0,0 size:1000x40
    offset:0,0 size:492x40
      offset:0,0 size:32x40
      offset:0,10 size:5x30
    offset:508,0 size:492x40
      offset:0,0 size:32x20
      offset:0,0 size:5x10
)");
}

// Tests that a positioned element without a top or bottom property stays in
// flow - even though it's treated as an OOF element.
TEST(ColumnLayoutTest, PositionedFragmentationInFlowWithAddedColumns) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #multicol {
        column-count:2; column-fill:auto; column-gap:16px; height:40px;
      }
      .rel {
        position:relative; width:30px;
      }
      .abs {
        position:absolute; width:5px; height:80px;
      }
     </style>
     <div id="container">
       <div id="multicol">
         <div class="rel">
           <div style="height: 60px; width: 32px;"></div>
           <div class="abs"></div>
         </div>
       </div>
     </div>
  )HTML"),
            R"(
size:1000x40
  offset:0,0 size:1000x40
    offset:0,0 size:492x40
      offset:0,0 size:30x40
        offset:0,0 size:32x40
    offset:508,0 size:492x40
      offset:0,0 size:30x20
        offset:0,0 size:32x20
      offset:0,20 size:5x20
    offset:1016,0 size:492x40
      offset:0,0 size:5x40
    offset:1524,0 size:492x40
      offset:0,0 size:5x20
)");
}

// Tests that the fragments of a positioned element are added to the right
// fragmentainer despite the presence of column spanners.
TEST(ColumnLayoutTest, PositionedFragmentationAndColumnSpanners) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #multicol {
        column-count:2; column-fill:auto; column-gap:16px; height:40px;
      }
      .rel {
        position:relative; width:30px;
      }
      .abs {
        position:absolute; width:5px; height:20px;
      }
     </style>
     <div id="container">
       <div id="multicol">
         <div class="rel">
           <div style="column-span:all;"></div>
           <div style="height: 60px; width: 32px;"></div>
           <div style="column-span:all;"></div>
           <div class="abs"></div>
         </div>
       </div>
     </div>
  )HTML"),
            R"(
size:1000x40
  offset:0,0 size:1000x40
    offset:0,0 size:492x0
      offset:0,0 size:30x0
    offset:0,0 size:1000x0
    offset:0,0 size:492x30
      offset:0,0 size:30x30
        offset:0,0 size:32x30
    offset:508,0 size:492x30
      offset:0,0 size:30x30
        offset:0,0 size:32x30
    offset:0,30 size:1000x0
    offset:0,30 size:492x10
      offset:0,0 size:30x0
      offset:0,0 size:5x10
    offset:508,30 size:492x10
      offset:0,0 size:5x10
)");
}

// Tests that column spanners are skipped over when laying out fragmented abspos
// elements.
TEST(ColumnLayoutTest, PositionedFragmentationWithNestedSpanner) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #multicol {
        column-count:2; column-fill:auto; column-gap:16px; height:40px;
      }
      .rel {
        position: relative; width:30px;
      }
      .abs {
        position:absolute; width:5px; height:50px;
      }
    </style>
    <div id="container">
      <div id="multicol">
        <div class="rel">
          <div style="column-span:all;"></div>
          <div class="abs"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x40
  offset:0,0 size:1000x40
    offset:0,0 size:492x0
      offset:0,0 size:30x0
    offset:0,0 size:1000x0
    offset:0,0 size:492x40
      offset:0,0 size:30x0
      offset:0,0 size:5x40
    offset:508,0 size:492x40
      offset:0,0 size:5x10
)");
}

// Tests that column spanners are skipped over when laying out fragmented abspos
// elements.
TEST(ColumnLayoutTest, PositionedFragmentationWithNestedSpanners) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #multicol {
        column-count:2; column-fill:auto; column-gap:16px; height:40px;
      }
      .rel {
        position: relative; width:30px;
      }
      .abs {
        position:absolute; width:5px; height:50px;
      }
      .content { height:20px; }
    </style>
    <div id="container">
      <div id="multicol">
        <div style="column-span:all;"></div>
        <div class="rel">
          <div class="content"></div>
          <div style="column-span:all;"></div>
          <div style="column-span:all;"></div>
          <div style="column-span:all;"></div>
          <div class="abs"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x40
  offset:0,0 size:1000x40
    offset:0,0 size:492x0
    offset:0,0 size:1000x0
    offset:0,0 size:492x10
      offset:0,0 size:30x10
        offset:0,0 size:30x10
    offset:508,0 size:492x10
      offset:0,0 size:30x10
        offset:0,0 size:30x10
    offset:0,10 size:1000x0
    offset:0,10 size:1000x0
    offset:0,10 size:1000x0
    offset:0,10 size:492x30
      offset:0,0 size:30x0
      offset:0,0 size:5x30
    offset:508,10 size:492x30
      offset:0,0 size:5x20
)");
}

// Tests that abspos elements bubble up to their containing block when nested
// inside of a spanner.
TEST(ColumnLayoutTest, AbsposInSpanner) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #multicol {
        column-count:2; column-fill:auto; column-gap:16px; height:40px;
      }
      .rel {
        position: relative;
      }
      .abs {
        position:absolute; width:5px; height:50px; top:5px;
      }
    </style>
    <div id="container">
      <div class="rel" style="width:50px;">
        <div id="multicol">
          <div class="rel" style="width:30px;">
            <div style="width:10px; height:30px;"></div>
            <div>
              <div style="column-span:all;">
                <div class="abs"></div>
              </div>
            </div>
          </div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x40
  offset:0,0 size:50x40
    offset:0,0 size:50x40
      offset:0,0 size:17x15
        offset:0,0 size:30x15
          offset:0,0 size:10x15
      offset:33,0 size:17x15
        offset:0,0 size:30x15
          offset:0,0 size:10x15
          offset:0,15 size:30x0
      offset:0,15 size:50x0
      offset:0,15 size:17x25
        offset:0,0 size:30x0
          offset:0,0 size:30x0
    offset:0,5 size:5x50
)");
}

// Tests that abspos elements bubble up to their containing block when nested
// inside of a spanner and get the correct static position.
TEST(ColumnLayoutTest, AbsposInSpannerStaticPos) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #multicol {
        column-count:2; column-fill:auto; column-gap:16px; height:40px;
      }
      .rel {
        position: relative;
      }
      .abs {
        position:absolute; width:5px; height:50px;
      }
    </style>
    <div id="container">
      <div class="rel" style="width:50px;">
        <div id="multicol">
          <div class="rel" style="width:30px;">
            <div style="width:10px; height:30px;"></div>
            <div style="column-span:all; margin-top:5px;">
              <div style="width:20px; height:5px;"></div>
              <div class="abs"></div>
            </div>
          </div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x40
  offset:0,0 size:50x40
    offset:0,0 size:50x40
      offset:0,0 size:17x15
        offset:0,0 size:30x15
          offset:0,0 size:10x15
      offset:33,0 size:17x15
        offset:0,0 size:30x15
          offset:0,0 size:10x15
      offset:0,20 size:50x5
        offset:0,0 size:20x5
      offset:0,25 size:17x15
        offset:0,0 size:30x0
    offset:0,25 size:5x50
)");
}

// Tests fragmented abspos elements with a spanner nested inside.
TEST(ColumnLayoutTest, SpannerInAbspos) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #multicol {
        column-count:2; column-fill:auto; column-gap:16px; height:40px;
      }
      .rel {
        position: relative; width:30px;
      }
      .abs {
        position:absolute; width:5px; height:50px;
      }
    </style>
    <div id="container">
      <div id="multicol">
        <div class="rel">
          <div class="abs">
            <div style="column-span:all;"></div>
          </div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x40
  offset:0,0 size:1000x40
    offset:0,0 size:492x40
      offset:0,0 size:30x0
      offset:0,0 size:5x40
        offset:0,0 size:5x0
    offset:508,0 size:492x40
      offset:0,0 size:5x10
)");
}

// Tests that new column fragments are added correctly if a positioned node
// fragments beyond the last fragmentainer in a context in the presence of a
// spanner.
TEST(ColumnLayoutTest, PositionedFragmentationWithNewColumnsAndSpanners) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #multicol {
        column-count:2; column-fill:auto; column-gap:16px; height:40px;
      }
      .rel {
        position: relative; width:30px;
      }
      .abs {
        position:absolute; width:5px; height:120px; top:0px;
      }
      .content { height:20px; }
    </style>
    <div id="container">
      <div id="multicol">
        <div class="rel">
          <div class="content"></div>
          <div class="abs"></div>
        </div>
        <div style="column-span:all;"></div>
        <div style="column-span:all;"></div>
        <div style="column-span:all;"></div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x40
  offset:0,0 size:1000x40
    offset:0,0 size:492x40
      offset:0,0 size:30x20
        offset:0,0 size:30x20
      offset:0,0 size:5x40
    offset:508,0 size:492x40
      offset:0,0 size:5x40
    offset:1016,0 size:492x40
      offset:0,0 size:5x40
    offset:0,40 size:1000x0
    offset:0,40 size:1000x0
    offset:0,40 size:1000x0
)");
}

// Tests that new column fragments are added correctly if a positioned node
// fragments beyond the last fragmentainer in a context directly after a
// spanner.
TEST(ColumnLayoutTest, PositionedFragmentationWithNewColumnsAfterSpanner) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #multicol {
        column-count:2; column-fill:auto; column-gap:16px; height:40px;
      }
      .rel {
        position: relative; width:30px;
      }
      .abs {
        position:absolute; width:5px; height:50px; top:25px;
      }
      .content { height:20px; }
    </style>
    <div id="container">
      <div id="multicol">
        <div class="rel">
          <div class="content"></div>
          <div class="abs"></div>
        </div>
        <div style="column-span:all;"></div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x40
  offset:0,0 size:1000x40
    offset:0,0 size:492x37.5
      offset:0,0 size:30x20
        offset:0,0 size:30x20
      offset:0,25 size:5x12.5
    offset:508,0 size:492x37.5
      offset:0,0 size:5x37.5
    offset:0,37.5 size:1000x0
)");
}

// Tests that new column fragments are added correctly if a positioned node
// fragments beyond the last fragmentainer in a context in the presence of a
// spanner.
TEST(ColumnLayoutTest, AbsposFragWithSpannerAndNewColumnsAutoHeight) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #multicol {
        column-count:2; column-fill:auto; column-gap:16px;
      }
      .rel {
        position: relative; width:30px;
      }
      .abs {
        position:absolute; width:5px; height:4px;
      }
    </style>
    <div id="container">
      <div id="multicol">
        <div class="rel">
          <div class="abs"></div>
        </div>
        <div style="column-span:all;"></div>
        <div style="column-span:all;"></div>
        <div style="column-span:all;"></div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x2
  offset:0,0 size:1000x2
    offset:0,0 size:492x2
      offset:0,0 size:30x0
      offset:0,0 size:5x2
    offset:508,0 size:492x2
      offset:0,0 size:5x2
    offset:0,2 size:1000x0
    offset:0,2 size:1000x0
    offset:0,2 size:1000x0
)");
}

// Tests that empty column fragments are added if an OOF element begins layout
// in a fragmentainer that is more than one index beyond the last existing
// column fragmentainer in the presence of a spanner.
TEST(ColumnLayoutTest, AbsposFragWithSpannerAndNewEmptyColumns) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #multicol {
        column-count:2; column-fill:auto; column-gap:16px; height:40px;
      }
      .rel {
        position: relative; width:30px;
      }
      .abs {
        position:absolute; top:80px; width:5px; height:120px;
      }
    </style>
    <div id="container">
      <div id="multicol">
        <div class="rel">
          <div class="abs"></div>
        </div>
        <div style="column-span:all;"></div>
        <div style="column-span:all;"></div>
        <div style="column-span:all;"></div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x40
  offset:0,0 size:1000x40
    offset:0,0 size:492x40
      offset:0,0 size:30x0
    offset:508,0 size:492x40
    offset:1016,0 size:492x40
      offset:0,0 size:5x40
    offset:1524,0 size:492x40
      offset:0,0 size:5x40
    offset:2032,0 size:492x40
      offset:0,0 size:5x40
    offset:0,40 size:1000x0
    offset:0,40 size:1000x0
    offset:0,40 size:1000x0
)");
}

// Fragmented OOF element with block-size percentage resolution.
TEST(ColumnLayoutTest, AbsposFragmentationPctResolution) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #multicol {
        column-count:2; column-fill:auto; column-gap:16px; height:40px;
      }
      .rel {
        position: relative; width:30px;
      }
      .abs {
        position:absolute; top:30px; width:5px; height:100%;
      }
      .spanner {
        column-span:all; height:25%;
      }
    </style>
    <div id="container">
      <div id="multicol">
        <div class="rel">
          <div class="abs"></div>
          <div style="width: 10px; height:30px;"></div>
        </div>
        <div class="spanner"></div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x40
  offset:0,0 size:1000x40
    offset:0,0 size:492x30
      offset:0,0 size:30x30
        offset:0,0 size:10x30
    offset:508,0 size:492x30
      offset:0,0 size:5x30
    offset:0,30 size:1000x10
)");
}

// Fragmented OOF element with block-size percentage resolution and overflow.
TEST(ColumnLayoutTest, AbsposFragmentationPctResolutionWithOverflow) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #multicol {
        columns:5; column-fill:auto; column-gap:0px; height:100px;
      }
      .rel {
        position: relative; width:55px;
      }
      .abs {
        position:absolute; top:0px; width:5px; height:100%;
      }
    </style>
    <div id="container">
      <div id="multicol">
        <div style="height:30px;"></div>
        <div class="rel">
          <div class="abs"></div>
          <div style="width:44px; height:200px;">
            <div style="width:33px; height:400px;"></div>
          </div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x100
  offset:0,0 size:1000x100
    offset:0,0 size:200x100
      offset:0,0 size:200x30
      offset:0,30 size:55x70
        offset:0,0 size:44x70
          offset:0,0 size:33x70
      offset:0,30 size:5x70
    offset:200,0 size:200x100
      offset:0,0 size:55x100
        offset:0,0 size:44x100
          offset:0,0 size:33x100
      offset:0,0 size:5x100
    offset:400,0 size:200x100
      offset:0,0 size:55x30
        offset:0,0 size:44x30
          offset:0,0 size:33x100
      offset:0,0 size:5x30
    offset:600,0 size:200x100
      offset:0,0 size:55x0
        offset:0,0 size:44x0
          offset:0,0 size:33x100
    offset:800,0 size:200x100
      offset:0,0 size:55x0
        offset:0,0 size:44x0
          offset:0,0 size:33x30
)");
}

// Fragmented OOF element inside a nested multi-column.
TEST(ColumnLayoutTest, SimpleAbsposNestedFragmentation) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      .multicol {
        columns:2; column-fill:auto; column-gap:0px;
      }
      .rel {
        position: relative; width:55px; height:80px;
      }
      .abs {
        position:absolute; top:0px; width:5px; height:80px;
      }
    </style>
    <div id="container">
      <div class="multicol" id="outer" style="height:100px;">
        <div style="height:40px; width:40px;"></div>
        <div class="multicol" id="inner">
          <div class="rel">
            <div class="abs"></div>
          </div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x100
  offset:0,0 size:1000x100
    offset:0,0 size:500x100
      offset:0,0 size:40x40
      offset:0,40 size:500x60
        offset:0,0 size:250x60
          offset:0,0 size:55x60
          offset:0,0 size:5x60
        offset:250,0 size:250x60
          offset:0,0 size:55x20
          offset:0,0 size:5x20
)");
}

// Fragmented OOF element inside a nested multi-column with new columns.
TEST(ColumnLayoutTest, AbsposNestedFragmentationNewColumns) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      .multicol {
        columns:2; column-fill:auto; column-gap:0px;
      }
      #inner {
        column-gap:16px; height:40px; padding:10px;
      }
      .rel {
        position: relative; width:55px; height:20px;
      }
      .abs {
        position:absolute; top:0px; width:5px; height:40px;
      }
    </style>
    <div id="container">
      <div class="multicol" id="outer" style="height:100px;">
        <div style="height:40px; width:40px;"></div>
        <div class="multicol" id="inner">
          <div class="rel">
            <div class="abs"></div>
          </div>
          <div style="column-span:all;"></div>
          <div style="column-span:all;"></div>
          <div style="column-span:all;"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x100
  offset:0,0 size:1000x100
    offset:0,0 size:500x100
      offset:0,0 size:40x40
      offset:0,40 size:500x60
        offset:10,10 size:232x20
          offset:0,0 size:55x20
          offset:0,0 size:5x20
        offset:10,30 size:480x0
        offset:10,30 size:480x0
        offset:10,30 size:480x0
        offset:258,10 size:232x20
          offset:0,0 size:5x20
)");
}

// Fragmented OOF element inside a nested multi-column starting at a
// fragmentainer index beyond the last existing fragmentainer.
TEST(ColumnLayoutTest, AbsposNestedFragmentationNewEmptyColumns) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      .multicol {
        columns:2; column-fill:auto; column-gap:0px;
      }
      .rel {
        position: relative; width:55px; height:80px;
      }
      .abs {
        position:absolute; top:120px; width:5px; height:120px;
      }
    </style>
    <div id="container">
      <div class="multicol" id="outer" style="height:100px;">
        <div style="height:40px; width:40px;"></div>
        <div class="multicol" id="inner" style="column-gap:16px;">
          <div class="rel">
            <div class="abs"></div>
          </div>
          <div style="column-span:all;"></div>
          <div style="column-span:all;"></div>
          <div style="column-span:all;"></div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x100
  offset:0,0 size:1000x100
    offset:0,0 size:500x100
      offset:0,0 size:40x40
      offset:0,40 size:500x60
        offset:0,0 size:242x60
          offset:0,0 size:55x60
        offset:258,0 size:242x60
          offset:0,0 size:55x20
        offset:0,60 size:500x0
        offset:0,60 size:500x0
        offset:0,60 size:500x0
        offset:516,0 size:242x60
          offset:0,0 size:5x60
        offset:774,0 size:242x60
          offset:0,0 size:5x60
)");
}

// Fragmented OOF with `height: auto` and positioned with the bottom property.
TEST(ColumnLayoutTest, PositionedFragmentationWithBottomPropertyAndHeightAuto) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #multicol {
        column-count:2; column-fill:auto; column-gap:16px; height:40px;
      }
      .rel {
        position:relative; height:60px; width:32px;
      }
      .abs {
        position:absolute; bottom:0; width:5px; height:auto;
      }
    </style>
    <div id="container">
      <div id="multicol">
        <div class="rel">
          <div class="abs">
            <div style="width: 2px; height: 10px"></div>
            <div style="width: 3px; height: 20px"></div>
            <div style="width: 4px; height: 10px"></div>
          </div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x40
  offset:0,0 size:1000x40
    offset:0,0 size:492x40
      offset:0,0 size:32x40
      offset:0,20 size:5x20
        offset:0,0 size:2x10
        offset:0,10 size:3x10
    offset:508,0 size:492x40
      offset:0,0 size:32x20
      offset:0,0 size:5x20
        offset:0,0 size:3x10
        offset:0,10 size:4x10
)");
}

// Tests an OOF element with an inline containing block inside a multicol
// with a column spanner.
TEST(ColumnLayoutTest, AbsposFragWithInlineCBAndSpanner) {
  EXPECT_EQ(Columns(uR"HTML(
    <style>
      #multicol {
        column-count:2; column-fill:auto; column-gap:16px; height:40px;
      }
      .rel {
        position: relative; width:30px;
      }
      .abs {
        position:absolute; top:80px; width:5px; height:120px;
      }
    </style>
    <div id="container">
      <div id="multicol">
        <div>
          <span class="rel">
            <div class="abs"></div>
          </span>
        </div>
        <div style="column-span:all;"></div>
        <div style="column-span:all;"></div>
        <div style="column-span:all;"></div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x40
  offset:0,0 size:1000x40
    offset:0,0 size:492x40
      offset:0,0 size:492x0
        offset:0,0 size:0x0
    offset:508,0 size:492x40
    offset:1016,0 size:492x40
      offset:0,0 size:5x40
    offset:1524,0 size:492x40
      offset:0,0 size:5x40
    offset:2032,0 size:492x40
      offset:0,0 size:5x40
    offset:0,40 size:1000x0
    offset:0,40 size:1000x0
    offset:0,40 size:1000x0
)");
}

TEST(ColumnLayoutTest, PositionedObjectsInMulticol) {
  const DocumentWithColumns document(
      uR"HTML(
    <style>
      .multicol {
        column-count: 2; column-fill: auto; column-gap: 0px;
      }
    </style>
    <div class="multicol" id="outer">
      <div class="multicol" id="inner" style="position:relative;">
        <div id="abs1" style="position:absolute;"></div>
        <div id="rel" style="position:relative;">
          <div id="abs2" style="position:absolute;"></div>
        </div>
      </div>
    </div>
  )HTML");
  EXPECT_TRUE(document.IsInColumn(u"abs1", u"outer"));
  EXPECT_TRUE(document.IsInColumn(u"abs2", u"inner"));
}

TEST(ColumnLayoutTest, PositionedObjectsInMulticolWithInline) {
  const DocumentWithColumns document(
      uR"HTML(
    <style>
      #multicol {
        column-count: 2; column-fill: auto; column-gap: 0px;
      }
    </style>
    <div id="multicol">
      <div id="target">
        <span style="position: relative;">
          <div id="abs1" style="position:absolute;"></div>
          <div id="abs2" style="position:absolute;"></div>
        </span>
      </div>
    </div>
  )HTML");
  EXPECT_TRUE(document.IsInColumn(u"abs1", u"multicol"));
  EXPECT_TRUE(document.IsInColumn(u"abs2", u"multicol"));
}

// Make sure the fragmentainer break tokens are correct when OOFs are added to
// existing fragmentainers.
TEST(ColumnLayoutTest, FragmentainerBreakTokens) {
  const DocumentWithColumns document(
      uR"HTML(
    <style>
      #multicol {
        column-count:2; column-fill:auto; column-gap:0px;
        height:150px; width:100px;
      }
      .abs {
        position:absolute; width:50px; height:200px; top:0;
      }
    </style>
    <div id="multicol">
      <div style="position:relative;">
        <div style="height:200px;"></div>
        <div class="abs"></div>
        <div style="column-span:all;"></div>
        <div style="height:100px;"></div>
      </div>
    </div>
  )HTML");
  EXPECT_EQ(document.BreakTokens(u"multicol"),
            "0: 100px, 1 child; 1: 200px, 1 child, spanner; spanner; "
            "2: 250px, 1 child; none");
}

// Make sure the fragmentainer break tokens are correct when a new column is
// created before a spanner for an OOF.
TEST(ColumnLayoutTest, FragmentainerBreakTokenBeforeSpanner) {
  const DocumentWithColumns document(
      uR"HTML(
    <style>
      #multicol {
        column-count:2; column-gap:0px; width:100px;
      }
      .abs {
        position:absolute; width:50px; height:200px; top:0;
      }
    </style>
    <div id="multicol">
      <div style="position:relative;">
        <div style="height:100px;"></div>
        <div class="abs"></div>
      </div>
      <div style="column-span:all;"></div>
      <div style="height:100px;"></div>
    </div>
  )HTML");
  EXPECT_EQ(document.BreakTokens(u"multicol"),
            "0: 100px, 1 child, spanner; 1: 200px, 1 child, spanner; spanner; "
            "2: 250px, 1 child; none");
}

// crbug.com/1296900
TEST(ColumnLayoutTest, RelayoutNestedMulticolWithOOF) {
  const DocumentWithColumns document(
      uR"HTML(
    <div id="outer" style="columns:1; column-fill:auto; width:333px; height:100px;">
      <div style="width:50px;">
        <div id="inner" style="columns:1; column-fill:auto; height:50px;">
          <div style="position:relative; height:10px;">
            <div id="oof" style="position:absolute; width:1px; height:1px;"></div>
          </div>
        </div>
      </div>
    </div>
  )HTML");
  // It has two children, the relpos and the OOF, and keeps them.
  constexpr std::string_view kColumn =
      "offset:0,0 size:50x50\n"
      "  offset:0,0 size:50x10\n"
      "  offset:0,0 size:1x1\n";
  EXPECT_EQ(document.Content(u"inner"), kColumn);
  for (const std::u16string_view width : {u"334px", u"335px"}) {
    document.SetStyle(
        u"outer", base::StrCat({u"columns:1; column-fill:auto; width:", width,
                                u"; height:100px;"}));
    EXPECT_EQ(document.Content(u"inner"), kColumn);
  }
}

// There's an OOF in the fourth, fifth and sixth columns.
TEST(ColumnLayoutTest, EmptyFragmentainersBeforeOOF) {
  const DocumentWithColumns document(
      uR"HTML(
    <div id="multicol" style="columns:6; column-fill:auto; height:100px;">
      <div style="position:relative;">
        <div style="position:absolute; width:50px; top:300px; height:300px;"></div>
      </div>
    </div>
  )HTML");
  EXPECT_EQ(document.BreakTokens(u"multicol"),
            "0: 100px, 0 children; 1: 200px, 0 children; "
            "2: 300px, 0 children; 3: 400px, 1 child; 4: 500px, 1 child; none");
}

// There's an OOF in every column, but none of them fragments. All columns but
// the last should have break tokens nevertheless.
TEST(ColumnLayoutTest, MultipleUnfragmentedOOFs) {
  const DocumentWithColumns document(
      uR"HTML(
    <div id="multicol" style="columns:3; column-fill:auto; height:100px;">
      <div style="position:relative;">
        <div style="position:absolute; top:0; width:50px; height:10px;"></div>
        <div style="position:absolute; top:100px; width:50px; height:10px;"></div>
        <div style="position:absolute; top:200px; width:50px; height:10px;"></div>
      </div>
    </div>
  )HTML");
  EXPECT_EQ(document.BreakTokens(u"multicol"),
            "0: 100px, 0 children; 1: 200px, 0 children; none");
}

TEST(ColumnLayoutTest, MultipleFragments) {
  const DocumentWithColumns document(
      uR"HTML(
    <div id="container">
      <div style="columns:3; width:620px; column-fill:auto; height:100px; column-gap:10px;">
        <div id="outer1" style="height:150px;">
          <div id="inner1" style="height:250px;"></div>
          <div id="inner2" style="height:10px;"></div>
        </div>
        <div id="outer2" style="height:90px;"></div>
      </div>
    </div>
  )HTML");
  // While the #outer1 box itself only needs two fragments, a third holds the
  // overflowing children in the third column.
  EXPECT_EQ(document.Fragments(u"outer1"), "200x100 200x50 200x0");
  EXPECT_EQ(document.Fragments(u"inner1"), "200x100 200x100 200x50");
  EXPECT_EQ(document.Fragments(u"inner2"), "200x10");
  EXPECT_EQ(document.Fragments(u"outer2"), "200x50 200x40");
}

TEST(ColumnLayoutTest, MultipleFragmentsAndColumnSpanner) {
  const DocumentWithColumns document(
      uR"HTML(
    <div id="container">
      <div id="multicol" style="columns:3; width:620px; column-gap:10px; orphans:1; widows:1; line-height:20px;">
        <div id="outer">
          <div id="inner1"><br><br><br><br></div>
          <div id="spanner1" style="column-span:all;"></div>
          <div id="inner2"><br><br><br><br><br></div>
          <div id="spanner2" style="column-span:all;"></div>
          <div id="inner3"><br><br><br><br><br><br><br></div>
        </div>
      </div>
    </div>
  )HTML");
  EXPECT_EQ(document.Fragments(u"multicol"), "620x140");
  EXPECT_EQ(document.Fragments(u"outer"),
            "200x40 200x40 200x40 200x40 200x20 200x60 200x60 200x20");
  EXPECT_EQ(document.Fragments(u"inner1"), "200x40 200x40");
  EXPECT_EQ(document.Fragments(u"inner2"), "200x40 200x40 200x20");
  EXPECT_EQ(document.Fragments(u"inner3"), "200x60 200x60 200x20");
  EXPECT_EQ(document.Fragments(u"spanner1"), "620x0");
  EXPECT_EQ(document.Fragments(u"spanner2"), "620x0");
}

TEST(ColumnLayoutTest, MultipleFragmentsNestedMulticol) {
  const DocumentWithColumns document(
      uR"HTML(
    <div id="container">
      <div id="outer_multicol" style="columns:3; column-fill:auto; height:100px; width:620px; column-gap:10px;">
        <div id="inner_multicol" style="columns:2; column-fill:auto;">
          <div id="child1" style="width:11px; height:350px;"></div>
          <div id="child2" style="width:22px; height:350px;"></div>
        </div>
      </div>
    </div>
  )HTML");
  // The content is too tall (350px + 350px, column height 100px, 2*3 columns =
  // 600px) and uses one more column than specified.
  EXPECT_EQ(document.Fragments(u"outer_multicol"), "620x100");
  EXPECT_EQ(document.Fragments(u"inner_multicol"),
            "200x100 200x100 200x100 200x100");
  EXPECT_EQ(document.Fragments(u"child1"), "11x100 11x100 11x100 11x50");
  EXPECT_EQ(document.Fragments(u"child2"), "22x50 22x100 22x100 22x100");
}

TEST(ColumnLayoutTest, HasSeenAllChildrenIfc) {
  const DocumentWithColumns document(
      uR"HTML(
    <div id="container">
      <div style="columns:3; column-fill:auto; height:50px; line-height:20px; orphans:1; widows:1;">
        <div id="ifc" style="height:300px;">
          <br><br>
          <br><br>
          <br><br>
          <br>
        </div>
      </div>
    </div>
  )HTML");
  const LayoutBox& ifc = document.Box(u"ifc");
  ASSERT_EQ(ifc.PhysicalFragmentCount(), 6u);
  for (size_t i = 0; i < 5; ++i) {
    const BlockBreakToken* const break_token =
        ifc.GetPhysicalFragment(i)->GetBreakToken();
    ASSERT_TRUE(break_token);
    EXPECT_EQ(break_token->HasSeenAllChildren(), i > 2);
  }
  EXPECT_FALSE(ifc.GetPhysicalFragment(5)->GetBreakToken());
}

TEST(ColumnLayoutTest, OffsetFromOwnerLayoutBoxFloat) {
  const DocumentWithColumns document(
      uR"HTML(
    <style>
    #columns {
      column-width: 100px;
      column-gap: 10px;
      column-fill: auto;
      width: 320px;
      height: 500px;
    }
    #float {
      float: left;
      width: 50px;
      height: 500px;
      background: orange;
    }
    </style>
    <div id="columns" style="background: blue">
      <!-- A spacer to make `target` start at 2nd column. -->
      <div style="height: 800px"></div>
      <div id="float"></div>
      Text
    </div>
  )HTML");
  EXPECT_EQ(document.Offsets(u"float"), "0,0 110,-300");
}

TEST(ColumnLayoutTest, OffsetFromOwnerLayoutBoxNested) {
  const DocumentWithColumns document(
      uR"HTML(
    <style>
    html, body {
      margin: 0;
    }
    #outer-columns {
      column-width: 100px;
      column-gap: 10px;
      column-fill: auto;
      width: 320px;
      height: 500px;
    }
    #inner-columns {
      column-width: 45px;
      column-gap: 10px;
      column-fill: auto;
      width: 100px;
      height: 800px;
    }
    </style>
    <div id="outer-columns" style="background: blue">
      <!-- A spacer to make `inner-columns` start at 2nd column. -->
      <div style="height: 700px"></div>
      <div id="inner-columns" style="height: 800px; background: purple">
        <!-- A spacer to make `target` start at 2nd column. -->
        <div style="height: 400px"></div>
        <div id="target" style="background: orange; height: 1000px"></div>
      </div>
    </div>
  )HTML");
  EXPECT_EQ(document.Offsets(u"target"), "0,0 55,-300 110,-300");
}

TEST(ColumnLayoutTest, ContentBoxFragmentedHtb) {
  const DocumentWithColumns document(
      uR"HTML(
    <div style="columns:3; column-fill:auto; block-size:100px; writing-mode:horizontal-tb;">
      <div id="elm" style="border:solid; border-width:1px 2px 3px 4px; padding:5px 10px 15px 20px; inline-size:50px; block-size:200px;">
        <div style="block-size:1000px;"></div>
      </div>
    </div>
  )HTML");
  const PhysicalRect rect = PhysicalContentBoxRect(document.Box(u"elm"));
  EXPECT_EQ(ToText(rect.size), "50x200");
  EXPECT_EQ(rect.offset, PhysicalOffset(LayoutUnit(24), LayoutUnit(6)));
}

TEST(ColumnLayoutTest, ContentBoxFragmentedVlr) {
  const DocumentWithColumns document(
      uR"HTML(
    <div style="columns:3; column-fill:auto; block-size:100px; writing-mode:vertical-lr;">
      <div id="elm" style="border:solid; border-width:1px 2px 3px 4px; padding:5px 10px 15px 20px; inline-size:50px; block-size:200px;">
        <div style="block-size:1000px;"></div>
      </div>
    </div>
  )HTML");
  const PhysicalRect rect = PhysicalContentBoxRect(document.Box(u"elm"));
  EXPECT_EQ(ToText(rect.size), "200x50");
  EXPECT_EQ(rect.offset, PhysicalOffset(LayoutUnit(24), LayoutUnit(6)));
}

TEST(ColumnLayoutTest, ContentBoxFragmentedVrl) {
  const DocumentWithColumns document(
      uR"HTML(
    <div style="columns:3; column-fill:auto; block-size:100px; writing-mode:vertical-rl;">
      <div id="elm" style="border:solid; border-width:1px 2px 3px 4px; padding:5px 10px 15px 20px; inline-size:50px; block-size:200px;">
        <div style="block-size:1000px;"></div>
      </div>
    </div>
  )HTML");
  const PhysicalRect rect = PhysicalContentBoxRect(document.Box(u"elm"));
  EXPECT_EQ(ToText(rect.size), "200x50");
  EXPECT_EQ(rect.offset, PhysicalOffset(LayoutUnit(24), LayoutUnit(6)));
}

TEST(ColumnLayoutTest, StitchedBlockSize) {
  const DocumentWithColumns document(
      uR"HTML(
    <div style="columns:3; column-fill:auto; block-size:100px;">
      <div id="outer" style="block-size:90px;">
        <div id="middle" style="block-size:100px;">
          <div id="inner" style="block-size:350px;"></div>
        </div>
      </div>
    </div>
  )HTML");
  EXPECT_EQ(document.Box(u"outer").StitchedSize().height, LayoutUnit(90));
  EXPECT_EQ(document.Box(u"middle").StitchedSize().height, LayoutUnit(100));
  EXPECT_EQ(document.Box(u"inner").StitchedSize().height, LayoutUnit(350));
}

TEST(ColumnLayoutTest, StitchedBlockSizeVrl) {
  const DocumentWithColumns document(
      uR"HTML(
    <div style="columns:3; column-fill:auto; block-size:100px; writing-mode:vertical-rl;">
      <div id="outer" style="block-size:90px;">
        <div id="middle" style="block-size:100px;">
          <div id="inner" style="block-size:350px;"></div>
        </div>
      </div>
    </div>
  )HTML");
  EXPECT_EQ(document.Box(u"outer").StitchedSize().width, LayoutUnit(90));
  EXPECT_EQ(document.Box(u"middle").StitchedSize().width, LayoutUnit(100));
  EXPECT_EQ(document.Box(u"inner").StitchedSize().width, LayoutUnit(350));
}

TEST(ColumnLayoutTest, IsInsideMulticol) {
  const DocumentWithColumns document(
      uR"HTML(
    <div id="outer">
      <div id="inner" style="columns:3;">
        <div id="container">
          <div id="child"></div>
        </div>
      </div>
    </div>
  )HTML");
  // Whether the four boxes are, from the outermost.
  const auto inside = [&document] {
    std::string text;
    for (const std::u16string_view id :
         {u"outer", u"inner", u"container", u"child"}) {
      text += document.Box(id).IsInsideMulticol() ? '1' : '0';
    }
    return text;
  };
  EXPECT_EQ(inside(), "0011");
  document.SetStyle(u"inner", u"columns: auto");
  EXPECT_EQ(inside(), "0000");
  document.SetStyle(u"inner", u"columns: 3");
  EXPECT_EQ(inside(), "0011");
  document.SetStyle(u"outer", u"columns: 3");
  EXPECT_EQ(inside(), "0111");
  document.SetStyle(u"inner", u"columns: auto");
  EXPECT_EQ(inside(), "0111");
}

TEST(ColumnLayoutTest, QuadsInAncestor) {
  const DocumentWithColumns document(
      uR"HTML(
    <div id="scroller" style="overflow:hidden; width:200px; height:200px;">
      <div id="child" style="margin-left:10px; margin-top:20px;">
        <div style="height:200px;"></div>
        <div style="columns:2; column-fill:auto; column-gap:0; width:200px; height:200px; margin-left:100px;">
          <div style="height:150px;"></div>
          <div style="columns:2; column-fill:auto; column-gap:0; height:90px;">
            <div style="height:20px;"></div>
            <div id="target" style="height:130px;"></div>
          </div>
        </div>
      </div>
    </div>
  )HTML");
  // #target starts in the first inner column in the first outer column, takes
  // up both inner columns there, and resumes in the first inner column in the
  // second outer column, also taking up both inner columns there.
  EXPECT_EQ(document.Rects(u"target", u"child"),
            "100,370 50x30; 150,350 50x50; 200,200 50x40; 250,200 50x10");
  EXPECT_EQ(document.Rects(u"target", u"scroller"),
            "110,390 50x30; 160,370 50x50; 210,220 50x40; 260,220 50x10");
}

TEST(ColumnLayoutTest, FragmentedHitTest) {
  const DocumentWithColumns document(
      uR"HTML(
    <style>
    div {
      break-inside: avoid-column;
      width: 50px;
      height: 50px;
      position: relative;
    }
    </style>
    <ul style="column-count: 4; position: relative">
      <div></div>
      <div id=target style=" position: relative; transform: translateY(0px);">
      </div>
    </ul>
  )HTML");
  EXPECT_EQ(document.HitTest(280, 30), "target");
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
       {u"", u"position: relative", u"overflow: clip",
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

// A box with columns that does not break is laid out by itself. What is in its
// columns is still in the part of a broken box that holds it.
TEST(ColumnLayoutTest, HitTestColumnsThatStayWhole) {
  for (const std::u16string_view style :
       {u"position: relative", u"overflow: clip", u"transform: translate(0)"}) {
    const DocumentWithColumns document(
        base::StrCat({uR"HTML(
    <style>
      body { margin: 0 }
      #multicol { columns: 3; column-gap: 10px; column-fill: auto;
                  width: 320px; height: 100px }
      #whole { columns: 2; column-gap: 0; column-fill: auto; height: 20px;
               overflow: hidden }
    </style>
    <div id="multicol">
      <div id="broken" style="height: 150px; )HTML",
                      style,
                      uR"HTML(">
        <div style="height: 110px"></div>
        <div id="whole">
          <div id="layer" style="position: relative; height: 30px"></div>
        </div>
      </div>
    </div>
  )HTML"}));
    EXPECT_EQ(document.Fragments(u"broken"), "100x100 100x50");
    EXPECT_EQ(document.Fragments(u"layer"), "50x20 50x10");
    EXPECT_EQ(document.HitTest(120, 5), "div");
    EXPECT_EQ(document.HitTest(120, 15), "layer");
    EXPECT_EQ(document.HitTest(170, 15), "layer");
    EXPECT_EQ(document.HitTest(170, 25), "whole");
    EXPECT_EQ(document.HitTest(120, 35), "broken");
  }
}

// The parts of a table that breaks, with the sizes that web-platform-tests'
// css/css-break/table/table-parts-offsetheight.html checks.
TEST(ColumnLayoutTest, PartsOfTableThatBreaks) {
  const DocumentWithColumns document(
      uR"HTML(
    <style>
      #multicol {
        position:absolute; top:0; left:0; columns:3; column-fill:auto;
        column-gap:0; width:300px; height:70px;
      }
    </style>
    <div id="multicol">
      <div id="table" style="display:table; border-spacing:7px; border:2px solid; padding:1px;">
        <div id="colgroup" style="display:table-column-group;">
          <div id="col" style="display:table-column;"></div>
        </div>
        <div id="rowgroup" style="display:table-row-group;">
          <div id="row" style="display:table-row;">
            <div id="cell" style="display:table-cell;">
              <div style="width:50px; height:100px;"></div>
            </div>
          </div>
        </div>
      </div>
    </div>
  )HTML");
  EXPECT_FALSE(document.View().HasStandInLayout());

  EXPECT_EQ(document.Rects(u"table"), "0,0 70x70; 100,0 70x50");
  for (const std::u16string_view id :
       {u"colgroup", u"col", u"rowgroup", u"row", u"cell"}) {
    SCOPED_TRACE(base::UTF16ToUTF8(id));
    EXPECT_EQ(document.Rects(id), "10,10 50x60; 110,0 50x40");
    EXPECT_EQ(document.Box(id).StitchedSize(),
              PhysicalSize(LayoutUnit(50), LayoutUnit(100)));
  }
  EXPECT_EQ(document.Box(u"colgroup").PhysicalLocation(),
            PhysicalOffset(LayoutUnit(10), LayoutUnit(10)));
  EXPECT_EQ(document.Box(u"col").PhysicalLocation(), PhysicalOffset());
}

// web-platform-tests' css/css-break/table/border-spacing.html.
TEST(ColumnLayoutTest, BorderSpacingOfTableThatBreaks) {
  EXPECT_EQ(Columns(uR"HTML(
    <div id="container">
      <div style="columns:2; column-fill:auto; gap:0; height:70px; width:200px;">
        <div style="display:table; border-spacing:10px;">
          <div style="display:table-cell; width:30px;">
            <div style="height:20px;"></div>
            <div style="height:20px;"></div>
            <div style="height:20px;"></div>
            <div style="height:20px;"></div>
            <div style="height:20px;"></div>
          </div>
        </div>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x70
  offset:0,0 size:200x70
    offset:0,0 size:100x70
      offset:0,0 size:50x70
        offset:10,10 size:30x60
          offset:0,0 size:30x60
            offset:0,0 size:30x60
              offset:0,0 size:30x20
              offset:0,20 size:30x20
              offset:0,40 size:30x20
    offset:100,0 size:100x70
      offset:0,0 size:50x50
        offset:10,0 size:30x40
          offset:0,0 size:30x40
            offset:0,0 size:30x40
              offset:0,0 size:30x20
              offset:0,20 size:30x20
)");
}

// The cells of a row go on beside each other, and the next row follows the
// tallest.
TEST(ColumnLayoutTest, CellsThatBreakBesideEachOther) {
  const DocumentWithColumns document(
      uR"HTML(
    <style>
      #multicol {
        position:absolute; top:0; left:0; columns:3; column-fill:auto;
        column-gap:0; width:300px; height:100px;
      }
      table { border-spacing:0; }
      td { padding:0; }
      td > div { width:10px; }
    </style>
    <div id="multicol">
      <table>
        <tr id="first">
          <td id="tall"><div style="height:250px;"></div></td>
          <td id="short"><div style="height:30px;"></div></td>
        </tr>
        <tr><td id="next"><div style="height:20px;"></div></td></tr>
      </table>
    </div>
  )HTML");
  EXPECT_EQ(document.Rects(u"first"), "0,0 20x100; 100,0 20x100; 200,0 20x50");
  EXPECT_EQ(document.Rects(u"tall"), "0,0 10x100; 100,0 10x100; 200,0 10x50");
  EXPECT_EQ(document.Rects(u"short"), "10,0 10x100; 110,0 10x100; 210,0 10x50");
  EXPECT_EQ(document.Rects(u"next"), "200,50 10x20");
}

// PhysicalFragmentTest.DumpFragmentTreeWithRepeatedContent: a header that has
// columns of its own, with two fragments each time it is there.
TEST(ColumnLayoutTest, RepeatedContent) {
  const DocumentWithColumns document(
      uR"HTML(
    <div id="outer" style="columns:2; width:100px; height:100px; gap:0; column-fill:auto;">
      <div id="table" style="display:table;">
        <div id="header" style="display:table-header-group; break-inside:avoid;">
          <div id="inner" style="columns:2; gap:0; column-fill:auto; height:20px;">
            <div id="content" style="height:40px;"></div>
          </div>
        </div>
        <div id="body" style="height:100px;"></div>
      </div>
    </div>
  )HTML");
  EXPECT_FALSE(document.View().HasStandInLayout());

  EXPECT_EQ(document.Fragments(u"table"), "0x100 0x40");
  EXPECT_EQ(document.Fragments(u"body"), "0x80 0x20");
  for (const std::u16string_view id : {u"header", u"inner"}) {
    SCOPED_TRACE(base::UTF16ToUTF8(id));
    const LayoutBox& box = document.Box(id);
    EXPECT_EQ(document.Fragments(id), "0x20 0x20");
    EXPECT_EQ(box.StitchedSize(), PhysicalSize(LayoutUnit(), LayoutUnit(20)));
    const PhysicalBoxFragment& first = *box.GetPhysicalFragment(0);
    ASSERT_TRUE(first.GetBreakToken());
    EXPECT_TRUE(first.IsFirstForNode());
    EXPECT_TRUE(first.GetBreakToken()->IsRepeated());
    EXPECT_EQ(first.GetBreakToken()->SequenceNumber(), 0u);
    EXPECT_FALSE(box.GetPhysicalFragment(1)->IsFirstForNode());
    EXPECT_FALSE(box.GetPhysicalFragment(1)->GetBreakToken());
  }

  // The columns of the header, which its two fragments count on.
  const LayoutBox& inner = document.Box(u"inner");
  const LayoutBox& content = document.Box(u"content");
  ASSERT_EQ(content.PhysicalFragmentCount(), 4u);
  for (size_t i = 0; i < 4; ++i) {
    SCOPED_TRACE(base::NumberToString(i));
    const auto& column = To<PhysicalBoxFragment>(
        *inner.GetPhysicalFragment(i / 2)->Children()[i % 2]);
    EXPECT_EQ(column.Children()[0].get(), content.GetPhysicalFragment(i));
    for (const PhysicalBoxFragment* fragment :
         {&column, content.GetPhysicalFragment(i)}) {
      const BlockBreakToken* const token = fragment->GetBreakToken();
      if (i == 3) {
        EXPECT_FALSE(token);
        continue;
      }
      ASSERT_TRUE(token);
      EXPECT_EQ(token->SequenceNumber(), i);
      EXPECT_EQ(token->IsRepeated(), i == 1);
      EXPECT_EQ(token->ConsumedBlockSize(), LayoutUnit(i == 1 ? 0 : 20));
    }
  }
}

// web-platform-tests' css/css-break/table/repeated-section/: a hit test finds
// what a repeated header holds in each column, with a layer and without.
TEST(ColumnLayoutTest, HitTestRepeatedContent) {
  for (const std::u16string_view style :
       {u"", u"position:relative; left:30px;", u"transform:translateX(30px);",
        u"position:relative; left:30px; z-index:1; contain:size;"}) {
    for (const std::u16string_view around : {u"", u"translate:0 0;"}) {
      SCOPED_TRACE(base::StrCat({style, u" ", around}));
      const DocumentWithColumns document(
          base::StrCat({uR"HTML(
    <style>
      body { margin:0; }
      #multicol {
        columns:2; width:200px; gap:0; column-fill:auto; height:100px;
      }
      #hitme { width:20px; height:20px; )HTML",
                        style,
                        uR"HTML( }
      .row { display:table-row; break-inside:avoid; }
      .row div { height:60px; }
    </style>
    <div id="multicol">
      <div style=")HTML",
                        around,
                        uR"HTML(">
        <div id="table" style="display:table; width:100%;">
          <div id="header" style="display:table-header-group; break-inside:avoid;">
            <div id="hitme"></div>
          </div>
          <div class="row"><div></div></div>
          <div class="row"><div id="last"></div></div>
        </div>
      </div>
    </div>
  )HTML"}));
      const float left = style.empty() ? 0.0f : 30.0f;
      for (const float column : {0.0f, 100.0f}) {
        SCOPED_TRACE(base::NumberToString(column));
        EXPECT_EQ(document.HitTest(column + left + 10, 10), "hitme");
        EXPECT_EQ(document.HitTest(column + left + 21, 10), "header");
        EXPECT_EQ(document.HitTest(column + 99, 10), "header");
      }
      EXPECT_EQ(document.HitTest(110, 30), "last");
      // Its rects do not tell the columns apart, as in Chrome.
      EXPECT_EQ(document.Rects(u"header"), "0,0 100x20; 0,0 100x20");
      EXPECT_EQ(document.Rects(u"last"), "100,20 100x60");
    }
  }
}

// What Chrome paints only once in a repeated header or footer is hit in the
// first column alone.
TEST(ColumnLayoutTest, HitTestContentThatIsNotRepeated) {
  const auto hit_in_second_column = [](std::u16string_view content) {
    return DocumentWithColumns(base::StrCat({uR"HTML(
    <style>
      body { margin:0; }
      #multicol {
        columns:2; width:200px; gap:0; column-fill:auto; height:100px;
      }
      #hitme { display:block; box-sizing:border-box; width:50px; height:20px; }
    </style>
    <div id="multicol">
      <div style="display:table; width:100%;">
        <div id="header" style="display:table-header-group; break-inside:avoid;">
          )HTML",
                                             content,
                                             uR"HTML(
        </div>
        <div style="height:150px;"></div>
      </div>
    </div>
  )HTML"}))
        .HitTest(110, 10);
  };
  for (const std::u16string_view content :
       {u"<img id=hitme>", u"<svg id=hitme></svg>",
        u"<div id=hitme style='contain:size'></div>",
        u"<div id=hitme style='overflow:clip'></div>",
        u"<div id=hitme style='display:flex'></div>"}) {
    SCOPED_TRACE(base::UTF16ToUTF8(content));
    EXPECT_EQ(hit_in_second_column(content), "hitme");
  }
  for (const std::u16string_view content :
       {u"<video id=hitme></video>", u"<input id=hitme>",
        u"<button id=hitme></button>",
        u"<div id=hitme style='overflow:hidden'></div>"}) {
    SCOPED_TRACE(base::UTF16ToUTF8(content));
    EXPECT_EQ(hit_in_second_column(content), "header");
  }
}

// A table that breaks inside a repeated header. Its first part holds the
// caption alone, which only the first copy knows. In the others the column has
// a rect without a height there, as in Chrome.
TEST(ColumnLayoutTest, TableColumnInRepeatedContent) {
  const DocumentWithColumns document(
      uR"HTML(
    <style>
      body { margin:0; }
      #multicol { columns:3; width:300px; gap:0; column-fill:auto; height:200px; }
      table { border-spacing:0; }
      td { padding:0; }
      thead { break-inside:avoid; }
      #inner { columns:2; width:100px; gap:0; column-fill:auto; height:30px; }
    </style>
    <div id="multicol">
      <table>
        <thead id="header"><tr><td>
          <div id="inner">
            <table id="nested">
              <caption><div style="width:10px; height:30px;"></div></caption>
              <colgroup id="colgroup"><col id="col"></colgroup>
              <tr><td><div style="width:10px; height:20px;"></div></td></tr>
            </table>
          </div>
        </td></tr></thead>
        <tr><td><div style="height:400px;"></div></td></tr>
      </table>
    </div>
  )HTML");
  EXPECT_EQ(document.Fragments(u"header"), "100x30 100x30 100x30");
  EXPECT_EQ(document.Fragments(u"nested"),
            "10x30 10x20 10x30 10x20 10x30 10x20");
  for (const std::u16string_view id : {u"colgroup", u"col"}) {
    SCOPED_TRACE(base::UTF16ToUTF8(id));
    EXPECT_EQ(document.Rects(id),
              "50,0 10x20; 0,0 10x0; 50,0 10x20; 0,0 10x0; 50,0 10x20");
  }
}

// The inner columns are balanced again in the second outer column, where the
// table goes on. Copies of the header that only the first try made stay, as in
// Chrome, so that there are more of them than parts of the table.
TEST(ColumnLayoutTest, RepeatedContentAfterBalancingAgain) {
  struct Case {
    std::u16string_view style;
    std::vector<int> rows;
    size_t table_fragments;
    size_t header_fragments;
  };
  for (const Case& test_case :
       {Case{u"columns:2; height:150px",
             {35, 15, 35, 15, 35, 15, 35, 15, 35},
             4,
             5},
        Case{u"columns:3; height:130px",
             {20, 45, 10, 30, 20, 45, 10, 30, 20, 45, 10},
             6,
             18}}) {
    SCOPED_TRACE(base::UTF16ToUTF8(test_case.style));
    std::u16string rows;
    for (const int height : test_case.rows) {
      base::StrAppend(
          &rows, {u"<tr><td><div style='width:10px; height:",
                  base::NumberToString16(height), u"px'></div></td></tr>"});
    }
    const DocumentWithColumns document(
        base::StrCat({uR"HTML(
    <style>
      #outer { columns:2; width:600px; gap:0; column-fill:auto; height:100px; }
      table { border-spacing:0; }
      td { padding:0; }
      thead, tfoot { break-inside:avoid; }
    </style>
    <div id="outer">
      <div style="gap:0; )HTML",
                      test_case.style,
                      uR"HTML(">
        <table id="table">
          <thead id="header"><tr><td><div style="height:5px;"></div></td></tr></thead>
          <tfoot id="footer"><tr><td><div style="height:5px;"></div></td></tr></tfoot>
          <tbody>)HTML",
                      rows,
                      uR"HTML(</tbody>
        </table>
      </div>
    </div>
  )HTML"}));
    EXPECT_EQ(document.Box(u"table").PhysicalFragmentCount(),
              test_case.table_fragments);
    for (const std::u16string_view id : {u"header", u"footer"}) {
      SCOPED_TRACE(base::UTF16ToUTF8(id));
      const LayoutBox& box = document.Box(id);
      ASSERT_EQ(box.PhysicalFragmentCount(), test_case.header_fragments);
      for (size_t i = 0; i < test_case.header_fragments; ++i) {
        const BlockBreakToken* const token =
            box.GetPhysicalFragment(i)->GetBreakToken();
        EXPECT_EQ(!token, i + 1 == test_case.header_fragments);
      }
    }
  }
}

// Blink breaks these across the columns, where they stay whole here, so that a
// page is told. One that fits is as in Chrome.
TEST(ColumnLayoutTest, BoxesThatLackBreaks) {
  for (const std::u16string_view display : {u"flex", u"grid"}) {
    for (const std::u16string_view style :
         {u"height: 150px", u"margin-top: 60px; height: 50px",
          u"position: absolute; top: 60px; height: 50px"}) {
      SCOPED_TRACE(base::StrCat({display, u" ", style}));
      const DocumentWithColumns document(base::StrCat(
          {u"<div style='columns: 3; column-fill: auto; height: 100px'>"
           u"<div style='position: relative'><div style='display: ",
           display, u"; ", style, u"'><p>a</p></div></div></div>"}));
      EXPECT_TRUE(document.View().HasStandInLayout());
    }
    const DocumentWithColumns balanced(base::StrCat(
        {u"<div style='columns: 3'><div style='height: 90px; display: ",
         display, u"'></div></div>"}));
    EXPECT_TRUE(balanced.View().HasStandInLayout());
    const DocumentWithColumns fitting(base::StrCat(
        {u"<div style='columns: 3; column-fill: auto; height: 100px'>"
         u"<div style='height: 50px; display: ",
         display, u"'></div></div>"}));
    EXPECT_FALSE(fitting.View().HasStandInLayout());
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
