// Copyright 2015 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The boxes of SVG's elements and what scripts read of them: which element has
// which, the sizes of an svg in a page, bounding boxes, CTMs and the lengths of
// shapes. Blink's cases of these and ours.
//
// Upstream: third_party/blink/renderer/core/layout/layout_object_test.cc
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_root_test.cc
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_shape_test.cc

#include <optional>
#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/document.h"
#include "mitto/dom/dom_rect.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/svg_elements.h"
#include "mitto/dom/svg_geometry.h"
#include "mitto/dom/svg_image_element.h"
#include "mitto/dom/svg_length.h"
#include "mitto/dom/svg_transforms.h"
#include "mitto/dom/text.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/test/dom/boxed_document.h"
#include "mitto/test/unit_test.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect_f.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// A document that is laid out in a viewport of 800px by 600px.
class SvgDocument : public BoxedDocument {
 public:
  explicit SvgDocument(std::u16string_view markup) : BoxedDocument(markup) {
    Layout();
  }

  void Layout() const {
    GetBoxTree().Update();
    GetBoxTree().Layout(PhysicalSize(LayoutUnit(800), LayoutUnit(600)));
  }

  void SetAttribute(std::u16string_view id,
                    std::u16string_view name,
                    std::u16string_view value) const {
    ById(id).SetAttributeWithoutValidation(name, std::u16string(value));
    Layout();
  }

  const LayoutObject& Object(std::u16string_view id) const {
    return *ById(id).GetLayoutObject();
  }
  SVGGraphicsElement& Graphics(std::u16string_view id) const {
    return static_cast<SVGGraphicsElement&>(ById(id));
  }
  SVGGeometryElement& Geometry(std::u16string_view id) const {
    return static_cast<SVGGeometryElement&>(ById(id));
  }

  // The class of an element's box without "Layout", or "none".
  std::string BoxOf(std::u16string_view id) const {
    const LayoutObject* const object = ById(id).GetLayoutObject();
    return object ? std::string(object->GetName()).substr(6) : "none";
  }
  std::string SizeOf(std::u16string_view id) const {
    const PhysicalSize size = To<LayoutBox>(Object(id)).StitchedSize();
    return base::StrCat({base::NumberToString(size.width.ToDouble()), "x",
                         base::NumberToString(size.height.ToDouble())});
  }
  std::string BBoxOf(std::u16string_view id) const {
    const SVGRect& rect = *Graphics(id).GetBBoxFromJavascript();
    return gfx::RectF(rect.X(), rect.Y(), rect.Width(), rect.Height())
        .ToString();
  }
  std::string ClientRectOf(std::u16string_view id) const {
    const DOMRect& rect = *ById(id).GetBoundingClientRectForBinding();
    return gfx::RectF(rect.X(), rect.Y(), rect.Width(), rect.Height())
        .ToString();
  }
};

std::string ToText(const SVGMatrix& matrix) {
  std::string text;
  for (const double value : {matrix.A(), matrix.B(), matrix.C(), matrix.D(),
                             matrix.E(), matrix.F()}) {
    base::StrAppend(&text,
                    {text.empty() ? "" : " ", base::NumberToString(value)});
  }
  return text;
}

// VisualRectInDocument().
std::string VisualRectInDocument(const LayoutObject& object) {
  PhysicalRect rect =
      PhysicalRect::EnclosingRect(object.DecoratedBoundingBox());
  MapToVisualRectInAncestorSpace(object, nullptr, rect);
  return gfx::RectF(rect).ToString();
}

}  // namespace

TEST(SvgBoxesTest, BoxesByElement) {
  const SvgDocument document(
      uR"HTML(<!doctype html>
    <svg id='root'>
      <a id='a'></a>
      <circle id='circle'/>
      <defs id='defs'>
        <rect id='in_defs'/>
        <linearGradient id='gradient'><stop id='stop'/></linearGradient>
        <filter id='filter'><feFlood id='flood'/></filter>
        <marker id='marker' style='display: none'/>
      </defs>
      <ellipse id='ellipse'/>
      <feFlood id='lone_flood'/>
      <g id='g'>
        text
        <title id='title'></title>
        <unknown id='unknown'><rect id='in_unknown'/></unknown>
      </g>
      <g id='hidden_g' style='display: none'><rect id='in_hidden_g'/></g>
      <line id='line'/>
      <path id='path'/>
      <polygon id='polygon'/>
      <polyline id='polyline'/>
      <rect id='rect'/>
      <rect id='hidden_rect' style='display: none'/>
      <svg id='inner'></svg>
      <symbol id='symbol'></symbol>
    </svg>
  )HTML");

  EXPECT_EQ(document.BoxOf(u"root"), "SVGRoot");
  EXPECT_EQ(document.BoxOf(u"a"), "SVGTransformableContainer");
  EXPECT_EQ(document.BoxOf(u"circle"), "SVGEllipse");
  EXPECT_EQ(document.BoxOf(u"defs"), "SVGHiddenContainer");
  EXPECT_EQ(document.BoxOf(u"in_defs"), "SVGRect");
  EXPECT_EQ(document.BoxOf(u"gradient"), "SVGHiddenContainer");
  EXPECT_EQ(document.BoxOf(u"stop"), "none");
  EXPECT_EQ(document.BoxOf(u"filter"), "SVGHiddenContainer");
  EXPECT_EQ(document.BoxOf(u"flood"), "SVGHiddenContainer");
  EXPECT_EQ(document.BoxOf(u"marker"), "SVGHiddenContainer");
  EXPECT_EQ(document.BoxOf(u"ellipse"), "SVGEllipse");
  EXPECT_EQ(document.BoxOf(u"lone_flood"), "none");
  EXPECT_EQ(document.BoxOf(u"g"), "SVGTransformableContainer");
  EXPECT_EQ(document.BoxOf(u"title"), "none");
  EXPECT_EQ(document.BoxOf(u"unknown"), "none");
  EXPECT_EQ(document.BoxOf(u"in_unknown"), "none");
  EXPECT_EQ(document.BoxOf(u"hidden_g"), "SVGHiddenContainer");
  EXPECT_EQ(document.BoxOf(u"in_hidden_g"), "SVGRect");
  EXPECT_EQ(document.BoxOf(u"line"), "SVGPath");
  EXPECT_EQ(document.BoxOf(u"path"), "SVGPath");
  EXPECT_EQ(document.BoxOf(u"polygon"), "SVGPath");
  EXPECT_EQ(document.BoxOf(u"polyline"), "SVGPath");
  EXPECT_EQ(document.BoxOf(u"rect"), "SVGRect");
  EXPECT_EQ(document.BoxOf(u"hidden_rect"), "none");
  EXPECT_EQ(document.BoxOf(u"inner"), "SVGViewportContainer");
  EXPECT_EQ(document.BoxOf(u"symbol"), "SVGHiddenContainer");
}

// The parser takes a div out of an svg, which a script can put into one.
TEST(SvgBoxesTest, HtmlInSvgHasNoBox) {
  const SvgDocument document(u"<svg><g id='g'></g></svg><div id='div'></div>");
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  document.ById(u"g").AppendChild(&document.ById(u"div"), exception_state);
  document.Layout();
  EXPECT_EQ(document.BoxOf(u"g"), "SVGTransformableContainer");
  EXPECT_EQ(document.BoxOf(u"div"), "none");
}

// An <svg> in an element of HTML that has no box of its own is an outermost
// one, which nothing of SVG takes as a child, a <switch> no more than a <g>.
TEST(SvgBoxesTest, OutermostSvgInSvgHasNoBox) {
  for (const std::u16string_view parent : {u"g", u"switch"}) {
    const SvgDocument document(
        u"<svg><" + std::u16string(parent) + u" id='parent'></" +
        std::u16string(parent) +
        u"></svg><div id='div' style='display: contents'><svg id='svg'></svg>"
        u"</div>");
    document.Layout();
    EXPECT_EQ(document.BoxOf(u"svg"), "SVGRoot");
    bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
    document.ById(u"parent").AppendChild(&document.ById(u"div"),
                                         exception_state);
    document.Layout();
    EXPECT_EQ(document.BoxOf(u"parent"), "SVGTransformableContainer");
    EXPECT_EQ(document.BoxOf(u"svg"), "none");
  }
}

// A sheet of symbols, as pages have for their icons: neither it nor anything in
// it has a box, a <g> and a <marker> included, which have one elsewhere.
TEST(SvgBoxesTest, SheetThatIsNotDisplayed) {
  const SvgDocument document(
      uR"HTML(<!doctype html>
    <svg id='sheet' style='display: none'>
      <defs id='defs'><marker id='marker'/></defs>
      <symbol id='symbol' viewBox='0 0 24 24'><path id='path' d='M0 0h9'/></symbol>
      <g id='g'><rect id='rect' width='10' height='10'/></g>
      <svg id='inner'></svg>
    </svg>
  )HTML");
  for (const std::u16string_view id : {u"sheet", u"defs", u"marker", u"symbol",
                                       u"path", u"g", u"rect", u"inner"}) {
    EXPECT_EQ(document.BoxOf(id), "none");
  }
}

TEST(SvgBoxesTest, DisplayContentsSVGGElementInHTML) {
  const SvgDocument document(
      uR"HTML(
    <style>*|g { display:contents}</style>
    <span id=span></span>
  )HTML");

  Element* const svg_element =
      (*document).CreateElement(html_names::kSvgNamespace, std::nullopt, u"g");
  Text* const text = (*document).CreateTextNode(u"text");
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  svg_element->AppendChild(text, exception_state);
  document.ById(u"span").AppendChild(svg_element, exception_state);

  document.Layout();

  ASSERT_FALSE(svg_element->GetLayoutObject());
  ASSERT_FALSE(text->GetLayoutObject());
}

TEST(SvgBoxesTest, ConditionalAttributes) {
  const SvgDocument document(
      uR"HTML(<!doctype html>
    <svg>
      <rect id='rect' width='10' height='10'/>
      <switch id='switch'>
        <rect id='first' requiredExtensions='x' width='10' height='10'/>
        <rect id='second' width='20' height='20'/>
        <rect id='third' width='30' height='30'/>
      </switch>
    </svg>
  )HTML");
  EXPECT_EQ(document.BoxOf(u"first"), "none");
  EXPECT_EQ(document.BoxOf(u"second"), "SVGRect");
  EXPECT_EQ(document.BoxOf(u"third"), "none");
  EXPECT_EQ(document.BBoxOf(u"switch"), "0,0 20x20");

  document.SetAttribute(u"rect", u"requiredExtensions", u"x");
  EXPECT_EQ(document.BoxOf(u"rect"), "none");
  document.SetAttribute(u"rect", u"requiredExtensions",
                        u"http://www.w3.org/1999/xhtml");
  EXPECT_EQ(document.BoxOf(u"rect"), "SVGRect");

  // It has no style to make a box with, until something else gives it one.
  document.SetAttribute(u"first", u"requiredExtensions",
                        u"http://www.w3.org/1999/xhtml");
  EXPECT_EQ(document.BoxOf(u"first"), "none");
  EXPECT_EQ(document.BoxOf(u"second"), "SVGRect");
}

TEST(SvgBoxesTest, SizesOfIcons) {
  const SvgDocument document(
      uR"HTML(<!doctype html>
    <style>body { margin: 0 } #em { font-size: 20px }</style>
    <svg id='none'></svg>
    <svg id='attributes' width='24' height='16'></svg>
    <svg id='css' width='24' height='16'
         style='width: 40px; height: 30px'></svg>
    <div style='width: 200px'>
      <svg id='view_box' viewBox='0 0 24 12'></svg>
    </div>
    <svg id='width_alone' viewBox='0 0 24 12' width='48'></svg>
    <svg id='css_height_alone' viewBox='0 0 24 12' style='height: 30px'></svg>
    <svg id='em' viewBox='0 0 24 24' width='1em' height='1em'></svg>
    <svg id='bordered' width='24' height='16'
         style='border: 1px solid; padding: 2px'></svg>
    <div style='width: 100px; height: 80px'>
      <svg id='percent' width='50%' height='50%'></svg>
    </div>
  )HTML");
  EXPECT_EQ(document.SizeOf(u"none"), "300x150");
  EXPECT_EQ(document.SizeOf(u"attributes"), "24x16");
  EXPECT_EQ(document.SizeOf(u"css"), "40x30");
  EXPECT_EQ(document.SizeOf(u"view_box"), "200x100");
  EXPECT_EQ(document.SizeOf(u"width_alone"), "48x24");
  EXPECT_EQ(document.SizeOf(u"css_height_alone"), "60x30");
  EXPECT_EQ(document.SizeOf(u"em"), "20x20");
  EXPECT_EQ(document.SizeOf(u"bordered"), "30x22");
  EXPECT_EQ(document.SizeOf(u"percent"), "50x40");

  document.SetAttribute(u"width_alone", u"viewBox", u"0 0 10 10");
  EXPECT_EQ(document.SizeOf(u"width_alone"), "48x48");
  document.SetAttribute(u"attributes", u"width", u"32");
  EXPECT_EQ(document.SizeOf(u"attributes"), "32x16");
}

TEST(SvgBoxesTest, BoundingBoxes) {
  const SvgDocument document(
      uR"HTML(<!doctype html>
    <svg>
      <g id='g'>
        <rect id='rect' x='10' y='20' width='30' height='40'
              transform='translate(5 5)' stroke='red' stroke-width='10'/>
        <circle id='circle' cx='100' cy='50' r='10'/>
        <rect id='empty' x='500' y='500'/>
      </g>
      <line id='line' x1='1' y1='2' x2='11' y2='2'/>
      <polygon id='polygon' points='0,0 10,0 5,20'/>
      <path id='path' d='M10 10h20v5z'/>
    </svg>
  )HTML");
  EXPECT_EQ(document.BBoxOf(u"rect"), "10,20 30x40");
  EXPECT_EQ(document.BBoxOf(u"circle"), "90,40 20x20");
  EXPECT_EQ(document.BBoxOf(u"line"), "1,2 10x0");
  EXPECT_EQ(document.BBoxOf(u"polygon"), "0,0 10x20");
  EXPECT_EQ(document.BBoxOf(u"path"), "10,10 20x5");
  // From 15 to 110, and from 25 to 65: the rect without a size is not in it.
  EXPECT_EQ(document.BBoxOf(u"g"), "15,25 95x40");

  document.SetAttribute(u"circle", u"r", u"20");
  EXPECT_EQ(document.BBoxOf(u"g"), "15,25 105x45");
  document.SetAttribute(u"rect", u"transform", u"");
  EXPECT_EQ(document.BBoxOf(u"g"), "10,20 110x50");
}

TEST(SvgBoxesTest, StrokeBoundingBoxOnEmptyShape) {
  const SvgDocument document(
      uR"HTML(
    <svg>
      <circle id="target" stroke="white" stroke-width="100"/>
    </svg>
  )HTML");

  EXPECT_EQ(document.Object(u"target").StrokeBoundingBox().ToString(),
            "0,0 0x0");
}

TEST(SvgBoxesTest, LengthsOfTheViewport) {
  const SvgDocument document(
      uR"HTML(<!doctype html>
    <svg id='svg' width='200' height='100'>
      <rect id='rect' x='10%' y='10%' width='50%' height='50%'/>
      <svg x='10' y='10' width='40' height='40' viewBox='0 0 20 20'>
        <rect id='inner' width='50%' height='100%'/>
      </svg>
    </svg>
  )HTML");
  EXPECT_EQ(document.BBoxOf(u"rect"), "20,10 100x50");
  EXPECT_EQ(document.BBoxOf(u"inner"), "0,0 10x20");

  document.SetAttribute(u"svg", u"width", u"400");
  EXPECT_EQ(document.BBoxOf(u"rect"), "40,10 200x50");
  EXPECT_EQ(document.BBoxOf(u"inner"), "0,0 10x20");
}

TEST(SvgBoxesTest, LengthsOfElementsWithoutBox) {
  // These have a box in Chrome, and lengths as every element with one.
  const SvgDocument document(
      uR"HTML(<!doctype html>
    <svg width='200' height='100' style='font-size:10px'>
      <image id='image' x='10%' y='2em' width='calc(10% + 5px)' height='50%'
        style='font-size:20px'/>
      <svg width='40' height='40' viewBox='0 0 20 10'>
        <image id='in-nested' x='10%' y='1em' width='50%' height='50%'/>
      </svg>
      <g style='display:contents'>
        <image id='in-contents' x='10%' y='1em' width='50%' height='50%'/>
      </g>
      <image id='hidden' x='10%' y='1em' width='50%' height='50%'
        style='display:none; font-size:20px'/>
    </svg>
  )HTML");
  const auto lengths_of = [&document](std::u16string_view id) {
    auto& image = static_cast<SVGImageElement&>(document.ById(id));
    return gfx::RectF(image.X()->UserUnits(), image.Y()->UserUnits(),
                      image.Width()->UserUnits(), image.Height()->UserUnits())
        .ToString();
  };
  EXPECT_EQ(lengths_of(u"image"), "20,40 25x50");
  EXPECT_EQ(lengths_of(u"in-nested"), "2,10 10x5");
  EXPECT_EQ(lengths_of(u"in-contents"), "20,10 100x50");
  // One in `display: none` has no viewport, and the font of the box around it.
  EXPECT_EQ(lengths_of(u"hidden"), "0,10 0x0");
}

TEST(SvgBoxesTest, ClientRects) {
  const SvgDocument document(
      uR"HTML(<!doctype html>
    <style>body { margin: 0 } svg { display: block }</style>
    <svg id='svg' width='100' height='50' viewBox='0 0 50 50'
         style='padding: 5px'>
      <defs><rect id='in_defs' width='10' height='10'/></defs>
      <g id='g' transform='translate(10 10)'>
        <rect id='rect' width='10' height='20' stroke='red' stroke-width='4'/>
      </g>
      <g id='hidden_g' style='display: none'>
        <rect id='in_hidden_g' width='10' height='10'/>
      </g>
    </svg>
  )HTML");
  // The viewBox stands in the middle, 25 pixels from the left, and a stroke
  // does not count.
  EXPECT_EQ(document.ClientRectOf(u"rect"), "40,15 10x20");
  EXPECT_EQ(document.ClientRectOf(u"g"), "40,15 10x20");
  EXPECT_EQ(document.ClientRectOf(u"svg"), "0,0 110x60");
  EXPECT_EQ(document.ClientRectOf(u"in_defs"), "0,0 0x0");
  EXPECT_EQ(document.ClientRectOf(u"in_hidden_g"), "0,0 0x0");
}

TEST(SvgBoxesTest, CTMs) {
  const SvgDocument document(
      uR"HTML(<!doctype html>
    <style>body { margin: 0 } svg { display: block }</style>
    <svg id='svg' width='100' height='100' viewBox='0 0 50 50'
         style='padding: 5px'>
      <g transform='translate(10 20)'>
        <rect id='rect' transform='scale(2)' width='10' height='10'/>
        <svg id='inner' x='4' y='4' width='20' height='20' viewBox='0 0 10 10'>
          <rect id='in_inner' transform='translate(1 1)'/>
        </svg>
      </g>
    </svg>
  )HTML");
  EXPECT_EQ(ToText(*document.Graphics(u"svg").GetCTM()), "2 0 0 2 0 0");
  EXPECT_EQ(ToText(*document.Graphics(u"rect").GetCTM()), "4 0 0 4 20 40");
  EXPECT_EQ(ToText(*document.Graphics(u"in_inner").GetCTM()), "2 0 0 2 6 6");
  EXPECT_EQ(ToText(*document.Graphics(u"rect").GetScreenCTM()),
            "4 0 0 4 25 45");
  // 5 + 2 * (10 + 4 + 2 * 1) and 5 + 2 * (20 + 4 + 2 * 1).
  EXPECT_EQ(ToText(*document.Graphics(u"in_inner").GetScreenCTM()),
            "4 0 0 4 37 57");
}

TEST(SvgBoxesTest, LengthsAlongShapes) {
  const SvgDocument document(
      uR"HTML(<!doctype html>
    <svg>
      <line id='line' x1='1' y1='1' x2='4' y2='5'/>
      <rect id='rect' width='10' height='20'/>
      <path id='path' d='M0 0h10v10'/>
      <path id='no_path'/>
    </svg>
  )HTML");
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  EXPECT_EQ(document.Geometry(u"line").GetTotalLength(exception_state), 5.f);
  EXPECT_EQ(document.Geometry(u"rect").GetTotalLength(exception_state), 60.f);
  EXPECT_EQ(document.Geometry(u"path").GetTotalLength(exception_state), 20.f);
  const SVGPoint& point =
      *document.Geometry(u"path").GetPointAtLength(15, exception_state);
  EXPECT_EQ(gfx::PointF(point.X(), point.Y()).ToString(), "10,5");
  EXPECT_EQ(document.Geometry(u"no_path").GetTotalLength(exception_state), 0.f);
}

TEST(SvgBoxesTest, VisualRectMappingWithoutViewportClipWithBorder) {
  const SvgDocument document(
      uR"HTML(
    <style>body { margin: 0 }</style>
    <svg id='root' style='border: 10px solid red; width: 200px; height:
    100px; overflow: visible' viewBox='0 0 200 100'>
       <rect id='rect' x='80' y='80' width='100' height='100'/>
    </svg>
  )HTML");

  // (80, 80, 100, 100) added by root's content rect offset from border rect,
  // not clipped.
  EXPECT_EQ(VisualRectInDocument(document.Object(u"rect")), "90,90 100x100");
}

TEST(SvgBoxesTest, VisualRectMappingWithViewportClipAndBorder) {
  const SvgDocument document(
      uR"HTML(
    <style>body { margin: 0 }</style>
    <svg id='root' style='border: 10px solid red; width: 200px; height:
    100px; overflow: hidden' viewBox='0 0 200 100'>
       <rect id='rect' x='80' y='80' width='100' height='100'/>
    </svg>
  )HTML");

  EXPECT_EQ(VisualRectInDocument(document.Object(u"rect")), "90,90 100x20");
}

}  // namespace mitto
