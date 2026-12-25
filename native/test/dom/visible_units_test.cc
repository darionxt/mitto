// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Where a caret may stand.
//
// Upstream: third_party/blink/renderer/core/editing/visible_units_test.cc
// Upstream: third_party/blink/renderer/core/editing/editing_utilities_test.cc

#include "mitto/dom/visible_units.h"

#include <stdint.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mitto/dom/document.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/text.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_box.h"
#include "mitto/test/dom/editing_document.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

// The place that the caret of `body` goes to.
std::string SnapBackward(std::u16string_view body) {
  const EditingDocument document(body);
  return Dump(MostBackwardCaretPosition(document.Focus()));
}
std::string SnapForward(std::u16string_view body) {
  const EditingDocument document(body);
  return Dump(MostForwardCaretPosition(document.Focus()));
}

std::string Backward(const Position& position) {
  return Dump(MostBackwardCaretPosition(position));
}
std::string Forward(const Position& position) {
  return Dump(MostForwardCaretPosition(position));
}
std::string Canonical(const Position& position) {
  return Dump(CanonicalPositionOf(position));
}

// The offsets in `node` where a caret may stand.
std::vector<uint32_t> CandidatesIn(const Node& node) {
  std::vector<uint32_t> offsets;
  for (uint32_t i = 0; i <= Position::LastOffsetInNode(node); ++i) {
    if (IsVisuallyEquivalentCandidate(Position(node, i))) {
      offsets.push_back(i);
    }
  }
  return offsets;
}

// An empty editing host is as high as its one empty line, so a caret stands at
// its start. An empty block that is none has no height, and no caret.
TEST(VisibleUnitsTest, EmptyEditingHost) {
  const EditingDocument document(
      u"<div id=host contenteditable style=line-height:20px></div>"
      u"<div id=plain style=line-height:20px></div>");
  const Element& host = document.ById(u"host");
  const Element& plain = document.ById(u"plain");
  EXPECT_EQ(To<LayoutBox>(host.GetLayoutObject())->StitchedSize().height,
            LayoutUnit(20));
  EXPECT_EQ(To<LayoutBox>(plain.GetLayoutObject())->StitchedSize().height,
            LayoutUnit());

  const Position start(host, 0);
  EXPECT_TRUE(IsVisuallyEquivalentCandidate(start));
  EXPECT_EQ(Canonical(start), Dump(start));
  EXPECT_FALSE(IsVisuallyEquivalentCandidate(Position(plain, 0)));
}

// A box whose content is hidden counts as one without height, so a block with
// nothing else in it has a caret at its start, as an empty one of its height.
TEST(VisibleUnitsTest, HiddenContentInBlock) {
  const EditingDocument document(
      u"<div id=block><div style='content-visibility: hidden; height: 20px'>"
      u"abc</div></div>");
  const Element& block = document.ById(u"block");
  EXPECT_EQ(To<LayoutBox>(block.GetLayoutObject())->StitchedSize().height,
            LayoutUnit(20));
  const Position start(block, 0);
  EXPECT_TRUE(IsVisuallyEquivalentCandidate(start));
  EXPECT_EQ(Canonical(start), Dump(start));
}

// The place after an image is the same point as the one that is asked for,
// and a caret stands there in a shadow tree as in the document's.
TEST(VisibleUnitsTest, SamePointInShadowTree) {
  const EditingDocument document(
      u"<p id=p><img width=10 height=10>ab</p>"
      u"<div id=host><template shadowrootmode=open>"
      u"<p id=p><img width=10 height=10>ab</p></template></div>");
  EXPECT_EQ(Canonical(Position(document.ById(u"p"), 1)), "IMG@afterAnchor");
  EXPECT_EQ(Canonical(Position(document.ById(u"host", u"p"), 1)),
            "IMG@afterAnchor");
}

// For http://crbug.com/695317
TEST(VisibleUnitsTest, CanonicalPositionOfWithInputElement) {
  const EditingDocument document(u"<input>123");
  EXPECT_EQ(
      Canonical(Position::FirstPositionInNode(*document->DocumentElement())),
      "INPUT@beforeAnchor");
}

// http://crbug.com/1116214
TEST(VisibleUnitsTest, CanonicalPositionOfWithCrossBlockFlowElement) {
  const EditingDocument document(
      u"<div id=one>line1<span id=s1>X</span><div>line2</div></div>"
      u"<div id=two>line3"
      u"<span id=s2 style='user-select: none'>X</span><div>line4</div></div>"
      u"<div id=three>line5"
      u"<span id=s3 style='user-select: none'>X</span>333<div>line6</div>"
      u"</div>");
  EXPECT_EQ(Canonical(Position(document.ChildOf(u"s1"), 1)),
            "#text \"X\"@offsetInAnchor[1]");
  EXPECT_EQ(Canonical(Position(document.ChildOf(u"s2"), 1)),
            "#text \"line3\"@offsetInAnchor[5]");
  EXPECT_EQ(Canonical(Position(document.ChildOf(u"s3"), 1)),
            "#text \"333\"@offsetInAnchor[0]");
}

// Regression test for crbug.com/675429
TEST(VisibleUnitsTest,
     CanonicalizationWithCollapsedSpaceAndIsolatedCombiningCharacter) {
  // Leading space is necessary
  const EditingDocument document(u"<p id=p>  &#x20E3;</p>");
  EXPECT_EQ(Canonical(Position::BeforeNode(document.ById(u"p"))),
            Dump(Position(document.ChildOf(u"p"), 2)));
}

TEST(VisibleUnitsTest, CandidatesInText) {
  const EditingDocument document(
      u"<p id=p> a\u0301b </p><p id=none style='user-select: none'>a</p>"
      u"<p id=hidden style='visibility: hidden'>a</p>"
      u"<p id=no-box style='display: none'>a</p>");
  // Neither beside white space that collapses nor in a grapheme cluster.
  EXPECT_EQ(CandidatesIn(document.ChildOf(u"p")),
            (std::vector<uint32_t>{1, 3, 4}));
  EXPECT_EQ(CandidatesIn(document.ChildOf(u"none")), std::vector<uint32_t>());
  EXPECT_EQ(CandidatesIn(document.ChildOf(u"hidden")), std::vector<uint32_t>());
  EXPECT_EQ(CandidatesIn(document.ChildOf(u"no-box")), std::vector<uint32_t>());
}

TEST(VisibleUnitsTest, CandidatesBesideNodes) {
  const EditingDocument document(
      u"<p id=p>a<br id=br><img id=img></p>"
      u"<div id=high style='height: 10px'></div><div id=low></div>"
      u"<table id=table><tr><td>b</table>");
  const Element& br = document.ById(u"br");
  EXPECT_TRUE(IsVisuallyEquivalentCandidate(Position::BeforeNode(br)));
  EXPECT_FALSE(IsVisuallyEquivalentCandidate(Position::AfterNode(br)));
  for (const std::u16string_view id : {u"img", u"table"}) {
    const Element& element = document.ById(id);
    EXPECT_TRUE(IsVisuallyEquivalentCandidate(Position::BeforeNode(element)));
    EXPECT_TRUE(IsVisuallyEquivalentCandidate(Position::AfterNode(element)));
  }
  // A block has one if nothing is in it but its height, or at its edge if it
  // can be edited, which this can't.
  EXPECT_EQ(CandidatesIn(document.ById(u"p")), std::vector<uint32_t>());
  EXPECT_EQ(CandidatesIn(document.ById(u"high")), std::vector<uint32_t>{0});
  EXPECT_EQ(CandidatesIn(document.ById(u"low")), std::vector<uint32_t>());
}

TEST(VisibleUnitsTest, IsVisuallyEquivalentCandidateWithDocument) {
  const EditingDocument document(u"");
  EXPECT_FALSE(IsVisuallyEquivalentCandidate(Position(*document, 0)));
  EXPECT_FALSE(IsVisuallyEquivalentCandidate(Position()));
}

TEST(VisibleUnitsTest, CaretPositionAfterShadowHost) {
  const EditingDocument document(
      u"<p id=host><template shadowrootmode=open>"
      u"<b id=two>22</b><slot name=one></slot><b id=three>333</b></template>"
      u"<b id=one>1</b></p><b id=two>22</b>");
  const Element& host = document.ById(u"host");
  EXPECT_EQ(Forward(Position::AfterNode(host)), "P id=\"host\"@afterChildren");
  EXPECT_EQ(Backward(Position::AfterNode(host)), "P id=\"host\"@afterAnchor");
}

// Note: first-letter pseudo-element contains letter and punctuations.
TEST(VisibleUnitsTest, MostBackwardCaretPositionFirstLetter) {
  const EditingDocument document(
      u"<style>p:first-letter {color:red;}</style><p id=sample> (2)45 </p>");
  const Element& p = document.ById(u"sample");
  const Node& sample = document.ChildOf(u"sample");
  const auto in_sample = [&](uint32_t offset) {
    return Dump(Position(sample, offset));
  };
  EXPECT_EQ(Backward(Position(sample, 0)), Dump(Position(p, 0)));
  EXPECT_EQ(Backward(Position(sample, 1)), Dump(Position(p, 0)));
  EXPECT_EQ(Backward(Position(sample, 2)), in_sample(2));
  EXPECT_EQ(Backward(Position(sample, 3)), in_sample(3));
  EXPECT_EQ(Backward(Position(sample, 4)), in_sample(4));
  EXPECT_EQ(Backward(Position(sample, 5)), in_sample(5));
  EXPECT_EQ(Backward(Position(sample, 6)), in_sample(6));
  EXPECT_EQ(Backward(Position(sample, 7)), in_sample(6));
  EXPECT_EQ(Backward(Position::LastPositionInNode(p)), in_sample(6));
  EXPECT_EQ(Backward(Position::AfterNode(p)), in_sample(6));
  EXPECT_EQ(Backward(Position::LastPositionInNode(*document->Body())),
            "BODY@afterChildren");
}

TEST(VisibleUnitsTest, MostBackwardCaretPositionFirstLetterSplit) {
  // "abc" as "a" "bc", which a script would split.
  const EditingDocument document(
      u"<style>p:first-letter {color:red;}</style><p "
      u"id=sample>a<!--|-->bc</p>");
  const Element& sample = document.ById(u"sample");
  const Node& first_letter = *sample.FirstChild();
  const Node& remaining = *sample.LastChild();
  EXPECT_NE(&first_letter, &remaining);

  EXPECT_EQ(Backward(Position(first_letter, 0)), Dump(Position(sample, 0)));
  EXPECT_EQ(Backward(Position(first_letter, 1)),
            Dump(Position(first_letter, 1)));
  EXPECT_EQ(Backward(Position(remaining, 0)), Dump(Position(first_letter, 1)));
  EXPECT_EQ(Backward(Position(remaining, 1)), Dump(Position(remaining, 1)));
  EXPECT_EQ(Backward(Position(remaining, 2)), Dump(Position(remaining, 2)));
  EXPECT_EQ(Backward(Position::LastPositionInNode(sample)),
            Dump(Position(remaining, 2)));
  EXPECT_EQ(Backward(Position::AfterNode(sample)),
            Dump(Position(remaining, 2)));
}

TEST(VisibleUnitsTest, MostForwardCaretPositionFirstLetter) {
  const EditingDocument document(
      u"<style>p:first-letter {color:red;}</style><p id=sample> (2)45 </p>");
  const Element& p = document.ById(u"sample");
  const Node& sample = document.ChildOf(u"sample");
  const auto in_sample = [&](uint32_t offset) {
    return Dump(Position(sample, offset));
  };
  EXPECT_EQ(Forward(Position::FirstPositionInNode(*document->Body())),
            "BODY@offsetInAnchor[0]");
  EXPECT_EQ(Forward(Position::BeforeNode(p)), in_sample(1));
  EXPECT_EQ(Forward(Position::FirstPositionInNode(p)), in_sample(1));
  EXPECT_EQ(Forward(Position(sample, 0)), in_sample(1));
  EXPECT_EQ(Forward(Position(sample, 1)), in_sample(1));
  EXPECT_EQ(Forward(Position(sample, 2)), in_sample(2));
  EXPECT_EQ(Forward(Position(sample, 3)), in_sample(3));
  EXPECT_EQ(Forward(Position(sample, 4)), in_sample(4));
  EXPECT_EQ(Forward(Position(sample, 5)), in_sample(5));
  EXPECT_EQ(Forward(Position(sample, 6)), in_sample(7));
  EXPECT_EQ(Forward(Position(sample, 7)), in_sample(7));
}

// http://crbug.com/1134470
TEST(VisibleUnitsTest, SnapBackwardWithZeroWidthSpace) {
  // Note: We should skip <wbr> otherwise caret stops before/after <wbr>.
  EXPECT_EQ(SnapBackward(u"<p>ab<wbr>|</p>"), "#text \"ab\"@offsetInAnchor[2]");
  EXPECT_EQ(SnapBackward(u"<p>ab\u200B|</p>"),
            "#text \"ab\u200B\"@offsetInAnchor[3]");
  EXPECT_EQ(SnapBackward(u"<p>ab<!-- -->\u200B|</p>"),
            "#text \"\u200B\"@offsetInAnchor[1]");

  EXPECT_EQ(SnapBackward(u"<p>ab<wbr><wbr>|</p>"),
            "#text \"ab\"@offsetInAnchor[2]");
  EXPECT_EQ(SnapBackward(u"<p>ab\u200B\u200B|</p>"),
            "#text \"ab\u200B\u200B\"@offsetInAnchor[4]");

  EXPECT_EQ(SnapBackward(u"<p>ab<wbr>|cd</p>"),
            "#text \"ab\"@offsetInAnchor[2]");
  EXPECT_EQ(SnapBackward(u"<p>ab\u200B|cd</p>"),
            "#text \"ab\u200Bcd\"@offsetInAnchor[3]");

  EXPECT_EQ(SnapBackward(u"<p>ab<wbr><wbr>|cd</p>"),
            "#text \"ab\"@offsetInAnchor[2]");
  EXPECT_EQ(SnapBackward(u"<p>ab\u200B\u200B|cd</p>"),
            "#text \"ab\u200B\u200Bcd\"@offsetInAnchor[4]");
}

TEST(VisibleUnitsTest, SnapForwardWithImg) {
  const EditingDocument document(u"<img id=img>");
  const Element& body = *document->Body();
  const Element& img = document.ById(u"img");
  const std::string before = "IMG id=\"img\"@beforeAnchor";
  const std::string after = "IMG id=\"img\"@afterAnchor";
  EXPECT_EQ(Forward(Position::FirstPositionInNode(body)), before);
  EXPECT_EQ(Forward(Position(body, 0)), before);
  EXPECT_EQ(Forward(Position::BeforeNode(img)), before);
  EXPECT_EQ(Forward(Position(img, 0)), before);
  EXPECT_EQ(Forward(Position::LastPositionInNode(img)), after);
  EXPECT_EQ(Forward(Position::AfterNode(img)), after);
}

TEST(VisibleUnitsTest, SnapForwardWithInput) {
  const EditingDocument document(u"<input id=input>");
  const Element& body = *document->Body();
  const Element& input = document.ById(u"input");
  const std::string before = "INPUT id=\"input\"@beforeAnchor";
  const std::string after = "INPUT id=\"input\"@afterAnchor";
  EXPECT_EQ(Forward(Position::FirstPositionInNode(body)), before);
  EXPECT_EQ(Forward(Position(body, 0)), before);
  EXPECT_EQ(Forward(Position::BeforeNode(input)), before);
  EXPECT_EQ(Forward(Position::FirstPositionInNode(input)), before);
  EXPECT_EQ(Forward(Position(input, 0)), before);
  EXPECT_EQ(Forward(Position::LastPositionInNode(input)), after);
  EXPECT_EQ(Forward(Position::AfterNode(input)), after);
}

// From ReplaceSelectionCommandTest.TableAndImages)
TEST(VisibleUnitsTest, SnapForwardWithTableAndImages) {
  const EditingDocument document(
      u"<table id=table> <tbody id=tbody></tbody> </table>");
  const Element& body = *document->Body();
  const Element& table = document.ById(u"table");
  Element& tbody = document.ById(u"tbody");
  Element& img1 = *document->CreateElement(html_names::kXhtmlNamespace,
                                           std::nullopt, u"img");
  tbody.ParserAppendChild(&img1);
  Element& img2 = *document->CreateElement(html_names::kXhtmlNamespace,
                                           std::nullopt, u"img");
  tbody.ParserAppendChild(&img2);
  document.UpdateLayout();

  EXPECT_EQ(Forward(Position(body, 0)), Dump(Position(body, 0)));
  EXPECT_EQ(Forward(Position::BeforeNode(table)), Dump(Position(table, 0)));
  EXPECT_EQ(Forward(Position(table, 0)), Dump(Position(table, 0)));
  EXPECT_EQ(Forward(Position(table, 1)), Dump(Position(table, 1)));
  EXPECT_EQ(Forward(Position::BeforeNode(tbody)),
            Dump(Position::BeforeNode(img1)));
  EXPECT_EQ(Forward(Position(tbody, 0)), Dump(Position::BeforeNode(img1)));
  EXPECT_EQ(Forward(Position(tbody, 1)), Dump(Position::BeforeNode(img2)));
  const std::string end_of_tbody = Dump(Position::LastPositionInNode(tbody));
  EXPECT_EQ(Forward(Position(tbody, 2)), end_of_tbody);
  EXPECT_EQ(Forward(Position::LastPositionInNode(tbody)), end_of_tbody);
  EXPECT_EQ(Forward(Position::AfterNode(tbody)), end_of_tbody);
  EXPECT_EQ(Forward(Position(table, 2)), Dump(Position(table, 2)));
  const std::string end_of_table = Dump(Position::LastPositionInNode(table));
  EXPECT_EQ(Forward(Position(table, 3)), end_of_table);
  EXPECT_EQ(Forward(Position::LastPositionInNode(table)), end_of_table);
  EXPECT_EQ(Forward(Position::AfterNode(table)), end_of_table);
}

// http://crbug.com/1134470
TEST(VisibleUnitsTest, SnapForwardWithZeroWidthSpace) {
  // Note: We should skip <wbr> otherwise caret stops before/after <wbr>.
  EXPECT_EQ(SnapForward(u"<p>ab|<wbr></p>"), "WBR@offsetInAnchor[0]");
  EXPECT_EQ(SnapForward(u"<p>ab|\u200B</p>"),
            "#text \"ab\u200B\"@offsetInAnchor[2]");
  EXPECT_EQ(SnapForward(u"<p>ab<!-- -->|\u200B</p>"),
            "#text \"\u200B\"@offsetInAnchor[0]");

  EXPECT_EQ(SnapForward(u"<p>ab|<wbr><wbr></p>"), "WBR@offsetInAnchor[0]");
  EXPECT_EQ(SnapForward(u"<p>ab|\u200B\u200B</p>"),
            "#text \"ab\u200B\u200B\"@offsetInAnchor[2]");

  EXPECT_EQ(SnapForward(u"<p>ab|<wbr>cd</p>"),
            "#text \"cd\"@offsetInAnchor[0]");
  EXPECT_EQ(SnapForward(u"<p>ab|\u200Bcd</p>"),
            "#text \"ab\u200Bcd\"@offsetInAnchor[2]");

  EXPECT_EQ(SnapForward(u"<p>ab|<wbr><wbr>cd</p>"),
            "#text \"cd\"@offsetInAnchor[0]");
  EXPECT_EQ(SnapForward(u"<p>ab|\u200B\u200Bcd</p>"),
            "#text \"ab\u200B\u200Bcd\"@offsetInAnchor[2]");
}

// The steps go by what the DOM has, whatever the text looks like.
TEST(VisibleUnitsTest, GraphemeBoundaryOfTextAndNodes) {
  const EditingDocument document(
      u"<style>#a::first-letter {color:red;} #b {text-transform:uppercase}"
      u"</style><p id=a>abc</p><p id=b>abc</p>");
  for (const std::u16string_view id : {u"a", u"b"}) {
    const Node& node = document.ChildOf(id);
    EXPECT_TRUE(node.GetLayoutObject());
    EXPECT_EQ(PreviousGraphemeBoundaryOf(node, 3), 2u);
    EXPECT_EQ(PreviousGraphemeBoundaryOf(node, 2), 1u);
    EXPECT_EQ(PreviousGraphemeBoundaryOf(node, 1), 0u);
    EXPECT_EQ(NextGraphemeBoundaryOf(node, 0), 1u);
    EXPECT_EQ(NextGraphemeBoundaryOf(node, 1), 2u);
    EXPECT_EQ(NextGraphemeBoundaryOf(node, 2), 3u);
  }
  const Element& body = *document->Body();
  EXPECT_EQ(NextGraphemeBoundaryOf(body, 0), 1u);
  EXPECT_EQ(PreviousGraphemeBoundaryOf(body, 2), 1u);
}

}  // namespace

}  // namespace mitto
