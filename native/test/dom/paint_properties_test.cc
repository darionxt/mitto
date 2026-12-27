// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The spaces and clips that boxes are painted in: how a visual rect maps by
// them, and where between two pixels a box is. Blink's cases of its mapping by
// property trees that need no frame, no compositor and no visual overflow, and
// ours of the offsets. Those of map_coordinates_test.cc map from container to
// container.
//
// Upstream: third_party/blink/renderer/core/layout/visual_rect_mapping_test.cc

#include "mitto/layout/paint_properties.h"

#include <cmath>
#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_box_model_object.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/map_coordinates_flags.h"
#include "mitto/test/dom/shown_document.h"
#include "mitto/test/unit_test.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_conversions.h"
#include "ui/gfx/geometry/rect_f.h"

namespace mitto {

namespace {

// To a hundredth, which leaves out the noise of the matrices.
std::string ToText(const gfx::RectF& rect) {
  const auto rounded = [](float value) {
    // Adding 0 makes a -0 a 0.
    return std::round(value * 100) / 100 + 0.f;
  };
  return gfx::RectF(rounded(rect.x()), rounded(rect.y()), rounded(rect.width()),
                    rounded(rect.height()))
      .ToString();
}

// A document laid out for each of its reads.
class MappedDocument {
 public:
  explicit MappedDocument(std::u16string_view markup) : document_(markup) {}
  MappedDocument(const MappedDocument&) = delete;
  MappedDocument& operator=(const MappedDocument&) = delete;
  ~MappedDocument() = default;

  Element& ById(std::u16string_view id) const { return document_.ById(id); }
  Element& Viewport() const { return *(*document_).DocumentElement(); }

  // What of `rect`, in the coordinates of the box of `id`, shows in those of
  // the contents of `ancestor`, or of the view for an empty one.
  gfx::RectF Map(std::u16string_view id,
                 std::u16string_view ancestor,
                 gfx::RectF rect,
                 VisualRectFlags flags = {},
                 bool expected = true) const {
    const LayoutObject& object = ObjectOf(id);
    const LayoutBoxModelObject& container =
        ancestor.empty() ? *object.View()
                         : To<LayoutBoxModelObject>(ObjectOf(ancestor));
    PaintProperties properties;
    EXPECT_EQ(properties.MapToVisualRectInAncestorSpace(object, container, rect,
                                                        flags),
              expected);
    return rect;
  }

  // Where the box of `id` is painted in its own space.
  std::string PaintOffsetOf(std::u16string_view id) const {
    const LayoutObject& object = ObjectOf(id);
    PaintProperties properties;
    const PhysicalOffset& offset =
        properties.LocalBorderBox(object).paint_offset;
    EXPECT_TRUE(PaintProperties::PaintOffsetOf(object) == offset);
    return base::StrCat({base::NumberToString(offset.left.ToDouble()), ",",
                         base::NumberToString(offset.top.ToDouble())});
  }

 private:
  const LayoutObject& ObjectOf(std::u16string_view id) const {
    (*document_).UpdateStyleAndLayout();
    return *ById(id).GetLayoutObject();
  }

  const ShownDocument document_;
};

}  // namespace

TEST(PaintPropertiesTest, RegressionTest_SkipAncestorClipExpansion) {
  const MappedDocument document(
      uR"HTML(
    <style>
      body { margin: 0; }
      #grandparent {
        position: relative;
        left: 100px; top: 100px;
      }
      #parent {
        width: 100px; height: 100px;
        transform: rotate(45deg);
        overflow: hidden;
      }
      #child {
        width: 20px; height: 20px;
        background: green;
        transform: rotate(-45deg);
      }
    </style>
    <div id="grandparent">
      <div id="parent">
        <div id="child"></div>
      </div>
    </div>
  )HTML");
  const gfx::RectF rect =
      document.Map(u"child", u"grandparent", gfx::RectF(0, 0, 20, 20),
                   {VisualRectFlag::kSkipAncestorAndViewportClips});
  EXPECT_EQ(ToText(gfx::RectF(rect.size())), "0,0 20x20");
}

TEST(PaintPropertiesTest, ContainerOverflowHidden) {
  const MappedDocument document(
      uR"HTML(
    <div id='container' style='position: absolute; top: 111px; left: 222px;
        border: 10px solid red; overflow: hidden; width: 50px;
        height: 80px;'>
      <div id='target' style='width: 100px; height: 90px'></div>
    </div>
  )HTML");
  Element& container = document.ById(u"container");
  container.SetScrollLeft(8);
  container.SetScrollTop(7);
  const gfx::RectF rect(0, 0, 100, 90);
  EXPECT_EQ(ToText(document.Map(u"target", u"target", rect)), "0,0 100x90");
  // Rect is not clipped by container's overflow clip, and not scrolled.
  EXPECT_EQ(ToText(document.Map(u"target", u"container", rect)),
            "10,10 100x90");
  // (224, 114, 100, 90) is clipped by container's overflow clip.
  EXPECT_EQ(ToText(document.Map(u"target", u"", rect)), "232,121 50x80");
  // Container should not apply overflow clip on its own overflow rect.
  EXPECT_EQ(ToText(document.Map(u"container", u"", gfx::RectF(0, 0, 70, 100))),
            "222,111 70x100");
}

TEST(PaintPropertiesTest, CSSClip) {
  const MappedDocument document(
      uR"HTML(
    <div id='container' style='position: absolute; top: 0px; left: 0px;
        clip: rect(0px, 200px, 200px, 0px)'>
      <div id='target' style='width: 400px; height: 400px'></div>
      <div id='fixed' style='position: fixed; top: 150px; left: 150px;
          width: 100px; height: 100px'></div>
    </div>
  )HTML");
  EXPECT_EQ(ToText(document.Map(u"target", u"", gfx::RectF(0, 0, 400, 400))),
            "0,0 200x200");
  // It also clips what it does not contain.
  EXPECT_EQ(ToText(document.Map(u"fixed", u"", gfx::RectF(0, 0, 100, 100))),
            "150,150 50x50");
}

TEST(PaintPropertiesTest, ClipPath) {
  const MappedDocument document(
      uR"HTML(<!doctype html>
    <style>
      body { margin: 0; }
      .clipped { width: 100px; height: 80px; clip-path: inset(10px); }
      #absolute, #fixed, #inner {
        position: absolute; top: 0; left: 0; width: 200px; height: 200px;
      }
      #fixed { position: fixed; }
    </style>
    <div class='clipped'>
      <div id='absolute'></div><div id='fixed'></div>
    </div>
    <div style='width: 30px; height: 30px; overflow: hidden; margin-top: -80px'>
      <div class='clipped'><div id='inner'></div></div>
    </div>
  )HTML");
  const gfx::RectF rect(0, 0, 200, 200);
  // It also clips what it does not contain, by the clips around it too.
  EXPECT_EQ(ToText(document.Map(u"absolute", u"", rect)), "10,10 80x60");
  EXPECT_EQ(ToText(document.Map(u"fixed", u"", rect)), "10,10 80x60");
  EXPECT_EQ(ToText(document.Map(u"inner", u"", rect)), "10,10 20x20");
}

TEST(PaintPropertiesTest, ClipPathElement) {
  const MappedDocument document(
      uR"HTML(<!doctype html>
    <style>
      body { margin: 0; }
      .clipped {
        position: absolute; left: 10px; top: 20px; width: 100px; height: 80px;
      }
    </style>
    <svg width='0' height='0' style='position: absolute'>
      <clipPath id='user'><rect x='5' y='10' width='50' height='40'/>
      </clipPath>
      <clipPath id='box' clipPathUnits='objectBoundingBox'>
        <rect x='0.1' y='0.2' width='0.5' height='0.25'/></clipPath>
    </svg>
    <div class='clipped' style='clip-path: url(#user)'>
      <div id='in-user' style='height: 80px'></div></div>
    <div class='clipped' style='clip-path: url(#box)'>
      <div id='in-box' style='height: 80px'></div></div>
    <div class='clipped' style='clip-path: url(#gone)'>
      <div id='in-none' style='height: 80px'></div></div>
    <svg style='position: absolute; left: 10px; top: 20px'>
      <g style='clip-path: url(#user)'>
        <rect id='shape' width='100' height='80'/></g></svg>
  )HTML");
  const gfx::RectF rect(0, 0, 100, 80);
  EXPECT_EQ(ToText(document.Map(u"in-user", u"", rect)), "15,30 50x40");
  EXPECT_EQ(ToText(document.Map(u"in-box", u"", rect)), "20,36 50x20");
  EXPECT_EQ(ToText(document.Map(u"in-none", u"", rect)), "10,20 100x80");
  EXPECT_EQ(ToText(document.Map(u"shape", u"", rect)), "15,30 50x40");
}

TEST(PaintPropertiesTest, Mask) {
  const MappedDocument document(
      uR"HTML(<!doctype html>
    <style>
      body { margin: 0; }
      .masked {
        width: 100px; height: 80px;
        mask-image: linear-gradient(black, black);
      }
      .child {
        position: absolute; top: 0; left: 0; width: 200px; height: 200px;
      }
    </style>
    <div class='masked'><div id='in' class='child'></div></div>
    <div class='masked' style='mask-clip: no-clip; margin-top: -80px'>
      <div id='in-no-clip' class='child'></div>
    </div>
    <div style='height: 80px; margin-top: -80px'>
      <div style='width: 30px; height: 30px; overflow: hidden'>
        <div class='masked' style='mask-clip: no-clip'>
          <div id='in-hidden' class='child'></div></div></div>
    </div>
    <div class='masked' style='margin-top: -80px; mask-image: none;
        border: 3px solid; -webkit-mask-box-image: linear-gradient(red, red);
        -webkit-mask-box-image-outset: 1px 2 3px 4px'>
      <div id='in-box-image' class='child'></div>
    </div>
  )HTML");
  const gfx::RectF rect(-20, -20, 220, 220);
  EXPECT_EQ(ToText(document.Map(u"in", u"", rect)), "0,0 100x80");
  EXPECT_EQ(ToText(document.Map(u"in-no-clip", u"", rect)), "-20,-20 220x220");
  // That has no bounds of its own, but those around the mask hold in it.
  EXPECT_EQ(ToText(document.Map(u"in-hidden", u"", rect)), "0,0 30x30");
  // A number is of widths of the border.
  EXPECT_EQ(ToText(document.Map(u"in-box-image", u"", rect)), "-4,-1 116x90");
}

TEST(PaintPropertiesTest, ClipMarginOfOutermostSvg) {
  const MappedDocument document(
      uR"HTML(<!doctype html>
    <style>
      body { margin: 0; }
      svg {
        position: absolute; top: 0; left: 0; width: 100px; height: 80px;
        overflow: clip;
      }
    </style>
    <svg><rect id='cut' width='200' height='200'/></svg>
    <svg style='overflow-clip-margin: 7px'>
      <rect id='cut-later' width='200' height='200'/>
    </svg>
    <svg style='overflow: visible'>
      <rect id='uncut' width='200' height='200'/>
    </svg>
  )HTML");
  const gfx::RectF rect(0, 0, 200, 200);
  EXPECT_EQ(ToText(document.Map(u"cut", u"", rect)), "0,0 100x80");
  EXPECT_EQ(ToText(document.Map(u"cut-later", u"", rect)), "0,0 107x87");
  EXPECT_EQ(ToText(document.Map(u"uncut", u"", rect)), "0,0 200x200");
}

TEST(PaintPropertiesTest, ContainPaint) {
  const MappedDocument document(
      uR"HTML(
    <div id='container' style='position: absolute; top: 0px; left: 0px;
        width: 200px; height: 200px; contain: paint'>
      <div id='target' style='width: 400px; height: 400px'></div>
    </div>
  )HTML");
  EXPECT_EQ(ToText(document.Map(u"target", u"", gfx::RectF(0, 0, 400, 400))),
            "0,0 200x200");
}

TEST(PaintPropertiesTest, ShouldAccountForPreserve3d) {
  const MappedDocument document(
      uR"HTML(
    <style>
    * { margin: 0; }
    .container {
      transform: rotateX(-45deg);
      width: 100px; height: 100px;
    }
    .target {
      transform-style: preserve-3d; transform: rotateX(45deg);
      width: 100px; height: 100px;
    }
    </style>
    <div class='container'><div class='target' id='flat'></div></div>
    <div class='container' style='transform-style: preserve-3d'>
      <div class='target' id='nested'></div></div>
  )HTML");
  // Half as high in the flat one, whose turns are each seen from the front.
  const gfx::RectF rect(0, 0, 100, 100);
  EXPECT_EQ(ToText(document.Map(u"flat", u"", rect)), "0,25 100x50");
  EXPECT_EQ(ToText(document.Map(u"nested", u"", rect)), "0,100 100x100");
}

TEST(PaintPropertiesTest, FixedContentsWithScrollOffset) {
  const MappedDocument document(
      uR"HTML(<!doctype html>
    <style>body { margin:0; }</style>
    <div id='space' style='height:10px;'></div>
    <div id='ancestor'>
      <div id='fixed' style='
          position:fixed; top:0; left:0; width:400px; height:300px;'>
      </div>
    </div>
    <div id='forcescroll' style='height:1000px;'></div>
  )HTML");
  const gfx::RectF rect(0, 0, 400, 300);
  EXPECT_EQ(ToText(document.Map(u"fixed", u"ancestor", rect)), "0,-10 400x300");
  EXPECT_EQ(ToText(document.Map(u"fixed", u"", rect)), "0,0 400x300");
  document.Viewport().SetScrollTop(50);
  // The fixed element does not scroll but the ancestor does which changes the
  // visual rect.
  EXPECT_EQ(ToText(document.Map(u"fixed", u"ancestor", rect)), "0,40 400x300");
  // Results of mapping to ancestor are in absolute coordinates of the
  // ancestor. Therefore a fixed-position element is (reverse) offset by scroll.
  EXPECT_EQ(ToText(document.Map(u"fixed", u"", rect)), "0,50 400x300");
}

TEST(PaintPropertiesTest, InclusiveIntersect) {
  const MappedDocument document(
      uR"HTML(
    <style>body { margin:0; }</style>
    <div id='ancestor' style='position: relative'>
      <div style='width: 50px; height: 50px; overflow: hidden'>
        <div id='child' style='width: 10px; height: 10px; position: relative; left: 50px'></div>
      </div>
    </div>
  )HTML");
  constexpr VisualRectFlags kInclusive = {VisualRectFlag::kEdgeInclusive};
  EXPECT_EQ(ToText(document.Map(u"child", u"ancestor", gfx::RectF(0, 0, 10, 10),
                                kInclusive)),
            "50,0 0x10");
  EXPECT_EQ(ToText(document.Map(u"child", u"ancestor", gfx::RectF(1, 1, 10, 10),
                                kInclusive, false)),
            "0,0 0x0");
  EXPECT_EQ(ToText(document.Map(u"child", u"child", gfx::RectF(1, 1, 10, 10),
                                kInclusive)),
            "1,1 10x10");
  EXPECT_TRUE(
      document.Map(u"child", u"ancestor", gfx::RectF(0, 0, 10, 10), {}, false)
          .IsEmpty());
}

TEST(PaintPropertiesTest, Perspective) {
  // It is that of the children alone, and not of what is in them.
  const MappedDocument document(
      uR"HTML(
    <style>body { margin:0; }</style>
    <div id='ancestor' style='perspective: 100px'>
      <div>
        <div id='child' style='width: 10px; height: 10px;
            transform: rotateY(45deg); position: absolute'></div>
      </div>
    </div>
  )HTML");
  EXPECT_EQ(gfx::ToEnclosingRect(
                document.Map(u"child", u"ancestor", gfx::RectF(0, 0, 10, 10))),
            gfx::Rect(1, 0, 8, 10));
}

TEST(PaintPropertiesTest, PerspectiveWithAnonymousTable) {
  const MappedDocument document(
      uR"HTML(
    <style>body { margin:0; }</style>
    <div id='ancestor' style='display: table; perspective: 100px; width: 10px;
        height: 10px;'>
      <div id='child' style='display: table-cell; width: 10px; height: 10px;
          transform: rotateY(45deg); position: absolute'></div>
    </table>
  )HTML");
  EXPECT_EQ(gfx::ToEnclosingRect(
                document.Map(u"child", u"ancestor", gfx::RectF(0, 0, 10, 10))),
            gfx::Rect(1, -1, 8, 12));
}

TEST(PaintPropertiesTest, NestedTransforms) {
  const MappedDocument document(
      uR"HTML(
    <style>
      body { margin: 0; }
      #parent {
        position: relative;
        top: 100px;
        left: 100px;
        width: 100px;
        height: 100px;
        transform: rotate(45deg);
      }
      #child {
        width: 100px;
        height: 100px;
        transform: rotate(45deg);
      }
      #grandchild {
        width: 100px;
        height: 100px;
      }
    </style>
    <div id="parent"><div id="child"><div id="grandchild"></div></div></div>
  )HTML");
  const gfx::RectF rect(0, 0, 100, 100);
  EXPECT_EQ(ToText(document.Map(u"child", u"", rect)), "100,100 100x100");
  EXPECT_EQ(ToText(document.Map(u"grandchild", u"", rect)), "100,100 100x100");
}

TEST(PaintPropertiesTest, NestedTransformsComposeAngles) {
  // Purpose: prove that nested rotations accumulate (10deg + 35deg = 45deg).
  // Using a non-square box and transform-origin: 0 0 ensures the bounding box
  // shifts and grows; if rotations were skipped we would still see 100x50 at
  // the origin.
  const MappedDocument document(
      uR"HTML(
    <style>
      body { margin: 0; }
      #parent {
        width: 100px;
        height: 50px;
        transform-origin: 0 0;
        transform: rotate(10deg);
      }
      #child {
        width: 100px;
        height: 50px;
        transform-origin: 0 0;
        transform: rotate(35deg);
      }
    </style>
    <div id="parent"><div id="child"></div></div>
  )HTML");
  EXPECT_EQ(
      ToText(document.Map(u"child", u"", gfx::RectF(0, 0, 100, 50),
                          {VisualRectFlag::kSkipAncestorAndViewportClips})),
      "-35.36,0 106.07x106.07");
}

TEST(PaintPropertiesTest, SVGTransforms) {
  const MappedDocument document(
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
  EXPECT_EQ(ToText(document.Map(u"green_box", u"", gfx::RectF(0, 0, 20, 20))),
            "10,0 20x5");
}

// What is in an outermost svg is in the units of its viewBox, wherever the svg
// is in the page.
TEST(PaintPropertiesTest, OutermostSvgAsAncestor) {
  const MappedDocument document(
      uR"HTML(
    <style>body { margin: 0; }</style>
    <div style="height: 30px"></div>
    <svg id="svg" style="display: block; margin-left: 40px" width="100"
        height="100" viewBox="0 0 50 50">
      <rect id="rect" x="10" y="5" width="20" height="10"/>
    </svg>
  )HTML");
  EXPECT_EQ(ToText(document.Map(u"rect", u"svg", gfx::RectF(10, 5, 20, 10))),
            "10,5 20x10");
  EXPECT_EQ(ToText(document.Map(u"rect", u"", gfx::RectF(10, 5, 20, 10))),
            "60,40 40x20");
  EXPECT_EQ(document.PaintOffsetOf(u"svg"), "0,0");
}

TEST(PaintPropertiesTest, FractionalSnapping) {
  const MappedDocument document(
      uR"HTML(
    <style>
      * { margin: 0; }
      #container {
        position: relative;
        transform-origin: 0 0;
        transform: scale(100);
      }
      #a {
        position: absolute;
        top: 0;
        left: 0.25px;
        width: 1px;
        height: 1px;
      }
      #b {
        position: absolute;
        top: 0;
        left: 0.75px;
        width: 1px;
        height: 1px;
      }
    </style>
    <div id="container">
      <div id="a"></div>
      <div id="b"></div>
    </div>
  )HTML");
  const gfx::RectF rect(0, 0, 1, 1);
  EXPECT_EQ(ToText(document.Map(u"a", u"", rect)), "25,0 100x100");
  EXPECT_EQ(ToText(document.Map(u"b", u"", rect)), "75,0 100x100");
}

// A box with a space of its own starts on a whole pixel, and what is left of
// its offset goes on into it only where the space is no other but moved.
TEST(PaintPropertiesTest, SubpixelAccumulation) {
  struct TestCase {
    std::u16string_view style;
    std::string_view expected;
  };
  constexpr TestCase kTestCases[] = {
      {u"", "10.296875,5.59375"},
      {u"transform: translate(100px)", "0.296875,-0.40625"},
      {u"transform: scaleX(2)", "0,-0.40625"},
      {u"transform: rotate(1deg)", "0,0"},
      {u"will-change: transform", "0,0"},
      {u"contain: paint", "0,0"},
      {u"contain: style layout", "0,0"},
      {u"contain: layout", "10.296875,5.59375"},
  };
  for (const TestCase& test_case : kTestCases) {
    SCOPED_TRACE(test_case.style);
    const MappedDocument document(base::StrCat(
        {u"<div id=box style='position: absolute; left: 10.3px; top: 5.6px;",
         test_case.style, u"'><div id=child></div></div>"}));
    EXPECT_EQ(document.PaintOffsetOf(u"box"), test_case.expected);
    EXPECT_EQ(document.PaintOffsetOf(u"child"), test_case.expected);
  }
}

}  // namespace mitto
