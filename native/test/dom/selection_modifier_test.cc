// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What Selection.modify() does to a selection, as Blink does on Windows.
//
// Upstream: third_party/blink/renderer/core/editing/selection_modifier_test.cc

#include "mitto/dom/selection_modifier.h"

#include <stdint.h>

#include <optional>
#include <string>
#include <string_view>

#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/node_traversal.h"
#include "mitto/dom/position.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/test/dom/editing_document.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

constexpr auto kMove = SelectionModifyAlteration::kMove;
constexpr auto kExtend = SelectionModifyAlteration::kExtend;

constexpr auto kBackward = SelectionModifyDirection::kBackward;
constexpr auto kForward = SelectionModifyDirection::kForward;
constexpr auto kLeft = SelectionModifyDirection::kLeft;
constexpr auto kRight = SelectionModifyDirection::kRight;

constexpr auto kCharacter = TextGranularity::kCharacter;
constexpr auto kWord = TextGranularity::kWord;
constexpr auto kSentence = TextGranularity::kSentence;
constexpr auto kSentenceBoundary = TextGranularity::kSentenceBoundary;
constexpr auto kDocumentBoundary = TextGranularity::kDocumentBoundary;

// The markup of `body` with what its selection becomes, or "unchanged".
std::string Modify(std::u16string_view body,
                   SelectionModifyAlteration alter,
                   SelectionModifyDirection direction,
                   TextGranularity granularity) {
  const EditingDocument document(body);
  const std::optional<SelectionInDomTree> selection =
      ModifySelection(document.Selection(), alter, direction, granularity);
  return selection ? document.Markup(*selection) : "unchanged";
}

TEST(SelectionModifierTest, None) {
  // We should not crash here. See http://crbug.com/832061
  EXPECT_EQ(Modify(u"abc", kMove, kForward, kWord), "unchanged");
  EXPECT_EQ(Modify(u"abc", kExtend, kForward, kWord), "unchanged");
}

TEST(SelectionModifierTest, NoText) {
  // We call |PreviousSentence()| with null-position.
  EXPECT_EQ(Modify(u"<style>b {display:inline-block}</style>"
                   u"<b><b><a>|</a></b></b>",
                   kMove, kBackward, kSentence),
            "unchanged");
  // We call |StartOfSentence()| with null-position.
  EXPECT_EQ(Modify(u"<style>b {display:inline-block}</style>"
                   u"|<b><b><a></a></b></b>",
                   kMove, kBackward, kSentenceBoundary),
            "unchanged");
}

TEST(SelectionModifierTest, DisconnectedInFlatTree) {
  EXPECT_EQ(Modify(u"<div><template shadowrootmode=open></template>"
                   u"<div><template shadowrootmode=open></template>^x|</div>"
                   u"</div>",
                   kMove, kBackward, kCharacter),
            "unchanged");
}

TEST(SelectionModifierTest, Extend) {
  constexpr std::u16string_view kCaret = u"<p>foo |bar baz</p>";
  EXPECT_EQ(Modify(kCaret, kExtend, kForward, kCharacter),
            "<p>foo ^b|ar baz</p>");
  EXPECT_EQ(Modify(kCaret, kExtend, kBackward, kCharacter),
            "<p>foo| ^bar baz</p>");
  EXPECT_EQ(Modify(kCaret, kExtend, kForward, kWord), "<p>foo ^bar |baz</p>");
  EXPECT_EQ(Modify(kCaret, kExtend, kBackward, kWord), "<p>|foo ^bar baz</p>");
  // The anchor stays, wherever the focus goes.
  EXPECT_EQ(Modify(u"<p>foo ^bar| baz</p>", kExtend, kBackward, kWord),
            "<p>foo |bar baz</p>");
  EXPECT_EQ(Modify(u"<p>|foo bar^ baz</p>", kExtend, kForward, kWord),
            "<p>foo |bar^ baz</p>");
}

TEST(SelectionModifierTest, MoveOfRange) {
  // A range collapses to its end first, by character.
  constexpr std::u16string_view kRange = u"<p>a^bc|d</p>";
  EXPECT_EQ(Modify(kRange, kMove, kForward, kCharacter), "<p>abc|d</p>");
  EXPECT_EQ(Modify(kRange, kMove, kBackward, kCharacter), "<p>a|bcd</p>");
  EXPECT_EQ(Modify(kRange, kMove, kRight, kCharacter), "<p>abc|d</p>");
  EXPECT_EQ(Modify(kRange, kMove, kLeft, kCharacter), "<p>a|bcd</p>");
  EXPECT_EQ(Modify(kRange, kMove, kForward, kWord), "<p>abcd|</p>");
}

TEST(SelectionModifierTest, LeftAndRight) {
  constexpr std::u16string_view kLtr = u"<p>a|bc</p>";
  EXPECT_EQ(Modify(kLtr, kMove, kLeft, kCharacter), "<p>|abc</p>");
  EXPECT_EQ(Modify(kLtr, kMove, kRight, kCharacter), "<p>ab|c</p>");
  EXPECT_EQ(Modify(kLtr, kExtend, kLeft, kWord), "<p>|a^bc</p>");
  EXPECT_EQ(Modify(kLtr, kExtend, kRight, kWord), "<p>a^bc|</p>");
  constexpr std::u16string_view kRtl = u"<p dir=rtl>\u05D0|\u05D1\u05D2</p>";
  EXPECT_EQ(Modify(kRtl, kMove, kLeft, kCharacter),
            "<p>\u05D0\u05D1|\u05D2</p>");
  EXPECT_EQ(Modify(kRtl, kMove, kRight, kCharacter),
            "<p>|\u05D0\u05D1\u05D2</p>");
  EXPECT_EQ(Modify(kRtl, kExtend, kLeft, kWord), "<p>\u05D0^\u05D1\u05D2|</p>");
  EXPECT_EQ(Modify(kRtl, kExtend, kRight, kWord),
            "<p>|\u05D0^\u05D1\u05D2</p>");
}

TEST(SelectionModifierTest, Sentences) {
  constexpr std::u16string_view kCaret = u"<p>One. T|wo. Three.</p>";
  EXPECT_EQ(Modify(kCaret, kMove, kForward, kSentence),
            "<p>One. Two. |Three.</p>");
  EXPECT_EQ(Modify(kCaret, kMove, kBackward, kSentence),
            "<p>One. |Two. Three.</p>");
  EXPECT_EQ(Modify(kCaret, kExtend, kForward, kSentenceBoundary),
            "<p>One. T^wo. |Three.</p>");
  EXPECT_EQ(Modify(kCaret, kExtend, kBackward, kSentenceBoundary),
            "<p>One. |T^wo. Three.</p>");
}

TEST(SelectionModifierTest, DocumentBoundaries) {
  EXPECT_EQ(Modify(u"<p>ab</p><p>c|d</p><p>ef</p>", kMove, kForward,
                   kDocumentBoundary),
            "<p>ab</p><p>cd</p><p>ef|</p>");
  EXPECT_EQ(Modify(u"<p>ab</p><p>c|d</p><p>ef</p>", kExtend, kBackward,
                   kDocumentBoundary),
            "<p>|ab</p><p>c^d</p><p>ef</p>");
  // Those of the host where the text can be edited.
  EXPECT_EQ(Modify(u"<p>ab</p><p contenteditable>c|d</p><p>ef</p>", kMove,
                   kForward, kDocumentBoundary),
            "<p>ab</p><p>cd|</p><p>ef</p>");
}

// The places that a caret goes to from `start` in `granularity`, until it stays
// where it is.
std::string Walk(const Position& start,
                 SelectionModifyDirection direction,
                 TextGranularity granularity) {
  std::string places;
  std::optional<SelectionInDomTree> selection =
      SelectionInDomTree::Collapsed(start);
  Position last;
  while ((selection =
              ModifySelection(*selection, kMove, direction, granularity)) &&
         !(selection->focus == last)) {
    last = selection->focus;
    places += Dump(last) + "\n";
  }
  return places;
}

TEST(SelectionModifierTest, MoveCaretWithShadow) {
  const EditingDocument document(
      u"a a<div id=host><template shadowrootmode=open>b b<slot name=c></slot>"
      u"d d<slot name=e></slot></template><span slot=e id=e>e e</span>"
      u"<span slot=c id=c>c c</span></div>f f");
  const Element& body = *document->Body();
  const Node& shadow_root = *document.ById(u"host").GetShadowRoot();
  const Node& a = *body.FirstChild();
  const Node& b = *shadow_root.FirstChild();
  const Node& c = document.ChildOf(u"c");
  const Node& d = *NodeTraversal::ChildAt(shadow_root, 2);
  const Node& e = document.ChildOf(u"e");
  const Node& f = *body.LastChild();
  const auto at = [](const Node& node, uint32_t offset) {
    return Dump(Position(node, offset)) + "\n";
  };
  const std::string before_b = Dump(Position::BeforeNode(b)) + "\n";
  const auto all_of = [&](const Node& node) {
    return at(node, 1) + at(node, 2) + at(node, 3);
  };

  const Position start(body, 0);
  EXPECT_EQ(Walk(start, kForward, kCharacter),
            all_of(a) + before_b + all_of(b) + all_of(c) + all_of(d) +
                all_of(e) + at(f, 0) + all_of(f));
  // Of the texts that run into another one, no word ends in between.
  EXPECT_EQ(Walk(start, kForward, kWord),
            at(a, 2) + at(a, 3) + before_b + at(b, 2) + at(c, 2) + at(d, 2) +
                at(e, 2) + at(e, 3) + at(f, 0) + at(f, 2) + at(f, 3));

  const Position end(body, 3);
  EXPECT_EQ(Walk(end, kBackward, kCharacter),
            at(f, 2) + at(f, 1) + at(f, 0) + at(e, 3) + at(e, 2) + at(e, 1) +
                at(d, 3) + at(d, 2) + at(d, 1) + at(c, 3) + at(c, 2) +
                at(c, 1) + at(b, 3) + at(b, 2) + at(b, 1) + before_b +
                at(a, 3) + at(a, 2) + at(a, 1) + at(a, 0));
  EXPECT_EQ(Walk(end, kBackward, kWord),
            at(f, 2) + at(f, 0) + at(e, 3) + at(e, 2) + at(d, 2) + at(c, 2) +
                at(b, 2) + before_b + at(a, 3) + at(a, 2) + at(a, 0));
}

}  // namespace

}  // namespace mitto
