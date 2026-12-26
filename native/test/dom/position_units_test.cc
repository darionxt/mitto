// Copyright 2015 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights
// reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Where a caret goes by character, by word, by sentence and to the ends of the
// document, with Blink's own cases for Windows.
//
// Upstream: third_party/blink/renderer/core/editing/position_units_test.cc
// Upstream: third_party/blink/renderer/core/editing/position_units_word_test.cc
// Upstream: third_party/blink/renderer/core/editing/position_units_sentence_test.cc
// Upstream: third_party/blink/renderer/core/editing/visible_units_word_test.cc

#include "mitto/dom/position_units.h"

#include <stdint.h>

#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/visible_position.h"
#include "mitto/dom/visible_units.h"
#include "mitto/test/dom/editing_document.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

using PositionFunction = PositionInFlatTree (*)(const PositionInFlatTree&);

// The markup of `body` with the caret where `function` puts it.
std::string Go(PositionFunction function, std::u16string_view body) {
  const EditingDocument document(body);
  return document.Markup(function(ToPositionInFlatTree(document.Focus())));
}

std::string StartOfWord(std::u16string_view body) {
  return Go(
      [](const PositionInFlatTree& position) {
        return StartOfWordPosition(position);
      },
      body);
}
std::string EndOfWord(std::u16string_view body) {
  return Go(
      [](const PositionInFlatTree& position) {
        return EndOfWordPosition(position);
      },
      body);
}

// Where a caret that goes there stands.
std::string Canonical(PositionFunction function, std::u16string_view body) {
  const EditingDocument document(body);
  return document.Markup(CanonicalPositionOf(
      ToPositionInDomTree(function(ToPositionInFlatTree(document.Focus())))));
}

std::string NextWord(std::u16string_view body) {
  return Canonical(NextWordPosition, body);
}
std::string PreviousWord(std::u16string_view body) {
  return Canonical(PreviousWordPosition, body);
}

// By character.

PositionInFlatTree NextPosition(const PositionInFlatTree& position) {
  return NextPositionOf(PositionInFlatTreeWithAffinity(position)).GetPosition();
}
PositionInFlatTree PreviousPosition(const PositionInFlatTree& position) {
  return PreviousPositionOf(position).GetPosition();
}

TEST(PositionUnitsTest, NextPosition) {
  EXPECT_EQ(Go(NextPosition, u"<p>|abc</p>"), "<p>a|bc</p>");
  EXPECT_EQ(Go(NextPosition, u"<p>a|bc</p>"), "<p>ab|c</p>");
  // There is none at the end.
  EXPECT_EQ(Go(NextPosition, u"<p>x|</p>"), "<p>x</p>");
}

// The one of the DOM tree leaves editing hosts.
TEST(PositionUnitsTest, NextPositionInDomTree) {
  const auto next = [](std::u16string_view body) {
    const EditingDocument document(body);
    return document.Markup(
        NextPositionOf(CreateVisiblePosition(document.Focus())).GetPosition());
  };
  EXPECT_EQ(next(u"<p>a|bc</p>"), "<p>ab|c</p>");
  EXPECT_EQ(next(u"<p contenteditable>a|</p><p>b</p>"), "<p>a</p><p>|b</p>");
  EXPECT_EQ(next(u"<p>x|</p>"), "<p>x</p>");
}

TEST(PositionUnitsTest, PreviousPosition) {
  EXPECT_EQ(Go(PreviousPosition, u"<p>abc|</p>"), "<p>ab|c</p>");
  EXPECT_EQ(Go(PreviousPosition, u"<p>a|bc</p>"), "<p>|abc</p>");
  EXPECT_EQ(Go(PreviousPosition, u"<p>|x</p>"), "<p>x</p>");
}

TEST(PositionUnitsTest, PreviousPositionOfStartOfDocument) {
  const EditingDocument document(u"<p>abc</p>");
  EXPECT_EQ(Dump(PreviousPosition(PositionInFlatTree::FirstPositionInNode(
                *document->DocumentElement()))),
            "null");
}

TEST(PositionUnitsTest, EditingBoundaries) {
  // One stays in its host.
  EXPECT_EQ(Go(NextPosition, u"<div contenteditable>abc|</div><div>def</div>"),
            "<div>abc</div><div>def</div>");
  EXPECT_EQ(
      Go(PreviousPosition, u"<div>abc</div><div contenteditable>|def</div>"),
      "<div>abc</div><div>def</div>");
  // It goes past what is not editable in it.
  EXPECT_EQ(Go(NextPosition,
               u"<div contenteditable>abc|<span contenteditable=false>NE</span>"
               u"xyz</div>"),
            "<div>abc<span>NE</span>|xyz</div>");
  EXPECT_EQ(Go(PreviousPosition,
               u"<div contenteditable>abc<span contenteditable=false>NE</span>"
               u"|xyz</div>"),
            "<div>abc|<span>NE</span>xyz</div>");
  // From what is not editable, an empty host is no place of its own.
  EXPECT_EQ(Go(NextPosition, u"<p>a|<span contenteditable></span>b</p>"),
            "<p>a<span></span>b|</p>");
  EXPECT_EQ(Go(PreviousPosition, u"<p>a<span contenteditable></span>|b</p>"),
            "<p>|a<span></span>b</p>");
}

// By word.

TEST(PositionUnitsTest, StartOfWord) {
  EXPECT_EQ(StartOfWord(u"<p>| (1) abc def</p>"), "<p> |(1) abc def</p>");
  EXPECT_EQ(StartOfWord(u"<p> |(1) abc def</p>"), "<p> |(1) abc def</p>");
  EXPECT_EQ(StartOfWord(u"<p> (|1) abc def</p>"), "<p> (|1) abc def</p>");
  EXPECT_EQ(StartOfWord(u"<p> (1|) abc def</p>"), "<p> (1|) abc def</p>");
  EXPECT_EQ(StartOfWord(u"<p> (1)| abc def</p>"), "<p> (1)| abc def</p>");
  EXPECT_EQ(StartOfWord(u"<p> (1) |abc def</p>"), "<p> (1) |abc def</p>");
  EXPECT_EQ(StartOfWord(u"<p> (1) a|bc def</p>"), "<p> (1) |abc def</p>");
  EXPECT_EQ(StartOfWord(u"<p> (1) ab|c def</p>"), "<p> (1) |abc def</p>");
  EXPECT_EQ(StartOfWord(u"<p> (1) abc| def</p>"), "<p> (1) abc| def</p>");
  EXPECT_EQ(StartOfWord(u"<p> (1) abc |def</p>"), "<p> (1) abc |def</p>");
  EXPECT_EQ(StartOfWord(u"<p> (1) abc d|ef</p>"), "<p> (1) abc |def</p>");
  EXPECT_EQ(StartOfWord(u"<p> (1) abc de|f</p>"), "<p> (1) abc |def</p>");
  EXPECT_EQ(StartOfWord(u"<p> (1) abc def|</p>"), "<p> (1) abc def|</p>");
  EXPECT_EQ(StartOfWord(u"<p> (1) abc def</p>|"), "<p> (1) abc def|</p>");
}

TEST(PositionUnitsTest, StartOfWordFirstLetter) {
  const auto start_of_word = [](std::u16string_view body) {
    return StartOfWord(base::StrCat(
        {u"<style>p::first-letter {font-size:200%;}</style>", body}));
  };
  // Note: Expectations should match with |StartOfWord|.
  EXPECT_EQ(start_of_word(u"<p>| (1) abc def</p>"), "<p> |(1) abc def</p>");
  EXPECT_EQ(start_of_word(u"<p> |(1) abc def</p>"), "<p> |(1) abc def</p>");
  EXPECT_EQ(start_of_word(u"<p> (|1) abc def</p>"), "<p> (|1) abc def</p>");
  EXPECT_EQ(start_of_word(u"<p> (1|) abc def</p>"), "<p> (1|) abc def</p>");
  EXPECT_EQ(start_of_word(u"<p> (1)| abc def</p>"), "<p> (1)| abc def</p>");
  EXPECT_EQ(start_of_word(u"<p> (1) |abc def</p>"), "<p> (1) |abc def</p>");
  EXPECT_EQ(start_of_word(u"<p> (1) ab|c def</p>"), "<p> (1) |abc def</p>");
  EXPECT_EQ(start_of_word(u"<p> (1) abc| def</p>"), "<p> (1) abc| def</p>");
  EXPECT_EQ(start_of_word(u"<p> (1) abc def|</p>"), "<p> (1) abc def|</p>");
}

TEST(PositionUnitsTest, StartOfWordCrossing) {
  EXPECT_EQ(StartOfWord(u"<b>abc</b><i>|def</i>"), "<b>|abc</b><i>def</i>");
  EXPECT_EQ(StartOfWord(u"<b>abc</b><i>def</i>|"), "<b>abc</b><i>def|</i>");
}

TEST(PositionUnitsTest, EndOfWord) {
  EXPECT_EQ(EndOfWord(u"<p>| (1) abc def</p>"), "<p> (|1) abc def</p>");
  EXPECT_EQ(EndOfWord(u"<p> |(1) abc def</p>"), "<p> (|1) abc def</p>");
  EXPECT_EQ(EndOfWord(u"<p> (|1) abc def</p>"), "<p> (1|) abc def</p>");
  EXPECT_EQ(EndOfWord(u"<p> (1|) abc def</p>"), "<p> (1)| abc def</p>");
  EXPECT_EQ(EndOfWord(u"<p> (1)| abc def</p>"), "<p> (1) |abc def</p>");
  EXPECT_EQ(EndOfWord(u"<p> (1) |abc def</p>"), "<p> (1) abc| def</p>");
  EXPECT_EQ(EndOfWord(u"<p> (1) a|bc def</p>"), "<p> (1) abc| def</p>");
  EXPECT_EQ(EndOfWord(u"<p> (1) ab|c def</p>"), "<p> (1) abc| def</p>");
  EXPECT_EQ(EndOfWord(u"<p> (1) abc| def</p>"), "<p> (1) abc |def</p>");
  EXPECT_EQ(EndOfWord(u"<p> (1) abc |def</p>"), "<p> (1) abc def|</p>");
  EXPECT_EQ(EndOfWord(u"<p> (1) abc d|ef</p>"), "<p> (1) abc def|</p>");
  EXPECT_EQ(EndOfWord(u"<p> (1) abc de|f</p>"), "<p> (1) abc def|</p>");
  EXPECT_EQ(EndOfWord(u"<p> (1) abc def|</p>"), "<p> (1) abc def|</p>");
  EXPECT_EQ(EndOfWord(u"<p> (1) abc def</p>|"), "<p> (1) abc def</p>|");
}

// Blink counts the letters that text-transform makes, "ASS B" here.
TEST(PositionUnitsTest, WordInTextThatTextTransformMakesLonger) {
  constexpr std::u16string_view kUpperCase =
      u"<style>p { text-transform: uppercase }</style>";
  EXPECT_EQ(EndOfWord(base::StrCat({kUpperCase, u"<p>|a\u00DF b</p>"})),
            "<p>a\u00DF |b</p>");
  EXPECT_EQ(EndOfWord(base::StrCat({kUpperCase, u"<p>|a\u00DF</p>"})),
            "<p>a\u00DF|</p>");
  EXPECT_EQ(StartOfWord(base::StrCat({kUpperCase, u"<p>a\u00DF b|c</p>"})),
            "<p>a\u00DF |bc</p>");
}

// https://crbug.com/40848794
TEST(PositionUnitsTest, WordInAdjacentEditableSpans) {
  constexpr std::u16string_view kBody =
      u"<div><span contenteditable>SpanNumber1</span>"
      u"<span contenteditable>SpanN|umber2</span>"
      u"<span contenteditable>SpanNumber3</span></div>";
  EXPECT_EQ(StartOfWord(kBody),
            "<div><span>SpanNumber1</span><span>|SpanNumber2</span>"
            "<span>SpanNumber3</span></div>");
  EXPECT_EQ(EndOfWord(kBody),
            "<div><span>SpanNumber1</span><span>SpanNumber2|</span>"
            "<span>SpanNumber3</span></div>");
}

TEST(PositionUnitsTest, WordShadowDom) {
  const EditingDocument document(
      u"<span id=host><template shadowrootmode=open>"
      u"<p><u id=four>44444</u><slot name=two></slot><span id=space> </span>"
      u"<slot name=one></slot><u id=five>55555</u></p></template>"
      u"<b slot=one id=one>1</b> <b slot=two id=two>22</b></span>"
      u"<i id=three>333</i>");
  const Node& one = document.ChildOf(u"one");
  const Node& two = document.ChildOf(u"two");
  const Node& three = document.ChildOf(u"three");
  const Node& four = *document.ById(u"host", u"four").FirstChild();
  const Node& five = *document.ById(u"host", u"five").FirstChild();
  const Node& space = *document.ById(u"host", u"space").FirstChild();

  const auto start_of_word = [](const Node& node, uint32_t offset) {
    return Dump(CanonicalPositionOf(StartOfWordPosition(
        CanonicalPositionOf(PositionInFlatTree(node, offset)))));
  };
  // Flat tree canonicalization moves result to downstream position
  const std::string after_space = Dump(PositionInFlatTree(space, 1));
  const std::string before_four = Dump(PositionInFlatTree(four, 0));
  EXPECT_EQ(start_of_word(one, 0), after_space);
  EXPECT_EQ(start_of_word(one, 1), after_space);
  EXPECT_EQ(start_of_word(two, 0), before_four);
  EXPECT_EQ(start_of_word(two, 1), before_four);
  EXPECT_EQ(start_of_word(three, 1), Dump(PositionInFlatTree(three, 0)));
  EXPECT_EQ(start_of_word(four, 1), before_four);
  EXPECT_EQ(start_of_word(five, 1), after_space);

  const auto end_of_word = [](const Node& node, uint32_t offset) {
    return Dump(EndOfWordPosition(PositionInFlatTree(node, offset)));
  };
  const std::string after_two = Dump(PositionInFlatTree(two, 2));
  const std::string after_five = Dump(PositionInFlatTree(five, 5));
  EXPECT_EQ(end_of_word(one, 0), after_five);
  EXPECT_EQ(end_of_word(one, 1), after_five);
  EXPECT_EQ(end_of_word(two, 0), after_two);
  EXPECT_EQ(end_of_word(two, 1), after_two);
  EXPECT_EQ(end_of_word(three, 1), Dump(PositionInFlatTree(three, 3)));
  EXPECT_EQ(end_of_word(four, 1), after_two);
  EXPECT_EQ(end_of_word(five, 1), after_five);
}

TEST(PositionUnitsTest, WordTextSecurity) {
  // Note: |StartOfWordPosition()| considers security characters
  // as a sequence "x".
  for (const std::u16string_view body :
       {u"|abc<s>foo bar</s>baz", u"abc|<s>foo bar</s>baz",
        u"abc<s>|foo bar</s>baz", u"abc<s>f|oo bar</s>baz",
        u"abc<s>foo| bar</s>baz", u"abc<s>foo |bar</s>baz",
        u"abc<s>foo bar|</s>baz", u"abc<s>foo bar</s>|baz",
        u"abc<s>foo bar</s>b|az"}) {
    const std::u16string markup =
        base::StrCat({u"<style>s {-webkit-text-security:disc;}</style>", body});
    EXPECT_EQ(StartOfWord(markup), "|abc<s>foo bar</s>baz");
    EXPECT_EQ(EndOfWord(markup), "abc<s>foo bar</s>baz|");
  }
}

TEST(PositionUnitsTest, WordTextControl) {
  EXPECT_EQ(StartOfWord(u"|foo<input value=bla>bar"), "|foo<input>bar");
  EXPECT_EQ(StartOfWord(u"fo|o<input value=bla>bar"), "|foo<input>bar");
  EXPECT_EQ(StartOfWord(u"foo|<input value=bla>bar"), "foo|<input>bar");
  EXPECT_EQ(StartOfWord(u"foo<input value=bla>|bar"), "foo<input>|bar");
  EXPECT_EQ(StartOfWord(u"foo<input value=bla>ba|r"), "foo<input>|bar");
  EXPECT_EQ(StartOfWord(u"foo<input value=bla>bar|"), "foo<input>bar|");

  EXPECT_EQ(EndOfWord(u"|foo<input value=bla>bar"), "foo|<input>bar");
  EXPECT_EQ(EndOfWord(u"fo|o<input value=bla>bar"), "foo|<input>bar");
  EXPECT_EQ(EndOfWord(u"foo|<input value=bla>bar"), "foo<input>|bar");
  EXPECT_EQ(EndOfWord(u"foo<input value=bla>|bar"), "foo<input>bar|");
  EXPECT_EQ(EndOfWord(u"foo<input value=bla>ba|r"), "foo<input>bar|");
  EXPECT_EQ(EndOfWord(u"foo<input value=bla>bar|"), "foo<input>bar|");
}

TEST(PositionUnitsTest, NextWord) {
  EXPECT_EQ(NextWord(u"<p>| (1) abc def</p>"), "<p> (|1) abc def</p>");
  EXPECT_EQ(NextWord(u"<p> |(1) abc def</p>"), "<p> (|1) abc def</p>");
  EXPECT_EQ(NextWord(u"<p> (|1) abc def</p>"), "<p> (1|) abc def</p>");
  EXPECT_EQ(NextWord(u"<p> (1|) abc def</p>"), "<p> (1) |abc def</p>");
  EXPECT_EQ(NextWord(u"<p> (1)| abc def</p>"), "<p> (1) |abc def</p>");
  EXPECT_EQ(NextWord(u"<p> (1) |abc def</p>"), "<p> (1) abc |def</p>");
  EXPECT_EQ(NextWord(u"<p> (1) a|bc def</p>"), "<p> (1) abc |def</p>");
  EXPECT_EQ(NextWord(u"<p> (1) ab|c def</p>"), "<p> (1) abc |def</p>");
  EXPECT_EQ(NextWord(u"<p> (1) abc| def</p>"), "<p> (1) abc |def</p>");
  EXPECT_EQ(NextWord(u"<p> (1) abc |def</p>"), "<p> (1) abc def|</p>");
  EXPECT_EQ(NextWord(u"<p> (1) abc d|ef</p>"), "<p> (1) abc def|</p>");
  EXPECT_EQ(NextWord(u"<p> (1) abc de|f</p>"), "<p> (1) abc def|</p>");
  EXPECT_EQ(NextWord(u"<p> (1) abc def|</p>"), "<p> (1) abc def|</p>");
  EXPECT_EQ(NextWord(u"<p> (1) abc def</p>|"), "<p> (1) abc def|</p>");
}

TEST(PositionUnitsTest, NextWordCrossingBlock) {
  EXPECT_EQ(NextWord(u"<p>|abc</p><p>def</p>"), "<p>abc|</p><p>def</p>");
  EXPECT_EQ(NextWord(u"<p>abc|</p><p>def</p>"), "<p>abc</p><p>|def</p>");
  EXPECT_EQ(NextWord(u"<p>|<br></p><p>abc</p>"), "<p><br></p><p>|abc</p>");
}

TEST(PositionUnitsTest, NextWordMixedEditability) {
  // Out of the host's text, past what is not editable in it.
  EXPECT_EQ(NextWord(u"<p contenteditable>|abc<b contenteditable=false>def ghi"
                     u"</b>jkl mno</p>"),
            "<p>abc<b>def ghi</b>|jkl mno</p>");
  EXPECT_EQ(NextWord(u"<p contenteditable>abc<b contenteditable=false>|def ghi"
                     u"</b>jkl mno</p>"),
            "<p>abc<b>def |ghi</b>jkl mno</p>");
  EXPECT_EQ(NextWord(u"<p contenteditable>abc<b contenteditable=false>def |ghi"
                     u"</b>jkl mno</p>"),
            "<p>abc<b>def ghi|</b>jkl mno</p>");
  EXPECT_EQ(NextWord(u"<p contenteditable>abc<b contenteditable=false>def ghi|"
                     u"</b>jkl mno</p>"),
            "<p>abc<b>def ghi|</b>jkl mno</p>");
}

TEST(PositionUnitsTest, NextWordPunctuation) {
  EXPECT_EQ(NextWord(u"|abc.def"), "abc|.def");
  EXPECT_EQ(NextWord(u"ab|c.def"), "abc|.def");
  EXPECT_EQ(NextWord(u"abc|.def"), "abc.|def");
  EXPECT_EQ(NextWord(u"abc.|def"), "abc.def|");

  EXPECT_EQ(NextWord(u"|abc...def"), "abc|...def");
  EXPECT_EQ(NextWord(u"abc|...def"), "abc...|def");
  EXPECT_EQ(NextWord(u"abc.|..def"), "abc...|def");
  EXPECT_EQ(NextWord(u"abc..|.def"), "abc...|def");
  EXPECT_EQ(NextWord(u"abc...|def"), "abc...def|");

  EXPECT_EQ(NextWord(u"|abc ((())) def"), "abc |((())) def");
  EXPECT_EQ(NextWord(u"abc |((())) def"), "abc ((())) |def");
  EXPECT_EQ(NextWord(u"|abc 32.3 def"), "abc |32.3 def");
  EXPECT_EQ(NextWord(u"abc |32.3 def"), "abc 32.3 |def");
}

// On Windows, caret navigation should treat punctuation following whitespace
// as a word boundary, even if immediately followed by a line break.
TEST(PositionUnitsTest, NextWordPunctuationFollowedByLineBreak) {
  const auto next_word = [](std::u16string_view text) {
    return NextWord(base::StrCat(
        {u"<style>p { white-space: pre; }</style><p>", text, u"</p>"}));
  };
  // 1. Verify caret stops at punctuation preceded by space, then moves to next
  // line.
  EXPECT_EQ(next_word(u"|    {\n"), "<p>    |{\n</p>");
  EXPECT_EQ(next_word(u"    |{\n"), "<p>    {|\n</p>");
  EXPECT_EQ(next_word(u"foo|\n    {\n"), "<p>foo\n    |{\n</p>");
  EXPECT_EQ(next_word(u"foo\n    |{\n"), "<p>foo\n    {|\n</p>");

  // 2. Verify skipping newline and whitespace to reach punctuation.
  EXPECT_EQ(next_word(u"|\n   ."), "<p>\n   |.</p>");

  // 3. Verify standard behavior: skip newline to reach punctuation immediately.
  EXPECT_EQ(next_word(u"|\n."), "<p>\n|.</p>");

  // 4. Verify stopping at punctuation boundaries within text.
  EXPECT_EQ(next_word(u"f|oo{bar}"), "<p>foo|{bar}</p>");
  EXPECT_EQ(next_word(u"foo|{bar}"), "<p>foo{|bar}</p>");
  EXPECT_EQ(next_word(u"foo{|bar}"), "<p>foo{bar|}</p>");

  // 5. Verify stopping at every punctuation separated by space.
  EXPECT_EQ(next_word(u"f|oo{ { bar} }"), "<p>foo|{ { bar} }</p>");
  EXPECT_EQ(next_word(u"foo|{ { bar} }"), "<p>foo{ |{ bar} }</p>");
  EXPECT_EQ(next_word(u"foo{ |{ bar} }"), "<p>foo{ { |bar} }</p>");
  EXPECT_EQ(next_word(u"foo{ { |bar} }"), "<p>foo{ { bar|} }</p>");
  EXPECT_EQ(next_word(u"foo{ { bar|} }"), "<p>foo{ { bar} |}</p>");

  // 6. Verify navigation across multiple lines with text and punctuation.
  EXPECT_EQ(next_word(u"|{\nhello\n}"), "<p>{|\nhello\n}</p>");
  EXPECT_EQ(next_word(u"{|\nhello\n}"), "<p>{\n|hello\n}</p>");
  EXPECT_EQ(next_word(u"{\nhe|llo\n}"), "<p>{\nhello|\n}</p>");
  EXPECT_EQ(next_word(u"{\nhello|\n}"), "<p>{\nhello\n|}</p>");

  // 7. Verify stopping at start of punctuation block, then moving to line end.
  EXPECT_EQ(next_word(u"\n  |   {{{{\n    world\n    }}}}"),
            "<p>\n     |{{{{\n    world\n    }}}}</p>");
  EXPECT_EQ(next_word(u"\n     |{{{{\n    world\n    }}}}"),
            "<p>\n     {{{{|\n    world\n    }}}}</p>");

  // 8. Verify skipping punctuation group in bulk and moving to the line end.
  EXPECT_EQ(next_word(u"\n    {|{{{\n    world\n    }}}}"),
            "<p>\n    {{{{|\n    world\n    }}}}</p>");

  // 9. Verify skipping mixed punctuation group in bulk and moving to the line
  // end.
  EXPECT_EQ(next_word(u"\n    {|{..{{\n    world\n    }}..}}"),
            "<p>\n    {{..{{|\n    world\n    }}..}}</p>");
  EXPECT_EQ(next_word(u"\n    {{..{{\n    world\n    }|}..}}"),
            "<p>\n    {{..{{\n    world\n    }}..}}|</p>");

  // 10. Verify handling of tabs (\t) as whitespace before punctuation.
  EXPECT_EQ(next_word(u"|\t\t{\n"), "<p>\t\t|{\n</p>");
  EXPECT_EQ(next_word(u"\t\t{|\n\t\thello\n\t\t}"),
            "<p>\t\t{\n\t\t|hello\n\t\t}</p>");
  EXPECT_EQ(next_word(u"\t\t{\n\t\t|hello\n\t\t}"),
            "<p>\t\t{\n\t\thello|\n\t\t}</p>");
  EXPECT_EQ(next_word(u"\t\t{\n\t\thello|\n\t\t}"),
            "<p>\t\t{\n\t\thello\n\t\t|}</p>");

  // 11. Verify non-ascii.
  EXPECT_EQ(next_word(u"|    \u00BF\n"), "<p>    |\u00BF\n</p>");
  EXPECT_EQ(next_word(u"|\n\u00BF\n"), "<p>\n|\u00BF\n</p>");
  EXPECT_EQ(next_word(u"|hello\u00BFworld"), "<p>hello|\u00BFworld</p>");
  EXPECT_EQ(next_word(u"hello|\u00BFworld"), "<p>hello\u00BF|world</p>");
}

TEST(PositionUnitsTest, NextWordSkipTab) {
  EXPECT_EQ(NextWord(u"<style>s { white-space: pre }</style>"
                     u"<p><s>\t|</s>foo</p>"),
            "<p><s>\t</s>foo|</p>");
}

TEST(PositionUnitsTest, NextWordSkipTextControl) {
  EXPECT_EQ(NextWord(u"|foo<input value=bla>bar"), "foo|<input>bar");
  EXPECT_EQ(NextWord(u"fo|o<input value=bla>bar"), "foo|<input>bar");
  EXPECT_EQ(NextWord(u"foo|<input value=bla>bar"), "foo<input>|bar");
  EXPECT_EQ(NextWord(u"foo<input value=bla>|bar"), "foo<input>bar|");
  EXPECT_EQ(NextWord(u"foo<input value=bla>ba|r"), "foo<input>bar|");
  EXPECT_EQ(NextWord(u"foo<input value=bla>bar|"), "foo<input>bar|");
}

TEST(PositionUnitsTest, NextWordEmoji) {
  EXPECT_EQ(NextWord(u"<p> |abc \U0001F602 def</p>"),
            "<p> abc |\U0001F602 def</p>");
  EXPECT_EQ(NextWord(u"<p> abc |\U0001F602 def</p>"),
            "<p> abc \U0001F602 |def</p>");
  EXPECT_EQ(NextWord(u"<p> abc \U0001F602 |def</p>"),
            "<p> abc \U0001F602 def|</p>");
}

TEST(PositionUnitsTest, PreviousWord) {
  EXPECT_EQ(PreviousWord(u"<p>| (1) abc def</p>"), "<p> |(1) abc def</p>");
  EXPECT_EQ(PreviousWord(u"<p> |(1) abc def</p>"), "<p> |(1) abc def</p>");
  EXPECT_EQ(PreviousWord(u"<p> (|1) abc def</p>"), "<p> |(1) abc def</p>");
  EXPECT_EQ(PreviousWord(u"<p> (1|) abc def</p>"), "<p> (|1) abc def</p>");
  EXPECT_EQ(PreviousWord(u"<p> (1)| abc def</p>"), "<p> (1|) abc def</p>");
  EXPECT_EQ(PreviousWord(u"<p> (1) |abc def</p>"), "<p> (1|) abc def</p>");
  EXPECT_EQ(PreviousWord(u"<p> (1) a|bc def</p>"), "<p> (1) |abc def</p>");
  EXPECT_EQ(PreviousWord(u"<p> (1) ab|c def</p>"), "<p> (1) |abc def</p>");
  EXPECT_EQ(PreviousWord(u"<p> (1) abc| def</p>"), "<p> (1) |abc def</p>");
  EXPECT_EQ(PreviousWord(u"<p> (1) abc |def</p>"), "<p> (1) |abc def</p>");
  EXPECT_EQ(PreviousWord(u"<p> (1) abc d|ef</p>"), "<p> (1) abc |def</p>");
  EXPECT_EQ(PreviousWord(u"<p> (1) abc de|f</p>"), "<p> (1) abc |def</p>");
  EXPECT_EQ(PreviousWord(u"<p> (1) abc def|</p>"), "<p> (1) abc |def</p>");
  EXPECT_EQ(PreviousWord(u"<p> (1) abc def</p>|"), "<p> (1) abc |def</p>");
  EXPECT_EQ(PreviousWord(u"<p> abc |((())) def</p>"),
            "<p> |abc ((())) def</p>");
  EXPECT_EQ(PreviousWord(u"<p> abc ((())) |def</p>"),
            "<p> abc |((())) def</p>");
  EXPECT_EQ(PreviousWord(u"<p> abc |32.3 def</p>"), "<p> |abc 32.3 def</p>");
  EXPECT_EQ(PreviousWord(u"<p> abc 32.3 |def</p>"), "<p> abc |32.3 def</p>");
}

TEST(PositionUnitsTest, PreviousWordCrossingBlock) {
  EXPECT_EQ(PreviousWord(u"<p>abc</p><p>|def</p>"), "<p>abc|</p><p>def</p>");
  EXPECT_EQ(PreviousWord(u"<p><br></p><p>|abc</p>"), "<p>|<br></p><p>abc</p>");
}

TEST(PositionUnitsTest, PreviousWordInBoxes) {
  for (const std::u16string_view style :
       {u"display: block; float: right", u"display: inline-block",
        u"display: block; position: absolute"}) {
    const auto previous_word = [&](std::u16string_view text) {
      return PreviousWord(
          base::StrCat({u"<style>c {", style, u"} e {display: block}</style>",
                        u"<c><e>", text, u"</e></c>"}));
    };
    EXPECT_EQ(previous_word(u"|abc def ghi"), "<c><e>|abc def ghi</e></c>");
    EXPECT_EQ(previous_word(u"ab|c def ghi"), "<c><e>|abc def ghi</e></c>");
    EXPECT_EQ(previous_word(u"abc| def ghi"), "<c><e>|abc def ghi</e></c>");
    EXPECT_EQ(previous_word(u"abc |def ghi"), "<c><e>|abc def ghi</e></c>");
    EXPECT_EQ(previous_word(u"abc d|ef ghi"), "<c><e>abc |def ghi</e></c>");
    EXPECT_EQ(previous_word(u"abc def |ghi"), "<c><e>abc |def ghi</e></c>");
    EXPECT_EQ(previous_word(u"abc def ghi|"), "<c><e>abc def |ghi</e></c>");
  }
}

TEST(PositionUnitsTest, PreviousWordSkipTextControl) {
  EXPECT_EQ(PreviousWord(u"|foo<input value=bla>bar"), "|foo<input>bar");
  EXPECT_EQ(PreviousWord(u"fo|o<input value=bla>bar"), "|foo<input>bar");
  EXPECT_EQ(PreviousWord(u"foo|<input value=bla>bar"), "|foo<input>bar");
  EXPECT_EQ(PreviousWord(u"foo<input value=bla>|bar"), "foo|<input>bar");
  EXPECT_EQ(PreviousWord(u"foo<input value=bla>ba|r"), "foo<input>|bar");
  EXPECT_EQ(PreviousWord(u"foo<input value=bla>bar|"), "foo<input>|bar");
}

// http://crbug.com/443752821
TEST(PositionUnitsTest, WordCrossingOutOfFlow) {
  for (const std::u16string_view style :
       {u"position: absolute", u"position: fixed", u"float: left"}) {
    const std::u16string blocks = base::StrCat(
        {u"<div><span style='", style,
         u"'></span>\n <span><span style='display: block'> </span></span>\n "
         u"</div>"});
    const EditingDocument before(base::StrCat(
        {u"<div contenteditable>Test|</div>", std::u16string_view(blocks)}));
    EXPECT_EQ(Dump(NextWordPosition(ToPositionInFlatTree(before.Focus()))),
              "null");

    const EditingDocument after(base::StrCat(
        {std::u16string_view(blocks), u"<div contenteditable>|Test</div>"}));
    EXPECT_EQ(Dump(PreviousWordPosition(ToPositionInFlatTree(after.Focus()))),
              "null");
  }
}

// By sentence.

TEST(PositionUnitsTest, Sentences) {
  EXPECT_EQ(Go(NextSentencePosition, u"<p>|First sentence. Second sentence."),
            "<p>First sentence. |Second sentence.</p>");
  EXPECT_EQ(
      Go(PreviousSentencePosition, u"<p>First sentence. Seco|nd sentence."),
      "<p>First sentence. |Second sentence.</p>");
  // With the space after it.
  EXPECT_EQ(Go(EndOfSentence, u"<p>|First sentence. Second sentence."),
            "<p>First sentence. |Second sentence.</p>");
}

TEST(PositionUnitsTest, StartOfSentenceWithShadowDom) {
  const EditingDocument document(
      u"<span id=host><template shadowrootmode=open>"
      u"<p><i id=three>333</i> <slot name=two></slot> <slot name=one></slot> "
      u"<i id=four>4444</i></p></template>"
      u"<b slot=one id=one>1</b><b slot=two id=two>22</b></span>");
  const Node& three = *document.ById(u"host", u"three").FirstChild();
  const Node& four = *document.ById(u"host", u"four").FirstChild();
  const std::string start = Dump(PositionInFlatTree(three, 0));
  const auto start_of_sentence = [](const Node& node) {
    return Dump(StartOfSentencePosition(PositionInFlatTree(node, 1)));
  };
  EXPECT_EQ(start_of_sentence(document.ChildOf(u"one")), start);
  EXPECT_EQ(start_of_sentence(document.ChildOf(u"two")), start);
  EXPECT_EQ(start_of_sentence(three), start);
  EXPECT_EQ(start_of_sentence(four), start);
}

TEST(PositionUnitsTest, SentenceBoundarySkipTextControl) {
  EXPECT_EQ(Go(EndOfSentence, u"f|oo <input value='xx. xx.'> bar."),
            "foo <input> bar.|");
  EXPECT_EQ(Go(StartOfSentencePosition, u"foo <input value='xx. xx.'> ba|r."),
            "|foo <input> bar.");
}

// The ends of the document and of an editing host.

TEST(PositionUnitsTest, Document) {
  const EditingDocument document(
      u"<span id=host><template shadowrootmode=open><p><slot></slot></p>"
      u"</template><b id=one>1</b></span>");
  const Element& root = *document->DocumentElement();
  const PositionInFlatTree position(document.ChildOf(u"one"), 0);
  EXPECT_EQ(Dump(StartOfDocument(position)),
            Dump(PositionInFlatTree::FirstPositionInNode(root)));
  EXPECT_EQ(Dump(EndOfDocument(position)),
            Dump(PositionInFlatTree::LastPositionInNode(root)));
}

TEST(PositionUnitsTest, EditableContent) {
  const EditingDocument document(
      u"<div contenteditable id=editor>hello <b>world</b></div>"
      u"<div id=sample>hello</div>");
  const Element& editor = document.ById(u"editor");
  const PositionInFlatTree editable(document.ChildOf(u"editor"), 3);
  EXPECT_EQ(Dump(StartOfEditableContent(editable)),
            Dump(PositionInFlatTree::FirstPositionInNode(editor)));
  EXPECT_EQ(Dump(EndOfEditableContent(editable)),
            Dump(PositionInFlatTree::LastPositionInNode(editor)));

  const PositionInFlatTree plain(document.ChildOf(u"sample"), 3);
  EXPECT_EQ(Dump(StartOfEditableContent(plain)), "null");
  EXPECT_EQ(Dump(EndOfEditableContent(plain)), "null");
}

}  // namespace

}  // namespace mitto
