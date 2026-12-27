// Copyright 2017 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// How a selection grows to words and paragraphs, and the ends of a word on
// either side of a position.
//
// Upstream: third_party/blink/renderer/core/editing/visible_units_word_test.cc
// Upstream: third_party/blink/renderer/core/editing/visible_selection_test.cc
// Upstream: third_party/blink/renderer/core/editing/selection_controller_test.cc

#include "mitto/dom/selection_granularity.h"

#include <string>
#include <string_view>

#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/position_units.h"
#include "mitto/dom/selection_template.h"
#include "mitto/test/dom/editing_document.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

// The markup of `body` with the start and the end of the word at the caret.
std::string WordAt(std::u16string_view body,
                   WordSide side = WordSide::kNextWordIfOnBoundary) {
  const EditingDocument document(body);
  const PositionInFlatTree focus = ToPositionInFlatTree(document.Focus());
  return document.Markup(
      SelectionInDomTree{ToPositionInDomTree(StartOfWordPosition(focus, side)),
                         ToPositionInDomTree(EndOfWordPosition(focus, side))});
}

// The markup of `body` with the selection that its caret grows to.
std::string Expanded(std::u16string_view body, TextGranularity granularity) {
  const EditingDocument document(body);
  return document.Markup(ToSelectionInDomTree(ExpandWithGranularity(
      PositionInFlatTreeWithAffinity(ToPositionInFlatTree(document.Focus())),
      granularity)));
}

std::string Word(std::u16string_view body) {
  return Expanded(body, TextGranularity::kWord);
}

std::string Paragraph(std::u16string_view body) {
  return Expanded(body, TextGranularity::kParagraph);
}

TEST(SelectionGranularityTest, NextWordIfOnBoundary) {
  EXPECT_EQ(WordAt(u"<p> |(1) abc def</p>"), "<p> ^(|1) abc def</p>");
  EXPECT_EQ(WordAt(u"<p> (|1) abc def</p>"), "<p> (^1|) abc def</p>");
  EXPECT_EQ(WordAt(u"<p> (1|) abc def</p>"), "<p> (1^)| abc def</p>");
  EXPECT_EQ(WordAt(u"<p> (1)| abc def</p>"), "<p> (1)^ |abc def</p>");
  EXPECT_EQ(WordAt(u"<p> (1) |abc def</p>"), "<p> (1) ^abc| def</p>");
  EXPECT_EQ(WordAt(u"<p> (1) a|bc def</p>"), "<p> (1) ^abc| def</p>");
  EXPECT_EQ(WordAt(u"<p> (1) abc| def</p>"), "<p> (1) abc^ |def</p>");
  EXPECT_EQ(WordAt(u"<p> (1) abc de|f</p>"), "<p> (1) abc ^def|</p>");
}

TEST(SelectionGranularityTest, PreviousWordIfOnBoundary) {
  constexpr auto kPrevious = WordSide::kPreviousWordIfOnBoundary;
  EXPECT_EQ(WordAt(u"<p> (|1) abc def</p>", kPrevious),
            "<p> ^(|1) abc def</p>");
  EXPECT_EQ(WordAt(u"<p> (1|) abc def</p>", kPrevious),
            "<p> (^1|) abc def</p>");
  EXPECT_EQ(WordAt(u"<p> (1)| abc def</p>", kPrevious),
            "<p> (1^)| abc def</p>");
  EXPECT_EQ(WordAt(u"<p> (1) |abc def</p>", kPrevious),
            "<p> (1)^ |abc def</p>");
  EXPECT_EQ(WordAt(u"<p> (1) ab|c def</p>", kPrevious),
            "<p> (1) ^abc| def</p>");
  EXPECT_EQ(WordAt(u"<p> (1) abc| def</p>", kPrevious),
            "<p> (1) ^abc| def</p>");
  EXPECT_EQ(WordAt(u"<p> (1) abc |def</p>", kPrevious),
            "<p> (1) abc^ |def</p>");
  EXPECT_EQ(WordAt(u"<p> (1) abc def|</p>", kPrevious),
            "<p> (1) abc ^def|</p>");
}

TEST(SelectionGranularityTest, Word) {
  // Beginning, middle and end of a word, before and after a comma.
  EXPECT_EQ(Word(u"<p>|Lorem ipsum, dolor</p>"), "<p>^Lorem| ipsum, dolor</p>");
  EXPECT_EQ(Word(u"<p>Lorem ip|sum, dolor</p>"), "<p>Lorem ^ipsum|, dolor</p>");
  EXPECT_EQ(Word(u"<p>Lorem| ipsum, dolor</p>"), "<p>Lorem^ |ipsum, dolor</p>");
  EXPECT_EQ(Word(u"<p>Lorem ipsum|, dolor</p>"), "<p>Lorem ipsum^,| dolor</p>");
  EXPECT_EQ(Word(u"<p>Lorem ipsum,| dolor</p>"), "<p>Lorem ipsum,^ |dolor</p>");
}

TEST(SelectionGranularityTest, WordAtTheEndOfALine) {
  EXPECT_EQ(Word(u"<pre>(1)|\n(2)</pre>"), "<pre>(1)^\n|(2)</pre>");
  EXPECT_EQ(Word(u"<pre>ab:|\ncd</pre>"), "<pre>ab:^\n|cd</pre>");
}

TEST(SelectionGranularityTest, ParagraphInATextWithoutOneAfterIt) {
  EXPECT_EQ(Paragraph(u"<div>Hello |World!</div>"),
            "<div>^Hello World!|</div>");
  // Its spans are one paragraph, also around a comment, which the markup leaves
  // out.
  EXPECT_EQ(Paragraph(u"<div><span>He|llo</span> <b>before</b><!-- c -->"
                      u"<span>after</span></div>"),
            "<div><span>^Hello</span> <b>before</b><span>after|</span></div>");
}

TEST(SelectionGranularityTest, SkipsWhitespace) {
  const EditingDocument document(
      u"<p id=t>ab cd</p><p id=u>ab</p><input id=i type=checkbox>"
      u"<div style=user-select:none>abc</div>");
  Node& text = document.ChildOf(u"t");
  EXPECT_EQ(Dump(SkipWhitespace(PositionInFlatTree(text, 2))),
            "#text \"ab cd\"@offsetInAnchor[3]");
  EXPECT_EQ(Dump(SkipWhitespace(PositionInFlatTree(text, 3))),
            "#text \"ab cd\"@offsetInAnchor[3]");
  EXPECT_EQ(Dump(SkipWhitespace(PositionInFlatTree(document.ChildOf(u"u"), 2))),
            "#text \"ab\"@offsetInAnchor[2]");
  // For http://crbug.com/700368
  const PositionInFlatTree after_input =
      PositionInFlatTree::AfterNode(document.ById(u"i"));
  EXPECT_TRUE(SkipWhitespace(after_input) == after_input);
}

}  // namespace

}  // namespace mitto
