// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What Selection.modify() does to a selection, as Blink does on Windows.
//
// Upstream: third_party/blink/renderer/core/editing/selection_modifier_test.cc

#include "mitto/dom/selection_modifier.h"

#include <stdint.h>

#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>

#include "base/strings/strcat.h"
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
constexpr auto kLine = TextGranularity::kLine;
constexpr auto kParagraph = TextGranularity::kParagraph;
constexpr auto kSentenceBoundary = TextGranularity::kSentenceBoundary;
constexpr auto kLineBoundary = TextGranularity::kLineBoundary;
constexpr auto kParagraphBoundary = TextGranularity::kParagraphBoundary;
constexpr auto kDocumentBoundary = TextGranularity::kDocumentBoundary;

// The markup of `body` with what its selection becomes, or "unchanged".
std::string Modify(std::u16string_view body,
                   SelectionModifyAlteration alter,
                   SelectionModifyDirection direction,
                   TextGranularity granularity) {
  const EditingDocument document(body);
  const std::optional<ModifiedSelection> modified =
      ModifySelection(document.Selection(), alter, direction, granularity);
  return modified ? document.Markup(modified->selection) : "unchanged";
}

// The same by a page of `distance` pixels.
std::string ModifyByPage(std::u16string_view body,
                         SelectionModifyAlteration alter,
                         int32_t distance,
                         SelectionModifyDirection direction) {
  const EditingDocument document(body);
  const std::optional<SelectionInDomTree> modified =
      ModifySelectionByPage(document.Selection(), alter, distance, direction);
  return modified ? document.Markup(*modified) : "unchanged";
}

// The same after each of `steps` changes in turn, on lines of their own, where
// each goes on from the one before as in a page.
std::string ModifyInSteps(std::u16string_view body,
                          SelectionModifyAlteration alter,
                          std::initializer_list<SelectionModifyDirection> steps,
                          TextGranularity granularity) {
  const EditingDocument document(body);
  ModifiedSelection last{document.Selection()};
  std::string result;
  for (const SelectionModifyDirection direction : steps) {
    const std::optional<ModifiedSelection> modified =
        ModifySelection(last.selection, alter, direction, granularity,
                        last.line_direction_point);
    if (!modified) {
      return result + "unchanged";
    }
    last = *modified;
    result += document.Markup(last.selection) + "\n";
  }
  return result;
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

TEST(SelectionModifierTest, Selects) {
  // What Chrome does with Selection.modify(). The step forward goes past the
  // text that a drop-down shows, which takes no edits.
  EXPECT_EQ(Modify(u"<div contenteditable>|<select><option>a</select>b</div>",
                   kMove, kForward, kCharacter),
            "<div><select><option>a</option></select>|b</div>");
  EXPECT_EQ(Modify(u"<div contenteditable>|<select></select>b</div>", kExtend,
                   kForward, kCharacter),
            "<div>^<select></select>|b</div>");
  EXPECT_EQ(Modify(u"<div contenteditable><select><option>a</select>|</div>",
                   kExtend, kBackward, kCharacter),
            "<div>|<select><option>a</option></select>^</div>");
  // It goes nowhere from before one whose text the user cannot select, or in a
  // document that can only be read, or from before a list.
  for (const std::u16string_view body :
       {std::u16string_view(
            u"<div contenteditable>|<select style='user-select: none'>"
            u"<option>a</select><p>b</p></div>"),
        std::u16string_view(
            u"<div contenteditable>|<select style='appearance: base-select'>"
            u"<option>a</select><p>b</p></div>"),
        std::u16string_view(u"<div>|<select><option>a</select><p>b</p></div>"),
        std::u16string_view(u"<div>|<select></select><p>b</p></div>"),
        std::u16string_view(
            u"<div contenteditable>|<select size=2></select><p>b</p></div>")}) {
    const EditingDocument document(body);
    const std::optional<ModifiedSelection> modified =
        ModifySelection(document.Selection(), kMove, kForward, kCharacter);
    EXPECT_EQ(
        document.Markup(modified ? modified->selection : document.Selection()),
        document.Markup(document.Selection()));
  }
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
  std::optional<ModifiedSelection> modified(
      ModifiedSelection{SelectionInDomTree::Collapsed(start)});
  Position last;
  while ((modified = ModifySelection(modified->selection, kMove, direction,
                                     granularity)) &&
         !(modified->selection.focus == last)) {
    last = modified->selection.focus;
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

// By line. All letters of a test are the same, so that no font matters to where
// the columns are.

TEST(SelectionModifierTest, MoveByLine) {
  for (const std::u16string_view writing_mode :
       {u"horizontal-tb", u"vertical-rl", u"vertical-lr"}) {
    const std::u16string body =
        base::StrCat({u"<style>p {padding: 10px; writing-mode: ", writing_mode,
                      u"}</style><p>aa|a<br>a<br><br>aaa</p>"});
    EXPECT_EQ(ModifyInSteps(body, kMove,
                            {kForward, kForward, kForward, kBackward, kBackward,
                             kBackward},
                            kLine),
              "<p>aaa<br>a|<br><br>aaa</p>\n"
              "<p>aaa<br>a<br>|<br>aaa</p>\n"
              "<p>aaa<br>a<br><br>aa|a</p>\n"
              "<p>aaa<br>a<br>|<br>aaa</p>\n"
              "<p>aaa<br>a|<br><br>aaa</p>\n"
              "<p>aa|a<br>a<br><br>aaa</p>\n");
  }
}

// http://crbug.com/1300781
TEST(SelectionModifierTest, MoveByLineBlockInInline) {
  EXPECT_EQ(ModifyInSteps(
                u"<div>aa|a<b><p>aaa</p><p>aaa</p>aaa</b></div>", kMove,
                {kForward, kForward, kForward, kBackward, kBackward, kBackward},
                kLine),
            "<div>aaa<b><p>aa|a</p><p>aaa</p>aaa</b></div>\n"
            "<div>aaa<b><p>aaa</p><p>aa|a</p>aaa</b></div>\n"
            "<div>aaa<b><p>aaa</p><p>aaa</p>aa|a</b></div>\n"
            "<div>aaa<b><p>aaa</p><p>aa|a</p>aaa</b></div>\n"
            "<div>aaa<b><p>aa|a</p><p>aaa</p>aaa</b></div>\n"
            "<div>aa|a<b><p>aaa</p><p>aaa</p>aaa</b></div>\n");
}

TEST(SelectionModifierTest, MoveByLineMultiColumn) {
  EXPECT_EQ(ModifyInSteps(u"<div style='column-count: 3; width: 600px'>"
                          u"|a<br>a<br>a<br>a<br>a<br>a</div>",
                          kMove,
                          {kForward, kForward, kForward, kForward, kForward,
                           kForward, kBackward, kBackward},
                          kLine),
            "<div>a<br>|a<br>a<br>a<br>a<br>a</div>\n"
            "<div>a<br>a<br>|a<br>a<br>a<br>a</div>\n"
            "<div>a<br>a<br>a<br>|a<br>a<br>a</div>\n"
            "<div>a<br>a<br>a<br>a<br>|a<br>a</div>\n"
            "<div>a<br>a<br>a<br>a<br>a<br>|a</div>\n"
            "<div>a<br>a<br>a<br>a<br>a<br>a|</div>\n"
            "<div>a<br>a<br>a<br>a<br>|a<br>a</div>\n"
            "<div>a<br>a<br>a<br>|a<br>a<br>a</div>\n");
}

// See https://crbug.com/40980028: consecutive Shift+Up operations each make
// progress through soft-wrapped text.
TEST(SelectionModifierTest, ExtendByLineThroughSoftWrap) {
  constexpr std::u16string_view kStyle =
      u"<style>p {width: 0; word-break: break-all}</style>";
  EXPECT_EQ(
      ModifyInSteps(base::StrCat({kStyle, u"<p contenteditable>aaa|</p>"}),
                    kExtend, {kBackward, kBackward, kBackward}, kLine),
      "<p>aa|a^</p>\n<p>a|aa^</p>\n<p>|aaa^</p>\n");
  EXPECT_EQ(
      ModifyInSteps(base::StrCat({kStyle, u"<p contenteditable>|aaa</p>"}),
                    kExtend, {kForward, kForward, kForward}, kLine),
      "<p>^a|aa</p>\n<p>^aa|a</p>\n<p>^aaa|</p>\n");
}

TEST(SelectionModifierTest, PreviousLineWithDisplayNone) {
  EXPECT_EQ(Modify(u"<div contenteditable><div>aaa aaa</div>"
                   u"<div>aaa <b style='display: none'>a</b> aaa|</div></div>",
                   kMove, kBackward, kLine),
            "<div><div>aaa aaa|</div><div>aaa <b>a</b> aaa</div></div>");
}

// Skips the line that has only the pseudo-element.
TEST(SelectionModifierTest, ExtendByLineWithInlineBlockPseudoAfterBr) {
  EXPECT_EQ(Modify(u"<style>.after::after {content: ''; display: inline-block}"
                   u"</style><div class=after>aa|<br></div><div>aaa</div>",
                   kExtend, kForward, kLine),
            "<div>aa^<br></div><div>aa|a</div>");
}

TEST(SelectionModifierTest, LinesInEditingHost) {
  // The last line and the first go to its ends.
  EXPECT_EQ(Modify(u"<p>aaa</p><p contenteditable>a|aa</p><p>aaa</p>", kMove,
                   kForward, kLine),
            "<p>aaa</p><p>aaa|</p><p>aaa</p>");
  EXPECT_EQ(Modify(u"<p>aaa</p><p contenteditable>a|aa</p><p>aaa</p>", kMove,
                   kBackward, kLine),
            "<p>aaa</p><p>|aaa</p><p>aaa</p>");
  // Lines that cannot be edited are skipped.
  EXPECT_EQ(Modify(u"<div contenteditable><p>a|aa</p>"
                   u"<p contenteditable=false>aaa</p><p>aaa</p></div>",
                   kMove, kForward, kLine),
            "<div><p>aaa</p><p>aaa</p><p>a|aa</p></div>");
}

TEST(SelectionModifierTest, LineBoundaries) {
  constexpr std::u16string_view kStyle =
      u"<style>p {width: 0; overflow-wrap: normal !important}</style>";
  EXPECT_EQ(
      ModifyInSteps(base::StrCat({kStyle, u"<p>ab c|d ef</p>"}), kMove,
                    {kForward, kForward, kBackward, kBackward}, kLineBoundary),
      "<p>ab cd| ef</p>\n<p>ab cd| ef</p>\n"
      "<p>ab |cd ef</p>\n<p>ab |cd ef</p>\n");
  // After the space that the line breaks at, and still on that line.
  EXPECT_EQ(
      ModifyInSteps(base::StrCat({kStyle, u"<p contenteditable>ab c|d ef</p>"}),
                    kMove, {kForward, kForward, kBackward, kBackward},
                    kLineBoundary),
      "<p>ab cd |ef</p>\n<p>ab cd |ef</p>\n"
      "<p>ab |cd ef</p>\n<p>ab |cd ef</p>\n");
  // Left and right go by the direction of the block.
  EXPECT_EQ(Modify(u"<p dir=rtl>ab|c</p>", kMove, kLeft, kLineBoundary),
            "<p>abc|</p>");
  EXPECT_EQ(Modify(u"<p dir=rtl>ab|c</p>", kExtend, kRight, kLineBoundary),
            "<p>|ab^c</p>");
  EXPECT_EQ(Modify(u"<p>ab|c</p>", kExtend, kRight, kLineBoundary),
            "<p>ab^c|</p>");
}

// By paragraph.

TEST(SelectionModifierTest, Paragraphs) {
  EXPECT_EQ(ModifyInSteps(u"<p style='width: 0; word-break: break-all'>|aaa</p>"
                          u"<p>aaa<br>aaa</p>",
                          kMove, {kForward, kForward, kBackward, kBackward},
                          kParagraph),
            "<p>aaa</p><p>|aaa<br>aaa</p>\n"
            "<p>aaa</p><p>aaa<br>|aaa</p>\n"
            "<p>aaa</p><p>|aaa<br>aaa</p>\n"
            "<p>aa|a</p><p>aaa<br>aaa</p>\n");
}

// For https://crbug.com/1155342 and https://crbug.com/1155309
TEST(SelectionModifierTest, PreviousParagraphOfObject) {
  EXPECT_EQ(Modify(u"<object>|</object>", kMove, kBackward, kParagraph),
            "|<object></object>");
}

TEST(SelectionModifierTest, ParagraphBoundaries) {
  EXPECT_EQ(Modify(u"<p>ab<br>c|d ef</p><p>gh</p>", kMove, kForward,
                   kParagraphBoundary),
            "<p>ab<br>cd ef|</p><p>gh</p>");
  EXPECT_EQ(Modify(u"<p>ab<br>c|d ef</p><p>gh</p>", kExtend, kBackward,
                   kParagraphBoundary),
            "<p>ab<br>|c^d ef</p><p>gh</p>");
  // A move in an editing host goes past what is not editable in it.
  constexpr std::u16string_view kMixed =
      u"<div contenteditable>a|b<b contenteditable=false>cd</b>ef</div>";
  EXPECT_EQ(Modify(kMixed, kMove, kForward, kParagraphBoundary),
            "<div>ab<b>cd</b>ef|</div>");
  EXPECT_EQ(Modify(kMixed, kExtend, kForward, kParagraphBoundary),
            "<div>a^b|<b>cd</b>ef</div>");
}

// By page, which Blink has no test of.

TEST(SelectionModifierTest, Pages) {
  // Lines that are 20 pixels apart.
  constexpr std::u16string_view kTop =
      u"<p style='line-height: 20px'>|ab<br>ab<br>ab<br>ab</p>";
  EXPECT_EQ(ModifyByPage(kTop, kMove, 39, kForward),
            "<p>ab<br>|ab<br>ab<br>ab</p>");
  EXPECT_EQ(ModifyByPage(kTop, kMove, 40, kForward),
            "<p>ab<br>ab<br>|ab<br>ab</p>");
  EXPECT_EQ(ModifyByPage(kTop, kExtend, 40, kForward),
            "<p>^ab<br>ab<br>|ab<br>ab</p>");
  EXPECT_EQ(ModifyByPage(kTop, kMove, 0, kForward), "unchanged");
  // Less than a line.
  EXPECT_EQ(ModifyByPage(kTop, kMove, 19, kForward), "unchanged");
  // Past the last line, to the end of it.
  EXPECT_EQ(ModifyByPage(kTop, kMove, 100, kForward),
            "<p>ab<br>ab<br>ab<br>ab|</p>");
  // A range starts from its end on the side that it goes to. From the first
  // and the last line it goes on to their start and end, no farther away.
  constexpr std::u16string_view kRange =
      u"<p style='line-height: 20px'>ab<br>a^b<br>a|b<br>ab</p>";
  EXPECT_EQ(ModifyByPage(kRange, kMove, 20, kBackward),
            "<p>|ab<br>ab<br>ab<br>ab</p>");
  EXPECT_EQ(ModifyByPage(kRange, kMove, 20, kForward),
            "<p>ab<br>ab<br>ab<br>ab|</p>");
  EXPECT_EQ(ModifyByPage(kRange, kExtend, 20, kBackward),
            "<p>ab<br>a|b<br>ab<br>ab</p>");
}

}  // namespace

}  // namespace mitto
