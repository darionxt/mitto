// Copyright (c) 2013, Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// The text of a range as a user sees it. Blink's tests of the flat tree and of
// what other settings than toString()'s give are left out, and the runs that
// its tests put in brackets are joined here.
//
// Upstream: third_party/blink/renderer/core/editing/iterators/text_iterator_test.cc

#include "mitto/dom/text_iterator.h"

#include <stddef.h>

#include <array>
#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/selection_template.h"
#include "mitto/test/dom/editing_document.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

std::string TextBetween(const Position& start, const Position& end) {
  return base::UTF16ToUTF8(PlainText(EphemeralRange(start, end)));
}

// The text of all that is in `node`.
std::string TextIn(const Node& node) {
  return TextBetween(Position::FirstPositionInNode(node),
                     Position::LastPositionInNode(node));
}
std::string Iterate(std::u16string_view body) {
  const EditingDocument document(body);
  return TextIn(*document->Body());
}

// The text from the "^" in the markup to the "|".
std::string IterateMarked(std::u16string_view body) {
  const EditingDocument document(body);
  return TextBetween(document.Selection().anchor, document.Selection().focus);
}

TEST(TextIteratorTest, BasicIteration) {
  EXPECT_EQ(Iterate(u"<p>Hello, \ntext</p><p>iterator.</p>"),
            "Hello, text\n\niterator.");
  EXPECT_EQ(Iterate(u""), "");
  EXPECT_EQ(Iterate(u"a"), "a");
  EXPECT_EQ(Iterate(u"<div>a</div>"), "a");
  EXPECT_EQ(Iterate(u"<div>a</div><div>b</div>"), "a\nb");
  EXPECT_EQ(Iterate(u"<div style='line-height: 18px; min-height: 436px; '>"
                    u"debugging this note</div>"),
            "debugging this note");
  EXPECT_EQ(Iterate(u"<div>Hello<div><br><span></span></div></div>"),
            "Hello\n\n");
}

TEST(TextIteratorTest, BasicIterationOnChildrenWithStyle) {
  EXPECT_EQ(Iterate(u"<div style='left:22px'></div>\t\t\n"
                    u"<div style='left:26px'></div>\t\t\n\n"
                    u"<div>\t\t\t\n<div>\t\t\t\t\n<div>\t\t\t\t\t\n"
                    u"<div contenteditable style='line-height: 20px; "
                    u"min-height: 580px; '>hey</div>"
                    u"\t\t\t\t\n</div>\t\t\t\n</div>\t\t\n</div>\n\t\n"),
            "hey");
}

// http://crbug.com/41350470
TEST(TextIteratorTest, BasicIterationWithoutLayoutBetweenTextNode) {
  const std::string_view three_lines = "Line1\n\nLine2\n\nLine3";
  EXPECT_EQ(Iterate(u"<p>Line1<!-- A Comment --></p><p>Line2</p><p>Line3</p>"),
            three_lines);
  EXPECT_EQ(
      Iterate(u"<p>Line1</p><p>Line2<span hidden>b</span></p><p>Line3</p>"),
      three_lines);
  EXPECT_EQ(Iterate(u"<p>Line1<span style='display: none;'>hidden "
                    u"content</span></p><p>Line2</p><p>Line3</p>"),
            three_lines);
  EXPECT_EQ(Iterate(u"<p>Line1</p><p>Line2<meta charset='UTF-8'></p>"
                    u"<p>Line3</p>"),
            three_lines);
  EXPECT_EQ(Iterate(u"<p>Line1<style>body{ font-family: Arial, sans-serif; "
                    u"}</style></p><p>Line2</p><p>Line3</p>"),
            three_lines);
  EXPECT_EQ(Iterate(u"<p>Line1</p><p>Line2<base href='http://crbug.com/"
                    u"41350470'></p><p>Line3</p>"),
            three_lines);
}

TEST(TextIteratorTest, BasicIterationWithButtonInInlineElement) {
  EXPECT_EQ(Iterate(u"<div><span>test<div style='display: inline-flex;'>"
                    u"<button> </button></div>;</span></div>"),
            "test;");
}

TEST(TextIteratorTest, TextSecurity) {
  EXPECT_EQ(Iterate(u"<style>s {-webkit-text-security:disc;}</style>"
                    u"abc<s>foo</s>baz"),
            "abc\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2"
            "baz");
}

TEST(TextIteratorTest, NotEnteringTextControls) {
  EXPECT_EQ(Iterate(u"<p>Hello <input type='text' value='input'>!</p>"),
            "Hello !");
  EXPECT_EQ(Iterate(u"<p>Hello <input type='image' alt='alt'>!</p>"),
            "Hello !");
  EXPECT_EQ(Iterate(u"<p>Hello <textarea>text</textarea>!</p>"), "Hello !");
}

TEST(TextIteratorTest, NotEnteringShadowTree) {
  // TextIterator doesn't emit "text" since its layoutObject is not created. The
  // shadow tree is ignored.
  EXPECT_EQ(Iterate(u"<div>Hello, <span><template shadowrootmode=open>"
                    u"<span>shadow</span></template>text</span> iterator."
                    u"</div>"),
            "Hello,  iterator.");
  EXPECT_EQ(Iterate(u"<div>Hello, <span><template shadowrootmode=open>"
                    u"<span>first <span><template shadowrootmode=open>"
                    u"<span>second shadow</span></template>shadow</span></span>"
                    u"</template>text</span> iterator.</div>"),
            "Hello,  iterator.");
  // In this case a layoutObject for "text" is created, so it shows up here.
  EXPECT_EQ(Iterate(u"<div>Hello, <span><template shadowrootmode=open>"
                    u"<span>shadow <slot>content</slot></span></template>"
                    u"text</span> iterator.</div>"),
            "Hello, text iterator.");
}

TEST(TextIteratorTest, InShadowTree) {
  const EditingDocument document(
      u"<div id=host><template shadowrootmode=open><p id=first>a</p>"
      u"<p id=last>b</p></template></div>");
  const Element& first = document.ById(u"host", u"first");
  const Element& last = document.ById(u"host", u"last");
  EXPECT_EQ(TextIn(*first.ParentNode()), "a\n\nb");
  EXPECT_EQ(TextBetween(Position::LastPositionInNode(first),
                        Position::LastPositionInNode(last)),
            "\nb");
}

TEST(TextIteratorTest, FullyClipsContents) {
  EXPECT_EQ(Iterate(u"<div style='overflow: hidden; width: 200px; height: 0;'>"
                    u"I'm invisible</div>"),
            "");
}

TEST(TextIteratorTest, IgnoresContainerClip) {
  EXPECT_EQ(
      Iterate(u"<div style='overflow: hidden; width: 200px; height: 0;'>"
              u"<div>I'm not visible</div>"
              u"<div style='position: absolute; width: 200px; height: 200px; "
              u"top: 0; right: 0;'>but I am!</div></div>"),
      "but I am!");
}

TEST(TextIteratorTest, FullyClippedContentsDistributed) {
  // FIXME: The text below is actually invisible but TextIterator currently
  // thinks it's visible.
  EXPECT_EQ(Iterate(u"<div><template shadowrootmode=open><div style='overflow: "
                    u"hidden; width: 200px; height: 0;'><slot></slot></div>"
                    u"</template><div>Am I visible?</div></div>"),
            "Am I visible?");
}

TEST(TextIteratorTest, TrailingSpace) {
  // text_content = "ab\ncd"
  // offset mapping units:
  //   [0] I DOM:0-2 TC:0-2 "ab"
  //   [1] C DOM:2-4 TC:2-2 " " spaces after "ab"
  //   [2] I DOM:0-1 TC:2-3 <br>
  //   [3] I DOM:0-2 TC:3-5 "cd"
  EXPECT_EQ(Iterate(u"ab  <br>  cd"), "ab\ncd");
}

TEST(TextIteratorTest, WhitespaceCollapseForReplacedElements) {
  EXPECT_EQ(Iterate(u"<span>Some text </span> <input type='button' "
                    u"value='Button text'/><span>Some more text</span>"),
            "Some text Some more text");
}

// Regression test for crbug.com/630921
TEST(TextIteratorTest, EndingConditionWithDisplayNone) {
  EXPECT_EQ(IterateMarked(u"^<div style='display: none'><span>|hello</span>"
                          u"world</div>Lorem ipsum dolor sit amet."),
            "");
}

TEST(TextIteratorTest, PreserveLeadingSpace) {
  EXPECT_EQ(IterateMarked(u"<div style='width: 2em;'><b><i>^foo</i></b> bar|"
                          u"</div>"),
            "foo bar");
  EXPECT_EQ(IterateMarked(u"<div style='width: 2em;'><b><i>^foo </i></b> bar|"
                          u"</div>"),
            "foo bar");
}

TEST(TextIteratorTest, VisitsDisplayContentsChildren) {
  EXPECT_EQ(Iterate(u"<p>Hello, \ntext</p>"
                    u"<p style='display: contents'>iterator.</p>"),
            "Hello, textiterator.");
}

TEST(TextIteratorTest, Floats) {
  // float doesn't affect text iteration
  EXPECT_EQ(Iterate(u"abc<span style='float:left'>DEF</span>ghi"), "abcDEFghi");
  EXPECT_EQ(Iterate(u"abc<span style='float:right'>DEF</span>ghi"),
            "abcDEFghi");
}

TEST(TextIteratorTest, InlineBlock) {
  // inline-block doesn't insert newline around itself.
  EXPECT_EQ(Iterate(u"abc<span style='display:inline-block'>DEF<br>GHI</span>"
                    u"jkl"),
            "abcDEF\nGHIjkl");
}

TEST(TextIteratorTest, NoZWSForSpaceAfterNoWrapSpace) {
  EXPECT_EQ(Iterate(u"<span style='white-space: nowrap'>foo </span> bar"),
            "foo bar");
}

TEST(TextIteratorTest, IterateWithLockedSubtree) {
  EXPECT_EQ(Iterate(u"<div>foo<div style='content-visibility: hidden'>text"
                    u"</div>bar</div>"),
            "foobar");
}

TEST(TextIteratorTest, IterateRangeEndingAtLockedSubtree) {
  const EditingDocument document(
      u"<div id=start>start</div><div hidden=until-found><div id=end>end</div>"
      u"\n      foo</div>\n    ");
  EXPECT_EQ(TextBetween(Position::FirstPositionInNode(document.ById(u"start")),
                        Position::LastPositionInNode(document.ById(u"end"))),
            "start\n");
}

TEST(TextIteratorTest, WhatAUserCannotSelectOrSee) {
  EXPECT_EQ(Iterate(u"ab<b style='user-select: none'>xx</b>cd"), "abcd");
  EXPECT_EQ(Iterate(u"ab<b style='user-select: none'>x<i style='user-select: "
                    u"text'>y</i></b>cd"),
            "abycd");
  EXPECT_EQ(Iterate(u"ab<b style='visibility: hidden'>xx</b>cd"), "abcd");
  // The line break of a block that can't be selected is its neighbor's.
  EXPECT_EQ(Iterate(u"<div>a</div><div style='user-select: none'>x</div>"
                    u"<div>b</div>"),
            "a\nb");
}

TEST(TextIteratorTest, TextAsRendered) {
  EXPECT_EQ(Iterate(u"<p style='text-transform: uppercase'>stra\u00DFe</p>"),
            "STRASSE");
  EXPECT_EQ(Iterate(u"<pre>a  b\nc</pre>"), "a  b\nc");
  EXPECT_EQ(IterateMarked(u"<p>a^  b c|d</p>"), " b c");
}

TEST(TextIteratorTest, OriginalText) {
  const EditingDocument document(
      u"<p id=p style='text-transform: uppercase'>stra\u00DFe   1</p>");
  const Node& text = document.ChildOf(u"p");
  EXPECT_EQ(OriginalText(EphemeralRange(Position(text, 2), Position(text, 10))),
            u"ra\u00DFe 1");
}

// The letter is not in the text that the rest of the node has.
TEST(TextIteratorTest, RangeWithFirstLetter) {
  const struct {
    std::u16string_view paragraph;
    std::string_view text;
  } kCases[] = {
      {u"<p>^| (1) abc def</p>", ""},
      {u"<p>^ |(1) abc def</p>", ""},
      {u"<p>^ (|1) abc def</p>", "("},
      {u"<p>^ (1)| abc def</p>", "(1)"},
      {u"<p>^ (1) |abc def</p>", "(1) "},
      {u"<p>^ (1) abc def|</p>", "(1) abc def"},
      {u"<p> (^1) a|bc def</p>", "1) a"},
      {u"<p> (1) a^bc |def</p>", "bc "},
      {u"<p>^  | foo</p>", ""},
      {u"<p>^   f|oo</p>", "f"},
      {u"<p>^   foo|</p>", "foo"},
      {u"<p>^f|</p>", "f"},
  };
  for (const auto& test : kCases) {
    SCOPED_TRACE(base::UTF16ToUTF8(test.paragraph));
    EXPECT_EQ(IterateMarked(base::StrCat(
                  {u"<style>p::first-letter { font-size: 200% }</style>",
                   test.paragraph})),
              test.text);
  }
}

// crbug.com/1175482
TEST(TextIteratorTest, FirstLetterAndRemainingAreDifferentBlocks) {
  EXPECT_EQ(Iterate(u"<style>dt { float: left }"
                    u"*::first-letter { float: inherit }</style>"
                    u"<dt>Cascade</dt>"),
            "Cascade");
  constexpr std::u16string_view kStyle =
      u"<style>p::first-letter { float: left }</style>";
  EXPECT_EQ(IterateMarked(base::StrCat({kStyle, u"<p>^a|bc</p>"})), "a");
  EXPECT_EQ(IterateMarked(base::StrCat({kStyle, u"<p>^ab|c</p>"})), "ab");
  EXPECT_EQ(IterateMarked(base::StrCat({kStyle, u"<p>a^bc|</p>"})), "bc");
  EXPECT_EQ(IterateMarked(base::StrCat({kStyle, u"<p>^a|</p>"})), "a");
}

TEST(TextIteratorTest, HiddenFirstLetter) {
  for (const std::u16string_view white_space : {u"normal", u"pre"}) {
    EXPECT_EQ(Iterate(base::StrCat(
                  {u"<style>body::first-letter { visibility: hidden }"
                   u"body { white-space: ",
                   white_space, u" }</style>foo"})),
              "oo");
  }
}

// Chrome 157's getSelection().toString() of the same ranges.
TEST(TextIteratorTest, RangesOfStyledFirstLetters) {
  constexpr size_t kRangeCount = 5;
  constexpr std::array<std::u16string_view, kRangeCount> kRanges = {
      u"^  (A)  xyz|", u"^  (|A)  xyz", u"  (^A)|  xyz", u"  (A^)  x|yz",
      u"  (A) ^ xy|z"};
  const struct {
    std::u16string_view declarations;
    std::array<std::string_view, kRangeCount> text;
    std::array<std::string_view, kRangeCount> preformatted_text;
  } kCases[] = {
      {u"color: red",
       {"(A) xyz", "(", "A)", ") x", "xy"},
       {"  (A)  xyz", "  (", "A)", ")  x", " xy"}},
      {u"float: left",
       {"(A)xyz", "(", "A)", ")x", "xy"},
       {"  (A)  xyz", "  (", "A)", ")  x", " xy"}},
      {u"visibility: hidden",
       {" xyz", "", "", " x", "xy"},
       {"  xyz", "", "", "  x", " xy"}},
      {u"float: left; visibility: hidden",
       {"xyz", "", "", "x", "xy"},
       {"  xyz", "", "", "  x", " xy"}},
  };
  for (const auto& test : kCases) {
    for (size_t i = 0; i < kRangeCount; ++i) {
      SCOPED_TRACE(base::UTF16ToUTF8(
          base::StrCat({test.declarations, u" ", kRanges[i]})));
      const std::u16string style = base::StrCat(
          {u"<style>p::first-letter { ", test.declarations, u" }</style>"});
      EXPECT_EQ(
          IterateMarked(base::StrCat({style, u"<p>", kRanges[i], u"</p>"})),
          test.text[i]);
      EXPECT_EQ(
          IterateMarked(base::StrCat(
              {style, u"<p style='white-space: pre'>", kRanges[i], u"</p>"})),
          test.preformatted_text[i]);
    }
  }
}

TEST(TextIteratorTest, Tables) {
  EXPECT_EQ(Iterate(u"<table><tr><td>a<td>b<tr><td>c<td>d</table>"),
            "a\tb\nc\td");
  EXPECT_EQ(Iterate(u"x<table><caption>t</caption><tr><td>a<td>b</table>y"),
            "x\nt\na\tb\ny");
  EXPECT_EQ(Iterate(u"x<div style='display: table-cell'>a</div>"
                    u"<div style='display: table-cell'>b</div>"),
            "xa\tb");
  EXPECT_EQ(Iterate(u"x<table style='display: inline-table'><tr><td>a</table>"
                    u"y"),
            "x \na\n y");
}

TEST(TextIteratorTest, FirstCellIsOfTheSectionThatShowsFirst) {
  // The header is after the anonymous section, but shows before it.
  EXPECT_EQ(Iterate(u"x<div style='display: inline-table'>"
                    u"<div style='display: table-cell'>a</div>"
                    u"<div style='display: table-header-group'>"
                    u"<div style='display: table-cell'>h</div></div></div>"),
            "x \ta\nh ");
  // A footer shows after it.
  EXPECT_EQ(Iterate(u"x<div style='display: inline-table'>"
                    u"<div style='display: table-cell'>a</div>"
                    u"<div style='display: table-footer-group'>"
                    u"<div style='display: table-cell'>f</div></div></div>"),
            "x a\nf ");
}

TEST(TextIteratorTest, StartPastTheTextBeforeABlock) {
  EXPECT_EQ(IterateMarked(u"<p>ab^</p><p>c|d</p>"), "\nc");
  // The block is in the node that the range starts in, and not in its line.
  EXPECT_EQ(IterateMarked(u"<div><b>x</b><!--^--><div>c|d</div></div>"), "\nc");
  EXPECT_EQ(IterateMarked(u"<div><b>x</b><!--^--><i>c|d</i></div>"), "c");
}

TEST(TextIteratorTest, EndAtTheStartOfABlock) {
  const EditingDocument document(u"<p>ab</p><p id=last>cd</p>");
  EXPECT_EQ(TextBetween(Position::FirstPositionInNode(*document->Body()),
                        Position::FirstPositionInNode(document.ById(u"last"))),
            "ab\n\n");
}

TEST(TextIteratorTest, EmptyRanges) {
  EXPECT_EQ(PlainText(EphemeralRange()), u"");
  EXPECT_EQ(IterateMarked(u"<p>a|b</p>"), "");
  EXPECT_EQ(IterateMarked(u"<p>ab</p><!--|--><p>cd</p>"), "");
}

}  // namespace

}  // namespace mitto
