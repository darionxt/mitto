// Copyright 2016 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The geometry of boxes that scripts read: how points, quads and visual rects
// map between boxes, the sizes and offsets of CSSOM View, through the members
// of elements that give them, and what of an inline box scrolls into view.
// Blink's cases of boxes in the flow and in columns, of positioned boxes and of
// transforms, and ours. Those of Blink's that scroll are not here, and the cases
// of transforms that are in positioned boxes are in the flow.
//
// Upstream: third_party/blink/renderer/core/layout/layout_inline_test.cc
// Upstream: third_party/blink/renderer/core/layout/map_coordinates_test.cc
// Upstream: third_party/blink/renderer/core/layout/visual_rect_mapping_test.cc

#include "mitto/layout/map_coordinates.h"

#include <stdint.h>

#include <cmath>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/containers/span.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/document.h"
#include "mitto/dom/dom_rect.h"
#include "mitto/dom/dom_rect_list.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/mouse_event_geometry.h"
#include "mitto/dom/node.h"
#include "mitto/dom/range.h"
#include "mitto/dom/style_engine.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_box_model_object.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_text.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/map_coordinates_flags.h"
#include "mitto/layout/outline_rects.h"
#include "mitto/layout/scrollable_area.h"
#include "mitto/layout/scrollbars.h"
#include "mitto/layout/text_geometry.h"
#include "mitto/layout/used_lengths.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/test/dom/styled_document.h"
#include "mitto/test/unit_test.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/quad_f.h"
#include "ui/gfx/geometry/rect_f.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// A document laid out in its page, by a box tree of its own, as no window
// shows it.
class LaidOutDocument {
 public:
  explicit LaidOutDocument(std::u16string_view markup,
                           const StyledDocumentOptions& options = {})
      : document_(markup, options),
        tree_(bindings::MakeGarbageCollected<BoxTree>(*document_,
                                                      document_.Engine())) {
    UpdateLayout();
  }

  // Lays out what a test has changed, which no window does for the document.
  void UpdateLayout() const {
    tree_->Update();
    tree_->Layout(document_.Engine().InitialContainingBlockSize());
  }

  Element& ById(std::u16string_view id) const { return document_.ById(id); }
  Element& ById(std::u16string_view host, std::u16string_view id) const {
    return document_.ById(host, id);
  }
  HTMLElement& HTMLById(std::u16string_view id) const {
    return static_cast<HTMLElement&>(ById(id));
  }
  const LayoutObject& Object(std::u16string_view id) const {
    return *ById(id).GetLayoutObject();
  }
  const LayoutBox& Box(std::u16string_view id) const {
    return To<LayoutBox>(Object(id));
  }
  const LayoutView& View() const { return tree_->View(); }

  // Scrolls the box of an element, or the viewport.
  void ScrollTo(std::u16string_view id, float x, float y) const {
    ScrollTo(*To<LayoutBox>(ById(id).GetLayoutObject()), x, y);
  }
  void ScrollViewportTo(float x, float y) const {
    ScrollTo(tree_->View(), x, y);
  }

 private:
  static void ScrollTo(LayoutBox& box, float x, float y) {
    box.EnsureScrollableArea().SetProgrammaticScrollOffset(
        ScrollOffset(x, y), ScrollBehavior::kInstant);
  }

  const StyledDocument document_;
  const cppgc::Persistent<BoxTree> tree_;
};

PhysicalOffset Offset(int left, int top) {
  return PhysicalOffset(LayoutUnit(left), LayoutUnit(top));
}

std::string ToText(const PhysicalOffset& offset) {
  return base::StrCat({base::NumberToString(offset.left.ToDouble()), ",",
                       base::NumberToString(offset.top.ToDouble())});
}

std::string ToText(const gfx::RectF& rect) {
  return rect.ToString();
}

std::string ToText(const PhysicalRect& rect) {
  return ToText(gfx::RectF(rect));
}

std::string ToText(const DOMRect& rect) {
  return ToText(gfx::RectF(rect.X(), rect.Y(), rect.Width(), rect.Height()));
}

// To 1/100 of a pixel, as the sines of a transform leave a little over.
std::string Rounded(double value) {
  const double rounded = std::round(value * 100) / 100;
  return base::NumberToString(rounded == 0 ? 0 : rounded);
}

std::string Rounded(const gfx::PointF& point) {
  return base::StrCat({Rounded(point.x()), ",", Rounded(point.y())});
}

std::string Rounded(const gfx::QuadF& quad) {
  return base::StrCat({Rounded(quad.p1()), ";", Rounded(quad.p2()), ";",
                       Rounded(quad.p3()), ";", Rounded(quad.p4())});
}

std::string Rounded(const gfx::RectF& rect) {
  return base::StrCat({Rounded(rect.x()), ",", Rounded(rect.y()), " ",
                       Rounded(rect.width()), "x", Rounded(rect.height())});
}

std::string Rounded(const DOMRect& rect) {
  return Rounded(gfx::RectF(rect.X(), rect.Y(), rect.Width(), rect.Height()));
}

gfx::QuadF Quad(float x, float y, float width, float height) {
  return gfx::QuadF(gfx::RectF(x, y, width, height));
}

// The resolved value of `property` that getComputedStyle() gives for
// `object`.
std::string ResolvedValue(const LayoutObject& object, CssPropertyId property) {
  return base::UTF16ToUTF8(BoxUsedLengths(object)
                               .TransformValueOf(property, object.Style())
                               ->CssText());
}

const LayoutBoxModelObject* ParentOf(const LayoutObject& object) {
  return To<LayoutBoxModelObject>(object.Parent());
}

struct Step {
  CPPGC_STACK_ALLOCATED();

 public:
  const LayoutBoxModelObject* ancestor;
  std::string_view point;
};

// Walks each ancestor in the chain above `target` separately, to verify each
// step on the way, and back.
void ExpectSteps(const LayoutBox& target, base::span<const Step> steps) {
  const LayoutObject* object = &target;
  PhysicalOffset point;
  for (const Step& step : steps) {
    point = LocalToAncestorPoint(*object, point, step.ancestor);
    EXPECT_EQ(ToText(point), step.point);
    object = step.ancestor;
  }
  for (size_t i = steps.size(); i-- > 0;) {
    const LayoutObject& below = i ? *steps[i - 1].ancestor : target;
    point = AncestorToLocalPoint(below, steps[i].ancestor, point);
    EXPECT_EQ(ToText(point), i ? steps[i - 1].point : "0,0");
  }
}

// The rect of `object`'s border box, as it shows in the viewport.
std::string VisualRect(const LayoutObject& object,
                       VisualRectFlags flags = {},
                       bool* intersects = nullptr) {
  PhysicalRect rect = PhysicalBorderBoxRect(To<LayoutBox>(object));
  const bool result =
      MapToVisualRectInAncestorSpace(object, nullptr, rect, flags);
  if (intersects) {
    *intersects = result;
  }
  return ToText(rect);
}

}  // namespace

TEST(MapCoordinatesTest, SimpleBlock) {
  const LaidOutDocument document(
      uR"HTML(
    <div style='margin:666px; border:8px solid; padding:7px;'>
        <div id='target' style='margin:10px; border:666px;
    padding:666px;'></div>
    </div>
  )HTML");

  const LayoutObject& target = document.Object(u"target");
  PhysicalOffset mapped_point =
      LocalToAncestorPoint(target, Offset(100, 100), ParentOf(target));
  EXPECT_EQ(ToText(mapped_point), "125,125");
  mapped_point = AncestorToLocalPoint(target, ParentOf(target), mapped_point);
  EXPECT_EQ(ToText(mapped_point), "100,100");
}

TEST(MapCoordinatesTest, OverflowClip) {
  const LaidOutDocument document(
      uR"HTML(
    <div id='overflow' style='height: 100px; width: 100px; border:8px
    solid; padding:7px; overflow:scroll'>
        <div style='height:200px; width:200px'></div>
        <div id='target' style='margin:10px; border:666px;
    padding:666px;'></div>
    </div>
  )HTML");

  const LayoutObject& target = document.Object(u"target");
  const LayoutBox& overflow = document.Box(u"overflow");
  PhysicalOffset mapped_point =
      LocalToAncestorPoint(target, Offset(100, 100), &overflow);
  EXPECT_EQ(ToText(mapped_point), "125,325");
  mapped_point = AncestorToLocalPoint(target, &overflow, mapped_point);
  EXPECT_EQ(ToText(mapped_point), "100,100");
}

TEST(MapCoordinatesTest, RelPosBlock) {
  const LaidOutDocument document(
      uR"HTML(
    <div id='container' style='margin:666px; border:8px solid;
    padding:7px;'>
        <div id='middle' style='margin:30px; border:1px solid;'>
            <div id='target' style='position:relative; left:50px; top:50px;
    margin:10px; border:666px; padding:666px;'></div>
        </div>
    </div>
  )HTML");

  const LayoutBox& target = document.Box(u"target");
  const LayoutBox& container = document.Box(u"container");

  PhysicalOffset mapped_point =
      LocalToAncestorPoint(target, PhysicalOffset(), &container);
  EXPECT_EQ(ToText(mapped_point), "106,106");
  mapped_point = AncestorToLocalPoint(target, &container, Offset(110, 110));
  EXPECT_EQ(ToText(mapped_point), "4,4");

  // Walk each ancestor in the chain separately, to verify each step on the way.
  const LayoutBox& middle = document.Box(u"middle");

  mapped_point = LocalToAncestorPoint(target, PhysicalOffset(), &middle);
  EXPECT_EQ(ToText(mapped_point), "61,61");

  mapped_point = LocalToAncestorPoint(middle, mapped_point, &container);
  EXPECT_EQ(ToText(mapped_point), "106,106");

  mapped_point = AncestorToLocalPoint(middle, &container, mapped_point);
  EXPECT_EQ(ToText(mapped_point), "61,61");

  mapped_point = AncestorToLocalPoint(target, &middle, mapped_point);
  EXPECT_EQ(ToText(mapped_point), "0,0");
}

TEST(MapCoordinatesTest, AbsPos) {
  const LaidOutDocument document(
      uR"HTML(
    <div id='container' style='position:relative; margin:666px; border:8px
    solid; padding:7px;'>
        <div id='staticChild' style='margin:30px; padding-top:666px;'>
            <div style='padding-top:666px;'></div>
            <div id='target' style='position:absolute; left:-1px; top:-1px;
    margin:10px; border:666px; padding:666px;'></div>
        </div>
    </div>
  )HTML");

  const LayoutBox& target = document.Box(u"target");
  const LayoutBox& container = document.Box(u"container");
  EXPECT_EQ(ToText(LocalToAncestorPoint(target, PhysicalOffset(), &container)),
            "17,17");
  EXPECT_EQ(ToText(AncestorToLocalPoint(target, &container, Offset(18, 18))),
            "1,1");
  ExpectSteps(target, {{&document.Box(u"staticChild"), "-28,-28"},
                       {&container, "17,17"}});
}

TEST(MapCoordinatesTest, AbsPosAuto) {
  const LaidOutDocument document(
      uR"HTML(
    <div id='container' style='position:absolute; margin:666px; border:8px
    solid; padding:7px;'>
        <div id='staticChild' style='margin:30px; padding-top:5px;'>
            <div style='padding-top:20px;'></div>
            <div id='target' style='position:absolute; margin:10px;
    border:666px; padding:666px;'></div>
        </div>
    </div>
  )HTML");

  const LayoutBox& target = document.Box(u"target");
  const LayoutBox& container = document.Box(u"container");
  EXPECT_EQ(ToText(LocalToAncestorPoint(target, PhysicalOffset(), &container)),
            "55,80");
  EXPECT_EQ(ToText(AncestorToLocalPoint(target, &container, Offset(56, 82))),
            "1,2");
  ExpectSteps(target, {{&document.Box(u"staticChild"), "10,35"},
                       {&container, "55,80"}});
}

TEST(MapCoordinatesTest, FixedPos) {
  // Assuming BODY margin of 8px.
  const LaidOutDocument document(
      uR"HTML(
    <div id='container' style='position:absolute; margin:4px; border:5px
    solid; padding:7px;'>
        <div id='staticChild' style='padding-top:666px;'>
            <div style='padding-top:666px;'></div>
            <div id='target' style='position:fixed; left:-1px; top:-1px;
    margin:10px; border:666px; padding:666px;'></div>
        </div>
    </div>
  )HTML");

  const LayoutBox& target = document.Box(u"target");
  const LayoutBox& container = document.Box(u"container");
  const LayoutBoxModelObject* const body = ParentOf(container);
  const LayoutBoxModelObject* const html = ParentOf(*body);
  const LayoutView& view = document.View();
  ASSERT_EQ(ParentOf(*html), &view);
  EXPECT_EQ(ToText(LocalToAncestorPoint(target, PhysicalOffset(), &view)),
            "9,9");
  EXPECT_EQ(ToText(AncestorToLocalPoint(target, &view, Offset(10, 11))), "1,2");
  ExpectSteps(target, {{&document.Box(u"staticChild"), "-15,-15"},
                       {&container, "-3,-3"},
                       {body, "1,1"},
                       {html, "9,9"},
                       {&view, "9,9"}});
}

TEST(MapCoordinatesTest, FixedPosAuto) {
  // Assuming BODY margin of 8px.
  const LaidOutDocument document(
      uR"HTML(
    <div id='container' style='position:absolute; margin:3px; border:8px
    solid; padding:7px;'>
        <div id='staticChild' style='padding-top:5px;'>
            <div style='padding-top:20px;'></div>
            <div id='target' style='position:fixed; margin:10px;
    border:666px; padding:666px;'></div>
        </div>
    </div>
  )HTML");

  const LayoutBox& target = document.Box(u"target");
  const LayoutBox& container = document.Box(u"container");
  const LayoutBoxModelObject* const body = ParentOf(container);
  const LayoutBoxModelObject* const html = ParentOf(*body);
  const LayoutView& view = document.View();
  ASSERT_EQ(ParentOf(*html), &view);
  ASSERT_EQ(target.ContainingBlock(), &view);
  EXPECT_EQ(ToText(LocalToAncestorPoint(target, PhysicalOffset(), &view)),
            "36,61");
  EXPECT_EQ(ToText(AncestorToLocalPoint(target, &view, Offset(36, 61))), "0,0");
  ExpectSteps(target, {{&document.Box(u"staticChild"), "10,35"},
                       {&container, "25,50"},
                       {body, "28,53"},
                       {html, "36,61"},
                       {&view, "36,61"}});
}

TEST(MapCoordinatesTest, FixedPosInFixedPos) {
  // Assuming BODY margin of 8px.
  const LaidOutDocument document(
      uR"HTML(
    <div id='container' style='position:absolute; margin:4px; border:5px
    solid; padding:7px;'>
        <div id='staticChild' style='padding-top:666px;'>
            <div style='padding-top:666px;'></div>
            <div id='outerFixed' style='position:fixed; left:100px;
    top:100px; margin:10px; border:666px; padding:666px;'>
                <div id='target' style='position:fixed; left:-1px;
    top:-1px; margin:10px; border:666px; padding:666px;'></div>
            </div>
        </div>
    </div>
  )HTML");

  const LayoutBox& target = document.Box(u"target");
  const LayoutBox& container = document.Box(u"container");
  const LayoutBoxModelObject* const body = ParentOf(container);
  const LayoutBoxModelObject* const html = ParentOf(*body);
  const LayoutView& view = document.View();
  ASSERT_EQ(ParentOf(*html), &view);
  EXPECT_EQ(ToText(LocalToAncestorPoint(target, PhysicalOffset(), &view)),
            "9,9");
  EXPECT_EQ(ToText(AncestorToLocalPoint(target, &view, Offset(9, 9))), "0,0");
  ExpectSteps(target, {{&document.Box(u"outerFixed"), "-101,-101"},
                       {&document.Box(u"staticChild"), "-15,-15"},
                       {&container, "-3,-3"},
                       {body, "1,1"},
                       {html, "9,9"},
                       {&view, "9,9"}});
}

TEST(MapCoordinatesTest, FixedPosInTransform) {
  const LaidOutDocument document(
      uR"HTML(
    <style>#container { transform: translateY(100px); position: absolute;
    left: 0; top: 100px; }
    .fixed { position: fixed; top: 0; }
    .spacer { height: 2000px; } </style>
    <div id='container'><div class='fixed' id='target'></div></div>
    <div class='spacer'></div>
  )HTML");

  const LayoutBox& target = document.Box(u"target");
  const LayoutBox& container = document.Box(u"container");
  const LayoutView& view = document.View();
  EXPECT_EQ(ToText(LocalToAncestorPoint(target, PhysicalOffset(), &view)),
            "0,200");
  EXPECT_EQ(ToText(AncestorToLocalPoint(target, &view, Offset(0, 200))), "0,0");
  ExpectSteps(target, {{&container, "0,0"}, {&view, "0,200"}});
}

TEST(MapCoordinatesTest, FixedPosInContainPaint) {
  const LaidOutDocument document(
      uR"HTML(
    <style>#container { contain: paint; position: absolute; left: 0; top:
    100px; }
    .fixed { position: fixed; top: 0; }
    .spacer { height: 2000px; } </style>
    <div id='container'><div class='fixed' id='target'></div></div>
    <div class='spacer'></div>
  )HTML");

  const LayoutBox& target = document.Box(u"target");
  const LayoutBox& container = document.Box(u"container");
  const LayoutView& view = document.View();
  EXPECT_EQ(ToText(LocalToAncestorPoint(target, PhysicalOffset(), &view)),
            "0,100");
  EXPECT_EQ(ToText(AncestorToLocalPoint(target, &view, Offset(0, 100))), "0,0");
  ExpectSteps(target, {{&container, "0,0"}, {&view, "0,100"}});
}

TEST(MapCoordinatesTest, MulticolWithText) {
  const LaidOutDocument document(
      uR"HTML(
    <div id='multicol' style='columns:2; column-gap:20px; width:400px;
    line-height:50px; padding:5px; orphans:1; widows:1;'>
        <br id='sibling'>
        text
    </div>
  )HTML");

  const LayoutObject& target = *document.Object(u"sibling").NextSibling();
  ASSERT_TRUE(target.IsText());
  const LayoutBox& container = document.Box(u"multicol");
  const PhysicalOffset mapped_point =
      LocalToAncestorPoint(target, Offset(220, 20), &container);
  EXPECT_EQ(ToText(mapped_point), "225,25");
  EXPECT_EQ(ToText(AncestorToLocalPoint(target, &container, mapped_point)),
            "220,20");
}

TEST(MapCoordinatesTest, MulticolWithInline) {
  const LaidOutDocument document(
      uR"HTML(
    <div id='multicol' style='columns:2; column-gap:20px; width:400px;
    line-height:50px; padding:5px; orphans:1; widows:1;'>
        <span id='target'><br>text</span>
    </div>
  )HTML");

  const LayoutObject& target = document.Object(u"target");
  const LayoutBox& container = document.Box(u"multicol");
  const PhysicalOffset mapped_point =
      LocalToAncestorPoint(target, Offset(220, 20), &container);
  EXPECT_EQ(ToText(mapped_point), "225,25");
  EXPECT_EQ(ToText(AncestorToLocalPoint(target, &container, mapped_point)),
            "220,20");
}

TEST(MapCoordinatesTest, MulticolWithBlock) {
  const LaidOutDocument document(
      uR"HTML(
    <div id='container' style='-webkit-columns:3; -webkit-column-gap:0;
    column-fill:auto; width:300px; height:100px; border:8px solid;
    padding:7px;'>
        <div style='height:110px;'></div>
        <div id='target' style='margin:10px; border:13px;
    padding:13px;'></div>
    </div>
  )HTML");

  const LayoutObject& target = document.Object(u"target");
  const LayoutBox& container = document.Box(u"container");
  const PhysicalOffset mapped_point =
      LocalToAncestorPoint(target, PhysicalOffset(), &container);
  EXPECT_EQ(ToText(mapped_point), "125,35");
  EXPECT_EQ(ToText(AncestorToLocalPoint(target, &container, mapped_point)),
            "0,0");
}

TEST(MapCoordinatesTest, MulticolWithBlockAbove) {
  const LaidOutDocument document(
      uR"HTML(
    <div id='container' style='columns:3; column-gap:0;
    column-fill:auto; width:300px; height:200px;'>
        <div id='target' style='margin-top:-50px; height:100px;'></div>
    </div>
  )HTML");

  const LayoutObject& target = document.Object(u"target");
  const LayoutBox& container = document.Box(u"container");
  const PhysicalOffset mapped_point =
      LocalToAncestorPoint(target, PhysicalOffset(), &container);
  EXPECT_EQ(ToText(mapped_point), "0,-50");
  EXPECT_EQ(ToText(AncestorToLocalPoint(target, &container, mapped_point)),
            "0,0");
}

TEST(MapCoordinatesTest, NestedMulticolWithBlock) {
  const LaidOutDocument document(
      uR"HTML(
    <div id='outerMulticol' style='columns:2; column-gap:0;
    column-fill:auto; width:560px; height:215px; border:8px solid;
    padding:7px;'>
        <div style='height:10px;'></div>
        <div id='innerMulticol' style='columns:2; column-gap:0; border:8px
    solid; padding:7px;'>
            <div style='height:630px;'></div>
            <div id='target' style='width:50px; height:50px;'></div>
        </div>
    </div>
  )HTML");

  ExpectSteps(document.Box(u"target"),
              {{&document.Box(u"outerMulticol"), "435,115"}});
  ExpectSteps(document.Box(u"target"),
              {{&document.Box(u"innerMulticol"), "420,90"},
               {&document.Box(u"outerMulticol"), "435,115"}});
}

TEST(MapCoordinatesTest, MulticolWithAbsPosInRelPos) {
  const LaidOutDocument document(
      uR"HTML(
    <div id='multicol' style='-webkit-columns:3; -webkit-column-gap:0;
    column-fill:auto; width:300px; height:100px; border:8px solid;
    padding:7px;'>
        <div style='height:110px;'></div>
        <div id='relpos' style='position:relative; left:4px; top:4px;'>
            <div id='target' style='position:absolute; left:15px; top:15px;
    margin:10px; border:13px; padding:13px;'></div>
        </div>
    </div>
  )HTML");

  ExpectSteps(document.Box(u"target"),
              {{&document.Box(u"multicol"), "144,54"}});
  ExpectSteps(document.Box(u"target"),
              {{&document.Box(u"relpos"), "25,25"},
               {&document.Box(u"multicol"), "144,54"}});
}

TEST(MapCoordinatesTest, MulticolWithAbsPosInInlineRelPos) {
  const LaidOutDocument document(
      uR"HTML(
    <div id='multicol' style='columns:3; column-gap:0; column-fill:auto;
    width:300px; height:100px; border:8px solid; padding:7px;'>
        <div style='height:110px;'></div>
        <div id='container'>
          <span id='relpos' style='position:relative; left:4px; top:4px;'>
              <div id='target' style='position:absolute; left:15px; top:15px;
               margin:10px; border:13px; padding:13px;'></div>
          </span>
        </div>
    </div>
  )HTML");

  ExpectSteps(document.Box(u"target"),
              {{&document.Box(u"multicol"), "144,54"}});
  ExpectSteps(document.Box(u"target"),
              {{&document.Box(u"container"), "29,29"},
               {&document.Box(u"multicol"), "144,54"}});
}

// The multicol container isn't in the containing block chain of the abspos
// #target.
TEST(MapCoordinatesTest, MulticolWithAbsPosNotContained) {
  const LaidOutDocument document(
      uR"HTML(
    <div id='container' style='position:relative; margin:666px; border:7px
    solid; padding:3px;'>
        <div id='multicol' style='-webkit-columns:3; -webkit-column-gap:0;
    column-fill:auto; width:300px; height:100px; border:8px solid;
    padding:7px;'>
            <div style='height:110px;'></div>
            <div id='target' style='position:absolute; left:-1px; top:-1px;
    margin:10px; border:13px; padding:13px;'></div>
        </div>
    </div>
  )HTML");

  ExpectSteps(document.Box(u"target"),
              {{&document.Box(u"container"), "16,16"}});
  ExpectSteps(document.Box(u"target"),
              {{&document.Box(u"multicol"), "6,6"},
               {&document.Box(u"container"), "16,16"}});
}

TEST(MapCoordinatesTest, MulticolRtl) {
  const LaidOutDocument document(
      uR"HTML(
    <div id='container' style='columns:4; column-gap:0; column-fill:auto;
    width:400px; height:200px; direction:rtl;'>
        <div style='height:200px;'></div>
        <div id='target' style='height:50px;'></div>
    </div>
  )HTML");

  const LayoutObject& target = document.Object(u"target");
  const LayoutBox& container = document.Box(u"container");
  const PhysicalOffset mapped_point =
      LocalToAncestorPoint(target, PhysicalOffset(), &container);
  EXPECT_EQ(ToText(mapped_point), "200,0");
  EXPECT_EQ(ToText(AncestorToLocalPoint(target, &container, mapped_point)),
            "0,0");
}

TEST(MapCoordinatesTest, MulticolWithLargeBorder) {
  const LaidOutDocument document(
      uR"HTML(
    <div id='container' style='columns:3; column-gap:0; column-fill:auto;
    width:300px; height:200px; border:200px solid;'>
        <div style='height:200px;'></div>
        <div id='target' style='height:50px;'></div>
        <div style='height:200px;'></div>
    </div>
  )HTML");

  const LayoutObject& target = document.Object(u"target");
  const LayoutBox& container = document.Box(u"container");
  const PhysicalOffset mapped_point =
      LocalToAncestorPoint(target, PhysicalOffset(), &container);
  EXPECT_EQ(ToText(mapped_point), "300,200");
  EXPECT_EQ(ToText(AncestorToLocalPoint(target, &container, mapped_point)),
            "0,0");
}

TEST(MapCoordinatesTest, QuadsOfABox) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <body style='margin:0'>
    <div id='a' style='margin:5px 10px; border:2px solid; padding:3px;
    width:50px; height:20px'></div>
  )HTML");

  std::vector<gfx::QuadF> quads;
  AbsoluteQuads(document.Object(u"a"), quads);
  ASSERT_EQ(quads.size(), 1u);
  EXPECT_EQ(ToText(quads[0].BoundingBox()), "10,5 60x30");
  EXPECT_EQ(ToText(AbsoluteBoundingBoxRectF(document.Object(u"a"))),
            "10,5 60x30");
}

// An inline box gives a quad for its part on each line, a culled one those of
// what is in it, and text one for each of its items.
TEST(MapCoordinatesTest, QuadsOfInlineBoxesAndText) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <body style='margin:0'>
    <div style='width:300px'><span id='lines'>a<br>b</span><b id='culled'><i
    id='inner'>c</i></b></div>
  )HTML");

  std::vector<gfx::QuadF> lines;
  AbsoluteQuads(document.Object(u"lines"), lines);
  // The br has a quad of its own, at the end of its line.
  ASSERT_EQ(lines.size(), 3u);
  EXPECT_EQ(lines[0].BoundingBox().x(), 0);
  EXPECT_EQ(lines[1].BoundingBox().x(), lines[0].BoundingBox().right());
  EXPECT_EQ(lines[1].BoundingBox().y(), lines[0].BoundingBox().y());
  EXPECT_EQ(lines[2].BoundingBox().x(), 0);
  EXPECT_TRUE(lines[2].BoundingBox().y() > lines[0].BoundingBox().y());

  std::vector<gfx::QuadF> culled;
  AbsoluteQuads(document.Object(u"culled"), culled);
  std::vector<gfx::QuadF> inner;
  AbsoluteQuads(document.Object(u"inner"), inner);
  ASSERT_EQ(culled.size(), 1u);
  ASSERT_EQ(inner.size(), 1u);
  EXPECT_EQ(ToText(culled[0].BoundingBox()), ToText(inner[0].BoundingBox()));
  EXPECT_TRUE(culled[0].BoundingBox().y() > lines[0].BoundingBox().y());

  std::vector<gfx::QuadF> text;
  AbsoluteQuads(*document.Object(u"lines").SlowFirstChild(), text);
  ASSERT_EQ(text.size(), 1u);
  EXPECT_EQ(text[0].BoundingBox().x(), 0);
  EXPECT_TRUE(text[0].BoundingBox().width() > 0);
}

// A range of text that an ellipsis cuts gives the whole text, which its line
// keeps hidden, and the part that shows, but not the ellipsis, for which the
// text itself has a quad.
TEST(MapCoordinatesTest, QuadsOfARangeThatAnEllipsisCuts) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <body style='margin:0'>
    <div id='cut' style='width:100px; white-space:nowrap; overflow:hidden;
      text-overflow:ellipsis'>XXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXX</div>
  )HTML");

  const auto& text = To<LayoutText>(*document.Object(u"cut").SlowFirstChild());
  std::vector<gfx::QuadF> all;
  AbsoluteQuads(text, all);
  ASSERT_EQ(all.size(), 3u);
  std::vector<gfx::QuadF> range;
  AbsoluteQuadsForRange(text, range, 0, std::numeric_limits<uint32_t>::max());
  ASSERT_EQ(range.size(), 2u);
  EXPECT_EQ(ToText(range[0].BoundingBox()), ToText(all[0].BoundingBox()));
  EXPECT_EQ(ToText(range[1].BoundingBox()), ToText(all[1].BoundingBox()));
}

// A range of a text whose first letter has a box of its own takes the rects of
// the letter and of the rest, each by its part of the range, also where the
// letter floats, away from the lines of the rest.
TEST(MapCoordinatesTest, RectsOfARangeOverAFirstLetter) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <style>
      body { margin: 0 }
      div::first-letter { padding-right: 10px }
      #floating::first-letter { float: left }
    </style>
    <div id='inline'>Abcd</div>
    <div id='floating'>Abcd</div>
  )HTML");

  for (const std::u16string_view id : {u"inline", u"floating"}) {
    Node& text = *document.ById(id).FirstChild();
    const auto rects = [&](uint32_t start, uint32_t end) {
      Range& range = *text.GetDocument().CreateRange();
      bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
      range.SetStart(&text, start, exception_state);
      range.SetEnd(&text, end, exception_state);
      const DOMRectList& list = *range.GetClientRects();
      std::vector<gfx::RectF> result;
      for (uint32_t i = 0; i < list.Length(); ++i) {
        const DOMRect& rect = *list.Item(i);
        result.emplace_back(rect.X(), rect.Y(), rect.Width(), rect.Height());
      }
      return result;
    };

    const std::vector<gfx::RectF> all = rects(0, 4);
    ASSERT_EQ(all.size(), 2u);
    EXPECT_EQ(all[0].x(), 0);
    EXPECT_TRUE(all[0].width() > 0);
    EXPECT_EQ(all[1].x(), all[0].right() + 10);

    ASSERT_EQ(rects(0, 1).size(), 1u);
    EXPECT_EQ(ToText(rects(0, 1)[0]), ToText(all[0]));
    ASSERT_EQ(rects(1, 4).size(), 1u);
    EXPECT_EQ(ToText(rects(1, 4)[0]), ToText(all[1]));

    // A caret after the letter is at the letter's end, not at the rest's start.
    // It is rounded down, and the width of the letter up.
    ASSERT_EQ(rects(1, 1).size(), 1u);
    const float end_of_letter = all[0].right();
    EXPECT_TRUE(rects(1, 1)[0].x() <= end_of_letter);
    EXPECT_TRUE(rects(1, 1)[0].x() >= end_of_letter - LayoutUnit::Epsilon());
    EXPECT_EQ(rects(1, 1)[0].width(), 0);

    ASSERT_EQ(rects(2, 3).size(), 1u);
    EXPECT_TRUE(rects(2, 3)[0].x() > all[1].x());
    EXPECT_TRUE(rects(2, 3)[0].right() < all[1].right());
  }
}

// A text whose first letter has become another text's gives its rects twice, as
// in Chrome 157: once as the letter and once as the rest.
TEST(MapCoordinatesTest, RectsOfARangeOverAFormerFirstLetter) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <style>div::first-letter { padding-right: 10px }</style>
    <div id='block'>Abcd<b id='other'>X</b></div>
  )HTML");

  Element& block = document.ById(u"block");
  Node& text = *block.FirstChild();
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  block.InsertBefore(&document.ById(u"other"), &text, exception_state);
  document.UpdateLayout();
  Range& range = *text.GetDocument().CreateRange();
  range.SetStart(&text, 0, exception_state);
  range.SetEnd(&text, 4, exception_state);
  const DOMRectList& rects = *range.GetClientRects();
  ASSERT_EQ(rects.Length(), 2u);
  EXPECT_TRUE(rects.Item(0)->Width() > 0);
  EXPECT_EQ(rects.Item(0)->X(), rects.Item(1)->X());
  EXPECT_EQ(rects.Item(0)->Width(), rects.Item(1)->Width());
}

// A ruby that is culled leaves out the quads of its annotations, which an
// inline box around it has. The ruby's and the annotation's are Chrome 157's,
// which had a web font with Consolas' numbers.
TEST(MapCoordinatesTest, QuadsOfARuby) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <body style='margin:0'>
    <div style='position:absolute; font:16px Consolas'>abc<b id='around'
    style='font-weight:400'><ruby id='ruby' style='ruby-align:center'>de<rt
    id='annotation' style='font-size:100%; line-height:inherit'>fghijk</rt
    ></ruby></b>lmn</div>
  )HTML");

  std::vector<gfx::QuadF> ruby;
  AbsoluteQuads(document.Object(u"ruby"), ruby);
  ASSERT_EQ(ruby.size(), 1u);
  EXPECT_EQ(Rounded(ruby[0].BoundingBox()), "18.39,13 52.78x19");

  std::vector<gfx::QuadF> annotation;
  AbsoluteQuads(document.Object(u"annotation"), annotation);
  ASSERT_EQ(annotation.size(), 1u);
  EXPECT_EQ(Rounded(annotation[0].BoundingBox()), "18.39,-3 52.78x19");

  std::vector<gfx::QuadF> around;
  AbsoluteQuads(document.Object(u"around"), around);
  ASSERT_EQ(around.size(), 2u);
  EXPECT_EQ(around[0], ruby[0]);
  EXPECT_EQ(around[1], annotation[0]);
}

// An inline box counts its offsets from the first of its parts, and its size
// is that of the bounds of them all.
TEST(MapCoordinatesTest, OffsetsOfInlineBoxes) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <body style='margin:0'>
    <div style='width:300px'><span id='first'>a</span><span id='second'
    style='padding-left:5px'>b<br>c</span></div>
  )HTML");

  HTMLElement& first = document.HTMLById(u"first");
  HTMLElement& second = document.HTMLById(u"second");
  EXPECT_EQ(first.UnclosedOffsetParent(), first.GetDocument().Body());
  EXPECT_EQ(first.OffsetLeftForBinding(), 0);
  EXPECT_TRUE(first.OffsetWidthForBinding() > 0);
  EXPECT_EQ(second.OffsetLeftForBinding(), first.OffsetWidthForBinding());
  EXPECT_EQ(second.OffsetTopForBinding(), first.OffsetTopForBinding());
  // Its second part starts the next line, left of the first.
  EXPECT_TRUE(second.OffsetHeightForBinding() > first.OffsetHeightForBinding());
}

// Where every rect of an inline box is empty, the last is its bounds: around an
// empty block, one at the block's top, as Chrome for Testing 157.0.8103.79
// gives it.
TEST(MapCoordinatesTest, BoundsOfAnInlineBoxAroundAnEmptyBlock) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <body style='margin:0'>
    <main style='width:300px'><div id='parent' style='display:flow-root'><div
    id='float' style='float:left'></div><span id='around'><div id='block'
    style='margin:32px 0'></div></span></div></main>
  )HTML");

  const auto bounds = [&document](std::u16string_view id) {
    return ToText(*document.HTMLById(id).GetBoundingClientRectForBinding());
  };
  EXPECT_EQ(bounds(u"parent"), "0,0 300x32");
  EXPECT_EQ(bounds(u"float"), "0,0 0x0");
  EXPECT_EQ(bounds(u"around"), "0,32 0x0");
  EXPECT_EQ(bounds(u"block"), "0,32 300x0");
}

// Blink's cases of an inline box that scrolls into view, whose lines are 20px
// high there. Consolas' are 19px at 16px. What stands for Blink's images is at
// the top of its line, so that no descent comes into it.
TEST(MapCoordinatesTest, BoundsToScrollIntoViewOfInlineBoxes) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <style>
      body { margin: 30px 50px; font: 16px Consolas; width: 400px }
      b { display: inline-block; vertical-align: top; width: 30px;
          height: 30px }
    </style>
    <br><br>
    <span id='target1'></span><br>
    <span id='target2'></span>after<br>
    <span id='target3'></span><span>after</span><br>
    <span id='target4'></span><b style='width: 16px; height: 16px'></b><br>
    <span><span><span id='target5'></span></span></span><span>after</span><br>
    <span id='target6'>
      <b></b>
      <div style='width: 100px; height: 100px'></div>
      <b></b>
    </span>
  )HTML");

  const auto bounds = [&document](std::u16string_view id) {
    return ToText(
        AbsoluteBoundingBoxRectHandlingEmptyInline(document.Object(id)));
  };
  EXPECT_EQ(bounds(u"target1"), "50,68 0x0");
  EXPECT_EQ(bounds(u"target2"), "50,87 0x0");
  EXPECT_EQ(bounds(u"target3"), "50,106 0x0");
  EXPECT_EQ(bounds(u"target4"), "50,125 0x0");
  EXPECT_EQ(bounds(u"target5"), "50,144 0x0");
  // The boxes on both sides of the block, and the block across the body.
  EXPECT_EQ(bounds(u"target6"), "50,163 400x160");
}

TEST(MapCoordinatesTest, BoundsToScrollIntoViewOfVerticalInlineBoxes) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <style>
      body { margin: 30px 50px; font: 16px Consolas }
      b { display: inline-block; vertical-align: top; width: 30px;
          height: 30px }
    </style>
    <br><br>
    <div style='width: 600px; height: 400px; writing-mode: vertical-rl'>
      <span id='target1'></span><br>
      <span id='target2'></span>after<br>
      <span id='target3'></span><span>after</span><br>
      <span id='target4'></span><b style='width: 19px; height: 19px'></b><br>
      <span><span><span id='target5'></span></span></span><span>after</span><br>
      <span id='target6'>
        <b></b>
        <div style='width: 100px; height: 100px'></div>
        <b></b>
      </span>
    </div>
  )HTML");

  const auto bounds = [&document](std::u16string_view id) {
    return ToText(
        AbsoluteBoundingBoxRectHandlingEmptyInline(document.Object(id)));
  };
  EXPECT_EQ(bounds(u"target1"), "631,68 0x0");
  EXPECT_EQ(bounds(u"target2"), "612,68 0x0");
  EXPECT_EQ(bounds(u"target3"), "593,68 0x0");
  EXPECT_EQ(bounds(u"target4"), "574,68 0x0");
  EXPECT_EQ(bounds(u"target5"), "555,68 0x0");
  EXPECT_EQ(bounds(u"target6"), "395,68 160x400");
}

// What overflows a block in an inline box counts, unless the block clips it.
// A box in it that has a transform counts where that takes it, beside the
// inline box's own part of the line, whose top is the line's here.
TEST(MapCoordinatesTest, BoundsToScrollIntoViewOfWhatIsInAnInlineBox) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <body style='margin: 0'>
    <div style='height: 100px'><span id='open'><div style='height: 10px'><div
    style='height: 50px'></div></div></span></div>
    <div style='height: 100px'><span id='clipped'><div style='height: 10px;
    overflow: hidden'><div style='height: 50px'></div></div></span></div>
    <div style='height: 100px'><span id='moved'><b style='display: inline-block;
    width: 10px; height: 30px; vertical-align: top;
    transform: translateY(40px)'></b></span></div>
  )HTML");

  const auto bounds = [&document](std::u16string_view id) {
    return ToText(
        AbsoluteBoundingBoxRectHandlingEmptyInline(document.Object(id)));
  };
  EXPECT_EQ(bounds(u"open"), "0,0 800x50");
  EXPECT_EQ(bounds(u"clipped"), "0,100 800x10");
  EXPECT_EQ(bounds(u"moved"), "0,200 10x70");
}

// A column has a fragment but no box of its own. One that overflows its
// container counts. What has a layer in a column counts from the view, as Blink
// has no box there to count from, so the place of the lines counts twice. An
// inline box with a layer gives the rects of its lines in every column. Chrome
// scrolls to the edges of these bounds.
TEST(MapCoordinatesTest, BoundsToScrollIntoViewOfColumnsInAnInlineBox) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <style>
      body { margin: 0 }
      p { margin: 0; height: 100px }
      b { display: inline-block; vertical-align: top; width: 100px;
          height: 50px }
      b b { height: 20px; columns: 2; column-gap: 0; column-fill: auto }
      i { display: block; font-size: 0; orphans: 1; widows: 1 }
      s { display: inline-block; vertical-align: top; height: 20px }
    </style>
    <p><span id='columns'><b><b><i
    style='height: 60px'></i></b></b></span></p>
    <p><span id='layer'><b><b><i
    style='height: 10px; position: relative'></i></b></b></span></p>
    <p><span id='lines'><b><b><i><u style='position: relative'><s
    style='width: 40px'></s><s style='width: 70px'></s></u></i></b></b></span>
    </p>
  )HTML");

  const auto bounds = [&document](std::u16string_view id) {
    return ToText(
        AbsoluteBoundingBoxRectHandlingEmptyInline(document.Object(id)));
  };
  EXPECT_EQ(bounds(u"columns"), "0,0 150x50");
  EXPECT_EQ(bounds(u"layer"), "0,100 100x110");
  EXPECT_EQ(bounds(u"lines"), "0,200 120x50");
}

// An offset from an inline offset parent counts from the border edge of the
// parent's first part.
TEST(MapCoordinatesTest, OffsetFromAnInlineOffsetParent) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <body style='margin:0'>
    <div style='width:300px'><span id='parent' style='position:relative;
    margin-left:10px; border-left:2px solid; padding-left:5px'><b id='target'
    style='display:inline-block; width:10px; height:10px; margin-left:3px'
    ></b></span></div>
  )HTML");

  HTMLElement& target = document.HTMLById(u"target");
  EXPECT_EQ(target.UnclosedOffsetParent(), &document.HTMLById(u"parent"));
  EXPECT_EQ(target.OffsetLeftForBinding(), 10);
  EXPECT_EQ(document.HTMLById(u"parent").OffsetLeftForBinding(), 10);
}

TEST(MapCoordinatesTest, VisualRectInAnOverflowClip) {
  // Each clip is 60px high, 10px below the one before.
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <body style='margin:0'>
    <div id='clip' style='overflow:hidden; width:100px; height:50px;
    border:5px solid; margin:10px'>
      <div id='inside' style='width:300px; height:300px;
      margin-left:20px'></div>
    </div>
    <div style='overflow:hidden; width:100px; height:50px; border:5px solid;
    margin:10px'>
      <div id='edge' style='width:30px; height:30px; margin-left:100px'></div>
    </div>
    <div style='overflow:hidden; width:100px; height:50px; border:5px solid;
    margin:10px'>
      <div id='outside' style='width:30px; height:30px;
      margin-left:120px'></div>
    </div>
  )HTML");

  bool intersects = false;
  EXPECT_EQ(VisualRect(document.Object(u"inside"), {}, &intersects),
            "35,15 80x50");
  EXPECT_TRUE(intersects);
  EXPECT_EQ(VisualRect(document.Object(u"inside"),
                       {VisualRectFlag::kSkipAncestorAndViewportClips}),
            "35,15 300x300");

  // At the clip's right edge, which only an inclusive intersection counts.
  // Otherwise nothing is left, not even a place.
  EXPECT_EQ(VisualRect(document.Object(u"edge"), {}, &intersects), "0,0 0x0");
  EXPECT_FALSE(intersects);
  EXPECT_EQ(VisualRect(document.Object(u"edge"),
                       {VisualRectFlag::kEdgeInclusive}, &intersects),
            "115,85 0x30");
  EXPECT_TRUE(intersects);

  VisualRect(document.Object(u"outside"), {VisualRectFlag::kEdgeInclusive},
             &intersects);
  EXPECT_FALSE(intersects);

  // The clip's own border box is not in its clip.
  EXPECT_EQ(VisualRect(document.Object(u"clip")), "10,10 110x60");
}

TEST(MapCoordinatesTest, VisualRectWithOverflowClipMargin) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <body style='margin:0'>
    <div style='overflow:clip; overflow-clip-margin:10px; width:100px;
    height:50px; border:5px solid; margin:10px'>
      <div id='inside' style='width:300px; height:300px;
      margin-left:20px'></div>
    </div>
    <div style='overflow-x:clip; width:100px; height:50px; border:5px solid;
    margin:10px'>
      <div id='one_axis' style='width:300px; height:300px;
      margin-left:20px'></div>
    </div>
  )HTML");

  EXPECT_EQ(VisualRect(document.Object(u"inside")), "35,15 90x60");
  // Clipped along x alone. The box starts below the first, which is 60px high
  // with a margin of 10px.
  EXPECT_EQ(VisualRect(document.Object(u"one_axis")), "35,85 80x300");
}

TEST(MapCoordinatesTest, ScrollAndClientSizes) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <body style='margin:0'>
    <div id='scroller' style='overflow:auto; width:100px; height:100px;
    border:3px solid; padding:4px'>
      <div style='width:300px; height:250px'></div>
    </div>
    <div id='visible' style='width:100px; height:50px; padding:5px'>
      <div style='width:200px; height:300px'></div>
    </div>
  )HTML");

  // The scroller's overflow, with its padding at each end.
  Element& scroller = document.ById(u"scroller");
  EXPECT_EQ(scroller.ScrollWidth(), 308);
  EXPECT_EQ(scroller.ScrollHeight(), 258);
  EXPECT_EQ(scroller.ClientTop(), 3);
  EXPECT_EQ(scroller.ClientLeft(), 3);
  // Without the scrollbars, as wide as the Machine's are.
  const LayoutBox& scroller_box = document.Box(u"scroller");
  const Scrollbars& scrollbars = *scroller_box.GetScrollbars();
  EXPECT_EQ(scroller.ClientWidth(),
            108 - scrollbars.VerticalWidth(scroller_box));
  EXPECT_EQ(scroller.ClientHeight(),
            108 - scrollbars.HorizontalHeight(scroller_box));

  // A box that is no scroll container: its padding box, or its overflow from
  // its padding box's corner.
  Element& visible = document.ById(u"visible");
  EXPECT_EQ(visible.ScrollWidth(), 205);
  EXPECT_EQ(visible.ScrollHeight(), 305);
  EXPECT_EQ(visible.ClientWidth(), 110);
  EXPECT_EQ(visible.ClientHeight(), 60);
}

TEST(MapCoordinatesTest, ScrolledContents) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <body style='margin:0; height:2000px'>
    <div id='scroller' style='overflow:hidden; width:100px; height:100px;
    border:3px solid; position:relative'>
      <div id='content' style='width:300px; height:250px'></div>
      <div id='inside' style='position:absolute; left:10px; top:20px;
      width:5px; height:5px'></div>
    </div>
    <div style='overflow:hidden; height:50px'>
      <div style='height:90px'></div>
      <div id='outside' style='position:absolute; left:1px; top:2px;
      width:5px; height:5px'></div>
    </div>
    <div id='fixed' style='position:fixed; left:7px; top:9px; width:5px;
    height:5px'>
      <div id='kept' style='position:sticky; top:0; height:1px'></div>
    </div>
    <div id='sticky' style='position:sticky; top:4px; height:5px'></div>
  )HTML");
  const auto rect = [&document](std::u16string_view id) {
    return ToText(AbsoluteBoundingBoxRectF(document.Object(id)));
  };
  EXPECT_EQ(rect(u"content"), "3,3 300x250");
  // The viewport shows a scrollbar.
  EXPECT_EQ(rect(u"sticky"), "0,156 785x5");

  document.ScrollTo(u"scroller", 40, 30);
  EXPECT_EQ(rect(u"scroller"), "0,0 106x106");
  EXPECT_EQ(rect(u"content"), "-37,-27 300x250");
  EXPECT_EQ(rect(u"inside"), "-27,-7 5x5");
  // The offsets leave it out.
  EXPECT_EQ(document.HTMLById(u"inside").OffsetTopForBinding(), 20);

  document.ScrollViewportTo(0, 200);
  EXPECT_EQ(rect(u"content"), "-37,-227 300x250");
  EXPECT_EQ(rect(u"outside"), "1,-198 5x5");
  // What is fixed stays, with what is sticky in it.
  EXPECT_EQ(rect(u"fixed"), "7,9 5x5");
  EXPECT_EQ(rect(u"kept"), "7,9 5x1");
  EXPECT_EQ(rect(u"sticky"), "0,4 785x5");
}

// An inline box that is sticky, and one that contains an absolutely positioned
// box. No font decides a size.
TEST(MapCoordinatesTest, ScrolledInlineBoxes) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <style>
      body { margin: 0; height: 2000px; font-size: 0; line-height: 0 }
      i { display: inline-block; vertical-align: top; width: 30px;
          height: 10px }
    </style>
    <body>
    <div id='scroller' style='overflow: hidden; width: 100px; height: 100px'>
      <div style='height: 300px'><span style='position: sticky; top: 10px'><i
        id='sticky'></i></span></div>
      <div style='height: 100px'><span style='position: relative'><b
        id='placed' style='position: absolute; left: 5px; top: 6px;
        width: 7px; height: 8px'></b><i></i></span></div>
    </div>
    <div style='position: fixed; left: 50px; top: 200px; height: 100px'><span
      style='position: sticky; top: 210px'><i id='fixed'></i></span></div>
  )HTML");
  const auto rect = [&document](std::u16string_view id) {
    return ToText(AbsoluteBoundingBoxRectF(document.Object(id)));
  };
  EXPECT_EQ(rect(u"sticky"), "0,10 30x10");
  EXPECT_EQ(rect(u"placed"), "5,306 7x8");
  EXPECT_EQ(rect(u"fixed"), "50,210 30x10");

  document.ScrollTo(u"scroller", 0, 250);
  EXPECT_EQ(rect(u"sticky"), "0,10 30x10");
  EXPECT_EQ(rect(u"placed"), "5,56 7x8");

  document.ScrollViewportTo(0, 200);
  EXPECT_EQ(rect(u"sticky"), "0,-190 30x10");
  EXPECT_EQ(rect(u"placed"), "5,-144 7x8");
  EXPECT_EQ(rect(u"fixed"), "50,210 30x10");
}

TEST(MapCoordinatesTest, ContentsSizeOfTheView) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <div style='height:2000px'></div>
  )HTML");

  // The body's margins of 8px are above and below.
  EXPECT_EQ(ScrollContainerContentsSize(document.View()).height(), 2016);
}

TEST(MapCoordinatesTest, OffsetsAndOffsetParent) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <body style='margin:0'>
    <div id='rel' style='position:relative; margin:10px; border:2px solid'>
      <div id='a' style='margin:5px; border:1px solid; width:20px;
      height:30px'></div>
    </div>
  )HTML");

  HTMLElement& a = document.HTMLById(u"a");
  EXPECT_EQ(a.UnclosedOffsetParent(), &document.ById(u"rel"));
  // From the padding box of the offset parent.
  EXPECT_EQ(a.OffsetTopForBinding(), 5);
  EXPECT_EQ(a.OffsetLeftForBinding(), 5);
  EXPECT_EQ(a.OffsetWidthForBinding(), 22);
  EXPECT_EQ(a.OffsetHeightForBinding(), 32);

  // From the body's border box. Its margin and that of `rel` are one.
  HTMLElement& rel = document.HTMLById(u"rel");
  HTMLElement& body = *rel.GetDocument().Body();
  EXPECT_EQ(rel.UnclosedOffsetParent(), &body);
  EXPECT_EQ(rel.OffsetTopForBinding(), 10);
  EXPECT_EQ(rel.OffsetLeftForBinding(), 10);

  EXPECT_FALSE(body.UnclosedOffsetParent());
  EXPECT_EQ(body.OffsetTopForBinding(), 0);
}

TEST(MapCoordinatesTest, OffsetParentOutOfAShadowTree) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <body style='margin:0'>
    <div id='host' style='position:relative; padding-top:2px'>
      <template shadowrootmode='open'>
        <div id='inner' style='position:relative; padding-top:7px'>
          <slot></slot>
        </div>
      </template>
      <div id='slotted' style='margin-top:3px'></div>
    </div>
  )HTML");

  // The slotted element cannot see `inner`, so its offsets go through it to
  // the host.
  HTMLElement& slotted = document.HTMLById(u"slotted");
  EXPECT_EQ(slotted.UnclosedOffsetParent(), &document.ById(u"host"));
  EXPECT_EQ(slotted.OffsetTopForBinding(), 12);

  // An element of the shadow tree sees `inner`.
  auto& inner = static_cast<HTMLElement&>(document.ById(u"host", u"inner"));
  EXPECT_EQ(inner.UnclosedOffsetParent(), &document.ById(u"host"));
  EXPECT_EQ(inner.OffsetTopForBinding(), 2);
}

TEST(MapCoordinatesTest, ClientRectsAreDividedByTheScale) {
  StyledDocumentOptions options;
  options.scale = 2;
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <body style='margin:0'>
    <div id='a' style='margin-left:3px; width:10.5px; height:7px'></div>
    <div id='zoomed' style='zoom:2; width:5px; height:5px'></div>
    <span id='none' style='display:none'></span>
  )HTML",
      options);

  Element& a = document.ById(u"a");
  EXPECT_EQ(ToText(*a.GetBoundingClientRectForBinding()), "3,0 10.5x7");
  const DOMRectList& rects = *a.GetClientRects();
  ASSERT_EQ(rects.Length(), 1u);
  EXPECT_EQ(ToText(*rects.Item(0)), "3,0 10.5x7");
  EXPECT_FALSE(rects.Item(1));
  // Rounded once divided.
  EXPECT_EQ(static_cast<HTMLElement&>(a).OffsetWidthForBinding(), 11);
  EXPECT_EQ(static_cast<HTMLElement&>(a).OffsetLeftForBinding(), 3);
  EXPECT_DOUBLE_EQ(a.CurrentCSSZoom(), 1.0);

  // CSS zoom stays in the rect, as only the display's scale is divided.
  Element& zoomed = document.ById(u"zoomed");
  EXPECT_EQ(ToText(*zoomed.GetBoundingClientRectForBinding()), "0,7 10x10");
  EXPECT_EQ(static_cast<HTMLElement&>(zoomed).OffsetWidthForBinding(), 5);
  EXPECT_DOUBLE_EQ(zoomed.CurrentCSSZoom(), 2.0);

  Element& none = document.ById(u"none");
  EXPECT_EQ(ToText(*none.GetBoundingClientRectForBinding()), "0,0 0x0");
  EXPECT_EQ(none.GetClientRects()->Length(), 0u);
}

TEST(MapCoordinatesTest, CheckVisibility) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <div id='hidden' style='visibility:hidden'></div>
    <div style='opacity:0'><div id='transparent'></div></div>
    <div id='none' style='display:none'></div>
  )HTML");

  const bindings::CheckVisibilityOptions plain;
  bindings::CheckVisibilityOptions visibility;
  visibility.check_visibility_css = true;
  bindings::CheckVisibilityOptions opacity;
  opacity.check_opacity = true;

  Element& hidden = document.ById(u"hidden");
  EXPECT_TRUE(hidden.CheckVisibility(plain));
  EXPECT_FALSE(hidden.CheckVisibility(visibility));
  EXPECT_TRUE(hidden.CheckVisibility(opacity));

  Element& transparent = document.ById(u"transparent");
  EXPECT_TRUE(transparent.CheckVisibility(visibility));
  EXPECT_FALSE(transparent.CheckVisibility(opacity));

  EXPECT_FALSE(document.ById(u"none").CheckVisibility(plain));
}

TEST(MapCoordinatesTest, MouseEventOffsetFromThePaddingBox) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <body style='margin:0'>
    <div id='target' style='margin:10px; border:4px solid; width:50px;
    height:50px'></div>
    <span id='none' style='display:none'></span>
  )HTML");

  const std::optional<gfx::PointF> offset = MouseEventOffsetInTarget(
      document.ById(u"target"), gfx::PointF(20, 20), 1);
  ASSERT_TRUE(offset);
  EXPECT_EQ(offset->ToString(), "6,6");
  EXPECT_FALSE(
      MouseEventOffsetInTarget(document.ById(u"none"), gfx::PointF(20, 20), 1));
}

TEST(MapCoordinatesTest, MouseEventOffsetFromASharedBorder) {
  // Half of the border that a cell without one shares with its neighbour.
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <body style='margin:0'>
    <table style='border-collapse:collapse'><tr>
    <td style='border:8px solid; padding:0; width:40px; height:40px'></td>
    <td id='target' style='padding:0; width:40px; height:40px'></td>
    </tr></table>
  )HTML");

  // The table's half of the border, the first cell's 48 and the target's own
  // half are 56.
  const std::optional<gfx::PointF> offset = MouseEventOffsetInTarget(
      document.ById(u"target"), gfx::PointF(60, 20), 1);
  ASSERT_TRUE(offset);
  EXPECT_EQ(offset->x(), 4);
}

TEST(MapCoordinatesTest, MouseEventOffsetInAnSvg) {
  // A shape's offsets are those of its outermost svg.
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <body style='margin:0'>
    <svg width='100' height='100' style='display:block; margin:10px;
    border:4px solid'>
      <g><svg><rect id='shape' x='30' width='10' height='10'></rect></svg></g>
      <g style='display:none'><rect id='in-hidden-g'></rect></g>
      <svg style='display:none'><rect id='in-hidden-svg'></rect></svg>
      <title id='title'></title>
      <tspan id='tspan'></tspan>
      <text id='text'><tspan id='tspan-in-text'></tspan></text>
      <text style='display:none'><tspan id='in-hidden-text'></tspan></text>
      <defs><rect id='in-defs'></rect><use id='use'></use></defs>
      <switch><rect></rect><rect id='passed-over'></rect></switch>
      <rect id='unmatched' requiredExtensions='x'></rect>
      <image id='unmatched-image' requiredExtensions='x'></image>
      <g id='contents' style='display:contents'><g style='display:contents'>
        <text id='text-in-contents'><tspan id='contents-in-text'
          style='display:contents'><tspan id='tspan-in-contents'></tspan>
        </tspan></text>
      </g></g>
      <text id='text-of-contents' style='display:contents'></text>
    </svg>
  )HTML");

  const auto offset_in = [&document](const char16_t* id) {
    const std::optional<gfx::PointF> offset =
        MouseEventOffsetInTarget(document.ById(id), gfx::PointF(20, 30), 1);
    return offset ? offset->ToString() : "none";
  };
  EXPECT_EQ(offset_in(u"shape"), "6,16");
  EXPECT_EQ(offset_in(u"text"), "6,16");
  EXPECT_EQ(offset_in(u"tspan-in-text"), "6,16");
  EXPECT_EQ(offset_in(u"in-defs"), "6,16");
  EXPECT_EQ(offset_in(u"use"), "6,16");
  // A g has a layout object whatever its display is.
  EXPECT_EQ(offset_in(u"in-hidden-g"), "6,16");
  EXPECT_EQ(offset_in(u"in-hidden-svg"), "none");
  EXPECT_EQ(offset_in(u"title"), "none");
  EXPECT_EQ(offset_in(u"tspan"), "none");
  EXPECT_EQ(offset_in(u"in-hidden-text"), "none");
  EXPECT_EQ(offset_in(u"passed-over"), "none");
  EXPECT_EQ(offset_in(u"unmatched"), "none");
  EXPECT_EQ(offset_in(u"unmatched-image"), "none");
  // What is in an element of `display: contents` is in the box around that.
  EXPECT_EQ(offset_in(u"text-in-contents"), "6,16");
  EXPECT_EQ(offset_in(u"tspan-in-contents"), "6,16");
  EXPECT_EQ(offset_in(u"contents"), "none");
  EXPECT_EQ(offset_in(u"contents-in-text"), "none");
  // A text of `display: contents` is in `display: none`.
  EXPECT_EQ(offset_in(u"text-of-contents"), "none");
}

TEST(MapCoordinatesTest, Transforms) {
  const LaidOutDocument document(
      uR"HTML(
    <div id='container'>
        <div id='outerTransform' style='transform:rotate(45deg);
    width:200px; height:200px;'>
            <div id='innerTransform' style='transform:rotate(45deg);
    width:200px; height:200px;'>
                <div id='target' style='width:200px; height:200px;'></div>
            </div>
        </div>
    </div>
  )HTML");

  const LayoutObject& target = document.Object(u"target");
  const auto* const container =
      &To<LayoutBoxModelObject>(document.Object(u"container"));

  const gfx::QuadF initial_quad = Quad(0, 0, 200, 200);
  gfx::QuadF mapped_quad = LocalToAncestorQuad(target, initial_quad, container);
  EXPECT_EQ(Rounded(mapped_quad), "200,0;200,200;0,200;0,0");
  mapped_quad = AncestorToLocalQuad(target, container, mapped_quad);
  EXPECT_EQ(Rounded(mapped_quad), Rounded(initial_quad));

  // Walk each ancestor in the chain separately, to verify each step on the way.
  const LayoutObject& inner_transform = document.Object(u"innerTransform");
  const auto* const inner = &To<LayoutBoxModelObject>(inner_transform);
  const LayoutObject& outer_transform = document.Object(u"outerTransform");
  const auto* const outer = &To<LayoutBoxModelObject>(outer_transform);

  mapped_quad = LocalToAncestorQuad(target, initial_quad, inner);
  EXPECT_EQ(Rounded(mapped_quad), Rounded(initial_quad));
  mapped_quad = AncestorToLocalQuad(target, inner, mapped_quad);
  EXPECT_EQ(Rounded(mapped_quad), Rounded(initial_quad));

  mapped_quad = LocalToAncestorQuad(inner_transform, initial_quad, outer);
  // Clockwise rotation by 45 degrees.
  EXPECT_EQ(Rounded(mapped_quad),
            "100,-41.42;241.42,100;100,241.42;-41.42,100");
  mapped_quad = AncestorToLocalQuad(inner_transform, outer, mapped_quad);
  EXPECT_EQ(Rounded(mapped_quad), Rounded(initial_quad));

  const gfx::QuadF rotated_quad(
      gfx::PointF(100, -41.42), gfx::PointF(241.42, 100),
      gfx::PointF(100, 241.42), gfx::PointF(-41.42, 100));
  mapped_quad = LocalToAncestorQuad(outer_transform, rotated_quad, container);
  // Another clockwise rotation by 45 degrees. So now 90 degrees in total.
  EXPECT_EQ(Rounded(mapped_quad), "200,0;200,200;0,200;0,0");
  mapped_quad = AncestorToLocalQuad(outer_transform, container, mapped_quad);
  EXPECT_EQ(Rounded(mapped_quad), Rounded(rotated_quad));
}

TEST(MapCoordinatesTest, LocalToAncestorTransform) {
  const LaidOutDocument document(
      uR"HTML(
    <div id='container'>
      <div id='rotate1' style='transform: rotate(45deg); transform-origin:
    left top;'>
        <div id='rotate2' style='transform: rotate(90deg);
    transform-origin: left top;'>
          <div id='child'></div>
        </div>
      </div>
    </div>
  )HTML");
  const auto* const container =
      &To<LayoutBoxModelObject>(document.Object(u"container"));
  const auto* const rotate1 =
      &To<LayoutBoxModelObject>(document.Object(u"rotate1"));
  const auto* const rotate2 =
      &To<LayoutBoxModelObject>(document.Object(u"rotate2"));
  const LayoutObject& child = document.Object(u"child");
  const gfx::PointF point(100, 0);

  EXPECT_EQ(Rounded(LocalToAncestorPoint(child, point, rotate2)), "100,0");
  // Rotate (100, 0) 90 degrees to (0, 100)
  EXPECT_EQ(Rounded(LocalToAncestorPoint(child, point, rotate1)), "0,100");
  // Rotate (100, 0) 135 degrees to (-70.7, 70.7)
  EXPECT_EQ(Rounded(LocalToAncestorPoint(child, point, container)),
            "-70.71,70.71");
}

TEST(MapCoordinatesTest, LocalToAbsoluteTransformFlattens) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <body style='margin:0'>
    <div style='width:0'>
      <div style='transform: rotateY(45deg); transform-style: preserve-3d;'>
        <div style='transform: rotateY(-45deg); transform-style: preserve-3d;'>
          <div id='child1'></div>
        </div>
      </div>
      <div style='transform: rotateY(45deg);'>
        <div style='transform: rotateY(-45deg);'>
          <div id='child2'></div>
        </div>
      </div>
    </div>
  )HTML");

  // With child1, the rotations cancel and points should map basically back to
  // themselves.
  const LayoutObject& child1 = document.Object(u"child1");
  EXPECT_EQ(Rounded(LocalToAbsolutePoint(child1, gfx::PointF(100, 50))),
            "100,50");
  EXPECT_EQ(Rounded(LocalToAbsolutePoint(child1, gfx::PointF(50, 100))),
            "50,100");

  // With child2, each rotation gets flattened and the end result is
  // approximately a scale(1.0, 0.5).
  const LayoutObject& child2 = document.Object(u"child2");
  EXPECT_EQ(Rounded(LocalToAbsolutePoint(child2, gfx::PointF(100, 50))),
            "50,50");
  EXPECT_EQ(Rounded(LocalToAbsolutePoint(child2, gfx::PointF(50, 100))),
            "25,100");
}

TEST(MapCoordinatesTest, Transform3DWithOffset) {
  const LaidOutDocument document(
      uR"HTML(
    <style>
      body { margin: 0; }
    </style>
    <div style="perspective: 400px; width: 0; height: 0">
      <div>
        <div style="height: 100px"></div>
        <div style="transform-style: preserve-3d; transform: rotateY(0deg)">
          <div id="target" style="width: 100px; height: 100px;
                                  transform: translateZ(200px)">
          </div>
        </div>
      </div>
    </div>
  )HTML");

  EXPECT_EQ(Rounded(LocalToAbsoluteQuad(document.Object(u"target"),
                                        Quad(0, 0, 100, 100))),
            Rounded(Quad(0, 100, 100, 100)));
}

TEST(MapCoordinatesTest, Transform3DWithOffset2) {
  const LaidOutDocument document(
      uR"HTML(
    <style>
      body { margin: 0; }
    </style>
    <div style="perspective: 400px; width: 0; height: 0">
      <div style="transform-style: preserve-3d">
        <div style="height: 100px"></div>
        <div style="transform-style: preserve-3d; transform: rotateY(0deg)">
          <div id="target" style="width: 100px; height: 100px;
                                  transform: translateZ(200px)">
          </div>
        </div>
      </div>
    </div>
  )HTML");

  EXPECT_EQ(Rounded(LocalToAbsoluteQuad(document.Object(u"target"),
                                        Quad(0, 0, 100, 100))),
            Rounded(Quad(0, 200, 200, 200)));
}

TEST(MapCoordinatesTest, RectsOfATransformedBox) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <body style='margin:0'>
    <div id='turned' style='width:100px; height:50px;
    transform:rotate(90deg)'></div>
    <div style='overflow:hidden; width:100px; height:100px'>
      <div id='clipped' style='width:100px; height:50px;
      transform:rotate(90deg)'></div>
    </div>
  )HTML");

  // The bounds of where the corners go, around the center.
  Element& turned = document.ById(u"turned");
  EXPECT_EQ(Rounded(*turned.GetBoundingClientRectForBinding()),
            "25,-25 50x100");
  ASSERT_EQ(turned.GetClientRects()->Length(), 1u);
  EXPECT_EQ(Rounded(*turned.GetClientRects()->Item(0)), "25,-25 50x100");
  // The offsets are of the box as layout placed it.
  EXPECT_EQ(static_cast<HTMLElement&>(turned).OffsetWidthForBinding(), 100);
  EXPECT_EQ(static_cast<HTMLElement&>(turned).OffsetTopForBinding(), 0);

  // Clipped by the container, which it overflows above.
  EXPECT_EQ(VisualRect(document.Object(u"clipped")), "25,50 50x75");
}

TEST(MapCoordinatesTest, ScrollableOverflowOfATransformedChild) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <body style='margin:0'>
    <div id='moved' style='width:100px; height:100px'>
      <div style='width:100px; height:100px; transform:translateX(150px)'></div>
    </div>
    <div id='scaled' style='width:100px; height:100px'>
      <div style='width:100px; height:100px; transform:scale(3);
      transform-origin:0 0'></div>
    </div>
    <div id='in_a_line' style='width:100px; height:100px; font-size:0'>
      <div style='display:inline-block; vertical-align:top; width:100px;
      height:100px; transform:translate(150px, 20px)'></div>
    </div>
  )HTML");

  EXPECT_EQ(document.ById(u"moved").ScrollWidth(), 250);
  EXPECT_EQ(document.ById(u"moved").ScrollHeight(), 100);
  EXPECT_EQ(document.ById(u"scaled").ScrollWidth(), 300);
  EXPECT_EQ(document.ById(u"scaled").ScrollHeight(), 300);
  EXPECT_EQ(document.ById(u"in_a_line").ScrollWidth(), 250);
  EXPECT_EQ(document.ById(u"in_a_line").ScrollHeight(), 120);
}

TEST(MapCoordinatesTest, ResolvedTransformValues) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <body style='margin:0'>
    <div id='moved' style='width:200px; height:100px;
    transform:translate(50%, 10px); transform-origin:25% 10px 3px;
    perspective-origin:10% 100%'></div>
    <div id='none' style='width:200px; height:100px'></div>
  )HTML");

  const LayoutObject& moved = document.Object(u"moved");
  EXPECT_EQ(ResolvedValue(moved, CssPropertyId::kTransform),
            "matrix(1, 0, 0, 1, 100, 10)");
  EXPECT_EQ(ResolvedValue(moved, CssPropertyId::kTransformOrigin),
            "50px 10px 3px");
  EXPECT_EQ(ResolvedValue(moved, CssPropertyId::kPerspectiveOrigin),
            "20px 100px");
  const LayoutObject& none = document.Object(u"none");
  EXPECT_EQ(ResolvedValue(none, CssPropertyId::kTransform), "none");
  EXPECT_EQ(ResolvedValue(none, CssPropertyId::kTransformOrigin), "100px 50px");
  EXPECT_FALSE(BoxUsedLengths(none).TransformValueOf(CssPropertyId::kWidth,
                                                     none.Style()));
}

// getComputedStyle() reads a style that its box does not have, as a
// pseudo-element's with display: contents.
TEST(MapCoordinatesTest, ResolvedTransformValuesOfAnotherStyle) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <body style='margin:0'>
    <div id='box' style='width:200px; height:100px'></div>
    <div id='style' style='width:10px; height:10px; transform-origin:12px 50%;
    perspective-origin:45px 10%'></div>
  )HTML");

  const BoxUsedLengths box(document.Object(u"box"));
  const ComputedStyle& style = document.Object(u"style").Style();
  EXPECT_EQ(base::UTF16ToUTF8(
                box.TransformValueOf(CssPropertyId::kTransformOrigin, style)
                    ->CssText()),
            "12px 50px");
  EXPECT_EQ(base::UTF16ToUTF8(
                box.TransformValueOf(CssPropertyId::kPerspectiveOrigin, style)
                    ->CssText()),
            "45px 10px");
}

TEST(MapCoordinatesTest, MotionPathOfABasicShape) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <body style='margin:0'>
    <div style='width:200px; height:100px'>
      <div id='along' style='width:20px; height:20px; offset-path:inset(0);
      offset-distance:100px'></div>
      <div id='fixed' style='width:20px; height:20px; offset-path:inset(0);
      offset-distance:250px; offset-rotate:0deg'></div>
    </div>
  )HTML");

  // Its center goes to the point on the top edge.
  EXPECT_EQ(Rounded(*document.ById(u"along").GetBoundingClientRectForBinding()),
            "90,-10 20x20");
  // And on the right edge, unturned, measured from the containing block as
  // the place that layout gave it is taken off.
  EXPECT_EQ(Rounded(*document.ById(u"fixed").GetBoundingClientRectForBinding()),
            "190,40 20x20");
}

// A path() starts where the box is, and ends where it is not closed; a shape()
// is in the containing block, and goes around.
TEST(MapCoordinatesTest, MotionPathOfAPath) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <style>.box { width: 20px; height: 20px }</style>
    <body style='margin:0'>
    <div style='width:200px; height:100px'>
      <div id='path' class='box' style='offset-path:path("M0 0H100V50");
      offset-distance:120px'></div>
      <div id='end' class='box' style='offset-path:path("M0 0H100");
      offset-distance:300px'></div>
      <div id='around' class='box' style='offset-path:path("M0 0H100V20H0Z");
      offset-distance:290px'></div>
      <div id='zoomed' style='width:10px; height:10px; zoom:2;
      offset-path:path("M0 0H100"); offset-distance:50px'></div>
      <div id='shape' class='box' style='offset-path:shape(from 0 0,
      hline to 100%); offset-distance:50%'></div>
    </div>
  )HTML");
  const auto rect_of = [&](std::u16string_view id) {
    return Rounded(*document.ById(id).GetBoundingClientRectForBinding());
  };

  EXPECT_EQ(rect_of(u"path"), "90,10 20x20");
  EXPECT_EQ(rect_of(u"end"), "90,10 20x20");
  EXPECT_EQ(rect_of(u"around"), "40,30 20x20");
  EXPECT_EQ(rect_of(u"zoomed"), "90,50 20x20");
  EXPECT_EQ(rect_of(u"shape"), "90,-10 20x20");
}

// From where the corner at the top left ends, along the curve of each corner.
TEST(MapCoordinatesTest, MotionPathAlongCornerShapes) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <style>
      body { margin: 0 }
      body > div { position: absolute; width: 100px; height: 100px;
                   border-radius: 50px }
      body > div > div { width: 10px; height: 10px; offset-path: border-box;
                         offset-distance: 12.5%; offset-rotate: 0deg }
    </style>
    <div style='corner-shape: bevel'><div id='bevel'></div></div>
    <div style='corner-shape: scoop'><div id='scoop'></div></div>
    <div style='corner-shape: square'><div id='square'></div></div>
    <div style='corner-top-right-shape: bevel'>
      <div id='mixed' style='offset-distance: 25px'></div>
    </div>
  )HTML");
  const auto rect_of = [&](std::u16string_view id) {
    return Rounded(*document.ById(id).GetBoundingClientRectForBinding());
  };

  EXPECT_EQ(rect_of(u"bevel"), "70,20 10x10");
  EXPECT_EQ(rect_of(u"scoop"), "59.64,30.36 10x10");
  EXPECT_EQ(rect_of(u"square"), "45,-5 10x10");
  EXPECT_EQ(rect_of(u"mixed"), "62.68,12.68 10x10");
}

TEST(MapCoordinatesTest, SVGShape) {
  const LaidOutDocument document(
      uR"HTML(
    <svg id='container'>
        <g transform='translate(100 200)'>
            <rect id='target' width='100' height='100'/>
        </g>
    </svg>
  )HTML");

  const LayoutObject& target = document.Object(u"target");
  const LayoutBox* const container = &document.Box(u"container");

  PhysicalOffset mapped_point =
      LocalToAncestorPoint(target, PhysicalOffset(), container);
  EXPECT_EQ(ToText(mapped_point), "100,200");
  mapped_point = AncestorToLocalPoint(target, container, mapped_point);
  EXPECT_EQ(ToText(mapped_point), "0,0");
}

TEST(MapCoordinatesTest, SVGShapeScale) {
  const LaidOutDocument document(
      uR"HTML(
    <svg id='container'>
        <g transform='scale(2) translate(50 40)'>
            <rect id='target' transform='translate(50 80)' x='66' y='77'
    width='100' height='100'/>
        </g>
    </svg>
  )HTML");

  const LayoutObject& target = document.Object(u"target");
  const LayoutBox* const container = &document.Box(u"container");

  PhysicalOffset mapped_point =
      LocalToAncestorPoint(target, PhysicalOffset(), container);
  EXPECT_EQ(ToText(mapped_point), "200,240");
  mapped_point = AncestorToLocalPoint(target, container, mapped_point);
  EXPECT_EQ(ToText(mapped_point), "0,0");
}

TEST(MapCoordinatesTest, SVGShapeWithViewBoxWithoutScale) {
  const LaidOutDocument document(
      uR"HTML(
    <svg id='container' viewBox='0 0 200 200' width='400' height='200'>
        <g transform='translate(100 50)'>
            <rect id='target' width='100' height='100'/>
        </g>
    </svg>
  )HTML");

  const LayoutObject& target = document.Object(u"target");
  const LayoutBox* const container = &document.Box(u"container");

  PhysicalOffset mapped_point =
      LocalToAncestorPoint(target, PhysicalOffset(), container);
  EXPECT_EQ(ToText(mapped_point), "200,50");
  mapped_point = AncestorToLocalPoint(target, container, mapped_point);
  EXPECT_EQ(ToText(mapped_point), "0,0");
}

TEST(MapCoordinatesTest, SVGShapeWithViewBoxWithScale) {
  const LaidOutDocument document(
      uR"HTML(
    <svg id='container' viewBox='0 0 100 100' width='400' height='200'>
        <g transform='translate(50 50)'>
            <rect id='target' width='100' height='100'/>
        </g>
    </svg>
  )HTML");

  const LayoutObject& target = document.Object(u"target");
  const LayoutBox* const container = &document.Box(u"container");

  PhysicalOffset mapped_point =
      LocalToAncestorPoint(target, PhysicalOffset(), container);
  EXPECT_EQ(ToText(mapped_point), "200,100");
  mapped_point = AncestorToLocalPoint(target, container, mapped_point);
  EXPECT_EQ(ToText(mapped_point), "0,0");
}

TEST(MapCoordinatesTest, SVGShapeWithViewBoxWithNonZeroOffset) {
  const LaidOutDocument document(
      uR"HTML(
    <svg id='container' viewBox='100 100 200 200' width='400' height='200'>
        <g transform='translate(100 50)'>
            <rect id='target' transform='translate(100 100)' width='100'
    height='100'/>
        </g>
    </svg>
  )HTML");

  const LayoutObject& target = document.Object(u"target");
  const LayoutBox* const container = &document.Box(u"container");

  PhysicalOffset mapped_point =
      LocalToAncestorPoint(target, PhysicalOffset(), container);
  EXPECT_EQ(ToText(mapped_point), "200,50");
  mapped_point = AncestorToLocalPoint(target, container, mapped_point);
  EXPECT_EQ(ToText(mapped_point), "0,0");
}

TEST(MapCoordinatesTest, SVGShapeWithViewBoxWithNonZeroOffsetAndScale) {
  const LaidOutDocument document(
      uR"HTML(
    <svg id='container' viewBox='100 100 100 100' width='400' height='200'>
        <g transform='translate(50 50)'>
            <rect id='target' transform='translate(100 100)' width='100'
    height='100'/>
        </g>
    </svg>
  )HTML");

  const LayoutObject& target = document.Object(u"target");
  const LayoutBox* const container = &document.Box(u"container");

  PhysicalOffset mapped_point =
      LocalToAncestorPoint(target, PhysicalOffset(), container);
  EXPECT_EQ(ToText(mapped_point), "200,100");
  mapped_point = AncestorToLocalPoint(target, container, mapped_point);
  EXPECT_EQ(ToText(mapped_point), "0,0");
}

// Blink's VisualRectMappingTest of the same name.
TEST(MapCoordinatesTest, SVGTransformsFastVsSlowPath) {
  const LaidOutDocument document(
      uR"HTML(
    <style>body { margin: 0; }</style>
    <svg width="100" height="100" viewBox="-10 10 100 200"
        preserveAspectRatio="none">
      <rect id="green_box" x="0" y="1" width="20" height="20" fill="green"/>
    </svg>
  )HTML");

  // The green box is located at the SVG origin with width and height 20, which
  // maps to (10, -5) with a width of 20 and height of 10. Note the y axis is
  // squished due to `preserveAspectRatio="none"`. Then, the negative y portion
  // is clipped away.
  PhysicalRect rect(PhysicalOffset(),
                    PhysicalSize(LayoutUnit(20), LayoutUnit(20)));
  EXPECT_TRUE(MapToVisualRectInAncestorSpace(document.Object(u"green_box"),
                                             nullptr, rect));
  EXPECT_EQ(ToText(rect), "10,0 20x5");
}

}  // namespace mitto
