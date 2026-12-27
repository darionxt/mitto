// Copyright 2018 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What a point and a rect hit in an svg, and the bounds of shapes with their
// markers. Blink's cases, whose rect-based hit tests of the view are
// getIntersectionList() here, as nothing else asks for one, and ours.
//
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_root_test.cc
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_shape_test.cc
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_text_test.cc
// Upstream: third_party/blink/renderer/core/layout/svg/svg_layout_support_test.cc

#include <stdint.h>

#include <cmath>
#include <optional>
#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/node_list.h"
#include "mitto/dom/svg_elements.h"
#include "mitto/dom/svg_geometry.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/hit_test_location.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/paint_layer.h"
#include "mitto/layout/svg/layout_svg_text.h"
#include "mitto/layout/svg/svg_layout_support.h"
#include "mitto/layout/svg/svg_markers.h"
#include "mitto/layout/svg/svg_resource_targets.h"
#include "mitto/test/dom/boxed_document.h"
#include "mitto/test/unit_test.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect_f.h"

namespace mitto {

namespace {

// The ID of an element, or its name if it has none.
std::string Name(const Node* node) {
  if (!node || !node->IsElementNode()) {
    return "none";
  }
  const auto& element = static_cast<const Element&>(*node);
  return base::UTF16ToUTF8(
      element.GetAttribute(u"id").value_or(element.LocalName()));
}

// A document that is laid out in a viewport of 800px by 600px.
class HitDocument : public BoxedDocument {
 public:
  explicit HitDocument(std::u16string_view markup)
      : BoxedDocument(base::StrCat({u"<!doctype html><style>body { margin: 0 } "
                                    u"svg { display: block }</style>",
                                    markup})) {
    LayOut();
  }

  void LayOut() const {
    Update();
    GetBoxTree().Layout(PhysicalSize(LayoutUnit(800), LayoutUnit(600)));
  }

  // The element that a point of the view hits.
  std::string HitTest(float x, float y) const {
    const HitTestLocation location(gfx::PointF(x, y));
    HitTestResult result(
        HitTestRequest(HitTestRequest::kReadOnly | HitTestRequest::kActive),
        location);
    HitTestView(View(), location, result);
    return Name(result.InnerElement());
  }

  // The elements in #svg that a rect meets, in the order of the tree.
  std::string RectBasedHitTest(float x,
                               float y,
                               float width,
                               float height) const {
    SVGRect* const rect =
        SVGRect::CreateDetached(gfx::RectF(x, y, width, height));
    const NodeList& nodes = *static_cast<SVGSVGElement&>(ById(u"svg"))
                                 .GetIntersectionList(rect, nullptr);
    std::string names;
    for (uint32_t i = 0; i < nodes.Length(); ++i) {
      base::StrAppend(&names, {i ? " " : "", Name(nodes.Item(i))});
    }
    return names;
  }

  // The text that is nearest a point in the coordinates of #svg.
  std::string ClosestText(float x, float y) const {
    const LayoutSVGText* const text =
        svg_layout_support::FindClosestLayoutSVGText(
            *ById(u"svg").GetLayoutObject(), gfx::PointF(x, y));
    return Name(text ? text->GetNode() : nullptr);
  }

  // The left, top, right and bottom, to 1/1000, as angles and arcs round.
  std::string BoundsOf(std::u16string_view id) const {
    const gfx::RectF bounds =
        DecoratedBoundingBoxWithMarkers(*ById(id).GetLayoutObject());
    std::string text;
    for (const double edge :
         {bounds.x(), bounds.y(), bounds.right(), bounds.bottom()}) {
      const double rounded = std::round(edge * 1000) / 1000;
      base::StrAppend(&text,
                      {text.empty() ? "" : " ",
                       base::NumberToString(rounded == 0 ? 0 : rounded)});
    }
    return text;
  }
};

}  // namespace

TEST(SvgHitTestTest, RectBasedHitTest_CircleEllipse) {
  const HitDocument document(
      uR"HTML(
    <svg id="svg" width="400" height="400">
      <circle id="stroked" cx="100" cy="100" r="50" stroke="blue"
              stroke-width="10" fill="none"/>
      <ellipse id="filled" cx="300" cy="300" rx="75" ry="50"/>
      <ellipse id="filled-xfrm" cx="100" cy="100" rx="75" ry="50"
               transform="translate(0 200) rotate(45, 100, 100)"/>
    </svg>
  )HTML");

  // Touching all the shapes.
  EXPECT_EQ(document.RectBasedHitTest(100, 100, 200, 200),
            "stroked filled filled-xfrm");
  // Inside #stroked.
  EXPECT_EQ(document.RectBasedHitTest(70, 70, 60, 60), "");
  // Covering #stroked.
  EXPECT_EQ(document.RectBasedHitTest(44, 44, 112, 112), "stroked");
  // Covering #filled-xfrm.
  EXPECT_EQ(document.RectBasedHitTest(30, 230, 140, 145), "filled-xfrm");
  // Overlapping #stroked's bounding box but not intersecting.
  EXPECT_EQ(document.RectBasedHitTest(30, 30, 30, 30), "");
}

TEST(SvgHitTestTest, RectBasedHitTest_Rect) {
  const HitDocument document(
      uR"HTML(
    <svg id="svg" width="200" height="200">
      <rect id="filled" x="10" y="25" width="80" height="50"/>
      <rect id="stroked" x="110" y="125" width="80" height="50"
            stroke="blue" stroke-width="10" fill="none"/>
      <rect id="filled-xfrm" x="10" y="25" width="80" height="50"
            transform="translate(100 0) rotate(45, 50, 50)"/>
      <rect id="stroked-xfrm" x="10" y="25" width="80" height="50"
            stroke="blue" stroke-width="10" fill="none"
            transform="translate(0 100) rotate(45, 50, 50)"/>
    </svg>
  )HTML");

  // Touching all the shapes.
  EXPECT_EQ(document.RectBasedHitTest(50, 50, 100, 100),
            "filled stroked filled-xfrm stroked-xfrm");
  // Inside #stroked-xfrm.
  EXPECT_EQ(document.RectBasedHitTest(40, 140, 20, 20), "");
  // Covering #filled-xfrm.
  EXPECT_EQ(document.RectBasedHitTest(100, 0, 100, 100), "filled-xfrm");
  // Covering #stroked.
  EXPECT_EQ(document.RectBasedHitTest(104, 119, 92, 62), "stroked");
  // Outside all shapes.
  EXPECT_EQ(document.RectBasedHitTest(75, 77, 50, 40), "");
}

TEST(SvgHitTestTest, RectBasedHitTest_Path) {
  const HitDocument document(
      uR"HTML(
    <svg id="svg" width="200" height="200">
      <path d="M30,50 Q0,0 50,30 100,0 70,50 100,100 50,70 0,100 30,50z"
            id="filled" fill-rule="evenodd"/>
      <path d="M30,50 Q0,0 50,30 100,0 70,50 100,100 50,70 0,100 30,50z"
            transform="translate(100 100) rotate(25, 50, 50)"
            id="filled-xfrm"/>
    </svg>
  )HTML");

  // Touching all the shapes.
  EXPECT_EQ(document.RectBasedHitTest(50, 50, 100, 100), "filled filled-xfrm");
  // Inside #filled.
  EXPECT_EQ(document.RectBasedHitTest(35, 35, 30, 30), "filled");
  // Covering #filled-xfrm.
  EXPECT_EQ(document.RectBasedHitTest(105, 105, 90, 90), "filled-xfrm");
  // Intersecting #filled.
  EXPECT_EQ(document.RectBasedHitTest(25, 25, 50, 50), "filled");
  // Intersecting #filled-xfrm.
  EXPECT_EQ(document.RectBasedHitTest(125, 125, 50, 50), "filled-xfrm");
}

// Blink's case of a text on a path has a turned text here.
TEST(SvgHitTestTest, RectBasedHitTest_Text) {
  const HitDocument document(
      uR"HTML(
    <svg id=svg width="300" height="300">
      <a id="link">
        <text id="text" y="20">text</text>
      </a>
      <text id="turned" font-size="100" transform="translate(100 100)
            rotate(45)">MM</text>
    </svg>
  )HTML");

  EXPECT_EQ(document.RectBasedHitTest(0, 0, 30, 30), "text");
  EXPECT_EQ(document.RectBasedHitTest(0, 0, 300, 300), "text turned");
  // On the first letter, above its baseline.
  EXPECT_EQ(document.RectBasedHitTest(115, 105, 10, 10), "turned");
  // Intersects the axis-aligned bounding box of the text but not the actual
  // (local) bounding box.
  EXPECT_EQ(document.RectBasedHitTest(100, 180, 5, 5), "");
}

TEST(SvgHitTestTest, OfRoot) {
  const HitDocument document(
      uR"HTML(
    <body id='body' style='height: 600px'>
    <svg id='svg' style='width: 300px; height: 300px; position: relative;
        top: 200px; left: 200px;'>
    </svg>
  )HTML");

  EXPECT_EQ(document.HitTest(150, 150), "body");
  EXPECT_EQ(document.HitTest(200, 200), "svg");
}

TEST(SvgHitTestTest, OfFillAndStroke) {
  const HitDocument document(
      uR"HTML(
    <svg id="svg" width="400" height="100">
      <rect id="stroked" x="10" y="10" width="80" height="80" fill="none"
            stroke="black" stroke-width="10"/>
      <rect id="unpainted" x="110" y="10" width="80" height="80" fill="none"
            pointer-events="fill"/>
      <rect id="untouched" x="210" y="10" width="80" height="80"
            pointer-events="none"/>
      <g transform="translate(300) scale(10)">
        <rect id="thin" x="1" y="1" width="8" height="8" fill="none"
              stroke="black" stroke-width="2"
              vector-effect="non-scaling-stroke"/>
      </g>
    </svg>
  )HTML");

  EXPECT_EQ(document.HitTest(50, 50), "svg");
  EXPECT_EQ(document.HitTest(6, 50), "stroked");
  EXPECT_EQ(document.HitTest(14, 50), "stroked");
  EXPECT_EQ(document.HitTest(3, 50), "svg");
  EXPECT_EQ(document.HitTest(150, 50), "unpainted");
  EXPECT_EQ(document.HitTest(250, 50), "svg");
  EXPECT_EQ(document.HitTest(310.5, 50), "thin");
  EXPECT_EQ(document.HitTest(312, 50), "svg");
}

TEST(SvgHitTestTest, OfDashes) {
  const HitDocument document(
      uR"HTML(
    <svg id="svg" width="400" height="100" fill="none" stroke="black"
         stroke-width="10">
      <line id="line" y1="10" x2="100" y2="10" stroke-dasharray="10"/>
      <line id="moved" y1="30" x2="100" y2="30" stroke-dasharray="10 20"
            stroke-dashoffset="15"/>
      <line id="measured" y1="50" x2="100" y2="50" stroke-dasharray="1"
            pathLength="4"/>
      <path id="path" d="M0 70h100v25" stroke-dasharray="90 20"/>
    </svg>
  )HTML");

  EXPECT_EQ(document.HitTest(5, 10), "line");
  EXPECT_EQ(document.HitTest(15, 10), "svg");
  EXPECT_EQ(document.HitTest(25, 10), "line");
  // The first dash starts after what is left of a gap, 15 pixels of it.
  EXPECT_EQ(document.HitTest(5, 30), "svg");
  EXPECT_EQ(document.HitTest(20, 30), "moved");
  EXPECT_EQ(document.HitTest(30, 30), "svg");
  EXPECT_EQ(document.HitTest(48, 30), "moved");
  EXPECT_EQ(document.HitTest(20, 50), "measured");
  EXPECT_EQ(document.HitTest(30, 50), "svg");
  EXPECT_EQ(document.HitTest(60, 50), "measured");
  EXPECT_EQ(document.HitTest(85, 70), "path");
  EXPECT_EQ(document.HitTest(97, 73), "svg");
  EXPECT_EQ(document.HitTest(100, 85), "path");
}

TEST(SvgHitTestTest, OfClippedElements) {
  const HitDocument document(
      uR"HTML(
    <svg id="svg" width="400" height="100">
      <clipPath id="left"><rect width="50" height="100"/></clipPath>
      <clipPath id="middle" clipPathUnits="objectBoundingBox">
        <rect x=".25" y=".25" width=".5" height=".5"/>
      </clipPath>
      <clipPath id="both" clip-path="url(#left)">
        <rect x="25" width="75" height="100"/>
      </clipPath>
      <clipPath id="empty"></clipPath>
      <clipPath id="through"><g style="display: contents">
        <rect width="50" height="100"/>
      </g></clipPath>
      <rect id="by_left" width="100" height="100" clip-path="url(#left)"/>
      <rect id="by_middle" x="100" width="100" height="100"
            clip-path="url(#middle)"/>
      <rect id="by_both" width="100" height="100" transform="translate(200)"
            clip-path="url(#both)"/>
      <rect id="by_empty" x="300" width="50" height="100"
            clip-path="url(#empty)"/>
      <rect id="by_rect" x="350" width="50" height="100"
            clip-path="url(#by_left)"/>
      <rect id="by_through" y="50" width="20" height="10"
            clip-path="url(#through)" transform="translate(0 -50)"/>
    </svg>
    <div id="div" style="width: 100px; height: 100px;
                         clip-path: url(#left)"></div>
  )HTML");

  EXPECT_EQ(document.HitTest(25, 50), "by_left");
  EXPECT_EQ(document.HitTest(75, 50), "svg");
  EXPECT_EQ(document.HitTest(150, 50), "by_middle");
  EXPECT_EQ(document.HitTest(110, 50), "svg");
  EXPECT_EQ(document.HitTest(235, 50), "by_both");
  EXPECT_EQ(document.HitTest(210, 50), "svg");
  EXPECT_EQ(document.HitTest(270, 50), "svg");
  EXPECT_EQ(document.HitTest(325, 50), "svg");
  // A reference to anything but a <clipPath> clips nothing.
  EXPECT_EQ(document.HitTest(375, 50), "by_rect");
  // A shape in a group without a box is no child of the <clipPath>.
  EXPECT_EQ(document.HitTest(10, 5), "by_left");
  EXPECT_EQ(document.HitTest(25, 150), "div");
  EXPECT_EQ(document.HitTest(75, 150), "body");
}

TEST(SvgHitTestTest, FindClosestLayoutSVGText) {
  const HitDocument document(
      uR"HTML(
<svg xmlns="http://www.w3.org/2000/svg"
    viewBox="0 0 450 500" id="svg">
  <g id="testContent" stroke-width="0.01" font-size="15">
    <text  x="50%" y="10%" text-anchor="middle" id="t1">
      Heading</text>
    <g text-anchor="start" id="innerContent">
      <text x="10%" y="20%" id="t2">Paragraph 1</text>
      <text x="10%" y="24%" id="t3">Paragraph 2</text>
    </g>
  </g>
</svg>)HTML");

  // Below #t3.
  EXPECT_EQ(document.ClosestText(220, 250), "t3");
}

TEST(SvgHitTestTest, ClosestTextInTransformedContainers) {
  const HitDocument document(
      uR"HTML(
    <svg id="svg" width="400" height="400">
      <text id="near" y="20">A</text>
      <g transform="translate(200 200)">
        <rect width="100" height="100"/>
        <text id="moved" y="20">A</text>
        <g transform="scale(0)"><text id="flat" y="100">A</text></g>
      </g>
    </svg>
    <svg id="none" width="100" height="100"><rect width="9" height="9"/></svg>
  )HTML");

  EXPECT_EQ(document.ClosestText(5, 30), "near");
  EXPECT_EQ(document.ClosestText(205, 230), "moved");
  // #flat has the nearer coordinates, but a container without an inverse is the
  // furthest of all.
  EXPECT_EQ(document.ClosestText(295, 295), "moved");
  EXPECT_TRUE(svg_layout_support::FindClosestLayoutSVGText(
                  *document.ById(u"none").GetLayoutObject(),
                  gfx::PointF(5, 5)) == nullptr);
}

TEST(SvgHitTestTest, BoundsOfMarkers) {
  const HitDocument document(
      uR"HTML(
    <svg id="svg" width="400" height="400" stroke-linejoin="round">
      <marker id="auto" orient="auto" markerUnits="userSpaceOnUse"
              markerWidth="10" markerHeight="10">
        <rect width="10" height="10"/>
      </marker>
      <marker id="reversed" orient="auto-start-reverse"
              markerUnits="userSpaceOnUse"><rect width="10" height="10"/>
      </marker>
      <marker id="scaled" viewBox="0 0 5 5" refX="2.5" refY="2.5"
              markerWidth="4" markerHeight="4"><rect width="5" height="5"/>
      </marker>
      <marker id="nested" markerUnits="userSpaceOnUse">
        <path d="M0 0h10" stroke="black" stroke-width="2"
              marker-end="url(#nested)" marker-start="url(#auto)"/>
      </marker>
      <g id="outer">
        <g id="group" transform="translate(5)">
          <line id="line" x2="100" stroke="black" stroke-width="2"
                marker-end="url(#auto)"/>
        </g>
      </g>
      <line id="turned" x1="50" y1="50" x2="50" y2="100" stroke="black"
            stroke-width="2" marker-end="url(#auto)"/>
      <line id="start" x1="50" y1="50" x2="100" y2="50" stroke="black"
            stroke-width="2" marker-start="url(#reversed)"/>
      <line id="by_width" x1="50" y1="50" x2="100" y2="50" stroke="black"
            stroke-width="2" marker-start="url(#scaled)"/>
      <line id="in_marker" x2="20" stroke="black" stroke-width="2"
            marker-end="url(#nested)"/>
      <path id="arc" d="M0 50A50 50 0 0 1 100 50" stroke="black"
            stroke-width="2" marker-end="url(#auto)"/>
      <rect id="rect" width="50" height="50" marker-start="url(#auto)"/>
    </svg>
  )HTML");

  // A stroke's bounds are half its width past the shape's on every side.
  EXPECT_EQ(document.BoundsOf(u"line"), "-1 -1 110 10");
  // A container's bounds have the transforms of its children, not its own.
  EXPECT_EQ(document.BoundsOf(u"group"), "-1 -1 110 10");
  EXPECT_EQ(document.BoundsOf(u"outer"), "4 -1 115 10");
  // The marker's x axis is the line's direction.
  EXPECT_EQ(document.BoundsOf(u"turned"), "40 49 51 110");
  EXPECT_EQ(document.BoundsOf(u"start"), "40 40 101 51");
  // 4 stroke widths wide, about the start.
  EXPECT_EQ(document.BoundsOf(u"by_width"), "46 46 101 54");
  // What the marker holds has a marker at its start, and not itself at its end.
  EXPECT_EQ(document.BoundsOf(u"in_marker"), "-1 -1 31 10");
  // The arc comes down on its end.
  EXPECT_EQ(document.BoundsOf(u"arc"), "-1 -1 101 60");
  // Only paths, lines, polylines and polygons have markers.
  EXPECT_EQ(document.BoundsOf(u"rect"), "0 0 50 50");
}

// Each marker of a chain has the next one at both its ends.
TEST(SvgHitTestTest, BoundsOfMarkersInMarkers) {
  constexpr int kMarkers = 40;
  std::u16string markup =
      u"<svg id='svg' width='100' height='100'>"
      u"<path id='path' d='M0 0v1h1' marker-start='url(#marker0)' "
      u"marker-end='url(#marker0)'/>";
  for (int i = 0; i < kMarkers; ++i) {
    const std::u16string next =
        base::StrCat({u"url(#marker", base::NumberToString16(i + 1), u")"});
    base::StrAppend(&markup,
                    {u"<marker id='marker", base::NumberToString16(i),
                     u"' markerUnits='userSpaceOnUse'><path d='M0 0v1h1' "
                     u"marker-start='",
                     next, u"' marker-end='", next, u"'/></marker>"});
  }
  const HitDocument document(base::StrCat({markup, u"</svg>"}));

  // Each is one further to the right and down than what holds it.
  EXPECT_EQ(document.BoundsOf(u"path"), "0 0 41 41");
}

// As Chrome 157 has it: the first reference that gets to the circle breaks it,
// so the second path's marker has no marker of its own in it.
TEST(SvgHitTestTest, BoundsOfMarkersInACircle) {
  const HitDocument document(
      uR"HTML(
    <svg id="svg" width="300" height="100">
      <g id="group">
        <path id="first" d="M0 0h10" marker-start="url(#a)"/>
        <path d="M100 0h10" marker-end="url(#b)"/>
      </g>
      <marker id="a" markerUnits="userSpaceOnUse">
        <path d="M0 0h20v20" marker-end="url(#b)"/>
      </marker>
      <marker id="b" markerUnits="userSpaceOnUse">
        <path d="M0 0h40v40" marker-end="url(#a)"/>
      </marker>
    </svg>
  )HTML");

  EXPECT_EQ(document.BoundsOf(u"first"), "0 0 60 60");
  EXPECT_EQ(document.BoundsOf(u"group"), "0 0 150 60");
}

TEST(SvgHitTestTest, ResourcesOfTreesThatChange) {
  const HitDocument document(
      uR"HTML(
    <svg id="svg" width="100" height="100">
      <rect id="rect" width="100" height="100" clip-path="url(#clip)"/>
      <clipPath id="other"><rect width="50" height="100"/></clipPath>
    </svg>
  )HTML");

  // A reference to nothing clips nothing.
  EXPECT_EQ(document.HitTest(75, 50), "rect");
  Element& other = document.ById(u"other");
  other.SetAttributeWithoutValidation(u"id", u"clip");
  document.LayOut();
  EXPECT_EQ(document.HitTest(75, 50), "svg");
  EXPECT_EQ(document.HitTest(25, 50), "rect");
  other.SetAttributeWithoutValidation(u"id", u"other");
  document.LayOut();
  EXPECT_EQ(document.HitTest(75, 50), "rect");
}

TEST(SvgHitTestTest, ResourcesThatAreMissing) {
  const HitDocument document(u"<svg><clipPath id='clip'/></svg>");
  SvgResourceTargets& targets = document.View().GetSvgResourceTargets();
  Element* const clip = &document.ById(u"clip");
  EXPECT_TRUE(targets.Find(*document, u"clip") == clip);

  // More than are kept.
  constexpr int kMissing = 2500;
  int found = 0;
  for (int i = 0; i < kMissing; ++i) {
    const std::u16string id =
        base::StrCat({u"missing", base::NumberToString16(i)});
    found += targets.Find(*document, id) != nullptr;
  }
  EXPECT_EQ(found, 0);
  EXPECT_TRUE(targets.Find(*document, u"clip") == clip);
  EXPECT_EQ(targets.GetSizeForTesting(), 1001u);
}

}  // namespace mitto
