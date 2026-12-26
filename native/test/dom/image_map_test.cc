// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Which area of an image's map a hit test finds, for the shapes and
// coordinates of web-platform-tests' html/semantics/embedded-content/
// the-area-element/area-coords.html, area-processing.html and area-shape.html.

#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/layout/hit_test_location.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/paint_layer.h"
#include "mitto/test/dom/boxed_document.h"
#include "mitto/test/unit_test.h"
#include "ui/gfx/geometry/point_f.h"

namespace mitto {

namespace {

struct Point {
  float x;
  float y;
};

// The ID of the element that a point of the viewport hits.
std::string HitTest(const BoxedDocument& document, Point point) {
  // Lays the document out.
  document.Place(u"i");
  const HitTestLocation location(gfx::PointF(point.x, point.y));
  HitTestResult result(
      HitTestRequest(HitTestRequest::kReadOnly | HitTestRequest::kActive),
      location);
  HitTestView(document.View(), location, result);
  const Element* const element = result.InnerElement();
  const std::u16string* const id =
      element ? element->FindAttribute(u"id") : nullptr;
  return id ? base::UTF16ToUTF8(*id) : "none";
}

constexpr char16_t kStyle[] =
    u"<!DOCTYPE html><style>body { margin: 0 } img { display: block; width: "
    u"300px; height: 300px }</style>";

TEST(ImageMapTest, Shapes) {
  static constexpr Point kAll[] = {{1, 1}, {299, 299}, {21, 41}, {101, 101}};
  static constexpr struct {
    std::u16string_view attributes;
    // Of the points (3, 3), (9, 9), (1, 3), (11, 9), (20, 31), (20, 49),
    // (12, 32), (101, 101), (119, 101), (118, 118), (150, 51) and (150, 125),
    // `a` for each that hits the area.
    std::string_view hits;
  } kCases[] = {
      {u"coords='2,2,10,10'", "aa.........."},
      {u"coords='2;2 10\t10'", "aa.........."},
      // The corners in another order.
      {u"coords='10,10,2,2'", "aa.........."},
      {u"shape=foobar coords='2,2,10,10'", "aa.........."},
      // Letters end a number, and are no separators.
      {u"coords='2a2b20c20,2,10,10'", "aa.........."},
      {u"coords='2:2:20:20,2,10,10'", "aa.........."},
      {u"coords=\"='2,2,10,10' \"", "aa.........."},
      {u"coords='2%,2in,1e1,10.0'", "aa.........."},
      {u"coords='\u201c2,2,10,10'", "aa.........."},
      {u"coords=',,2;,;2,;,10 \t\r\n10;;'", "aa.........."},
      // Too few.
      {u"coords='2,2,10,'", "............"},
      {u"coords='2\u000b2\u000b10\u000b10'", "............"},
      {u"coords='2\u20002\u200010\u200010'", "............"},
      {u"", "............"},
      {u"shape=circle coords='20,40,10'", "....aa......"},
      {u"shape=circ coords='20,40,10,5'", "....aa......"},
      {u"shape=circle coords='20,40'", "............"},
      {u"shape=circle coords='20,40,0'", "............"},
      {u"shape=circle coords='20,40,-10'", "............"},
      {u"shape=poly coords='100,100,120,100,100,120'", ".......aa..."},
      // One too many.
      {u"shape=POLYGON coords='100,100,120,100,100,120,300,'", ".......aa..."},
      {u"shape=poly coords='100,100,120,100'", "............"},
      // A star, whose middle is not in it.
      {u"shape=poly coords='100,100,200,100,100,200,150,50,200,200'",
       ".......aaaa."},
      {u"shape=default", "aaaaaaaaaaaa"},
      {u"shape=default coords='2,2,10,10'", "aaaaaaaaaaaa"},
  };
  static constexpr Point kPoints[] = {{3, 3},   {9, 9},     {1, 3},
                                      {11, 9},  {20, 31},   {20, 49},
                                      {12, 32}, {101, 101}, {119, 101},
                                      {118, 118}, {150, 51}, {150, 125}};
  for (const auto& test : kCases) {
    SCOPED_TRACE(base::UTF16ToUTF8(test.attributes));
    const BoxedDocument document(
        base::StrCat({kStyle, u"<img id=i usemap=#x><map name=x><area id=a ",
                      test.attributes, u"></map>"}));
    std::string hits;
    for (const Point point : kPoints) {
      const std::string hit = HitTest(document, point);
      hits += hit == "a" ? "a" : hit == "i" ? "." : "?";
    }
    EXPECT_EQ(hits, test.hits);
  }
  for (const Point point : kAll) {
    const BoxedDocument document(base::StrCat(
        {kStyle, u"<img id=i usemap=#x><map name=x></map>"}));
    EXPECT_EQ(HitTest(document, point), "i");
  }
}

TEST(ImageMapTest, OrderOfAreas) {
  const BoxedDocument document(base::StrCat(
      {kStyle, u"<img id=i usemap=#x><map name=x><area id=d shape=default>"
               u"<p><area id=a coords='0,0,20,20'></p>"
               u"<area id=b coords='0,0,40,40'>"
               u"<area id=e shape=default></map>"}));
  EXPECT_EQ(HitTest(document, {10, 10}), "a");
  EXPECT_EQ(HitTest(document, {30, 30}), "b");
  // A second default area is one like the others, and the first one the last
  // resort.
  EXPECT_EQ(HitTest(document, {50, 50}), "e");
}

TEST(ImageMapTest, Names) {
  static constexpr struct {
    std::u16string_view use_map;
    std::string_view hit;
  } kCases[] = {
      {u"#one", "a1"},
      // What precedes the first '#' doesn't count.
      {u"page.html#one", "a1"},
      {u"one", "i"},
      {u"#", "i"},
      {u"", "i"},
      {u"#ONE", "i"},
      {u"#two", "a2"},
      // By the ID, and by the first of a name in the tree.
      {u"#three", "a3"},
      {u"#same", "a3"},
      // A map whose name starts with '#' has it without that.
      {u"#hash", "a5"},
      {u"##hash", "i"},
  };
  for (const auto& test : kCases) {
    SCOPED_TRACE(base::UTF16ToUTF8(test.use_map));
    const BoxedDocument document(base::StrCat(
        {kStyle, u"<img id=i usemap='", test.use_map,
         u"'><map name=one><area id=a1 shape=default></map>"
         u"<map name=two><area id=a2 shape=default></map>"
         u"<map name=same id=three><area id=a3 shape=default></map>"
         u"<map name=same><area id=a4 shape=default></map>"
         u"<map name='#hash'><area id=a5 shape=default></map>"}));
    EXPECT_EQ(HitTest(document, {10, 10}), test.hit);
  }
}

TEST(ImageMapTest, ZoomAndBorder) {
  const BoxedDocument document(base::StrCat(
      {kStyle,
       u"<img id=i usemap=#x><map name=x><area id=a coords='2,2,10,10'>"
       u"</map>"}));
  document.SetStyle(u"i", u"zoom: 2");
  EXPECT_EQ(HitTest(document, {3, 3}), "i");
  EXPECT_EQ(HitTest(document, {5, 5}), "a");
  EXPECT_EQ(HitTest(document, {19, 19}), "a");
  EXPECT_EQ(HitTest(document, {21, 21}), "i");
  // The coordinates go from the corner of the border box.
  document.SetStyle(u"i", u"border: 5px solid; margin: 10px");
  EXPECT_EQ(HitTest(document, {13, 13}), "a");
  EXPECT_EQ(HitTest(document, {19, 19}), "a");
  EXPECT_EQ(HitTest(document, {21, 21}), "i");
}

}  // namespace

}  // namespace mitto
