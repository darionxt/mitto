// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Where a caret stands beside a line break. The lines break wherever they can,
// so no font matters.
//
// Upstream: third_party/blink/renderer/core/editing/visible_position_test.cc

#include "mitto/dom/visible_position.h"

#include <stdint.h>

#include <string>
#include <string_view>

#include "base/strings/string_number_conversions.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/position_units.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/visible_selection.h"
#include "mitto/test/dom/editing_document.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

constexpr auto kUpstream = TextAffinity::kUpstream;
constexpr auto kDownstream = TextAffinity::kDownstream;

std::string Visible(const Position& position,
                    TextAffinity affinity = kDownstream) {
  const PositionWithAffinity visible_position =
      CreateVisiblePosition(position, affinity);
  std::string result = Dump(visible_position.GetPosition());
  if (visible_position.Affinity() == kUpstream) {
    result += ", upstream";
  }
  return result;
}

TEST(VisiblePositionTest, Null) {
  EXPECT_TRUE(CreateVisiblePosition(Position()).IsNull());
  EXPECT_TRUE(CreateVisiblePosition(PositionInFlatTree(), kUpstream).IsNull());
}

TEST(VisiblePositionTest, EmptyEditable) {
  const EditingDocument document(u"<div id=target contenteditable></div>");
  const Element& target = document.ById(u"target");
  const std::string expected = Dump(Position(target, 0));
  EXPECT_EQ(Visible(Position(target, 0)), expected);
  EXPECT_EQ(Visible(Position::FirstPositionInNode(target)), expected);
  EXPECT_EQ(Visible(Position::LastPositionInNode(target)), expected);
}

TEST(VisiblePositionTest, PlaceholderBR) {
  const EditingDocument document(u"<div id=target> <br id=br> </div>");
  const Element& target = document.ById(u"target");
  const Element& br = document.ById(u"br");
  for (const Position& position :
       {Position(target, 0), Position(target, 1), Position(target, 2),
        Position(target.FirstChild(), 0), Position(target.LastChild(), 1),
        Position::BeforeNode(br), Position::AfterNode(br)}) {
    EXPECT_EQ(Visible(position), "BR id=\"br\"@beforeAnchor");
  }
}

TEST(VisiblePositionTest, NormalizationAroundLineBreak) {
  const EditingDocument document(
      u"<style>div {width: 0}</style>"
      u"<div id=a style='word-break: break-all'>12</div>"
      u"<div id=b>1<br>2</div>"
      u"<div id=c>1<wbr>2</div>"
      u"<div id=d style='word-break: break-all'>1<span></span>2</div>");
  for (const std::u16string_view id : {u"a", u"b", u"c", u"d"}) {
    const Element& test = document.ById(id);
    const Node* const first = test.FirstChild();
    const Node* const last = test.LastChild();
    const PositionInFlatTreeWithAffinity line1_end(PositionInFlatTree(first, 1),
                                                   kUpstream);
    const PositionInFlatTreeWithAffinity line2_start(
        PositionInFlatTree(last, first == last ? 1 : 0), kDownstream);
    const PositionInFlatTreeWithAffinity line1_end_normalized =
        CreateVisiblePosition(line1_end);
    const PositionInFlatTreeWithAffinity line2_start_normalized =
        CreateVisiblePosition(line2_start);
    EXPECT_FALSE(InSameLine(line1_end, line2_start));
    EXPECT_FALSE(InSameLine(line1_end_normalized, line2_start_normalized));
    EXPECT_TRUE(InSameLine(line1_end, line1_end_normalized));
    EXPECT_TRUE(InSameLine(line2_start, line2_start_normalized));
  }
}

// The canonical position of the start of a line may be on the line before.
TEST(VisiblePositionTest, SpacesAroundLineBreak) {
  const EditingDocument document(
      u"<style>div {width: 0}</style>"
      u"<div id=one>a b</div>"
      u"<div id=two>a<span id=b> b</span></div>"
      u"<div id=three>a <span id=c>b</span></div>");
  const Node& one = document.ChildOf(u"one");
  EXPECT_EQ(Visible(Position(one, 1)), Dump(Position(one, 1)));
  EXPECT_EQ(Visible(Position(one, 2)), Dump(Position(one, 2)));

  const Node& two = document.ChildOf(u"two");
  const Node& b = document.ChildOf(u"b");
  EXPECT_EQ(Visible(Position(two, 1)), Dump(Position(two, 1)));
  EXPECT_EQ(Visible(Position(b, 0)), Dump(Position(two, 1)));
  EXPECT_EQ(Visible(Position(b, 1)), Dump(Position(b, 1)));

  const Node& three = document.ChildOf(u"three");
  const Node& c = document.ChildOf(u"c");
  EXPECT_EQ(Visible(Position(three, 2)), Dump(Position(three, 2)));
  EXPECT_EQ(Visible(Position(c, 0)), Dump(Position(three, 2)));
}

// It is upstream only where a line breaks.
TEST(VisiblePositionTest, Affinity) {
  const EditingDocument document(
      u"<div id=t style='width: 0; word-break: break-all'>ab</div>");
  const Node& text = document.ChildOf(u"t");
  EXPECT_EQ(Visible(Position(text, 0), kUpstream), Dump(Position(text, 0)));
  EXPECT_EQ(Visible(Position(text, 1), kUpstream),
            Dump(Position(text, 1)) + ", upstream");
  EXPECT_EQ(Visible(Position(text, 1)), Dump(Position(text, 1)));
  EXPECT_EQ(Visible(Position(text, 2), kUpstream), Dump(Position(text, 2)));
}

// The ends of a range are on the lines that hold some of it, and its focus is
// on the other one. A caret is on the selection's.
TEST(VisiblePositionTest, EndsOfVisibleSelection) {
  const EditingDocument document(
      u"<div id=t style='width: 0; word-break: break-all'>abcd</div>");
  const Node& text = document.ChildOf(u"t");
  const auto ends = [&text](uint32_t anchor, uint32_t focus,
                            TextAffinity affinity = kDownstream) {
    const VisibleSelection selection(SelectionInDomTree{
        Position(text, anchor), Position(text, focus), affinity});
    std::string result;
    for (const PositionWithAffinity& position :
         {selection.VisibleStart(), selection.VisibleEnd(),
          selection.VisibleFocus()}) {
      result += base::NumberToString(
          position.GetPosition().ComputeOffsetInContainerNode());
      result += position.Affinity() == kUpstream ? "^ " : "v ";
    }
    return result;
  };
  EXPECT_EQ(ends(1, 3), "1v 3^ 3v ");
  EXPECT_EQ(ends(3, 1), "1v 3^ 1^ ");
  EXPECT_EQ(ends(2, 2), "2v 2v 2v ");
  EXPECT_EQ(ends(2, 2, kUpstream), "2^ 2^ 2^ ");
}

}  // namespace

}  // namespace mitto
