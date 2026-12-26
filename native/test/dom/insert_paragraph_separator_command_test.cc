// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/insert_paragraph_separator_command.h"

#include <string>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/insert_line_break_command.h"
#include "mitto/dom/node.h"
#include "mitto/dom/typing_command.h"
#include "mitto/test/dom/selected_document.h"
#include "mitto/test/unit_test.h"

// Upstream: third_party/blink/renderer/core/editing/commands/insert_paragraph_separator_command_test.cc

namespace mitto {
namespace {

// The markup that a paragraph, or a line break, in the place of the selection
// of `body` leaves.
template <typename Command = InsertParagraphSeparatorCommand>
std::string MarkupAfterInserting(std::u16string_view body) {
  const SelectedDocument document(body);
  EXPECT_TRUE(bindings::MakeGarbageCollected<Command>(*document)->Apply());
  return document.Markup();
}

}  // namespace

// http://crbug.com/777378
TEST(InsertParagraphSeparatorCommandTest,
     CrashWithAppearanceStyleOnEmptyColgroup) {
  const SelectedDocument document(
      u"<table contenteditable>"
      u"    <colgroup style='-webkit-appearance:radio;'><!--|--></colgroup>"
      u"</table>");
  // Crash should not be observed here.
  bindings::MakeGarbageCollected<InsertParagraphSeparatorCommand>(*document)
      ->Apply();
  EXPECT_EQ(document.Markup(), "<table>    <colgroup>|</colgroup></table>");
}

// crbug.com/1420675
TEST(InsertParagraphSeparatorCommandTest, PhrasingContent) {
  EXPECT_EQ(MarkupAfterInserting(u"<span contenteditable>"
                                 u"<div><span>a|</span></div></span>"),
            "<span><div><span>a<br>|<br></span></div></span>");
}

TEST(InsertParagraphSeparatorCommandTest, ANewBlockIsLikeTheOneItComesFrom) {
  EXPECT_EQ(MarkupAfterInserting(u"<div contenteditable><p>a|b</p></div>"),
            "<div><p>a</p><p>|b</p></div>");
  EXPECT_EQ(MarkupAfterInserting(u"<div contenteditable><p>ab|</p></div>"),
            "<div><p>ab</p><p>|<br></p></div>");
  EXPECT_EQ(MarkupAfterInserting(u"<div contenteditable><p>|ab</p></div>"),
            "<div><p><br></p><p>|ab</p></div>");
  EXPECT_EQ(MarkupAfterInserting(u"<ul contenteditable><li>ab|</li></ul>"),
            "<ul><li>ab</li><li>|<br></li></ul>");
}

TEST(InsertParagraphSeparatorCommandTest, TheHostItselfIsNotSplit) {
  EXPECT_EQ(MarkupAfterInserting(u"<div contenteditable>a|b</div>"),
            "<div>a<div>|b</div></div>");
  EXPECT_EQ(MarkupAfterInserting(u"<div contenteditable>ab|</div>"),
            "<div>ab<div>|<br></div></div>");
}

TEST(InsertParagraphSeparatorCommandTest, NoHeadingAfterAHeading) {
  EXPECT_EQ(MarkupAfterInserting(u"<div contenteditable><h1>ab|</h1></div>"),
            "<div><h1>ab</h1><div>|<br></div></div>");
  EXPECT_EQ(MarkupAfterInserting(u"<div contenteditable><h1>a|b</h1></div>"),
            "<div><h1>a</h1><h1>|b</h1></div>");
}

TEST(InsertLineBreakCommandTest, ALineAtTheEndNeedsASecondBreak) {
  EXPECT_EQ(MarkupAfterInserting<InsertLineBreakCommand>(
                u"<div contenteditable>a|b</div>"),
            "<div>a<br>|b</div>");
  EXPECT_EQ(MarkupAfterInserting<InsertLineBreakCommand>(
                u"<div contenteditable>ab|</div>"),
            "<div>ab<br>|<br></div>");
}

TEST(BreakBlockquoteCommandTest, AListInAQuoteGoesOnCounting) {
  const SelectedDocument document(
      u"<div contenteditable><blockquote id=quote type=cite><ol>"
      u"<li>a</li><li>b|c</li><li>d</li></ol></blockquote></div>");
  EXPECT_TRUE(
      TypingCommand::InsertParagraphSeparatorInQuotedContent(*document));
  EXPECT_EQ(document.Markup(),
            "<div><blockquote><ol><li>a</li><li>b</li></ol></blockquote>|<br>"
            "<blockquote><ol><li>c</li><li>d</li></ol></blockquote></div>");
  const Node* const second_quote =
      document.ById(u"quote").NextSibling()->NextSibling();
  EXPECT_EQ(static_cast<const Element*>(second_quote->FirstChild())
                ->GetAttribute(u"start"),
            u"2");
}

TEST(BreakBlockquoteCommandTest, GeneratedListItemsCountToo) {
  const SelectedDocument document(
      u"<style>#first::before { content: 'x'; display: list-item }</style>"
      u"<div contenteditable><blockquote id=quote type=cite><ol>"
      u"<li id=first>a</li><li>b|c</li></ol></blockquote></div>");
  EXPECT_TRUE(
      TypingCommand::InsertParagraphSeparatorInQuotedContent(*document));
  const Node* const second_quote =
      document.ById(u"quote").NextSibling()->NextSibling();
  EXPECT_EQ(static_cast<const Element*>(second_quote->FirstChild())
                ->GetAttribute(u"start"),
            u"3");
}

}  // namespace mitto
