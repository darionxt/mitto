// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/editing/commands/replace_selection_command_test.cc

#include "mitto/dom/replace_selection_command.h"

#include <optional>
#include <string>
#include <string_view>

#include "base/check.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/dom/document_fragment.h"
#include "mitto/dom/edit_command.h"
#include "mitto/dom/editing_fragments.h"
#include "mitto/dom/editor.h"
#include "mitto/dom/element.h"
#include "mitto/dom/frame_selection.h"
#include "mitto/dom/input_event.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/text_control_element.h"
#include "mitto/dom/text_control_inner_elements.h"
#include "mitto/dom/visible_selection.h"
#include "mitto/test/dom/editing_document.h"
#include "mitto/test/dom/selected_document.h"
#include "mitto/test/unit_test.h"

namespace mitto {
namespace {

// As Editor::ReplaceSelectionWithFragment() has them for a text.
constexpr ReplaceSelectionCommand::Options kPasteOptions = {
    .match_style = true,
    .prevent_nesting = true};

ReplaceSelectionCommand& CommandOf(
    const SelectedDocument& document,
    const std::u16string& fragment,
    const ReplaceSelectionCommand::Options& options = {},
    InputEvent::Kind kind = InputEvent::Kind::kInsertFromPaste) {
  return *bindings::MakeGarbageCollected<ReplaceSelectionCommand>(
      *document, *CreateFragmentFromMarkup(*document, fragment), options, kind);
}

// The markup that `fragment` in the place of the selection of `body` leaves.
std::string MarkupAfterReplacing(
    std::u16string_view body,
    const std::u16string& fragment,
    const ReplaceSelectionCommand::Options& options = {},
    InputEvent::Kind kind = InputEvent::Kind::kInsertFromPaste) {
  const SelectedDocument document(body);
  EXPECT_TRUE(CommandOf(document, fragment, options, kind).Apply());
  return document.Markup();
}

// The same of a paste of `text`.
std::string MarkupAfterPasting(std::u16string_view body,
                               const std::u16string& text) {
  const SelectedDocument document(body);
  document->UpdateStyleAndLayout();
  const EphemeralRange selected = document->EnsureFrameSelection()
                                      .ComputeVisibleSelectionInDomTree()
                                      .ToNormalizedEphemeralRange();
  EXPECT_TRUE(bindings::MakeGarbageCollected<ReplaceSelectionCommand>(
                  *document, *CreateFragmentFromText(selected, text),
                  kPasteOptions, InputEvent::Kind::kInsertFromPaste)
                  ->Apply());
  return document.Markup();
}

// The control with the ID `test`, which gets the focus.
TextControlElement& FocusedControl(const SelectedDocument& document) {
  Element& element = document.ById(u"test");
  TextControlElement* const control = AsTextControl(element);
  CHECK(control);
  element.Focus();
  return *control;
}

}  // namespace

// This is a regression test for https://crbug.com/796840
TEST(ReplaceSelectionCommandTest, CrashWithNoSelection) {
  const SelectedDocument document(u"<div contenteditable></div>");
  // Crash should not occur on applying ReplaceSelectionCommand
  EXPECT_FALSE(CommandOf(document, u"").Apply());
}

TEST(ReplaceSelectionCommandTest, InsertLineFeedsToTextArea) {
  const SelectedDocument document(u"<textarea id=test></textarea>");
  const TextControlElement& control = FocusedControl(document);
  EXPECT_TRUE(
      CommandOf(document, u"\nfoo\n", {}, InputEvent::Kind::kNone).Apply());
  EXPECT_EQ(Dump(control.InnerEditorElement()->FirstChild()), "BR");
  EXPECT_EQ(control.Value(), u"\nfoo\n");
  // The last line feed goes in as a break after the caret.
  EXPECT_EQ(control.SelectionStart(), 4u);
}

TEST(ReplaceSelectionCommandTest, TrivialFragmentTextDataForInputEvent) {
  const SelectedDocument document(u"<textarea id=test></textarea>");
  FocusedControl(document);
  ReplaceSelectionCommand& command =
      CommandOf(document, u"<span>test content</span>", {},
                InputEvent::Kind::kInsertFromDrop);
  EXPECT_TRUE(command.Apply());
  // The command is an EditCommand for its events.
  const EditCommand& edit_command = command;
  EXPECT_EQ(edit_command.TextDataForInputEvent(),
            std::optional<std::u16string>(u"test content"));
}

// This is a regression test for https://crbug.com/41024699
// Tests that execCommand('insertHTML') with an empty inline element inserts
// content at the caret position inside the nested block, not outside it.
TEST(ReplaceSelectionCommandTest, InsertHTMLEmptyInlineInNestedBlock) {
  std::string markup = MarkupAfterReplacing(
      u"<div contenteditable><div><div>te|xt</div></div></div>",
      u"<span class=new></span>", {.prevent_nesting = true},
      InputEvent::Kind::kNone);
  std::erase(markup, '|');
  EXPECT_EQ(markup, "<div><div><div>te<span></span>xt</div></div></div>");
}

TEST(ReplaceSelectionCommandTest, NormalizeNbspOnlyOfAPaste) {
  constexpr char16_t kText[] = u"Hello\u00A0World";
  EXPECT_EQ(MarkupAfterReplacing(u"<div contenteditable>|</div>", kText, {},
                                 InputEvent::Kind::kInsertReplacementText),
            "<div>Hello\u00A0World|</div>");
  EXPECT_EQ(MarkupAfterReplacing(u"<div contenteditable>|</div>", kText),
            "<div>Hello World|</div>");
  EXPECT_EQ(MarkupAfterReplacing(u"<div contenteditable=plaintext-only>|</div>",
                                 kText),
            "<div>Hello\u00A0World|</div>");
  EXPECT_EQ(
      MarkupAfterReplacing(u"<div contenteditable=plaintext-only>|</div>",
                           std::u16string(u"<span>") + kText + u"</span>"),
      "<div>Hello\u00A0World|</div>");
}

TEST(ReplaceSelectionCommandTest, NormalizeNbspBetweenWordsAlone) {
  constexpr std::u16string_view kEmpty = u"<div contenteditable>|</div>";
  EXPECT_EQ(MarkupAfterReplacing(kEmpty, u"\u00A0Hello"),
            "<div>\u00A0Hello|</div>");
  EXPECT_EQ(MarkupAfterReplacing(kEmpty, u"Hello\u00A0"),
            "<div>Hello\u00A0|</div>");
  EXPECT_EQ(MarkupAfterReplacing(u"<div contenteditable>hello |world</div>",
                                 u"hello\u00A0"),
            "<div>hello hello |world</div>");
  EXPECT_EQ(MarkupAfterReplacing(u"<div contenteditable>A\u00A0B|</div>", u"X"),
            "<div>A\u00A0BX|</div>");
}

TEST(ReplaceSelectionCommandTest, NormalizeNbspCrossNodeBoundaries) {
  EXPECT_EQ(MarkupAfterReplacing(u"<div contenteditable>foo|bar</div>",
                                 u"<span>\u00A0baz\u00A0</span>"),
            "<div>foo<span> baz |</span>bar</div>");
  EXPECT_EQ(MarkupAfterReplacing(
                u"<div contenteditable>|</div>",
                u"Some\u00A0<span>cats</span>\u00A0and\u00A0<span>dogs</span>"
                u"\u00A0for\u00A0you"),
            "<div>Some <span>cats</span> and <span>dogs</span> for you|</div>");
}

TEST(ReplaceSelectionCommandTest, NormalizeNbspSkippedForTextControls) {
  for (const std::u16string_view body :
       {u"<input id=test>", u"<textarea id=test></textarea>"}) {
    const SelectedDocument document(body);
    const TextControlElement& control = FocusedControl(document);
    EXPECT_TRUE(CommandOf(document, u"Hello\u00A0World").Apply());
    EXPECT_EQ(control.Value(), u"Hello\u00A0World");
  }
}

TEST(ReplaceSelectionCommandTest, APasteOfOneLineGoesIntoTheText) {
  EXPECT_EQ(MarkupAfterPasting(u"<div contenteditable>a|d</div>", u"bc"),
            "<div>abc|d</div>");
  EXPECT_EQ(MarkupAfterPasting(u"<div contenteditable>a^xx|d</div>", u"bc"),
            "<div>abc|d</div>");
  EXPECT_EQ(MarkupAfterPasting(u"<div contenteditable>|<br></div>", u"a"),
            "<div>a|</div>");
}

TEST(ReplaceSelectionCommandTest, APasteOfLinesMakesADivOfEach) {
  EXPECT_EQ(MarkupAfterPasting(u"<div contenteditable>|</div>", u"a\nb"),
            "<div><div>a</div><div>b|</div></div>");
  EXPECT_EQ(
      MarkupAfterPasting(
          u"<div contenteditable=plaintext-only style='white-space: pre'>x|y"
          u"</div>",
          u"a\r\nb"),
      "<div>xa\nb|y</div>");
}

TEST(ReplaceSelectionCommandTest, APasteOfLinesJoinsWhatIsAroundIt) {
  EXPECT_EQ(
      MarkupAfterPasting(u"<div contenteditable><p>a|d</p></div>", u"b\nc"),
      "<div><p>ab</p><p>c|d</p></div>");
  EXPECT_EQ(
      MarkupAfterPasting(u"<div contenteditable><p>a|e</p></div>", u"b\nc\nd"),
      "<div><p>ab</p><p>c</p><p>d|e</p></div>");
}

TEST(ReplaceSelectionCommandTest, APasteIsUndoneAtOnce) {
  const SelectedDocument document(u"<div contenteditable>x^y|z</div>");
  EXPECT_TRUE(CommandOf(document, u"a<b>b</b>c").Apply());
  EXPECT_EQ(document.Markup(), "<div>xa<b>b</b>c|z</div>");
  document->EnsureEditor().Undo();
  EXPECT_EQ(document.Markup(), "<div>x^y|z</div>");
  document->EnsureEditor().Redo();
  EXPECT_EQ(document.Markup(), "<div>xa<b>b</b>c|z</div>");
}

}  // namespace mitto
