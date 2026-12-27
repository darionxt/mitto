// Copyright 2022 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_foreign_object_test.cc
// Upstream: third_party/blink/renderer/core/svg/svg_foreign_object_element_test.cc

#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/geometry/affine_transform.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/hit_test_location.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/paint_layer.h"
#include "mitto/style/computed_style.h"
#include "mitto/test/dom/boxed_document.h"
#include "mitto/test/unit_test.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect_f.h"

namespace mitto {

namespace {

// A document that is laid out in a viewport of 800px by 600px.
class ForeignDocument : public BoxedDocument {
 public:
  explicit ForeignDocument(std::u16string_view markup)
      : BoxedDocument(base::StrCat({u"<!doctype html><style>body { margin: 0 } "
                                    u"svg { display: block }</style>",
                                    markup})) {
    LayOut();
  }

  void LayOut() const {
    Update();
    GetBoxTree().Layout(PhysicalSize(LayoutUnit(800), LayoutUnit(600)));
  }

  const LayoutObject& Object(std::u16string_view id) const {
    return *ById(id).GetLayoutObject();
  }

  // The ID of the element that a point of the view hits, and the point in its
  // frame.
  std::string HitTest(int x, int y) const {
    const PhysicalOffset point{LayoutUnit(x), LayoutUnit(y)};
    const HitTestLocation location(point);
    HitTestResult result(
        HitTestRequest(HitTestRequest::kReadOnly | HitTestRequest::kActive),
        location);
    HitTestView(View(), location, result);
    EXPECT_TRUE(result.PointInInnerNodeFrame() == point);
    const Element* const element = result.InnerElement();
    return element ? base::UTF16ToUTF8(element->GetAttribute(u"id").value_or(
                         element->LocalName()))
                   : "none";
  }

  PhysicalOffset ToView(std::u16string_view id) const {
    return LocalToAncestorPoint(Object(id), PhysicalOffset(), &View());
  }
  PhysicalOffset FromView(std::u16string_view id,
                          const PhysicalOffset& point) const {
    return AncestorToLocalPoint(Object(id), &View(), point);
  }
};

PhysicalOffset Offset(double left, double top) {
  return PhysicalOffset(LayoutUnit(left), LayoutUnit(top));
}

}  // namespace

TEST(SvgForeignObjectTest, DivInForeignObject) {
  const ForeignDocument document(
      uR"HTML(
    <svg id='svg' style='width: 500px; height: 400px'>
      <foreignObject id='foreign' x='100' y='100' width='300' height='200'>
        <div id='div' style='margin: 50px; width: 200px; height: 100px'>
        </div>
      </foreignObject>
    </svg>
  )HTML");
  const LayoutObject& foreign = document.Object(u"foreign");
  EXPECT_EQ(foreign.ObjectBoundingBox(), gfx::RectF(100, 100, 300, 200));
  EXPECT_TRUE(foreign.LocalSVGTransform() == AffineTransform());
  EXPECT_TRUE(foreign.LocalToSVGParentTransform() == AffineTransform());

  PhysicalRect div_rect(LayoutUnit(), LayoutUnit(), LayoutUnit(100),
                        LayoutUnit(50));
  EXPECT_TRUE(MapToVisualRectInAncestorSpace(document.Object(u"div"),
                                             &document.View(), div_rect));
  EXPECT_TRUE(div_rect == PhysicalRect(LayoutUnit(150), LayoutUnit(150),
                                       LayoutUnit(100), LayoutUnit(50)));
  EXPECT_TRUE(document.ToView(u"div") == Offset(150, 150));
  EXPECT_TRUE(document.FromView(u"div", PhysicalOffset()) ==
              Offset(-150, -150));

  EXPECT_EQ(document.HitTest(1, 1), "svg");
  EXPECT_EQ(document.HitTest(149, 149), "foreign");
  EXPECT_EQ(document.HitTest(150, 150), "div");
  EXPECT_EQ(document.HitTest(349, 249), "div");
  EXPECT_EQ(document.HitTest(350, 250), "foreign");
  EXPECT_EQ(document.HitTest(450, 350), "svg");
}

TEST(SvgForeignObjectTest, HitTestZoomedForeignObject) {
  const ForeignDocument document(
      uR"HTML(
    <style>* { margin: 0; zoom: 150% }</style>
    <svg id='svg' style='width: 200px; height: 200px'>
      <foreignObject id='foreign' x='10' y='10' width='100' height='150'
                     style='overflow: visible'>
        <div id='div' style='margin: 50px; width: 50px; height: 50px'></div>
      </foreignObject>
    </svg>
  )HTML");
  const LayoutObject& foreign = document.Object(u"foreign");
  EXPECT_EQ(foreign.ObjectBoundingBox(), gfx::RectF(10, 10, 100, 150));
  EXPECT_TRUE(foreign.LocalSVGTransform() == AffineTransform());
  AffineTransform zoom;
  zoom.Scale(1 / foreign.Style().EffectiveZoom());
  EXPECT_TRUE(foreign.LocalToSVGParentTransform() == zoom);

  PhysicalRect div_rect(LayoutUnit(), LayoutUnit(), LayoutUnit(100),
                        LayoutUnit(50));
  EXPECT_TRUE(MapToVisualRectInAncestorSpace(document.Object(u"div"),
                                             &document.View(), div_rect));
  // Origin at x=y=(50 * 1.5 + 10) * 1.5 * 1.5 * 1.5 = 286.875
  // Dimensions will be subjected to scaling with 1/1.5 because the
  // accumulated zoom on the <fO> is one more than that of its parent <svg>.
  EXPECT_TRUE(div_rect == PhysicalRect(LayoutUnit(286), LayoutUnit(286),
                                       LayoutUnit(68), LayoutUnit(35)));
  EXPECT_TRUE(document.ToView(u"div") == Offset(286.875, 286.875));
  EXPECT_TRUE(document.FromView(u"div", Offset(286.875, 286.875)) ==
              PhysicalOffset());

  EXPECT_EQ(document.HitTest(20, 20), "svg");
  EXPECT_EQ(document.HitTest(280, 280), "foreign");
  // Check all corners of the <div>.
  EXPECT_EQ(document.HitTest(290, 290), "div");
  EXPECT_EQ(document.HitTest(290, 286 + 250), "div");
  EXPECT_EQ(document.HitTest(286 + 250, 290), "div");
  EXPECT_EQ(document.HitTest(286 + 250, 286 + 250), "div");
  // Check (just) outside the <div>.
  EXPECT_EQ(document.HitTest(286 + 256, 290), "svg");
  EXPECT_EQ(document.HitTest(290, 286 + 256), "svg");
}

TEST(SvgForeignObjectTest, HitTestViewBoxForeignObject) {
  const ForeignDocument document(
      uR"HTML(
    <style>body { margin: 8px }</style>
    <svg id='svg' style='width: 200px; height: 200px' viewBox='0 0 100 100'>
      <foreignObject id='foreign' x='10' y='10' width='100' height='150'>
        <div id='div' style='margin: 50px; width: 50px; height: 50px'>
        </div>
      </foreignObject>
    </svg>
  )HTML");
  EXPECT_TRUE(document.ToView(u"div") == Offset(128, 128));
  EXPECT_TRUE(document.FromView(u"div", Offset(128, 128)) == PhysicalOffset());

  EXPECT_EQ(document.HitTest(20, 20), "svg");
  EXPECT_EQ(document.HitTest(120, 110), "foreign");
  EXPECT_EQ(document.HitTest(160, 160), "div");
}

TEST(SvgForeignObjectTest, HitTestUnderClipPath) {
  const ForeignDocument document(
      uR"HTML(
    <svg id="svg" style="width: 500px; height: 500px">
      <clipPath id="c">
        <circle cx="250" cy="250" r="200"/>
      </clipPath>
      <g clip-path="url(#c)">
        <foreignObject id="foreignObject" width="100%" height="100%">
        </foreignObject>
      </g>
    </svg>
  )HTML");
  // The first and the third hit the svg because the circle clip-path clips out
  // the foreignObject.
  EXPECT_EQ(document.HitTest(20, 20), "svg");
  EXPECT_EQ(document.HitTest(250, 250), "foreignObject");
  EXPECT_EQ(document.HitTest(400, 400), "svg");
}

TEST(SvgForeignObjectTest,
     HitTestUnderClippedPositionedForeignObjectDescendant) {
  const ForeignDocument document(
      uR"HTML(
    <svg id="svg" style="width: 600px; height: 600px">
      <foreignObject id="foreignObject" x="200" y="200" width="100"
          height="100">
        <div id="target" style="overflow: hidden; position: relative;
            width: 100px; height: 50px; left: 5px"></div>
      </foreignObject>
    </svg>
  )HTML");
  EXPECT_EQ(document.HitTest(1, 1), "svg");
  EXPECT_EQ(document.HitTest(201, 201), "foreignObject");
  EXPECT_EQ(document.HitTest(206, 206), "target");
  EXPECT_EQ(document.HitTest(205, 255), "foreignObject");
}

TEST(SvgForeignObjectTest, HitTestUnderTransformedForeignObjectDescendant) {
  const ForeignDocument document(
      uR"HTML(
    <svg id="svg" style="width: 600px; height: 600px">
      <foreignObject id="foreignObject" x="200" y="200" width="100"
          height="100" transform="translate(30)">
        <div id="target" style="overflow: hidden; position: relative;
            width: 100px; height: 50px; left: 5px"></div>
      </foreignObject>
    </svg>
  )HTML");
  EXPECT_EQ(document.HitTest(1, 1), "svg");
  EXPECT_EQ(document.HitTest(231, 201), "foreignObject");
  EXPECT_EQ(document.HitTest(236, 206), "target");
  EXPECT_EQ(document.HitTest(235, 255), "foreignObject");
}

// Blink zooms the frame.
TEST(SvgForeignObjectTest, BBoxPropagationZoomed) {
  const ForeignDocument document(
      uR"HTML(
    <svg style="zoom: 2">
      <g id="g">
        <foreignObject x="6" y="5" width="100" height="50" id="target"/>
      </g>
    </svg>
  )HTML");
  const LayoutObject& target = document.Object(u"target");
  ASSERT_EQ(target.Style().EffectiveZoom(), 2);

  EXPECT_EQ(target.ObjectBoundingBox(), gfx::RectF(6, 5, 100, 50));
  EXPECT_EQ(target.DecoratedBoundingBox(), gfx::RectF(12, 10, 200, 100));
  const LayoutObject& parent_g = document.Object(u"g");
  EXPECT_EQ(parent_g.ObjectBoundingBox(), gfx::RectF(6, 5, 100, 50));
  EXPECT_EQ(parent_g.DecoratedBoundingBox(), gfx::RectF(6, 5, 100, 50));
}

// crbug.com/1335655
TEST(SvgForeignObjectTest, SetNeedsCollectInlines) {
  const ForeignDocument document(
      u"<svg><foreignObject id='target' width='90'>abc</foreignObject></svg>");
  document.ById(u"target").SetAttributeWithoutValidation(u"unicode-bidi",
                                                         u"bidi-override");
  // Pass if no crash.
  document.LayOut();
}

// crbug.com/1372886
TEST(SvgForeignObjectTest, SubtreeLayoutCrash) {
  const ForeignDocument document(
      uR"HTML(
<svg style="position:absolute;">
  <svg></svg>
  <foreignObject>
    <div id="in-foreign"></div>
  </foreignObject>
</svg>
<div></div>
<span></span>
<div id="sibling-div"></div>
<svg><pattern id="pat"></pattern>
</svg>)HTML");
  document.SetStyle(u"in-foreign", u"display: inline-block");
  document.LayOut();
  document.ById(u"pat").SetAttributeWithoutValidation(u"viewBox",
                                                      u"972 815 1088 675");
  document.LayOut();
  document.SetStyle(u"sibling-div", u"display: none");
  // Pass if no crashes.
  document.LayOut();
}

TEST(SvgForeignObjectTest, LocalToAncestorPoint) {
  const ForeignDocument document(
      uR"HTML(
<div style="height:3px"></div>
<svg width="200" height="100">
<foreignObject id="foreign" width="200" height="100">
<div style="height:17px"></div>
<div id="target">b</div>
</foreignObject>
</svg>)HTML");
  const LayoutObject& target = document.Object(u"target");
  EXPECT_TRUE(LocalToAbsolutePoint(target, PhysicalOffset()) == Offset(0, 20));
  EXPECT_TRUE(LocalToAncestorPoint(target, PhysicalOffset(),
                                   To<LayoutBox>(&document.Object(
                                       u"foreign"))) == Offset(0, 17));
}

TEST(SvgForeignObjectTest, NoLayoutObjectInNonRendered) {
  const ForeignDocument document(
      uR"HTML(
    <svg>
      <pattern>
        <foreignObject id="fo"></foreignObject>
      </pattern>
    </svg>
  )HTML");
  EXPECT_TRUE(document.ById(u"fo").GetLayoutObject() == nullptr);
}

TEST(SvgForeignObjectTest, ReferenceForeignObjectInNonRenderedCrash) {
  // This should not trigger any DCHECK failures or crashes.
  const ForeignDocument document(
      uR"HTML(
    <style>
      div { writing-mode: vertical-rl; }
      div > svg { float: right; }
    </style>
    <svg>
      <radialGradient id="gradient">
        <pattern>
          <foreignObject>
            <div id="foRoot">
              <svg><rect fill="url(#gradient)" /></svg>
            </div>
          </foreignObject>
        </pattern>
      </radialGradient>
    </svg>
  )HTML");
}

// A <foreignObject> holds what is positioned in it, even what is fixed.
TEST(SvgForeignObjectTest, HoldsWhatIsPositioned) {
  const ForeignDocument document(
      uR"HTML(
    <svg width="400" height="400">
      <foreignObject id="foreign" x="50" y="60" width="100" height="100">
        <p id="fixed" style="position: fixed; right: 0; bottom: 0; margin: 0;
            width: 10px; height: 20px"></p>
        <p id="absolute" style="position: absolute; left: 1px; top: 2px;
            margin: 0; width: 10px; height: 20px"></p>
      </foreignObject>
    </svg>
  )HTML");
  EXPECT_TRUE(document.ToView(u"fixed") == Offset(140, 140));
  EXPECT_TRUE(document.ToView(u"absolute") == Offset(51, 62));
}

}  // namespace mitto
