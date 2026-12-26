// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The fragment that a caret stands at. The lines break wherever they can, so
// no font matters.
//
// Upstream: third_party/blink/renderer/core/layout/inline/inline_caret_position_test.cc

#include "mitto/layout/inline/inline_caret_position.h"

#include <stdint.h>

#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/layout/inline/inline_cursor.h"
#include "mitto/layout/inline/text_offset_range.h"
#include "mitto/layout/layout_object.h"
#include "mitto/test/dom/editing_document.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

constexpr auto kUpstream = TextAffinity::kUpstream;
constexpr auto kDownstream = TextAffinity::kDownstream;

// The text of the fragment with a "|" where the caret is, or the box with one
// before or after it.
std::string CaretAt(const Position& position,
                    TextAffinity affinity = kDownstream) {
  const InlineCaretPosition caret =
      ComputeInlineCaretPosition(PositionWithAffinity(position, affinity));
  if (caret.IsNull()) {
    return "null";
  }
  switch (caret.position_type) {
    case InlineCaretPositionType::kBeforeBox:
      return "|" + Dump(caret.cursor.Current().GetLayoutObject()->GetNode());
    case InlineCaretPositionType::kAfterBox:
      return Dump(caret.cursor.Current().GetLayoutObject()->GetNode()) + "|";
    case InlineCaretPositionType::kAtTextOffset:
      break;
  }
  const uint32_t start = caret.cursor.Current().TextOffset().start;
  std::u16string text(caret.cursor.CurrentText());
  text.insert(caret.text_offset - start, u"|");
  return base::UTF16ToUTF8(text);
}

TEST(InlineCaretPositionTest, OneLineOfText) {
  const EditingDocument document(u"<div id=t>foo</div>");
  const Node& text = document.ChildOf(u"t");
  for (const TextAffinity affinity : {kUpstream, kDownstream}) {
    EXPECT_EQ(CaretAt(Position(text, 0), affinity), "|foo");
    EXPECT_EQ(CaretAt(Position(text, 1), affinity), "f|oo");
    EXPECT_EQ(CaretAt(Position(text, 3), affinity), "foo|");
  }
}

TEST(InlineCaretPositionTest, SoftHyphen) {
  // We have three fragment "foo\u00AD", "\u2010", "bar"
  const EditingDocument document(
      u"<div id=t style='width: 0'>foo\u00ADbar</div>");
  const Node& text = document.ChildOf(u"t");
  EXPECT_EQ(CaretAt(Position(text, 4), kDownstream), "foo\u00AD|");
  EXPECT_EQ(CaretAt(Position(text, 4), kUpstream), "foo\u00AD|");
}

TEST(InlineCaretPositionTest, SoftLineWrap) {
  const EditingDocument document(
      u"<div id=t style='width: 0; word-break: break-all'>ab</div>");
  const Node& text = document.ChildOf(u"t");
  EXPECT_EQ(CaretAt(Position(text, 1), kDownstream), "|b");
  EXPECT_EQ(CaretAt(Position(text, 1), kUpstream), "a|");
}

TEST(InlineCaretPositionTest, SoftLineWrapWithSpace) {
  const EditingDocument document(u"<div id=t style='width: 0'>foo bar</div>");
  const Node& text = document.ChildOf(u"t");
  for (const TextAffinity affinity : {kUpstream, kDownstream}) {
    EXPECT_EQ(CaretAt(Position(text, 3), affinity), "foo|");
    EXPECT_EQ(CaretAt(Position(text, 4), affinity), "|bar");
  }
}

// As in what can be edited.
TEST(InlineCaretPositionTest, SoftLineWrapAfterWhiteSpace) {
  const EditingDocument document(
      u"<p id=t style='width: 0; -webkit-line-break: after-white-space'>"
      u"abc xyz</p>");
  const Node& text = document.ChildOf(u"t");
  // Note: upstream/downstream before "xyz" are in different line.
  EXPECT_EQ(CaretAt(Position(text, 4), kUpstream), "abc|");
  EXPECT_EQ(CaretAt(Position(text, 4), kDownstream), "|xyz");
}

TEST(InlineCaretPositionTest, ForcedLineBreaks) {
  const EditingDocument document(
      u"<div id=t>foo<br><br id=empty><i id=i>bar</i></div>");
  const Position empty = Position::BeforeNode(document.ById(u"empty"));
  for (const TextAffinity affinity : {kUpstream, kDownstream}) {
    EXPECT_EQ(CaretAt(Position(document.ChildOf(u"t"), 3), affinity), "foo|");
    EXPECT_EQ(CaretAt(empty, affinity), "|\n");
    EXPECT_EQ(CaretAt(Position(document.ChildOf(u"i"), 0), affinity), "|bar");
  }
}

TEST(InlineCaretPositionTest, Images) {
  const EditingDocument document(
      u"<style>img {width: 10px; height: 10px}</style>"
      u"<div><img id=one></div>"
      u"<div style='width: 0'><img id=a><img id=b></div>");
  const Element& one = document.ById(u"one");
  for (const TextAffinity affinity : {kUpstream, kDownstream}) {
    EXPECT_EQ(CaretAt(Position::BeforeNode(one), affinity), "|IMG id=\"one\"");
    EXPECT_EQ(CaretAt(Position::AfterNode(one), affinity), "IMG id=\"one\"|");
  }
  const Position wrap = Position::AfterNode(document.ById(u"a"));
  EXPECT_EQ(CaretAt(wrap, kDownstream), "|IMG id=\"b\"");
  EXPECT_EQ(CaretAt(wrap, kUpstream), "IMG id=\"a\"|");
}

TEST(InlineCaretPositionTest, SoftLineWrapBetweenTextNodes) {
  const EditingDocument document(
      u"<div style='width: 0; word-break: break-all'>"
      u"<span id=c>C</span><span id=d>D</span></div>");
  const Position wrap(document.ChildOf(u"c"), 1);
  EXPECT_EQ(CaretAt(wrap, kUpstream), "C|");
  EXPECT_EQ(CaretAt(wrap, kDownstream), "|D");
}

TEST(InlineCaretPositionTest, ZeroWidthSpace) {
  // We have ZWS before "abcd" due by "pre-wrap".
  const EditingDocument document(
      u"<p id=generated style='width: 0; white-space: pre-wrap'>    abcd</p>"
      u"<p id=own style='width: 0'>abcd\u200Bwxyz</p>");
  const Position after_generated(document.ChildOf(u"generated"), 4);
  EXPECT_EQ(CaretAt(after_generated, kUpstream), "    |");
  EXPECT_EQ(CaretAt(after_generated, kDownstream), "|abcd");
  const Position after_own(document.ChildOf(u"own"), 5);
  EXPECT_EQ(CaretAt(after_own, kUpstream), "abcd|\u200B");
  EXPECT_EQ(CaretAt(after_own, kDownstream), "|wxyz");
}

TEST(InlineCaretPositionTest, GeneratedContent) {
  // Test caret position of "|bar", which shouldn't be affected by ::before
  const EditingDocument document(
      u"<style>span::before{display:inline-block; content:'foo'}</style>"
      u"<div><span id=span>bar</span></div>");
  EXPECT_EQ(CaretAt(Position(document.ChildOf(u"span"), 0)), "|bar");
}

// The letter has its own box, which is in other lines than the rest's where it
// floats.
TEST(InlineCaretPositionTest, FirstLetter) {
  for (const std::u16string_view declarations :
       {u"color: red", u"float: left"}) {
    SCOPED_TRACE(base::UTF16ToUTF8(declarations));
    const EditingDocument document(
        base::StrCat({u"<style>p::first-letter { ", declarations,
                      u" }</style><p id=p>abc</p><p id=q>a</p>"}));
    const Node& text = document.ChildOf(u"p");
    EXPECT_EQ(CaretAt(Position(text, 0)), "|a");
    EXPECT_EQ(CaretAt(Position(text, 1)), "|bc");
    EXPECT_EQ(CaretAt(Position(text, 3)), "bc|");
    const Node& letter = document.ChildOf(u"q");
    EXPECT_EQ(CaretAt(Position(letter, 0)), "|a");
    EXPECT_EQ(CaretAt(Position(letter, 1)), "a|");
  }
}

// The marks that `<bdo>` puts around its text are at the caret's own place.
TEST(InlineCaretPositionTest, BidiControls) {
  for (const std::u16string_view body :
       {u"<div dir=ltr><bdo id=t dir=ltr>ABCD</bdo><bdo dir=ltr>E</bdo></div>",
        u"<div dir=rtl><bdo id=t dir=rtl>ABCD</bdo><bdo "
        u"dir=rtl>E</bdo></div>"}) {
    const EditingDocument document(body);
    const Node& text = document.ChildOf(u"t");
    EXPECT_EQ(CaretAt(Position(text, 0)), "|ABCD");
    EXPECT_EQ(CaretAt(Position(text, 4)), "ABCD|");
  }
}

TEST(InlineCaretPositionTest, NoLine) {
  const EditingDocument document(
      u"<area id=area><p id=p>a</p><p style='display: none' id=none>b</p>");
  const Element& area = document.ById(u"area");
  EXPECT_EQ(CaretAt(Position::BeforeNode(area)), "null");
  EXPECT_EQ(CaretAt(Position::AfterNode(area)), "null");
  EXPECT_EQ(CaretAt(Position(document.ById(u"p"), 0)), "null");
  EXPECT_EQ(CaretAt(Position(document.ChildOf(u"none"), 0)), "null");
  EXPECT_EQ(CaretAt(Position()), "null");
}

}  // namespace

}  // namespace mitto
