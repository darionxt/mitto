// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Where a caret is drawn. No font matters to what is tested of the places in
// text, and the lines of images are as high as those.
//
// Upstream: third_party/blink/renderer/core/editing/local_caret_rect_test.cc

#include "mitto/dom/local_caret_rect.h"

#include <stdint.h>

#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/layout_object.h"
#include "mitto/test/dom/editing_document.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

constexpr auto kUpstream = TextAffinity::kUpstream;
constexpr auto kDownstream = TextAffinity::kDownstream;

LocalCaretRect CaretRectAt(const Position& position,
                           TextAffinity affinity = kDownstream) {
  return LocalCaretRectOfPosition(
      PositionInFlatTreeWithAffinity(ToPositionInFlatTree(position), affinity));
}

// The node that the caret is in the coordinates of, and its rect as
// "left, top, width, height".
std::string Caret(const Position& position,
                  TextAffinity affinity = kDownstream) {
  const LocalCaretRect caret = CaretRectAt(position, affinity);
  if (!caret.layout_object) {
    return "none";
  }
  return base::StrCat(
      {Dump(caret.layout_object->GetNode()), " ", caret.rect.X().ToString(),
       ", ", caret.rect.Y().ToString(), ", ", caret.rect.Width().ToString(),
       ", ", caret.rect.Height().ToString()});
}

// "left, width" of a caret at `offset` in the first child of `t`, or in `t`
// where that has none.
std::string InlineCaret(std::u16string_view body, uint32_t offset) {
  const EditingDocument document(body);
  const Node& t = document.ById(u"t");
  const LocalCaretRect caret =
      CaretRectAt(Position(t.FirstChild() ? *t.FirstChild() : t, offset));
  EXPECT_TRUE(caret.rect.Height() > LayoutUnit());
  return base::StrCat({base::NumberToString(caret.rect.X().ToFloat()), ", ",
                       base::NumberToString(caret.rect.Width().ToFloat())});
}

TEST(LocalCaretRectTest, None) {
  const EditingDocument document(u"<p id=t style='display: none'>a</p>");
  EXPECT_TRUE(CaretRectAt(Position()).IsEmpty());
  EXPECT_TRUE(CaretRectAt(Position(document.ChildOf(u"t"), 0)).IsEmpty());
}

// A caret stays in the block that its line is in.
TEST(LocalCaretRectTest, Text) {
  EXPECT_EQ(InlineCaret(u"<p id=t style='width: 99.6px'>aa</p>", 0), "0, 1");
  EXPECT_EQ(InlineCaret(u"<p id=t style='width: 99.6px; text-align: right'>"
                        u"aa</p>",
                        2),
            "98, 1");
  EXPECT_EQ(InlineCaret(u"<bdo id=t dir=rtl style='display: block; "
                        u"width: 100px'>aa</bdo>",
                        0),
            "99, 1");
  EXPECT_EQ(InlineCaret(u"<bdo id=t dir=rtl style='display: block; width: "
                        u"100px; text-align: left'>aa</bdo>",
                        2),
            "0, 1");
}

TEST(LocalCaretRectTest, SoftLineWrap) {
  const EditingDocument document(
      u"<div id=t style='width: 0; word-break: break-all; line-height: 20px'>"
      u"ab</div>");
  const Node& text = document.ChildOf(u"t");
  const PhysicalRect upstream = CaretRectAt(Position(text, 1), kUpstream).rect;
  const PhysicalRect downstream = CaretRectAt(Position(text, 1)).rect;
  EXPECT_EQ(downstream.X(), LayoutUnit());
  EXPECT_TRUE(upstream.X() > downstream.X());
  EXPECT_EQ(upstream.Y() + LayoutUnit(20), downstream.Y());
}

// Box-anchored LocalCaretRect is local to the box itself, instead of its
// containing block.
TEST(LocalCaretRectTest, Images) {
  constexpr std::u16string_view kImages =
      u"<img id=one><img id=two style='height: 20px'>";
  constexpr std::u16string_view kStyle =
      u"<style>img {width: 10px; height: 10px; vertical-align: top}</style>";
  {
    const EditingDocument document(
        base::StrCat({kStyle, u"<div>", kImages, u"</div>"}));
    const Element& one = document.ById(u"one");
    const Element& two = document.ById(u"two");
    EXPECT_EQ(Caret(Position::BeforeNode(one)), "IMG id=\"one\" 0, 0, 1, 20");
    EXPECT_EQ(Caret(Position::AfterNode(two)), "IMG id=\"two\" 9, 0, 1, 20");
  }
  {
    const EditingDocument document(base::StrCat(
        {kStyle, u"<bdo dir=rtl style='display: block'>", kImages, u"</bdo>"}));
    const Element& one = document.ById(u"one");
    const Element& two = document.ById(u"two");
    EXPECT_EQ(Caret(Position::BeforeNode(one)), "IMG id=\"one\" 9, 0, 1, 20");
    EXPECT_EQ(Caret(Position::AfterNode(two)), "IMG id=\"two\" 0, 0, 1, 20");
  }
  {
    const EditingDocument document(base::StrCat(
        {kStyle,
         u"<div style='writing-mode: vertical-rl; line-height: 10px'>"
         u"<img id=one></div>"}));
    const Element& one = document.ById(u"one");
    EXPECT_EQ(Caret(Position::BeforeNode(one)), "IMG id=\"one\" 0, 0, 10, 1");
    EXPECT_EQ(Caret(Position::AfterNode(one)), "IMG id=\"one\" 0, 9, 10, 1");
  }
}

// In a block without lines the caret is where the text would start.
TEST(LocalCaretRectTest, EmptyBlock) {
  const auto caret = [](std::u16string_view style, std::u16string_view dir) {
    return InlineCaret(base::StrCat({u"<div id=t dir=", dir,
                                     u" style='width: 100px; padding: 5px; ",
                                     style, u"'></div>"}),
                       0);
  };
  EXPECT_EQ(caret(u"", u"ltr"), "5, 1");
  EXPECT_EQ(caret(u"text-indent: 20px", u"ltr"), "25, 1");
  EXPECT_EQ(caret(u"text-align: center", u"ltr"), "55, 1");
  EXPECT_EQ(caret(u"text-align: right", u"ltr"), "104, 1");
  EXPECT_EQ(caret(u"text-align: end", u"rtl"), "5, 1");
  EXPECT_EQ(caret(u"", u"rtl"), "104, 1");
  EXPECT_EQ(caret(u"text-indent: 20px", u"rtl"), "84, 1");
}

}  // namespace

}  // namespace mitto
