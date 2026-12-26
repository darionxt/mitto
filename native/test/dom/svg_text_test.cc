// Copyright 2018 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The boxes of SVG's text and what scripts read of its characters. Blink's
// cases of these and ours, whose text is in Consolas at 1024 pixels: each of
// its characters is 563 pixels wide.
//
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_inline_test.cc
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_text_test.cc
// Upstream: third_party/blink/renderer/core/layout/svg/svg_text_layout_algorithm_test.cc

#include <math.h>
#include <stdint.h>

#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/css/css_property_id.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/document.h"
#include "mitto/dom/dom_rect.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/svg_elements.h"
#include "mitto/dom/svg_geometry.h"
#include "mitto/dom/text.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_box_model_object.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/used_lengths.h"
#include "mitto/test/dom/boxed_document.h"
#include "mitto/test/unit_test.h"
#include "ui/gfx/geometry/rect_f.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// A document that is laid out in a viewport of 800px by 600px.
class SvgTextDocument : public BoxedDocument {
 public:
  explicit SvgTextDocument(std::u16string_view markup) : BoxedDocument(markup) {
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

  const LayoutObject* Object(std::u16string_view id) const {
    return ById(id).GetLayoutObject();
  }
  // The class of an element's box without "Layout", or "none".
  std::string BoxOf(std::u16string_view id) const {
    const LayoutObject* const object = Object(id);
    return object ? std::string(object->GetName()).substr(6) : "none";
  }
  SVGTextContentElement& TextOf(std::u16string_view id) const {
    return static_cast<SVGTextContentElement&>(ById(id));
  }
  // Where each character starts, such as "0,0 563,0".
  std::string StartsOf(std::u16string_view id) const {
    SVGTextContentElement& text = TextOf(id);
    bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
    std::string starts;
    const auto count = static_cast<uint32_t>(text.GetNumberOfChars());
    for (uint32_t i = 0; i < count; ++i) {
      const SVGPoint& start = *text.GetStartPositionOfChar(i, exception_state);
      base::StrAppend(&starts, {i ? " " : "", base::NumberToString(start.X()),
                                ",", base::NumberToString(start.Y())});
    }
    return starts;
  }
};

constexpr std::u16string_view kStyle =
    u"<style>body { margin: 0 } svg { display: block }"
    u"text { font: 1024px Consolas }</style>";

std::u16string InSvg(std::u16string_view markup) {
  return std::u16string(kStyle) + u"<svg id='svg' width='800' height='600'>" +
         std::u16string(markup) + u"</svg>";
}

}  // namespace

TEST(SvgTextTest, BoxesByElement) {
  const SvgTextDocument document(
      InSvg(uR"HTML(
    <text id='text'>A<tspan id='tspan'>B</tspan><a id='a'>C</a>
      <rect id='rect' width='10' height='10'/><text id='inner'>D</text>
      <tspan id='hidden' style='display: none'>E</tspan></text>
    <tspan id='stray'>F</tspan>
    <defs><text id='in_defs'>G</text></defs>
    <text id='empty'></text>
  )HTML"));
  EXPECT_EQ(document.BoxOf(u"text"), "SVGText");
  EXPECT_EQ(document.BoxOf(u"tspan"), "SVGTSpan");
  EXPECT_EQ(document.BoxOf(u"a"), "SVGInline");
  EXPECT_EQ(document.BoxOf(u"rect"), "none");
  EXPECT_EQ(document.BoxOf(u"inner"), "none");
  EXPECT_EQ(document.BoxOf(u"hidden"), "none");
  EXPECT_EQ(document.BoxOf(u"stray"), "none");
  EXPECT_EQ(document.BoxOf(u"in_defs"), "SVGText");
  EXPECT_EQ(document.BoxOf(u"empty"), "SVGText");
}

// Not one of Blink's cases: a text's box has a size, but its resolved `width`
// and `height` are the computed ones.
TEST(SvgTextTest, ComputedWidthAndHeight) {
  const SvgTextDocument document(
      InSvg(u"<text id='text' width='30%' style='width: 50%'>A</text>"
            u"<rect id='rect' width='20' height='10'/>"));
  const BoxUsedLengths text(*document.Object(u"text"));
  const BoxUsedLengths rect(*document.Object(u"rect"));
  for (const CssPropertyId property :
       {CssPropertyId::kWidth, CssPropertyId::kHeight}) {
    EXPECT_FALSE(text.LengthOf(property).has_value());
    EXPECT_FALSE(text.IsKnownGap(property));
    EXPECT_FALSE(rect.IsKnownGap(property));
  }
  EXPECT_EQ(rect.LengthOf(CssPropertyId::kWidth), 20);
  EXPECT_EQ(rect.LengthOf(CssPropertyId::kHeight), 10);
}

TEST(SvgTextTest, PlacesOfCharacters) {
  const SvgTextDocument document(
      InSvg(uR"HTML(
    <text id='plain' x='10' y='50'>ABC</text>
    <text id='lists' x='10 700' y='50' dy='0 5'>ABC</text>
    <text id='span' x='10' y='50'>A<tspan id='inner' dx='7'>BC</tspan></text>
    <text id='end' x='2000' y='50' text-anchor='end'>ABC</text>
    <text id='length' x='10' y='50' textLength='2689'>ABC</text>
    <text id='glyphs' x='10' y='50' textLength='3378'
          lengthAdjust='spacingAndGlyphs'>ABC</text>
  )HTML"));
  EXPECT_EQ(document.StartsOf(u"plain"), "10,50 573,50 1136,50");
  EXPECT_EQ(document.StartsOf(u"lists"), "10,50 700,55 1263,55");
  EXPECT_EQ(document.StartsOf(u"span"), "10,50 580,50 1143,50");
  EXPECT_EQ(document.StartsOf(u"inner"), "580,50 1143,50");
  EXPECT_EQ(document.StartsOf(u"end"), "311,50 874,50 1437,50");
  // A thousand more than the text is long, half after each of two characters.
  EXPECT_EQ(document.StartsOf(u"length"), "10,50 1073,50 2136,50");
  // Twice as long as the text is.
  EXPECT_EQ(document.StartsOf(u"glyphs"), "10,50 1136,50 2262,50");
  EXPECT_EQ(document.TextOf(u"plain").GetComputedTextLength(), 1689.f);
  EXPECT_EQ(document.TextOf(u"inner").GetComputedTextLength(), 1126.f);
}

TEST(SvgTextTest, PlacesAfterChanges) {
  const SvgTextDocument document(InSvg(
      u"<g id='g'><text id='text' x='10' y='50'>AB<tspan id='span'>C</tspan>"
      u"</text></g>"));
  EXPECT_EQ(document.StartsOf(u"text"), "10,50 573,50 1136,50");
  document.SetAttribute(u"text", u"x", u"20 30");
  EXPECT_EQ(document.StartsOf(u"text"), "20,50 30,50 593,50");
  document.SetAttribute(u"span", u"dy", u"9");
  EXPECT_EQ(document.StartsOf(u"text"), "20,50 30,50 593,59");
  document.SetAttribute(u"g", u"transform", u"scale(2)");
  EXPECT_EQ(document.StartsOf(u"text"), "20,50 30,50 593,59");
  document.SetAttribute(u"svg", u"viewBox", u"0 0 200 150");
  EXPECT_EQ(document.StartsOf(u"text"), "20,50 30,50 593,59");
  document.Remove(u"span");
  document.Layout();
  EXPECT_EQ(document.StartsOf(u"text"), "20,50 30,50");
}

TEST(SvgTextTest, AbsoluteQuads) {
  const SvgTextDocument document(
      uR"HTML(
<style>
body { margin:0; padding: 0; }
</style>
<svg xmlns="http://www.w3.org/2000/svg" width="400" height="400">
  <text id="t" font-size="16" x="7" textLength="300">Foo</text>
</svg>)HTML");
  const DOMRect& rect = *document.ById(u"t").GetBoundingClientRectForBinding();
  EXPECT_EQ(rect.X(), 7.);
  EXPECT_EQ(rect.X() + rect.Width(), 307.);
}

TEST(SvgTextTest, ObjectBoundingBox) {
  const SvgTextDocument document(
      uR"HTML(
<svg xmlns="http://www.w3.org/2000/svg" width="100%" height="100%" viewBox="0 0 480 360">
<text text-anchor="middle" x="240" y="25" font-size="16" id="t">
qqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqqq</text>
</svg>
<style>
* { scale: 4294967108 33 -0.297499; }
</style>)HTML");
  const gfx::RectF box = document.Object(u"t")->ObjectBoundingBox();
  EXPECT_FALSE(isinf(box.x()));
  EXPECT_FALSE(isinf(box.y()));
  EXPECT_FALSE(isinf(box.width()));
  EXPECT_FALSE(isinf(box.height()));
}

TEST(SvgTextTest, WillBeRemovedFromTree) {
  const SvgTextDocument document(
      uR"HTML(
<div id="to_be_skipped">
<div id="d">
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 480 360" id="svg">
<text id="t">foo</text>
</svg>
</div>
</div>)HTML");
  // The containing block of #d will be the view.
  document.SetAttribute(u"d", u"style", u"position:absolute;");
  document.Remove(u"svg");
  document.SetAttribute(u"to_be_skipped", u"style", u"transform:rotate(20deg)");
}

TEST(SvgTextTest, LocalToAncestorPoint) {
  const SvgTextDocument document(
      uR"HTML(
<style>body { margin:0; }</style>
<div style="height:3px"></div>
<svg width="200" height="100">
<text>
<tspan id="container">abc<a id="target">foo</a></tspan>
</text>
</svg>)HTML");
  const LayoutObject& target = *document.Object(u"target");
  const auto& container =
      To<LayoutBoxModelObject>(*document.Object(u"container"));
  EXPECT_FALSE(LocalToAbsolutePoint(target, PhysicalOffset()) ==
               LocalToAncestorPoint(target, PhysicalOffset(), &container));
}

// Blink's cases of texts that made it crash.
TEST(SvgTextTest, Crashes) {
  for (const std::u16string_view markup : {
           std::u16string_view(
               u"<svg><text textLength='5' lengthAdjust='spacingAndGlyphs'>"
               u"&zwj;<!---->&zwj;</text></svg>"),
           std::u16string_view(
               u"<svg width='450' height='450'><style>text { scale: "
               u"164200659412402627052690764101706730609458780205866816130527"
               u"98923953430637521913631296811416; }</style>"
               u"<text x='-10' y='14'>A</text></svg>"),
           std::u16string_view(u"<style>text { white-space: pre; }</style>"
                               u"<svg><text>a&#xC;d</text></svg>"),
           std::u16string_view(
               u"<svg><style>text::first-line { text-transform: uppercase; }"
               u"</style><text>&#xDF;</text></svg>"),
           std::u16string_view(u"<svg><text>C AxBxC<textPath textLength='100'>"
                               u"</textPath></text></svg>"),
           std::u16string_view(
               u"<svg><text><textPath><a><textPath></textPath></a></textPath>"
               u"</text></svg>"),
       }) {
    const SvgTextDocument document(markup);
    document.Layout();
  }
}

// Not one of Blink's cases: a chunk that starts after a character that
// `text-transform` made longer.
TEST(SvgTextTest, ChunksAfterLongerCharacter) {
  const SvgTextDocument document(
      InSvg(uR"HTML(
    <g style='text-transform: uppercase'>
      <text id='first' x='0 1000 2000 3000'>&#xDF;ab</text>
      <text id='second' x='0 1000 2000 3000'>a&#xDF;b</text>
      <text id='some' x='0 1000 2000'>&#xDF;ab</text>
      <text id='rtl' x='0 1000 2000 3000' direction='rtl'>&#xDF;ab</text>
    </g>
  )HTML"));
  EXPECT_EQ(document.StartsOf(u"first"), "0,0 1000,0 2000,0 3000,0");
  EXPECT_EQ(document.StartsOf(u"second"), "0,0 1000,0 2000,0 3000,0");
  EXPECT_EQ(document.StartsOf(u"some"), "0,0 1000,0 2000,0 2563,0");
  EXPECT_EQ(document.TextOf(u"rtl").GetNumberOfChars(), 4);
}

}  // namespace mitto
