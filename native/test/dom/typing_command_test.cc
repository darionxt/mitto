// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/editing/commands/typing_command_test.cc

#include "mitto/dom/typing_command.h"

#include <string>

#include "mitto/dom/composite_edit_command.h"
#include "mitto/dom/document.h"
#include "mitto/dom/edit_command.h"
#include "mitto/dom/editor.h"
#include "mitto/dom/element.h"
#include "mitto/dom/frame_selection.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_element_factory.h"
#include "mitto/dom/input_event.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/selection_modifier.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/text.h"
#include "mitto/test/dom/selected_document.h"
#include "mitto/test/unit_test.h"

namespace mitto {
namespace {

void InsertText(const SelectedDocument& document, const std::u16string& text) {
  EditingState editing_state;
  TypingCommand::InsertText(
      *document, text, document->EnsureFrameSelection().GetSelectionInDomTree(),
      editing_state);
  EXPECT_FALSE(editing_state.IsAborted());
}

}  // namespace

// http://crbug.com/1322746
TEST(TypingCommandTest, DeleteInsignificantText) {
  const SelectedDocument document(
      u"<style>b { display: inline-block; width: 100px; }"
      u"div { width: 100px; }</style>"
      u"<div contenteditable>"
      u"|<b><pre></pre></b> <a>abc</a>"
      u"</div>");
  EditingState editing_state;
  TypingCommand::ForwardDeleteKeyPressed(*document, editing_state);
  ASSERT_FALSE(editing_state.IsAborted());
  EXPECT_EQ(document.Markup(), "<div>|\u00A0<a>abc</a></div>");
}

// crbug.com/794397
TEST(TypingCommandTest, ForwardDeleteInvalidatesSelection) {
  const SelectedDocument document(
      u"<blockquote>^"
      u"<q>"
      u"<table contenteditable=\"false\"><colgroup width=\"-1\">\n</table>|"
      u"</q>"
      u"</blockquote>"
      u"<q>\n<svg></svg></q>");
  document->SetDesignMode(u"on");
  EditingState editing_state;
  TypingCommand::ForwardDeleteKeyPressed(*document, editing_state);
  EXPECT_EQ(document.Markup(),
            "<blockquote>"
            "<q>|<br></q>"
            "</blockquote>"
            "<q>\n<svg></svg></q>");
}

// crbug.com/1382250
TEST(TypingCommandTest, ForwardDeleteAtTableEnd) {
  const SelectedDocument document(u"<table id=table contenteditable></table>");
  Element& table = document.ById(u"table");
  Text* const text = Text::Create(*document, u"a");
  table.ParserAppendChild(text);
  document->UpdateStyleAndLayout();
  const Position caret(text, 1);
  document.Select({caret, caret});
  // Should not crash.
  EditingState editing_state;
  TypingCommand::ForwardDeleteKeyPressed(*document, editing_state);
  EXPECT_EQ(document.Markup(), "<table>a|</table>");
}

TEST(TypingCommandTest, KeysOfAKindAreOneEdit) {
  const SelectedDocument document(u"<p contenteditable>abcd|efgh</p>");
  Editor& editor = document->EnsureEditor();
  TypingCommand::DeleteKeyPressed(*document);
  TypingCommand::DeleteKeyPressed(*document);
  EXPECT_EQ(document.Markup(), "<p>ab|efgh</p>");
  // One of the other kind goes on with it.
  EditingState editing_state;
  TypingCommand::ForwardDeleteKeyPressed(*document, editing_state);
  EXPECT_EQ(document.Markup(), "<p>ab|fgh</p>");
  // A Backspace after that starts another one.
  TypingCommand::DeleteKeyPressed(*document);
  EXPECT_EQ(document.Markup(), "<p>a|fgh</p>");
  editor.Undo();
  EXPECT_EQ(document.Markup(), "<p>ab|fgh</p>");
  editor.Undo();
  EXPECT_EQ(document.Markup(), "<p>abcd|efgh</p>");
  EXPECT_FALSE(editor.CanUndo());
}

// Each line ending is one line feed, and those part paragraphs.
TEST(TypingCommandTest, InsertTextNormalizesLineEndings) {
  for (const char16_t* const text : {u"a\nb\nc", u"a\r\nb\nc", u"a\rb\r\nc"}) {
    const SelectedDocument document(u"<div contenteditable>|</div>");
    InsertText(document, text);
    EXPECT_EQ(document.Markup(), "<div>a<div>b</div><div>c|</div></div>");
    // Ensure undo works correctly after CRLF normalization
    document->EnsureEditor().Undo();
    EXPECT_EQ(document.Markup(), "<div>|</div>");
  }
}

// The input event of a line that comes with a text is one of a text.
TEST(TypingCommandTest, InputTypeOfALineFeed) {
  const SelectedDocument document(u"<div contenteditable>|</div>");
  const Editor& editor = document->EnsureEditor();
  InsertText(document, u"a\n");
  EXPECT_TRUE(editor.LastEditCommand()->GetInputType() ==
              InputEvent::Kind::kInsertText);
  EXPECT_TRUE(TypingCommand::InsertParagraphSeparator(*document));
  EXPECT_TRUE(editor.LastEditCommand()->GetInputType() ==
              InputEvent::Kind::kInsertParagraph);
  TypingCommand::DeleteKeyPressed(*document);
  EXPECT_TRUE(editor.LastEditCommand()->GetInputType() ==
              InputEvent::Kind::kDeleteContentBackward);
}

TEST(TypingCommandTest, TextAndLinesAreOneEdit) {
  const SelectedDocument document(u"<div contenteditable><p>|<br></p></div>");
  Editor& editor = document->EnsureEditor();
  InsertText(document, u"a");
  InsertText(document, u"b");
  EXPECT_EQ(document.Markup(), "<div><p>ab|</p></div>");
  EXPECT_TRUE(TypingCommand::InsertParagraphSeparator(*document));
  InsertText(document, u"c");
  EXPECT_EQ(document.Markup(), "<div><p>ab</p><p>c|</p></div>");
  editor.Undo();
  EXPECT_EQ(document.Markup(), "<div><p>|<br></p></div>");
  EXPECT_FALSE(editor.CanUndo());
  editor.Redo();
  EXPECT_EQ(document.Markup(), "<div><p>ab</p><p>c|</p></div>");
}

TEST(TypingCommandTest, AnotherSelectionEndsTyping) {
  const SelectedDocument document(u"<p id=p contenteditable>abcd|</p>");
  Editor& editor = document->EnsureEditor();
  TypingCommand::DeleteKeyPressed(*document);
  const Position caret(document.ById(u"p").FirstChild(), 1);
  document.Select({caret, caret});
  TypingCommand::DeleteKeyPressed(*document);
  EXPECT_EQ(document.Markup(), "<p>|bc</p>");
  editor.Undo();
  EXPECT_EQ(document.Markup(), "<p>a|bc</p>");
  EXPECT_TRUE(editor.CanUndo());
}

TEST(TypingCommandTest, RemovalOfANodeEndsTypingOnlyInTheDocument) {
  const SelectedDocument document(u"<p contenteditable>abcd|</p><i id=i>e</i>");
  Editor& editor = document->EnsureEditor();
  Element* const detached = CreateHTMLElement(*document, u"i");
  detached->ParserAppendChild(Text::Create(*document, u"f"));
  TypingCommand::DeleteKeyPressed(*document);
  detached->ParserRemoveChild(*detached->FirstChild());
  TypingCommand::DeleteKeyPressed(*document);
  Element& connected = document.ById(u"i");
  connected.ParserRemoveChild(*connected.FirstChild());
  TypingCommand::DeleteKeyPressed(*document);
  EXPECT_EQ(document.Markup(), "<p>a|</p><i></i>");
  editor.Undo();
  EXPECT_EQ(document.Markup(), "<p>ab|</p><i></i>");
  editor.Undo();
  EXPECT_EQ(document.Markup(), "<p>abcd|</p><i></i>");
  EXPECT_FALSE(editor.CanUndo());
}

TEST(TypingCommandTest, DeleteWord) {
  const SelectedDocument document(u"<p contenteditable>ab cd| ef</p>");
  TypingCommand::DeleteKeyPressed(*document, TextGranularity::kWord);
  // Of the two spaces that are left, the first is a no-break one.
  EXPECT_EQ(document.Markup(), "<p>ab\u00A0| ef</p>");
}

}  // namespace mitto
