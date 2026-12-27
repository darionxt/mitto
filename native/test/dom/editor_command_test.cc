// Copyright 2016 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/editing/commands/editing_command_test.cc
// Upstream: third_party/blink/renderer/core/editing/commands/editing_commands_utilities_test.cc

#include "mitto/dom/editor_command.h"

#include <string>
#include <string_view>

#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/idl_conversions.h"
#include "mitto/dom/document.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/frame_selection.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_element_factory.h"
#include "mitto/dom/node.h"
#include "mitto/test/dom/editing_document.h"
#include "mitto/test/dom/selected_document.h"
#include "mitto/test/unit_test.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

bool Execute(Document& document,
             const std::u16string& name,
             const std::u16string& value = std::u16string()) {
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  const bool executed = document.ExecCommand(
      name, false, bindings::TrustedString{.value = value}, exception_state);
  EXPECT_FALSE(exception_state.HadException());
  return executed;
}

// The document's root becomes an element named `local_name`, and a command
// runs in design mode.
Element& TidyUpFrom(Document& document, std::u16string_view local_name) {
  while (Node* const child = document.FirstChild()) {
    document.ParserRemoveChild(*child);
  }
  document.SetDesignMode(u"on");
  Element* const root = CreateHTMLElement(document, std::u16string(local_name));
  document.ParserAppendChild(root);
  Execute(document, u"unselect");
  return *root;
}

}  // namespace

TEST(EditorCommandTest, Names) {
  const SelectedDocument document(u"<p contenteditable>a|b</p>");
  for (const std::u16string_view name :
       {u"delete", u"DELETE", u"Delete", u"insertHTML", u"styleWithCSS"}) {
    EXPECT_TRUE(EditorCommand(*document, name).IsSupported());
  }
  // The last two are of keys and menus alone.
  for (const std::u16string_view name :
       {u"", u"iNvAlId", u"12345", u"paste", u"deleteBackward"}) {
    const EditorCommand command(*document, name);
    EXPECT_FALSE(command.IsSupported());
    EXPECT_FALSE(command.IsEnabled());
    EXPECT_FALSE(command.Execute(std::u16string()));
    EXPECT_EQ(command.GetValue(), u"");
  }
}

TEST(EditorCommandTest, NoCommandsWithoutAFrame) {
  const EditingDocument document(u"<p contenteditable>a|b</p>");
  EXPECT_FALSE(EditorCommand(*document, u"delete").IsSupported());
}

TEST(EditorCommandTest, EnabledBySelection) {
  struct Case {
    std::u16string_view body;
    bool deletes;
    bool unlinks;
    bool transposes;
    bool unselects;
  };
  constexpr Case kCases[] = {
      {u"<p>ab</p>", false, false, false, false},
      {u"<p>a|b</p>", false, false, false, false},
      {u"<p>^a|b</p>", false, false, false, true},
      {u"<p contenteditable>a|b</p>", true, false, true, true},
      {u"<p contenteditable>^a|b</p>", true, true, false, true},
      {u"<p contenteditable=plaintext-only>^a|b</p>", true, false, false, true},
  };
  for (const Case& test : kCases) {
    const SelectedDocument document(test.body);
    EXPECT_EQ(EditorCommand(*document, u"delete").IsEnabled(), test.deletes);
    EXPECT_EQ(EditorCommand(*document, u"unlink").IsEnabled(), test.unlinks);
    EXPECT_EQ(EditorCommand(*document, u"transpose").IsEnabled(),
              test.transposes);
    EXPECT_EQ(EditorCommand(*document, u"unselect").IsEnabled(),
              test.unselects);
  }
}

TEST(EditorCommandTest, SelectAllOfAnEmptyLine) {
  const SelectedDocument empty(u"<p contenteditable>|<br></p>");
  EXPECT_FALSE(EditorCommand(*empty, u"selectAll").IsEnabled());
  EXPECT_FALSE(Execute(*empty, u"selectAll"));
  const SelectedDocument document(u"<p contenteditable>a|b</p>");
  EXPECT_TRUE(Execute(*document, u"selectAll"));
  EXPECT_EQ(document.Markup(), "<p>^ab|</p>");
}

TEST(EditorCommandTest, Settings) {
  const SelectedDocument document(u"<p>a</p>");
  const EditorCommand separator(*document, u"defaultParagraphSeparator");
  EXPECT_EQ(separator.GetValue(), u"div");
  EXPECT_TRUE(Execute(*document, u"defaultParagraphSeparator", u"P"));
  EXPECT_EQ(separator.GetValue(), u"p");
  // Another value changes nothing, but the command has run.
  EXPECT_TRUE(Execute(*document, u"defaultParagraphSeparator", u"br"));
  EXPECT_EQ(separator.GetValue(), u"p");

  const EditorCommand css(*document, u"styleWithCSS");
  EXPECT_EQ(css.GetState(), EditingTriState::kFalse);
  EXPECT_TRUE(Execute(*document, u"styleWithCSS"));
  EXPECT_EQ(css.GetState(), EditingTriState::kTrue);
  EXPECT_EQ(css.GetValue(), u"");
  EXPECT_TRUE(Execute(*document, u"useCSS"));
  EXPECT_EQ(css.GetState(), EditingTriState::kFalse);
}

TEST(EditorCommandTest, UndoAndRedo) {
  const SelectedDocument document(u"<p contenteditable>ab|c</p>");
  EXPECT_FALSE(Execute(*document, u"undo"));
  EXPECT_TRUE(Execute(*document, u"delete"));
  EXPECT_EQ(document.Markup(), "<p>a|c</p>");
  EXPECT_FALSE(Execute(*document, u"redo"));
  EXPECT_TRUE(Execute(*document, u"undo"));
  EXPECT_EQ(document.Markup(), "<p>ab|c</p>");
  EXPECT_TRUE(Execute(*document, u"redo"));
  EXPECT_EQ(document.Markup(), "<p>a|c</p>");
}

TEST(EditorCommandTest, TidyUpHTMLStructureFromBody) {
  const SelectedDocument document(u"");
  const Element& body = TidyUpFrom(*document, u"body");
  EXPECT_TRUE(IsHTMLElementNamed(*document->DocumentElement(), u"html"));
  EXPECT_TRUE(document->Body() == &body);
  EXPECT_TRUE(body.ParentNode() == document->DocumentElement());
}

TEST(EditorCommandTest, TidyUpHTMLStructureFromDiv) {
  const SelectedDocument document(u"");
  const Element& div = TidyUpFrom(*document, u"div");
  EXPECT_TRUE(IsHTMLElementNamed(*document->DocumentElement(), u"html"));
  EXPECT_TRUE(document->Body());
  EXPECT_TRUE(div.ParentNode() == document->Body());
}

TEST(EditorCommandTest, TidyUpHTMLStructureFromHead) {
  const SelectedDocument document(u"");
  const Element& head = TidyUpFrom(*document, u"head");
  EXPECT_TRUE(IsHTMLElementNamed(*document->DocumentElement(), u"html"));
  EXPECT_TRUE(document->Body());
  EXPECT_TRUE(head.ParentNode() == document->DocumentElement());
}

}  // namespace mitto
