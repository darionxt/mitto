// Copyright 2018 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The texts that a walk for the end of a word or of a sentence sees, and the
// places of what it finds in them.
//
// Upstream: third_party/blink/renderer/core/editing/text_offset_mapping_test.cc

#include "mitto/dom/text_segments.h"

#include <stddef.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/position.h"
#include "mitto/dom/text_iterator.h"
#include "mitto/test/dom/editing_document.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

// The first text that a walk forward from the "|" of `body` sees, with a "|"
// where the walk starts.
std::string TextAt(std::u16string_view body) {
  const EditingDocument document(body);
  std::string marked = "none";
  FindTextBoundaryForward(
      ToPositionInFlatTree(document.Focus()),
      [&](std::u16string_view text, size_t offset) {
        marked = base::UTF16ToUTF8(
            base::StrCat({text.substr(0, offset), u"|", text.substr(offset)}));
        return std::optional(
            TextBoundary{.offset = offset, .side = CharacterSide::kBefore});
      });
  return marked;
}

std::string TextAt(std::u16string_view style, std::u16string_view body) {
  return TextAt(base::StrCat({u"<style>", style, u"</style>", body}));
}

// The place in a text with white space that collapses that is on `side` of the
// character at `offset` of what a walk sees of it.
std::string PlaceOf(CharacterSide side, size_t offset) {
  const EditingDocument document(u"|  012  456  ");
  return document.Markup(FindTextBoundaryForward(
      ToPositionInFlatTree(document.Focus()),
      [&](std::u16string_view text, size_t) {
        EXPECT_EQ(text, u"012 456");
        return std::optional(TextBoundary{.offset = offset, .side = side});
      }));
}

TEST(TextSegmentsTest, Offsets) {
  EXPECT_EQ(TextAt(u"<p>| (1) abc def</p>"), "|(1) abc def");
  EXPECT_EQ(TextAt(u"<p> |(1) abc def</p>"), "|(1) abc def");
  EXPECT_EQ(TextAt(u"<p> (|1) abc def</p>"), "(|1) abc def");
  EXPECT_EQ(TextAt(u"<p> (1|) abc def</p>"), "(1|) abc def");
  EXPECT_EQ(TextAt(u"<p> (1)| abc def</p>"), "(1)| abc def");
  EXPECT_EQ(TextAt(u"<p> (1) |abc def</p>"), "(1) |abc def");
  EXPECT_EQ(TextAt(u"<p> (1) a|bc def</p>"), "(1) a|bc def");
  EXPECT_EQ(TextAt(u"<p> (1) abc de|f</p>"), "(1) abc de|f");
  EXPECT_EQ(TextAt(u"<p> (1) abc def|</p>"), "(1) abc def|");
}

TEST(TextSegmentsTest, OffsetsWithFirstLetter) {
  constexpr std::u16string_view kStyle = u"p::first-letter {font-size:200%;}";
  // Expectation should be as same as |Offsets|
  EXPECT_EQ(TextAt(kStyle, u"<p>| (1) abc def</p>"), "|(1) abc def");
  EXPECT_EQ(TextAt(kStyle, u"<p> |(1) abc def</p>"), "|(1) abc def");
  EXPECT_EQ(TextAt(kStyle, u"<p> (|1) abc def</p>"), "(|1) abc def");
  EXPECT_EQ(TextAt(kStyle, u"<p> (1|) abc def</p>"), "(1|) abc def");
  EXPECT_EQ(TextAt(kStyle, u"<p> (1)| abc def</p>"), "(1)| abc def");
  EXPECT_EQ(TextAt(kStyle, u"<p> (1) |abc def</p>"), "(1) |abc def");
  EXPECT_EQ(TextAt(kStyle, u"<p> (1) abc def|</p>"), "(1) abc def|");
}

TEST(TextSegmentsTest, OffsetsWithFloat) {
  constexpr std::u16string_view kStyle = u"b { float:right; }";
  EXPECT_EQ(TextAt(kStyle, u"<p>|a<b>BCD</b>e</p>"), "|aBCDe");
  EXPECT_EQ(TextAt(kStyle, u"<p>a|<b>BCD</b>e</p>"), "a|BCDe");
  EXPECT_EQ(TextAt(kStyle, u"<p>a<b>|BCD</b>e</p>"), "|BCD");
  EXPECT_EQ(TextAt(kStyle, u"<p>a<b>B|CD</b>e</p>"), "B|CD");
  EXPECT_EQ(TextAt(kStyle, u"<p>a<b>BCD|</b>e</p>"), "BCD|");
  EXPECT_EQ(TextAt(kStyle, u"<p>a<b>BCD</b>|e</p>"), "aBCD|e");
  EXPECT_EQ(TextAt(kStyle, u"<p>a<b>BCD</b>e|</p>"), "aBCDe|");
  // http://crbug.com/832101
  EXPECT_EQ(TextAt(u"b, i { float: right; }", u"<b>abc <i>d|ef</i> ghi</b>xyz"),
            "d|ef");
}

TEST(TextSegmentsTest, OffsetsWithInlineBlock) {
  constexpr std::u16string_view kStyle = u"b { display:inline-block; }";
  EXPECT_EQ(TextAt(kStyle, u"<p>|a<b>BCD</b>e</p>"), "|aBCDe");
  EXPECT_EQ(TextAt(kStyle, u"<p>a|<b>BCD</b>e</p>"), "a|BCDe");
  EXPECT_EQ(TextAt(kStyle, u"<p>a<b>|BCD</b>e</p>"), "a|BCDe");
  EXPECT_EQ(TextAt(kStyle, u"<p>a<b>B|CD</b>e</p>"), "aB|CDe");
  EXPECT_EQ(TextAt(kStyle, u"<p>a<b>BCD|</b>e</p>"), "aBCD|e");
  EXPECT_EQ(TextAt(kStyle, u"<p>a<b>BCD</b>|e</p>"), "aBCD|e");
  EXPECT_EQ(TextAt(kStyle, u"<p>a<b>BCD</b>e|</p>"), "aBCDe|");
  // One with blocks in it has the text of each on its own.
  EXPECT_EQ(TextAt(kStyle, u"a<b>|b<p>c</p>d</b>e"), "|b");
  EXPECT_EQ(TextAt(kStyle, u"a<b>b<p>|c</p>d</b>e"), "|c");
  EXPECT_EQ(TextAt(kStyle, u"a<b>b<p>c</p>|d</b>e"), "|d");
}

TEST(TextSegmentsTest, AnonymousBlocks) {
  EXPECT_EQ(TextAt(u"<div><p>abc</p>d|ef<p>ghi</p></div>"), "d|ef");
  // "abc" and "xyz" are in anonymous block.
  EXPECT_EQ(TextAt(u"a|bc<p>def</p>xyz"), "a|bc");
  EXPECT_EQ(TextAt(u"abc<p>d|ef</p>xyz"), "d|ef");
  EXPECT_EQ(TextAt(u"abc<p>def</p>x|yz"), "x|yz");
  // http://crbug.com/1295233
  EXPECT_EQ(TextAt(u"<div><p>ab</p><b><p>cd</p></b>|yz</div>"), "|yz");
}

TEST(TextSegmentsTest, LineBreaks) {
  // BR doesn't affect block
  EXPECT_EQ(TextAt(u"abc|<br>xyz"), "abc|\nxyz");
  // "\n" doesn't affect block.
  EXPECT_EQ(TextAt(u"<pre>abc\n|def\nghi</pre>"), "abc\n|def\nghi");
}

TEST(TextSegmentsTest, Tables) {
  EXPECT_EQ(TextAt(u"|abc<table><tr><td>one</table>xyz"), "|abc");
  EXPECT_EQ(TextAt(u"abc<table><tr><td>o|ne</table>xyz"), "o|ne");
  EXPECT_EQ(TextAt(u"abc<table><tr><td>one</table>x|yz"), "x|yz");
}

TEST(TextSegmentsTest, ListItems) {
  for (const std::u16string_view style : {u"", u"li { float: left; }"}) {
    EXPECT_EQ(TextAt(style, u"<ul><li>|First</li><li>Second</li></ul>"),
              "|First");
    EXPECT_EQ(TextAt(style, u"<ul><li>First|</li><li>Second</li></ul>"),
              "First|");
    EXPECT_EQ(TextAt(style, u"<ul><li>First</li><li>|Second</li></ul>"),
              "|Second");
    EXPECT_EQ(TextAt(style, u"<ul><li>First</li><li>Second|</li></ul>"),
              "Second|");
  }
}

// An empty block has a text, and so has one whose white space collapses.
TEST(TextSegmentsTest, EmptyBlocks) {
  EXPECT_EQ(TextAt(u"<div><p>abc</p><p>|</p><p>ghi</p></div>"), "|");
  // http://crbug.com/832497
  EXPECT_EQ(TextAt(u"| <div> <a></a></div>"), "|");
}

// An atomic inline counts as a mark, and hidden characters as letters.
TEST(TextSegmentsTest, Placeholders) {
  EXPECT_EQ(TextAt(u"A|<img>B<div>C</div>D"), "A|,B");
  EXPECT_EQ(TextAt(u"foo|<input value=bla>bar"), "foo|,bar");
  EXPECT_EQ(TextAt(u"s {-webkit-text-security:disc;}", u"a<s>b| c</s>d"),
            "ax|xxd");
}

// The texts that walks from `position` see, in order.
std::vector<std::string> TextsForward(const PositionInFlatTree& position) {
  std::vector<std::string> texts;
  FindTextBoundaryForward(position, [&](std::u16string_view text, size_t) {
    texts.push_back(base::UTF16ToUTF8(text));
    return std::optional<TextBoundary>();
  });
  return texts;
}

std::vector<std::string> TextsBackward(const PositionInFlatTree& position) {
  std::vector<std::string> texts;
  FindTextBoundaryBackward(position, [&](std::u16string_view text, size_t) {
    texts.push_back(base::UTF16ToUTF8(text));
    return std::optional<TextBoundary>();
  });
  return texts;
}

// A walk that starts in a text control stays in it. One that starts outside
// sees the control as a mark in the text around it, and goes past a block that
// has only controls in it, as ComputeInlineContentsAsBlockFlow() finds no text
// in a box with blocks in it.
TEST(TextSegmentsTest, TextControls) {
  using Texts = std::vector<std::string>;
  const EditingDocument document(
      u"<p id=p>foo</p><input id=input value=bla><textarea id=textarea>one&#10;"
      u"two</textarea><p id=q>bar</p>");
  const Element& input = document.ById(u"input");
  const PositionInFlatTree first =
      PositionInFlatTree::FirstPositionInNode(input);
  const PositionInFlatTree last = PositionInFlatTree::LastPositionInNode(input);
  EXPECT_EQ(TextsForward(first), Texts{"bla"});
  EXPECT_EQ(TextsForward(last), Texts());
  EXPECT_EQ(TextsBackward(last), Texts{"bla"});
  EXPECT_EQ(TextsBackward(first), Texts());
  const Element& textarea = document.ById(u"textarea");
  // Each line of its value is in a block of its own.
  EXPECT_EQ(TextsForward(PositionInFlatTree::FirstPositionInNode(textarea)),
            (Texts{"one\n", "two"}));

  EXPECT_EQ(TextsForward(PositionInFlatTree(document.ChildOf(u"p"), 1)),
            (Texts{"foo", "bar"}));
  EXPECT_EQ(TextsBackward(PositionInFlatTree(document.ChildOf(u"q"), 1)),
            (Texts{"bar", "foo"}));

  const EditingDocument in_text(
      u"<p id=p>foo</p>x<input value=bla><textarea>one</textarea>y<p "
      u"id=q>bar</p>");
  EXPECT_EQ(TextsForward(PositionInFlatTree(in_text.ChildOf(u"p"), 1)),
            (Texts{"foo", "x,,y", "bar"}));
  EXPECT_EQ(TextsBackward(PositionInFlatTree(in_text.ChildOf(u"q"), 1)),
            (Texts{"bar", "x,,y", "foo"}));
}

TEST(TextSegmentsTest, Places) {
  constexpr auto kBefore = CharacterSide::kBefore;
  EXPECT_EQ(PlaceOf(kBefore, 0), "  |012  456  ");
  EXPECT_EQ(PlaceOf(kBefore, 1), "  0|12  456  ");
  EXPECT_EQ(PlaceOf(kBefore, 2), "  01|2  456  ");
  EXPECT_EQ(PlaceOf(kBefore, 3), "  012|  456  ");
  EXPECT_EQ(PlaceOf(kBefore, 4), "  012  |456  ");
  EXPECT_EQ(PlaceOf(kBefore, 6), "  012  45|6  ");
  EXPECT_EQ(PlaceOf(kBefore, 7), "  012  456|  ");
  constexpr auto kAfter = CharacterSide::kAfter;
  EXPECT_EQ(PlaceOf(kAfter, 0), "  0|12  456  ");
  EXPECT_EQ(PlaceOf(kAfter, 2), "  012|  456  ");
  EXPECT_EQ(PlaceOf(kAfter, 3), "  012 | 456  ");
  EXPECT_EQ(PlaceOf(kAfter, 4), "  012  4|56  ");
  EXPECT_EQ(PlaceOf(kAfter, 6), "  012  456|  ");
}

// Walks that find nothing reach the ends of the document.
TEST(TextSegmentsTest, WalksEnd) {
  const auto none = [](std::u16string_view, size_t) {
    return std::optional<TextBoundary>();
  };
  for (const std::u16string_view body :
       {// https://crbug.com/903723
        u"<style>*{position:fixed}</style><i id=target></i>",
        u"<i id=target><div>foo</div></i>",
        u"<i id=target><div style='float:left'>foo</div></i>",
        u"<i id=target><div style='position:absolute'>foo</div></i>",
        u"<div style='columns:2'><i id=target><div style='float:left'>foo</div>"
        u"</i></div>",
        u"<div style='display:flex'><i id=target><div>foo</div></i></div>",
        // http://crbug.com/900906
        u"<style>table::after{content:close-quote;float:right;}</style>"
        u"<table></table><i id=target>foo</i>",
        // http://crbug.com/1324970
        u"<style>a { position:absolute; } #t { position: relative; }</style>"
        u"<div id=t><i><p><a></a></p></i> </div><p id=target>ab</p>"}) {
    const EditingDocument document(body);
    const Element& target = document.ById(u"target");
    for (const PositionInFlatTree& position :
         {PositionInFlatTree::BeforeNode(target),
          PositionInFlatTree::FirstPositionInNode(target),
          PositionInFlatTree::LastPositionInNode(target),
          PositionInFlatTree::AfterNode(target)}) {
      EXPECT_TRUE(FindTextBoundaryForward(position, none).IsNotNull());
      EXPECT_TRUE(FindTextBoundaryBackward(position, none).IsNotNull());
    }
  }
}

}  // namespace

}  // namespace mitto
