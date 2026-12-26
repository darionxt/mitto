// Copyright 2026 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The ends of the paragraph that a position is in.
//
// Upstream: third_party/blink/renderer/core/editing/position_units_paragraph_test.cc
// Upstream: third_party/blink/renderer/core/editing/visible_units_paragraph_test.cc

#include <string>
#include <string_view>

#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/position_units.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/visible_units.h"
#include "mitto/test/dom/editing_document.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

constexpr auto kCannotCross = EditingBoundaryCrossingRule::kCannotCross;
constexpr auto kCanSkipOver = EditingBoundaryCrossingRule::kCanSkipOver;

// The markup of `body` with a selection of the paragraph that the caret is in,
// which is the same in both trees.
std::string Paragraph(std::u16string_view body,
                      EditingBoundaryCrossingRule rule = kCannotCross) {
  const EditingDocument document(body);
  const std::string result = document.Markup(
      SelectionInDomTree{StartOfParagraph(document.Focus(), rule),
                         EndOfParagraph(document.Focus(), rule)});
  const PositionInFlatTree focus = ToPositionInFlatTree(document.Focus());
  EXPECT_EQ(document.Markup(SelectionInDomTree{
                ToPositionInDomTree(StartOfParagraph(focus, rule)),
                ToPositionInDomTree(EndOfParagraph(focus, rule))}),
            result);
  return result;
}

TEST(PositionUnitsParagraphTest, Null) {
  EXPECT_TRUE(StartOfParagraph(Position()).IsNull());
  EXPECT_TRUE(EndOfParagraph(Position()).IsNull());
}

TEST(PositionUnitsParagraphTest, IsAtEnd) {
  EXPECT_FALSE(IsStartOfParagraph(Position()));
  EXPECT_FALSE(IsEndOfParagraph(Position()));

  const EditingDocument document(u"<p id=p>ab<br>c</p>");
  const Node& text = document.ChildOf(u"p");
  EXPECT_TRUE(IsStartOfParagraph(Position(text, 0)));
  EXPECT_FALSE(IsEndOfParagraph(Position(text, 0)));
  EXPECT_FALSE(IsStartOfParagraph(Position(text, 1)));
  EXPECT_FALSE(IsEndOfParagraph(Position(text, 1)));
  EXPECT_FALSE(IsStartOfParagraph(Position(text, 2)));
  EXPECT_TRUE(IsEndOfParagraph(Position(text, 2)));
  const Node& last = *document.ById(u"p").LastChild();
  EXPECT_TRUE(IsStartOfParagraph(Position(last, 0)));
  EXPECT_TRUE(IsEndOfParagraph(Position(last, 1)));
}

TEST(PositionUnitsParagraphTest, Simple) {
  EXPECT_EQ(Paragraph(u"<div>|1ab\nde</div>"), "<div>^1ab\nde|</div>");
  EXPECT_EQ(Paragraph(u"<div>1ab|\nde</div>"), "<div>^1ab\nde|</div>");
  EXPECT_EQ(Paragraph(u"<div>1ab\nde|</div>"), "<div>^1ab\nde|</div>");
}

TEST(PositionUnitsParagraphTest, Pre) {
  EXPECT_EQ(Paragraph(u"<pre>|1ab\nde</pre>"), "<pre>^1ab|\nde</pre>");
  EXPECT_EQ(Paragraph(u"<pre>1a|b\nde</pre>"), "<pre>^1ab|\nde</pre>");
  EXPECT_EQ(Paragraph(u"<pre>1ab|\nde</pre>"), "<pre>^1ab|\nde</pre>");
  EXPECT_EQ(Paragraph(u"<pre>1ab\n|de</pre>"), "<pre>1ab\n^de|</pre>");
  EXPECT_EQ(Paragraph(u"<pre>1ab\nd|e</pre>"), "<pre>1ab\n^de|</pre>");
}

// The line feed counts where the lines show it, which is past its place in the
// node, and in the second one past the end of the node too.
TEST(PositionUnitsParagraphTest, PreThatTextTransformMakesLonger) {
  const EditingDocument document(
      u"<style>pre {text-transform: uppercase}</style>"
      u"<pre id=one>\u00DFa\nb</pre>"
      u"<pre id=three><b>\u00DF\u00DF\u00DF\nb</b>c</pre>");
  const Node* const one = document.ById(u"one").FirstChild();
  EXPECT_EQ(Dump(EndOfParagraph(Position(one, 0))), Dump(Position(one, 3)));
  EXPECT_EQ(Dump(StartOfParagraph(Position(one, 4))), Dump(Position(one, 4)));

  const Element& three = document.ById(u"three");
  const Node* const text = three.FirstChild()->FirstChild();
  EXPECT_EQ(Dump(EndOfParagraph(Position(text, 0))), Dump(Position(text, 5)));
  EXPECT_EQ(Dump(StartOfParagraph(Position(three.LastChild(), 1))),
            Dump(Position(text, 5)));
}

TEST(PositionUnitsParagraphTest, ForcedLineBreaks) {
  EXPECT_EQ(Paragraph(u"<div>a|bc<br>def</div>"), "<div>^abc|<br>def</div>");
  EXPECT_EQ(Paragraph(u"<div>abc<br>d|ef</div>"), "<div>abc<br>^def|</div>");
}

TEST(PositionUnitsParagraphTest, Blocks) {
  EXPECT_EQ(Paragraph(u"<div>be|fore<div>inside</div>after</div>"),
            "<div>^before|<div>inside</div>after</div>");
  EXPECT_EQ(Paragraph(u"<div>before<div>in|side</div>after</div>"),
            "<div>before<div>^inside|</div>after</div>");
  EXPECT_EQ(Paragraph(u"<div>before<div>inside</div>af|ter</div>"),
            "<div>before<div>inside</div>^after|</div>");
}

TEST(PositionUnitsParagraphTest, HiddenElements) {
  EXPECT_EQ(Paragraph(u"<div contenteditable>aaa<span style='display:none'>"
                      u"hidden</span><b>b|bb</b></div>"),
            "<div>^aaa<span>hidden</span><b>bbb|</b></div>");
}

TEST(PositionUnitsParagraphTest, StartNodeIsBlock) {
  const EditingDocument document(u"<div id=block>text inside</div>");
  const Element& block = document.ById(u"block");
  EXPECT_EQ(Dump(EndOfParagraph(Position::FirstPositionInNode(block))),
            Dump(Position(block.FirstChild(), 11)));
}

// Any of these is a paragraph of its own.
TEST(PositionUnitsParagraphTest, RulesImagesAndTables) {
  const EditingDocument document(
      u"<style>img {width: 10px; height: 10px}</style>"
      u"<p>abc</p><hr id=hr><p>def</p><img id=img><p>ghi</p>text"
      u"<table id=table><tr><td>cell</table>more");
  for (const std::u16string_view id : {u"hr", u"img"}) {
    const Element& element = document.ById(id);
    EXPECT_EQ(Dump(StartOfParagraph(Position(element, 0))),
              Dump(Position::BeforeNode(element)));
    EXPECT_EQ(Dump(EndOfParagraph(Position(element, 0))),
              Dump(Position::AfterNode(element)));
  }
  const Element& table = document.ById(u"table");
  EXPECT_EQ(Dump(StartOfParagraph(Position::AfterNode(table))),
            Dump(Position::BeforeNode(table)));
}

TEST(PositionUnitsParagraphTest, ImageInText) {
  const EditingDocument document(
      u"<style>img {width: 10px; height: 10px}</style>"
      u"<div>abc<img id=img>def</div>");
  const Element& image = document.ById(u"img");
  EXPECT_EQ(Dump(StartOfParagraph(Position::AfterNode(image))),
            Dump(Position(image.PreviousSibling(), 0)));
  EXPECT_EQ(Dump(EndOfParagraph(Position::BeforeNode(image))),
            Dump(Position(image.NextSibling(), 3)));
}

TEST(PositionUnitsParagraphTest, EditingBoundaries) {
  EXPECT_EQ(Paragraph(u"<div contenteditable>a|aa<span contenteditable=false>"
                      u"bbb</span>ccc</div>"),
            "<div>^aaa|<span>bbb</span>ccc</div>");
  EXPECT_EQ(Paragraph(u"<div contenteditable>a|aa<span contenteditable=false>"
                      u"bbb</span>ccc</div>",
                      kCanSkipOver),
            "<div>^aaa<span>bbb</span>ccc|</div>");
  EXPECT_EQ(Paragraph(u"<div contenteditable>aaa<span contenteditable=false>"
                      u"bbb</span>c|cc</div>",
                      kCanSkipOver),
            "<div>^aaa<span>bbb</span>ccc|</div>");
}

}  // namespace

}  // namespace mitto
