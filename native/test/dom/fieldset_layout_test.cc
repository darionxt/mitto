// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Blink's tests of the layout of fieldsets, and some of their boxes.
//
// Upstream: third_party/blink/renderer/core/layout/forms/fieldset_layout_algorithm_test.cc

#include <string>
#include <string_view>

#include "base/check_op.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_dialog_element.h"
#include "mitto/dom/style_engine.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/block_break_token.h"
#include "mitto/layout/block_layout_algorithm.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/forms/fieldset_layout_algorithm.h"
#include "mitto/layout/forms/layout_fieldset.h"
#include "mitto/layout/geometry/fragment_geometry.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/layout_algorithm.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_input_node.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/length_utils.h"
#include "mitto/layout/min_max_sizes.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/physical_fragment.h"
#include "mitto/layout/physical_fragment_link.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/writing_direction_mode.h"
#include "mitto/test/dom/boxed_document.h"
#include "mitto/test/dom/styled_document.h"
#include "mitto/test/unit_test.h"
#include "mitto/text/text_direction.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

namespace {

constexpr std::u16string_view kStandards = u"<!DOCTYPE html>";
constexpr std::u16string_view kQuirks = u"";

// How wide the space is that Blink's tests give the box.
constexpr int kContainerWidth = 1000;

std::string ToText(LayoutUnit value) {
  return base::NumberToString(value.ToDouble());
}

// The size of a fragment and what it holds, as Blink's tests write it down.
void AppendContent(const PhysicalBoxFragment& fragment,
                   const std::string& indent,
                   std::string& text) {
  base::StrAppend(&text, {"size:", ToText(fragment.Size().width), "x",
                          ToText(fragment.Size().height), "\n"});
  for (const PhysicalFragmentLink& link : fragment.Children()) {
    const PhysicalOffset offset = link.Offset();
    base::StrAppend(&text, {indent, "  offset:", ToText(offset.left), ",",
                            ToText(offset.top), " "});
    AppendContent(To<PhysicalBoxFragment>(*link), indent + "  ", text);
  }
}

// A document laid out in its page.
class DocumentWithFieldset {
 public:
  DocumentWithFieldset(std::u16string_view doctype, std::u16string_view markup)
      : document_(base::StrCat({doctype, markup})),
        tree_(bindings::MakeGarbageCollected<BoxTree>(*document_,
                                                      document_.Engine())) {
    tree_->Update();
    tree_->Layout(document_.Engine().InitialContainingBlockSize());
  }

  BlockNode Node(std::u16string_view id) const {
    return BlockNode(To<LayoutBox>(document_.ById(id).GetLayoutObject()));
  }

 private:
  const StyledDocument document_;
  const cppgc::Persistent<BoxTree> tree_;
};

// The space for `node`, in fragmentainers of `fragmentainer_block_size` or, if
// that is indefinite, in none.
ConstraintSpace SpaceFor(const BlockNode& node,
                         LogicalSize size,
                         LayoutUnit fragmentainer_block_size) {
  const WritingDirectionMode writing_direction = {WritingMode::kHorizontalTb,
                                                  TextDirection::kLtr};
  ConstraintSpaceBuilder builder(writing_direction.GetWritingMode(),
                                 writing_direction,
                                 node.CreatesNewFormattingContext());
  builder.SetAvailableSize(size);
  builder.SetPercentageResolutionSize(size);
  builder.SetInlineAutoBehavior(AutoSizeBehavior::kStretchImplicit);
  if (fragmentainer_block_size != kIndefiniteSize) {
    builder.SetFragmentainerBlockSize(fragmentainer_block_size);
    builder.SetFragmentationType(FragmentationType::kFragmentColumn);
    builder.SetShouldPropagateChildBreakValues();
  }
  return builder.ToConstraintSpace();
}

// The element "container" with what is in it.
std::string Container(std::u16string_view markup,
                      std::u16string_view doctype = kStandards) {
  const DocumentWithFieldset document(doctype, markup);
  const BlockNode node = document.Node(u"container");
  const LayoutResult& result = *node.Layout(
      SpaceFor(node, LogicalSize(LayoutUnit(kContainerWidth), kIndefiniteSize),
               kIndefiniteSize));
  CHECK_EQ(result.Status(), LayoutResult::kSuccess);
  std::string text = "\n";
  AppendContent(To<PhysicalBoxFragment>(result.GetPhysicalFragment()), "",
                text);
  return text;
}

// The fragments of the element `id`, a fieldset or a block container, with what
// is in each, in fragmentainers of `fragmentainer_block_size`, or in none if
// that is 0.
std::string Fragments(std::u16string_view markup,
                      int fragmentainer_block_size,
                      std::u16string_view id = u"fieldset") {
  const DocumentWithFieldset document(kStandards, markup);
  const BlockNode node = document.Node(id);
  const ConstraintSpace space =
      SpaceFor(node, LogicalSize(LayoutUnit(kContainerWidth), kIndefiniteSize),
               fragmentainer_block_size ? LayoutUnit(fragmentainer_block_size)
                                        : kIndefiniteSize);
  const FragmentGeometry geometry =
      CalculateInitialFragmentGeometry(space, node, /*break_token=*/nullptr);
  std::string text = "\n";
  const BlockBreakToken* token = nullptr;
  int count = 0;
  do {
    CHECK_LT(count++, 10);
    LayoutAlgorithmParams params(node, geometry, space);
    params.break_token = token;
    const LayoutResult& result = node.IsFieldsetContainer()
                                     ? *FieldsetLayoutAlgorithm(params).Layout()
                                     : *BlockLayoutAlgorithm(params).Layout();
    CHECK_EQ(result.Status(), LayoutResult::kSuccess);
    const auto& fragment =
        To<PhysicalBoxFragment>(result.GetPhysicalFragment());
    AppendContent(fragment, "", text);
    token = fragment.GetBreakToken();
  } while (token);
  return text;
}

// The min-content and the max-content size of the box of `id`.
std::string MinMax(const DocumentWithFieldset& document,
                   std::u16string_view id) {
  const BlockNode node = document.Node(id);
  const ConstraintSpace space =
      SpaceFor(node, LogicalSize(LayoutUnit(), LayoutUnit()), kIndefiniteSize);
  const FragmentGeometry geometry = CalculateInitialFragmentGeometry(
      space, node, /*break_token=*/nullptr, /*is_intrinsic=*/true);
  const MinMaxSizes sizes =
      FieldsetLayoutAlgorithm(LayoutAlgorithmParams(node, geometry, space))
          .ComputeMinMaxSizes(MinMaxSizesInput::Unconstrained())
          .sizes;
  return base::StrCat({ToText(sizes.min_size), " ", ToText(sizes.max_size)});
}

}  // namespace

TEST(FieldsetLayoutTest, Empty) {
  EXPECT_EQ(Container(uR"HTML(
    <style>
      fieldset { margin:0; border:3px solid; padding:10px; width:100px; }
    </style>
    <div id="container">
      <fieldset></fieldset>
    </div>
  )HTML"),
            R"(
size:1000x26
  offset:0,0 size:126x26
    offset:3,3 size:120x20
)");
}

TEST(FieldsetLayoutTest, NoLegend) {
  EXPECT_EQ(Container(uR"HTML(
    <style>
      fieldset { margin:0; border:3px solid; padding:10px; width:100px; }
    </style>
    <div id="container">
      <fieldset>
        <div style="height:100px;"></div>
      </fieldset>
    </div>
  )HTML"),
            R"(
size:1000x126
  offset:0,0 size:126x126
    offset:3,3 size:120x120
      offset:10,10 size:100x100
)");
}

TEST(FieldsetLayoutTest, Legend) {
  EXPECT_EQ(Container(uR"HTML(
    <style>
      fieldset { margin:0; border:3px solid; padding:10px; width:100px; }
    </style>
    <div id="container">
      <fieldset>
        <legend style="padding:0; width:50px; height:200px;"></legend>
        <div style="height:100px;"></div>
      </fieldset>
    </div>
  )HTML"),
            R"(
size:1000x323
  offset:0,0 size:126x323
    offset:13,0 size:50x200
    offset:3,200 size:120x120
      offset:10,10 size:100x100
)");
}

TEST(FieldsetLayoutTest, SmallLegendLargeBorder) {
  EXPECT_EQ(Container(uR"HTML(
    <style>
      fieldset { margin:0; border:40px solid; padding:10px; width:100px; }
      legend { padding:0; width:10px; height:10px;
               margin-top:5px; margin-bottom:15px; }
    </style>
    <div id="container">
      <fieldset>
        <legend></legend>
        <div style="height:100px;"></div>
      </fieldset>
    </div>
  )HTML"),
            R"(
size:1000x200
  offset:0,0 size:200x200
    offset:50,15 size:10x10
    offset:40,40 size:120x120
      offset:10,10 size:100x100
)");
}

TEST(FieldsetLayoutTest, LegendOrthogonalWritingMode) {
  EXPECT_EQ(Container(uR"HTML(
    <style>
      fieldset { margin:0; border:3px solid; padding:10px; width:100px; }
      legend { writing-mode:vertical-rl; padding:0; margin:10px 15px 20px 30px;
               width:10px; height:50px; }
    </style>
    <div id="container">
      <fieldset>
        <legend></legend>
        <div style="height:100px;"></div>
      </fieldset>
    </div>
  )HTML"),
            R"(
size:1000x193
  offset:0,0 size:126x193
    offset:43,0 size:10x50
    offset:3,70 size:120x120
      offset:10,10 size:100x100
)");
}

TEST(FieldsetLayoutTest, VerticalLr) {
  EXPECT_EQ(Container(uR"HTML(
    <style>
      fieldset { writing-mode:vertical-lr; margin:0; border:3px solid;
                 padding:10px; height:100px; }
      legend { padding:0; margin:10px 15px 20px 30px; width:10px; height:50px; }
    </style>
    <div id="container">
      <fieldset>
        <legend></legend>
        <div style="width:100px;"></div>
      </fieldset>
    </div>
  )HTML"),
            R"(
size:1000x126
  offset:0,0 size:148x126
    offset:0,23 size:10x50
    offset:25,3 size:120x120
      offset:10,10 size:100x100
)");
}

TEST(FieldsetLayoutTest, VerticalRl) {
  EXPECT_EQ(Container(uR"HTML(
    <style>
      fieldset { writing-mode:vertical-rl; margin:0; border:3px solid;
                 padding:10px; height:100px; }
      legend { padding:0; margin:10px 15px 20px 30px; width:10px; height:50px; }
    </style>
    <div id="container">
      <fieldset>
        <legend></legend>
        <div style="width:100px;"></div>
      </fieldset>
    </div>
  )HTML"),
            R"(
size:1000x126
  offset:0,0 size:163x126
    offset:153,23 size:10x50
    offset:3,3 size:120x120
      offset:10,10 size:100x100
)");
}

TEST(FieldsetLayoutTest, LegendAutoSize) {
  EXPECT_EQ(Container(uR"HTML(
    <style>
      fieldset { margin:0; border:3px solid; padding:10px; width:100px; }
    </style>
    <div id="container">
      <fieldset>
        <legend style="padding:0;">
          <div style="float:left; width:25px; height:200px;"></div>
          <div style="float:left; width:25px; height:200px;"></div>
        </legend>
        <div style="height:100px;"></div>
      </fieldset>
    </div>
  )HTML"),
            R"(
size:1000x323
  offset:0,0 size:126x323
    offset:13,0 size:50x200
      offset:0,0 size:25x200
      offset:25,0 size:25x200
    offset:3,200 size:120x120
      offset:10,10 size:100x100
)");
}

TEST(FieldsetLayoutTest, PercentageHeightChild) {
  EXPECT_EQ(Container(uR"HTML(
    <style>
      fieldset {
        margin:0; border:3px solid; padding:10px; width:100px; height:100px;
      }
    </style>
    <div id="container">
      <fieldset>
        <legend style="padding:0; width:30px; height:30px;"></legend>
        <div style="height:100%;"></div>
      </fieldset>
    </div>
  )HTML"),
            R"(
size:1000x126
  offset:0,0 size:126x126
    offset:13,0 size:30x30
    offset:3,30 size:120x93
      offset:10,10 size:100x73
)");
}

TEST(FieldsetLayoutTest, AbsposChild) {
  EXPECT_EQ(Container(uR"HTML(
    <style>
      fieldset {
        position:relative; margin:0; border:3px solid; padding:10px;
        width:100px; height:100px;
      }
    </style>
    <div id="container">
      <fieldset>
        <legend style="padding:0; width:30px; height:30px;"></legend>
        <div style="position:absolute; top:0; right:0; bottom:0; left:0;"></div>
      </fieldset>
    </div>
  )HTML"),
            R"(
size:1000x126
  offset:0,0 size:126x126
    offset:13,0 size:30x30
    offset:3,30 size:120x93
      offset:0,0 size:120x93
)");
}

// Used height needs to be adjusted to encompass the legend, if specified height
// requests a lower height than that.
TEST(FieldsetLayoutTest, ZeroHeight) {
  EXPECT_EQ(Container(uR"HTML(
    <style>
      fieldset {
        margin:0; border:3px solid; padding:10px; width:100px; height:0;
      }
    </style>
    <div id="container">
      <fieldset>
        <legend style="padding:0; width:30px; height:30px;"></legend>
        <div style="height:200px;"></div>
      </fieldset>
    </div>
  )HTML"),
            R"(
size:1000x53
  offset:0,0 size:126x53
    offset:13,0 size:30x30
    offset:3,30 size:120x20
      offset:10,10 size:100x200
)");
}

// Used height needs to be adjusted to encompass the legend, if specified height
// requests a lower max-height than that.
TEST(FieldsetLayoutTest, ZeroMaxHeight) {
  EXPECT_EQ(Container(uR"HTML(
    <style>
      fieldset {
        margin:0; border:3px solid; padding:10px; width:100px; max-height:0;
      }
    </style>
    <div id="container">
      <fieldset>
        <legend style="padding:0; width:30px; height:30px;"></legend>
        <div style="height:200px;"></div>
      </fieldset>
    </div>
  )HTML"),
            R"(
size:1000x53
  offset:0,0 size:126x53
    offset:13,0 size:30x30
    offset:3,30 size:120x20
      offset:10,10 size:100x200
)");
}

// Things inside legends and fieldsets are treated as if there was no fieldsets
// and legends involved, as far as the percentage height quirk is concerned.
TEST(FieldsetLayoutTest, PercentHeightQuirks) {
  EXPECT_EQ(Container(uR"HTML(
    <style>
      fieldset {
        margin:0; border:3px solid; padding:10px; width:100px;
      }
    </style>
    <div id="container" style="height:200px;">
      <fieldset>
        <legend style="padding:0;">
          <div style="width:100px; height:50%;"></div>
        </legend>
        <div style="width:40px; height:20%;"></div>
      </fieldset>
    </div>
  )HTML",
                      kQuirks),
            R"(
size:1000x200
  offset:0,0 size:126x163
    offset:13,0 size:100x100
      offset:0,0 size:100x100
    offset:3,100 size:120x60
      offset:10,10 size:40x40
)");
}

// Legends are treated as regular elements, as far as the percentage height
// quirk is concerned.
TEST(FieldsetLayoutTest, LegendPercentHeightQuirks) {
  EXPECT_EQ(Container(uR"HTML(
    <style>
      fieldset {
        margin:0; border:3px solid; padding:10px; width:100px;
      }
    </style>
    <div id="container" style="height:200px;">
      <fieldset>
        <legend style="padding:0; width:100px; height:50%;"></legend>
        <div style="width:40px; height:20%;"></div>
      </fieldset>
    </div>
  )HTML",
                      kQuirks),
            R"(
size:1000x200
  offset:0,0 size:126x163
    offset:13,0 size:100x100
    offset:3,100 size:120x60
      offset:10,10 size:40x40
)");
}

// This test makes sure that the fieldset content handles fieldset padding
// when the fieldset is expanded to encompass the legend.
TEST(FieldsetLayoutTest, FieldsetPaddingWithLegend) {
  EXPECT_EQ(Fragments(uR"HTML(
      <style>
        #fieldset {
          border:none; margin:0; padding:10px; width: 150px; height: 100px;
        }
        #legend {
          padding:0px; margin:0; width: 50px; height: 120px;
        }
        #child {
          width: 100px; height: 40px;
        }
      </style>
      <fieldset id="fieldset">
        <legend id="legend"></legend>
        <div id="child"></div>
      </fieldset>
  )HTML",
                      0),
            R"(
size:170x140
  offset:10,0 size:50x120
  offset:0,120 size:170x20
    offset:10,10 size:100x40
)");
}

TEST(FieldsetLayoutTest, MinMax) {
  const DocumentWithFieldset document(kStandards,
                                      uR"HTML(
    <style>
      fieldset { margin:123px; border:3px solid; padding:10px; width:100px; }
      legend { margin:20px; border:11px solid; padding:7px; }
      .float { float:left; width:50px; height:50px; }
    </style>
    <div id="container">
      <fieldset id="fieldset1"></fieldset>
      <fieldset id="fieldset2">
        <legend></legend>
      </fieldset>
      <fieldset id="fieldset3">
        <legend></legend>
        <div class="float"></div>
        <div class="float"></div>
      </fieldset>
      <fieldset id="fieldset4">
        <legend>
          <div class="float"></div>
          <div class="float"></div>
        </legend>
        <div class="float"></div>
      </fieldset>
      <fieldset id="fieldset5">
        <legend>
          <div class="float"></div>
        </legend>
        <div class="float"></div>
        <div class="float"></div>
        <div class="float"></div>
      </fieldset>
      <fieldset id="fieldset6">
        <div class="float"></div>
        <div class="float"></div>
      </fieldset>
    </div>
  )HTML");
  EXPECT_EQ(MinMax(document, u"fieldset1"), "26 26");
  EXPECT_EQ(MinMax(document, u"fieldset2"), "102 102");
  EXPECT_EQ(MinMax(document, u"fieldset3"), "102 126");
  EXPECT_EQ(MinMax(document, u"fieldset4"), "152 202");
  EXPECT_EQ(MinMax(document, u"fieldset5"), "152 176");
  EXPECT_EQ(MinMax(document, u"fieldset6"), "76 126");
}

// Tests that a fieldset won't fragment if it doesn't reach the fragmentation
// line.
TEST(FieldsetLayoutTest, NoFragmentation) {
  EXPECT_EQ(Fragments(uR"HTML(
      <style>
        fieldset {
          border:3px solid; margin:0; padding:10px; width: 150px; height: 100px;
        }
      </style>
      <fieldset id="fieldset"></fieldset>
  )HTML",
                      200),
            R"(
size:176x126
  offset:3,3 size:170x120
)");
}

// Tests that a fieldset will fragment if it reaches the fragmentation line.
TEST(FieldsetLayoutTest, SimpleFragmentation) {
  EXPECT_EQ(Fragments(uR"HTML(
      <style>
        #fieldset {
          border:3px solid; margin:0; padding:10px; width: 150px; height: 500px;
        }
      </style>
      <fieldset id="fieldset"></fieldset>
  )HTML",
                      200),
            R"(
size:176x200
  offset:3,3 size:170x197
size:176x200
  offset:3,0 size:170x200
size:176x126
  offset:3,0 size:170x123
)");
}

// Tests that a fieldset with no content or padding will fragment if it reaches
// the fragmentation line.
TEST(FieldsetLayoutTest, FragmentationNoPadding) {
  EXPECT_EQ(Fragments(uR"HTML(
    <style>
      #fieldset { margin:0; border:10px solid; padding:0px; width:100px; }
    </style>
    <fieldset id="fieldset"></fieldset>
  )HTML",
                      10),
            R"(
size:120x10
  offset:10,10 size:100x0
size:120x10
)");
}

// Tests that a fieldset with auto height will fragment when its content reaches
// the fragmentation line.
TEST(FieldsetLayoutTest, FieldsetContentFragmentationAutoHeight) {
  EXPECT_EQ(Fragments(uR"HTML(
      <style>
        #fieldset {
          border:3px solid; margin:0; padding:10px; width: 150px;
        }
        #child {
          margin:0; width: 50px; height: 500px;
        }
      </style>
      <fieldset id="fieldset">
        <div id="child"></div>
      </fieldset>
  )HTML",
                      200),
            R"(
size:176x200
  offset:3,3 size:170x197
    offset:10,10 size:50x187
size:176x200
  offset:3,0 size:170x200
    offset:10,0 size:50x200
size:176x126
  offset:3,0 size:170x123
    offset:10,0 size:50x113
)");
}

// Tests that a fieldset with a set height will fragment when its content
// reaches the fragmentation line.
TEST(FieldsetLayoutTest, FieldsetContentFragmentation) {
  EXPECT_EQ(Fragments(uR"HTML(
      <style>
        #fieldset {
          border:3px solid; margin:0; padding:10px; width: 150px; height: 100px;
        }
        #child {
          margin:0; width: 50px; height: 500px;
        }
      </style>
      <fieldset id="fieldset">
        <div id="child"></div>
      </fieldset>
  )HTML",
                      200),
            R"(
size:176x126
  offset:3,3 size:170x120
    offset:10,10 size:50x187
size:176x0
  offset:3,0 size:170x0
    offset:10,0 size:50x200
size:176x0
  offset:3,0 size:170x0
    offset:10,0 size:50x113
)");
}

// Tests that a fieldset with auto height will not fragment when its legend
// reaches the fragmentation line.
TEST(FieldsetLayoutTest, LegendFragmentationAutoHeight) {
  EXPECT_EQ(Fragments(uR"HTML(
      <style>
        #fieldset {
          border:3px solid; margin:0; padding:10px; width: 150px;
        }
        #legend {
          padding:0px; margin:0; width: 50px; height: 500px;
        }
      </style>
      <fieldset id="fieldset">
        <legend id="legend"></legend>
      </fieldset>
  )HTML",
                      200),
            R"(
size:176x500
  offset:13,0 size:50x500
size:176x23
  offset:3,0 size:170x20
)");
}

// Tests that a fieldset with a set height will not fragment when its legend
// reaches the fragmentation line. The used height should also be extended to
// encompass the legend.
TEST(FieldsetLayoutTest, LegendFragmentation) {
  EXPECT_EQ(Fragments(uR"HTML(
      <style>
        #fieldset {
          border:3px solid; margin:0; padding:10px; width: 150px; height: 100px;
        }
        #legend {
          padding:0px; margin:0; width: 50px; height: 500px;
        }
      </style>
      <fieldset id="fieldset">
        <legend id="legend"></legend>
      </fieldset>
  )HTML",
                      200),
            R"(
size:176x500
  offset:13,0 size:50x500
size:176x23
  offset:3,0 size:170x20
)");
}

// Tests that a fieldset with auto height will not fragment when its legend
// reaches the fragmentation line. The content of the fieldset should fragment
// when it reaches the fragmentation line.
TEST(FieldsetLayoutTest, LegendAndContentFragmentationAutoHeight) {
  EXPECT_EQ(Fragments(uR"HTML(
      <style>
        #fieldset {
          border:3px solid; margin:0; padding:10px; width: 150px;
        }
        #legend {
          padding:0px; margin:0; width: 50px; height: 500px;
        }
        #child {
          margin:0; width: 100px; height: 200px;
        }
      </style>
      <fieldset id="fieldset">
        <legend id="legend"></legend>
        <div id="child"></div>
      </fieldset>
  )HTML",
                      200),
            R"(
size:176x500
  offset:13,0 size:50x500
size:176x200
  offset:3,0 size:170x200
    offset:10,10 size:100x190
size:176x23
  offset:3,0 size:170x20
    offset:10,0 size:100x10
)");
}

// Tests that a fieldset with a set height will fragment when its legend reaches
// the fragmentation line. The content of the fieldset should fragment when it
// reaches the fragmentation line.
TEST(FieldsetLayoutTest, LegendAndContentFragmentation) {
  EXPECT_EQ(Fragments(uR"HTML(
      <style>
        #fieldset {
          border:3px solid; margin:0; padding:10px; width: 150px; height: 100px;
        }
        #legend {
          padding:0px; margin:0; width: 50px; height: 500px;
        }
        #child {
          margin:0; width: 100px; height: 200px;
        }
      </style>
      <fieldset id="fieldset">
        <legend id="legend"></legend>
        <div id="child"></div>
      </fieldset>
  )HTML",
                      200),
            R"(
size:176x500
  offset:13,0 size:50x500
size:176x23
  offset:3,0 size:170x20
    offset:10,10 size:100x190
size:176x0
  offset:3,0 size:170x0
    offset:10,0 size:100x10
)");
}

// Tests fragmentation when a legend's child content overflows.
TEST(FieldsetLayoutTest, LegendFragmentationWithOverflow) {
  EXPECT_EQ(Fragments(uR"HTML(
      <style>
        fieldset, legend { margin:0; border:none; padding:0; }
      </style>
      <fieldset id="fieldset">
        <legend style="height:30px;">
          <div style="width:55px; height:150px;"></div>
        </legend>
        <div style="width:44px; height:150px;"></div>
      </fieldset>
  )HTML",
                      100),
            R"(
size:1000x100
  offset:0,0 size:55x30
    offset:0,0 size:55x150
  offset:0,30 size:1000x70
    offset:0,0 size:44x70
size:1000x80
  offset:0,0 size:1000x80
    offset:0,0 size:44x80
)");
}

// Tests that fragmentation works as expected when the fieldset content has a
// negative margin block start.
TEST(FieldsetLayoutTest, LegendAndContentFragmentationNegativeMargin) {
  EXPECT_EQ(Fragments(uR"HTML(
      <style>
        #fieldset {
          border:none; margin:0; padding:0px; width: 150px; height: 100px;
        }
        #legend {
          padding:0px; margin:0; width: 50px; height: 100px;
        }
        #child {
          margin-top: -20px; width: 100px; height: 40px;
        }
      </style>
      <fieldset id="fieldset">
        <legend id="legend"></legend>
        <div id="child"></div>
      </fieldset>
  )HTML",
                      100),
            R"(
size:150x100
  offset:0,0 size:50x100
  offset:0,100 size:150x0
    offset:0,-20 size:100x20
size:150x0
  offset:0,0 size:150x0
    offset:0,0 size:100x20
)");
}

TEST(FieldsetLayoutTest, OverflowedLegend) {
  EXPECT_EQ(Fragments(uR"HTML(
    <style>
      #fieldset {
        border:none; margin:0; padding:0px; width: 100px; height: 100px;
      }
      #legend {
        padding:0px; margin:0px;
      }
    </style>
    <fieldset id="fieldset">
      <legend id="legend" style="width:75%; height:60px;">
        <div id="grandchild1" style="width:50px; height:120px;"></div>
        <div id="grandchild2" style="width:40px; height:20px;"></div>
      </legend>
      <div id="child" style="width:85%; height:10px;"></div>
    </fieldset>
  )HTML",
                      100),
            R"(
size:100x100
  offset:0,0 size:75x60
    offset:0,0 size:50x120
    offset:0,120 size:40x20
  offset:0,60 size:100x40
    offset:0,0 size:85x10
)");
}

TEST(FieldsetLayoutTest, OverflowedFieldsetContent) {
  EXPECT_EQ(Fragments(uR"HTML(
    <style>
      #fieldset {
        border:none; margin:0; padding:0px; width: 100px; height: 100px;
      }
      #legend {
        padding:0px; margin:0px;
      }
    </style>
    <fieldset id="fieldset">
      <legend id="legend" style="width:75%; height:10px;">
        <div style="width:50px; height:220px;"></div>
      </legend>
      <div style="width:85%; height:10px;"></div>
      <div id="child" style="width:65%; height:10px;">
        <div style="width:51px; height:220px;"></div>
      </div>
    </fieldset>
  )HTML",
                      100),
            R"(
size:100x100
  offset:0,0 size:75x10
    offset:0,0 size:50x220
  offset:0,10 size:100x90
    offset:0,0 size:85x10
    offset:0,10 size:65x10
      offset:0,0 size:51x80
size:100x0
  offset:0,0 size:100x0
    offset:0,0 size:65x0
      offset:0,0 size:51x100
size:100x0
  offset:0,0 size:100x0
    offset:0,0 size:65x0
      offset:0,0 size:51x40
)");
}

TEST(FieldsetLayoutTest, BreakInsideAvoid) {
  EXPECT_EQ(Fragments(uR"HTML(
    <style>
      #fieldset {
        border:none; margin:0; padding:0px; width: 100px; height: 100px;
      }
    </style>
     <fieldset id="fieldset">
      <div style="width:10px; height:50px;"></div>
      <div style="break-inside:avoid; width:20px; height:70px;"></div>
    </fieldset>
  )HTML",
                      100),
            R"(
size:100x100
  offset:0,0 size:100x100
    offset:0,0 size:10x50
size:100x0
  offset:0,0 size:100x0
    offset:0,0 size:20x70
)");
}

TEST(FieldsetLayoutTest, BreakInsideAvoidTallBlock) {
  // The block that has break-inside:avoid is too tall to fit in one
  // fragmentainer. So a break is unavoidable. Let's check that:
  // 1. The block is still shifted to the start of the next fragmentainer
  // 2. We give up shifting it any further (would cause infinite an loop)
  EXPECT_EQ(Fragments(uR"HTML(
    <style>
      #fieldset {
        border:none; margin:0; padding:0px; width: 100px; height: 100px;
      }
    </style>
     <fieldset id="fieldset">
      <div style="width:10px; height:50px;"></div>
      <div style="break-inside:avoid; width:20px; height:170px;"></div>
    </fieldset>
  )HTML",
                      100),
            R"(
size:100x100
  offset:0,0 size:100x100
    offset:0,0 size:10x50
size:100x0
  offset:0,0 size:100x0
    offset:0,0 size:20x100
size:100x0
  offset:0,0 size:100x0
    offset:0,0 size:20x70
)");
}

TEST(FieldsetLayoutTest, LegendBreakInsideAvoid) {
  EXPECT_EQ(Fragments(uR"HTML(
    <style>
      #fieldset {
        border:none; margin:0; padding:0px; width: 100px; height: 50px;
      }
      #legend {
        padding:0px; margin:0px;
      }
    </style>
    <div id="container">
      <div style="width:20px; height:50px;"></div>
      <fieldset id="fieldset">
        <legend id="legend" style="break-inside:avoid; width:10px; height:60px;">
        </legend>
      </fieldset>
    </div>
  )HTML",
                      100, u"container"),
            R"(
size:1000x100
  offset:0,0 size:20x50
size:1000x60
  offset:0,0 size:100x60
    offset:0,0 size:10x60
    offset:0,60 size:100x0
)");
}

TEST(FieldsetLayoutTest, BreakBeforeAvoid) {
  EXPECT_EQ(Fragments(uR"HTML(
    <style>
      #fieldset {
        border:none; margin:0; padding:0px; width: 100px;
      }
    </style>
    <div id="container">
      <div style="width:20px; height:50px;"></div>
      <fieldset id="fieldset">
        <div style="width:10px; height:25px;"></div>
        <div style="width:30px; height:25px;"></div>
        <div style="break-before:avoid; width:15px; height:25px;"></div>
      </fieldset>
    </div>
  )HTML",
                      100, u"container"),
            R"(
size:1000x100
  offset:0,0 size:20x50
  offset:0,50 size:100x50
    offset:0,0 size:100x50
      offset:0,0 size:10x25
size:1000x50
  offset:0,0 size:100x50
    offset:0,0 size:100x50
      offset:0,0 size:30x25
      offset:0,25 size:15x25
)");
}

TEST(FieldsetLayoutTest, LegendBreakBeforeAvoid) {
  EXPECT_EQ(Fragments(uR"HTML(
    <style>
      #fieldset {
        border:10px solid; margin:0; padding:0px; width: 100px;
      }
      #legend {
        padding:0px; margin:10px; width:10px; height:25px;
      }
    </style>
    <div id="container">
      <div style="width:20px; height:90px;"></div>
      <fieldset id="fieldset">
        <legend id="legend" style="break-before:avoid;"></legend>
      </fieldset>
    </div>
  )HTML",
                      100, u"container"),
            R"(
size:1000x100
  offset:0,0 size:20x90
size:1000x45
  offset:0,0 size:120x45
    offset:20,0 size:10x25
    offset:10,35 size:100x0
)");
}

TEST(FieldsetLayoutTest, BreakAfterAvoid) {
  EXPECT_EQ(Container(uR"HTML(
    <style>
      #multicol {
        columns:2; column-gap:0; column-fill:auto; width: 200px;
        height: 100px;
      }
      #fieldset {
        border:none; margin:0; padding:0px; width: 100px; height:50px;
      }
    </style>
    <div id="container">
      <div id="multicol">
        <div style="width:20px; height:50px;"></div>
        <fieldset id="fieldset">
          <div style="width:10px; height:25px;"></div>
          <div style="break-after:avoid; width:30px; height:25px;"></div>
          <div style="width:15px; height:25px; break-after:column;"></div>
          <div style="width:12px; height:25px;"></div>
        </fieldset>
      </div>
    </div>
  )HTML"),
            R"(
size:1000x100
  offset:0,0 size:200x100
    offset:0,0 size:100x100
      offset:0,0 size:20x50
      offset:0,50 size:100x50
        offset:0,0 size:100x50
          offset:0,0 size:10x25
    offset:100,0 size:100x100
      offset:0,0 size:100x0
        offset:0,0 size:100x0
          offset:0,0 size:30x25
          offset:0,25 size:15x25
    offset:200,0 size:100x100
      offset:0,0 size:100x0
        offset:0,0 size:100x0
          offset:0,0 size:12x25
)");
}

TEST(FieldsetLayoutTest, LegendBreakAfterAvoid) {
  EXPECT_EQ(Fragments(uR"HTML(
    <style>
      #fieldset {
        border:0px solid; margin:0; padding:0px; width: 100px;
      }
      #legend {
        padding:0px; margin:0px; width:10px; height:50px;
      }
    </style>
    <div id="container">
      <div style="width:20px; height:50px;"></div>
      <fieldset id="fieldset">
        <legend id="legend" style="break-after:avoid;"></legend>
        <div style="width:15px; height:25px;"></div>
      </fieldset>
    </div>
  )HTML",
                      100, u"container"),
            R"(
size:1000x100
  offset:0,0 size:20x50
size:1000x75
  offset:0,0 size:100x75
    offset:0,0 size:10x50
    offset:0,50 size:100x25
      offset:0,0 size:15x25
)");
}

TEST(FieldsetLayoutTest, MarginBottomPastEndOfFragmentainer) {
  // A block whose border box would start past the end of the current
  // fragmentainer should start exactly at the start of the next fragmentainer,
  // discarding what's left of the margin.
  // https://www.w3.org/TR/css-break-3/#break-margins
  EXPECT_EQ(Fragments(uR"HTML(
    <style>
      #fieldset {
        border:none; margin:0; padding:0px; width: 100px; height: 100px;
      }
      #legend {
        padding:0px; margin:0px;
      }
    </style>
     <fieldset id="fieldset">
      <legend id="legend" style="margin-bottom:20px; height:90px;"></legend>
      <div style="width:20px; height:20px;"></div>
    </fieldset>
  )HTML",
                      100),
            R"(
size:100x110
  offset:0,0 size:0x90
size:100x0
  offset:0,0 size:100x0
    offset:0,0 size:20x20
)");
}

// Tests that a fieldset with a large border and a small legend fragment
// correctly. Since we don't allow breaking inside borders, they will overflow
// fragmentainers.
TEST(FieldsetLayoutTest, SmallLegendLargeBorderFragmentation) {
  EXPECT_EQ(Fragments(uR"HTML(
    <style>
      #fieldset { margin:0; border:60px solid; padding:0px; width:100px;
                  height:10px; }
      #legend { padding:0; width:10px; height:50px; }
    </style>
    <fieldset id="fieldset">
      <legend id="legend"></legend>
    </fieldset>
  )HTML",
                      40),
            R"(
size:220x60
  offset:60,5 size:10x50
size:220x10
  offset:60,0 size:100x10
size:220x60
)");
}

// Tests that a fieldset with a large border and a small legend fragment
// correctly. In this case, the legend block offset is adjusted because the
// legend fits inside the first fragment.
TEST(FieldsetLayoutTest, SmallerLegendLargeBorderFragmentation) {
  EXPECT_EQ(Fragments(uR"HTML(
    <style>
      #fieldset { margin:0; border:60px solid; padding:0px; width:100px;
                  height:10px; }
      #legend { padding:0; width:10px; height:5px; }
    </style>
    <fieldset id="fieldset">
      <legend id="legend"></legend>
    </fieldset>
  )HTML",
                      40),
            R"(
size:220x60
  offset:60,27.5 size:10x5
size:220x10
  offset:60,0 size:100x10
size:220x60
)");
}

// Tests that a fieldset with a large border and a small legend fragment
// correctly. In this case, since the legend doesn't stick below the block-start
// border, there's no class C breakpoint before the fieldset contents.
// Therefore, prefer breaking before the fieldset to breaking before the child
// DIV.
TEST(FieldsetLayoutTest, SmallerLegendLargeBorderFragmentation2) {
  EXPECT_EQ(Fragments(uR"HTML(
    <style>
      #fieldset { margin:0; border:30px solid; padding:0px; width:100px; }
      #legend { padding:0; width:10px; height:5px; }
    </style>
    <div id="container" style="width:300px;">
      <div style="width:33px; height:70px;"></div>
      <fieldset id="fieldset">
        <legend id="legend"></legend>
        <div style="width:44px; height:30px; break-inside:avoid;"></div>
      </fieldset>
    </div>
  )HTML",
                      100, u"container"),
            R"(
size:300x100
  offset:0,0 size:33x70
size:300x90
  offset:0,0 size:160x90
    offset:30,12.5 size:10x5
    offset:30,30 size:100x30
      offset:0,0 size:44x30
)");
}

// Tests that a fieldset with a large border and a small legend fragment
// correctly.
TEST(FieldsetLayoutTest, SmallerLegendLargeBorderWithBreak) {
  EXPECT_EQ(Fragments(uR"HTML(
    <style>
      #fieldset { margin:0; border:60px solid; padding:0px; width:100px;
                  height:10px; }
      #legend { padding:0; width:10px; height:5px; margin-top:16px; }
    </style>
    <fieldset id="fieldset">
      <legend id="legend"></legend>
    </fieldset>
  )HTML",
                      40),
            R"(
size:220x60
  offset:60,27.5 size:10x5
size:220x10
  offset:60,0 size:100x10
size:220x60
)");
}

// What is around the content is not in the box that `display`, `overflow`,
// padding and columns are for.
TEST(FieldsetBoxesTest, ContentBox) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body><fieldset id=f style='display: flex; overflow: "
      u"auto; padding: 5px'><p id=p></p><legend id=l></legend><legend id=m>"
      u"</legend></fieldset>");
  EXPECT_EQ(document.Boxes(), "fieldset#f(legend#l *(p#p legend#m))");
  const auto& fieldset =
      *To<LayoutFieldset>(document.ById(u"f").GetLayoutObject());
  const LayoutBox& content = *fieldset.FindAnonymousFieldsetContentBox();
  EXPECT_TRUE(content.IsFlexibleBox());
  EXPECT_TRUE(content.IsScrollContainer());
  EXPECT_FALSE(fieldset.IsScrollContainer());
  EXPECT_TRUE(document.ById(u"l").GetLayoutObject()->IsRenderedLegend());
  EXPECT_FALSE(document.ById(u"m").GetLayoutObject()->IsRenderedLegend());
}

// Whichever legend comes first, once it is in the flow.
TEST(FieldsetBoxesTest, LegendsThatChange) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body><fieldset id=f>a<legend id=l></legend><b id=b>"
      u"</b><legend id=m></legend></fieldset>");
  EXPECT_EQ(document.Boxes(), "fieldset#f(legend#l *(*('a' b#b) legend#m))");
  document.SetStyle(u"l", u"float: left");
  EXPECT_EQ(document.Boxes(), "fieldset#f(legend#m *('a' legend#l b#b))");
  document.SetStyle(u"l", u"position: absolute");
  EXPECT_EQ(document.Boxes(), "fieldset#f(legend#m *('a' legend#l b#b))");
  document.SetStyle(u"l", u"");
  EXPECT_EQ(document.Boxes(), "fieldset#f(legend#l *(*('a' b#b) legend#m))");
  document.Remove(u"l");
  EXPECT_EQ(document.Boxes(), "fieldset#f(legend#m *('a' b#b))");
  document.Remove(u"m");
  EXPECT_EQ(document.Boxes(), "fieldset#f(*('a' b#b))");
}

// A box in front of the legend that goes back into the tree looks at the next
// node after the legend alone. It comes last if that has no box in the content.
TEST(FieldsetBoxesTest, InFrontOfTheLegend) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body><fieldset id=f><div id=x style='position: "
      u"absolute'></div><legend id=l></legend><dialog id=d></dialog><div id=a>"
      u"</div></fieldset>");
  EXPECT_EQ(document.Boxes(), "fieldset#f(legend#l *(div#x div#a))");
  const auto is_last = [&document] {
    document.Update();
    const LayoutObject& box = *document.ById(u"x").GetLayoutObject();
    return !box.NextSibling() &&
           box.PreviousSibling() == document.ById(u"a").GetLayoutObject();
  };
  document.SetStyle(u"x", u"");
  EXPECT_TRUE(is_last());
  // The box of the dialog is a child of the view.
  auto& dialog = static_cast<HTMLDialogElement&>(document.ById(u"d"));
  dialog.SetAttributeWithoutValidation(u"open", std::u16string());
  dialog.SetIsModal(true);
  EXPECT_EQ(document.Boxes(), "fieldset#f(legend#l *(div#x div#a))");
  document.SetStyle(u"x", u"position: absolute");
  EXPECT_TRUE(is_last());
  document.SetStyle(u"x", u"float: left");
  EXPECT_TRUE(is_last());
}

// So does one before a text in an anonymous inline box, which stands for it.
TEST(FieldsetBoxesTest, InFrontOfTheLegendBeforeWrappedText) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body><fieldset id=f><div id=x style='position: "
      u"absolute'></div><legend id=l></legend><span id=s style='display: "
      u"contents; color: red'>t</span></fieldset>");
  const auto is_first = [&document] {
    document.Update();
    const LayoutObject& box = *document.ById(u"x").GetLayoutObject();
    return !box.PreviousSibling() && box.NextSibling();
  };
  EXPECT_TRUE(is_first());
  document.SetStyle(u"x", u"");
  EXPECT_TRUE(is_first());
  EXPECT_EQ(document.Boxes(), "fieldset#f(legend#l *(div#x *(*('t'))))");
  document.SetStyle(u"x", u"float: left");
  EXPECT_TRUE(is_first());
}

// The content's box stays with nothing in it.
TEST(FieldsetBoxesTest, WithoutContent) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body><fieldset id=f><p id=p></p></fieldset>");
  document.Remove(u"p");
  EXPECT_EQ(document.Boxes(), "fieldset#f(*)");
}

// The content contains what the fieldset does.
TEST(FieldsetBoxesTest, PositionedContent) {
  const BoxedDocument document(
      u"<!DOCTYPE html><body style='margin: 0'><fieldset id=f style='margin: "
      u"0 0 0 20px; border: 3px solid; padding: 10px; width: 100px; height: "
      u"100px'><i id=i style='position: absolute; right: 0; bottom: 0; width: "
      u"5px; "
      u"height: 5px'></i></fieldset>");
  EXPECT_EQ(document.Place(u"i"), "5x5@795,595");
  document.SetStyle(u"f",
                    u"margin: 0 0 0 20px; border: 3px solid; padding: 10px; "
                    u"width: 100px; height: 100px; position: relative");
  EXPECT_EQ(document.Place(u"i"), "5x5@115,115");
  document.SetStyle(u"f",
                    u"margin: 0 0 0 20px; border: 3px solid; padding: 10px; "
                    u"width: 100px; height: 100px");
  EXPECT_EQ(document.Place(u"i"), "5x5@795,595");
}

}  // namespace mitto
