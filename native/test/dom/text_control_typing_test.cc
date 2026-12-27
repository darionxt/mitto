// Copyright 2018 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the editing commands make of the texts of text fields and textareas:
// their trees, what they take of a text, and their validity. The events and the
// keys are in tests/test_page_keyboard.py.
//
// Upstream: third_party/blink/renderer/core/editing/commands/insert_line_break_command_test.cc
// Upstream: third_party/blink/renderer/core/html/forms/html_text_area_element_test.cc
// Upstream: third_party/blink/renderer/core/html/forms/number_input_type_test.cc

#include <stdint.h>

#include <string>
#include <string_view>

#include "base/check.h"
#include "base/memory/scoped_refptr.h"
#include "base/strings/strcat.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/idl_conversions.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/dom/edit_command.h"
#include "mitto/dom/editor.h"
#include "mitto/dom/editor_command.h"
#include "mitto/dom/element.h"
#include "mitto/dom/frame_selection.h"
#include "mitto/dom/insert_line_break_command.h"
#include "mitto/dom/node.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/shadow_element_utils.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/text_control_element.h"
#include "mitto/dom/text_control_inner_elements.h"
#include "mitto/dom/typing_command.h"
#include "mitto/dom/validity_state.h"
#include "mitto/style/computed_style.h"
#include "mitto/test/dom/editing_document.h"
#include "mitto/test/dom/selected_document.h"
#include "mitto/test/dom/styled_document.h"
#include "mitto/test/unit_test.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

constexpr char kPlaceholderBreak[] = " BR id=\"textarea-placeholder-break\"";

// The control with the ID `test`, which gets the focus.
TextControlElement& FocusedControl(const SelectedDocument& document) {
  Element& element = document.ById(u"test");
  TextControlElement* const control = AsTextControl(element);
  CHECK(control);
  element.Focus();
  EXPECT_TRUE(element.IsFocused());
  return *control;
}

bool Execute(const SelectedDocument& document,
             const std::u16string& name,
             const std::u16string& value = std::u16string()) {
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  const bool executed = document->ExecCommand(
      name, false, bindings::TrustedString{.value = value}, exception_state);
  EXPECT_FALSE(exception_state.HadException());
  return executed;
}

bool Insert(const SelectedDocument& document, const std::u16string& text) {
  return Execute(document, u"insertText", text);
}

// What is in the inner editor, each after a space.
std::string Lines(const TextControlElement& control) {
  std::string lines;
  for (const Node* child = control.InnerEditorElement()->FirstChild(); child;
       child = child->NextSibling()) {
    base::StrAppend(&lines, {" ", Dump(child)});
  }
  return lines;
}

}  // namespace

TEST(TextControlTypingTest, InsertToTextArea) {
  const SelectedDocument document(u"<textarea id=test>foobar</textarea>");
  TextControlElement& control = FocusedControl(document);
  control.SetSelectionRange(3, 3);
  EXPECT_TRUE(bindings::MakeGarbageCollected<InsertLineBreakCommand>(*document)
                  ->Apply());
  EXPECT_EQ(Lines(control), " #text \"foo\" BR #text \"bar\"");
  EXPECT_EQ(control.Value(), u"foo\nbar");
  EXPECT_EQ(control.SelectionStart(), 4u);
  EXPECT_EQ(control.SelectionEnd(), 4u);
}

TEST(TextControlTypingTest, PlaceholderBreakAfterUndo) {
  const SelectedDocument empty(u"<textarea id=test></textarea>");
  const TextControlElement& control = FocusedControl(empty);
  EXPECT_EQ(Lines(control), kPlaceholderBreak);
  // A text with a line feed at its end needs the break behind it too.
  ASSERT_TRUE(Insert(empty, u"foo\n"));
  EXPECT_EQ(control.Value(), u"foo\n");
  Execute(empty, u"undo");
  EXPECT_EQ(control.Value(), u"");
  EXPECT_EQ(Lines(control), kPlaceholderBreak);

  const SelectedDocument document(u"<textarea id=test>foo\n</textarea>");
  const TextControlElement& other = FocusedControl(document);
  const std::string lines = Lines(other);
  Execute(document, u"selectAll");
  ASSERT_TRUE(Execute(document, u"delete"));
  EXPECT_EQ(other.Value(), u"");
  EXPECT_EQ(Lines(other), kPlaceholderBreak);
  Execute(document, u"undo");
  EXPECT_EQ(other.Value(), u"foo\n");
  EXPECT_EQ(Lines(other), lines);
}

// crbug.com/442551790
TEST(TextControlTypingTest, ClearWithInsertText) {
  const SelectedDocument document(u"<textarea id=test>some text\n</textarea>");
  TextControlElement& control = FocusedControl(document);
  control.Select();
  Insert(document, u"");
  EXPECT_EQ(control.Value(), u"");
  EXPECT_EQ(Lines(control), kPlaceholderBreak);
}

// crbug.com/442600643
TEST(TextControlTypingTest, RemoveLastLineWithInsertText) {
  const SelectedDocument document(u"<textarea id=test>a\nb</textarea>");
  TextControlElement& control = FocusedControl(document);
  control.SetSelectionRange(2, 3);
  Insert(document, u"");
  EXPECT_EQ(control.Value(), u"a\n");
  EXPECT_EQ(Lines(control),
            base::StrCat({" #text \"a\" BR", kPlaceholderBreak}));
}

// As HTMLTextAreaElementTest.SanitizeUserInputValue has it.
TEST(TextControlTypingTest, MaxLengthOfATextArea) {
  struct Case {
    std::u16string_view maxlength;
    std::u16string typed;
    std::u16string value;
  };
  const std::u16string lead_surrogate(1, u'\xD800');
  const Case kCases[] = {
      {u"0", u"a", u""},
      {u"0", u"\n", u""},
      {u"0", lead_surrogate, u""},
      {u"1", lead_surrogate, u""},
      {u"1", u"a", u"a"},
      {u"1", u"\n", u"\n"},
      {u"2", u"\n", u"\n"},
      {u"4", u"abc" + lead_surrogate, u"abc"},
      {u"4", u"a\ncdef", u"a\ncd"},
  };
  for (const Case& test : kCases) {
    const SelectedDocument document(base::StrCat(
        {u"<textarea id=test maxlength=", test.maxlength, u"></textarea>"}));
    const TextControlElement& control = FocusedControl(document);
    Insert(document, test.typed);
    EXPECT_EQ(control.Value(), test.value);
  }
}

TEST(TextControlTypingTest, MaxLengthCountsWhatGoes) {
  const SelectedDocument document(u"<input id=test maxlength=3 value=ab>");
  TextControlElement& control = FocusedControl(document);
  control.SetSelectionRange(1, 2);
  Insert(document, u"xyz");
  EXPECT_EQ(control.Value(), u"axy");
  Insert(document, u"z");
  EXPECT_EQ(control.Value(), u"axy");
}

// A field has one line.
TEST(TextControlTypingTest, LineFeedsInAField) {
  const SelectedDocument document(u"<input id=test>");
  const TextControlElement& control = FocusedControl(document);
  Insert(document, u"a\nb\r\nc\n");
  EXPECT_EQ(control.Value(), u"a b c");
  EXPECT_EQ(Lines(control), " #text \"a b c\"");
}

TEST(TextControlTypingTest, WhatIsTypedIsOneStep) {
  const SelectedDocument document(u"<input id=test value=a>");
  TextControlElement& control = FocusedControl(document);
  control.SetSelectionRange(1, 1);
  Insert(document, u"b");
  Insert(document, u"c");
  EXPECT_EQ(control.Value(), u"abc");
  Editor& editor = document->EnsureEditor();
  editor.Undo();
  EXPECT_EQ(control.Value(), u"a");
  EXPECT_FALSE(editor.CanUndo());
  editor.Redo();
  EXPECT_EQ(control.Value(), u"abc");
}

TEST(TextControlTypingTest, ReadOnlyTakesNothing) {
  for (const std::u16string_view body :
       {u"<input id=test value=a readonly>",
        u"<textarea id=test readonly>a</textarea>"}) {
    const SelectedDocument document(body);
    const TextControlElement& control = FocusedControl(document);
    EXPECT_FALSE(EditorCommand(*document, u"insertText").IsEnabled());
    EXPECT_FALSE(Insert(document, u"b"));
    EXPECT_FALSE(Execute(document, u"delete"));
    EXPECT_EQ(control.Value(), u"a");
  }
}

// Only a value that a person's edit made last breaks minlength and maxlength,
// and a script's command is none.
TEST(TextControlTypingTest, LengthsOfAnEditedValue) {
  for (const std::u16string_view body :
       {u"<input id=test maxlength=2>",
        u"<textarea id=test maxlength=2></textarea>"}) {
    const SelectedDocument document(body);
    TextControlElement& control = FocusedControl(document);
    control.SetValue(u"abcd", TextControlSetValueSelection::kSetSelectionToEnd);
    EXPECT_FALSE(control.Validity()->TooLong());
    TypingCommand::DeleteKeyPressed(*document);
    EXPECT_EQ(control.Value(), u"abc");
    EXPECT_TRUE(control.Validity()->TooLong());
    control.SetValue(u"abcd", TextControlSetValueSelection::kSetSelectionToEnd);
    EXPECT_FALSE(control.Validity()->TooLong());
    EXPECT_TRUE(Execute(document, u"delete"));
    EXPECT_EQ(control.Value(), u"abc");
    EXPECT_FALSE(control.Validity()->TooLong());
  }
}

// NumberInputTypeTest.NormalizeFullWidthNumberChars, as a person sees it, and
// which characters a number input takes where.
TEST(TextControlTypingTest, CharactersOfANumber) {
  struct Case {
    std::u16string typed;
    std::u16string shown;
  };
  const Case kCases[] = {
      {u"abc", u""},
      {u"\u30FC", u"-"},
      {u"\uFF0D", u"-"},
      {u"\uFF0E", u"."},
      {u"\uFF0D\uFF10\uFF11\uFF12\uFF0E\uFF13", u"-012.3"},
      {u"\uFF0F", u""},
      {u"1.2.3", u"1.23"},
      {u"1e2e3", u"1e23"},
      {u"--1", u"--1"},
  };
  for (const Case& test : kCases) {
    const SelectedDocument document(u"<input id=test type=number>");
    const TextControlElement& control = FocusedControl(document);
    Insert(document, test.typed);
    EXPECT_EQ(control.InnerEditorValue(), test.shown);
  }
}

// As Blink's fast/forms/number/number-validity-badinput.html has it.
TEST(TextControlTypingTest, BadInputOfANumber) {
  const SelectedDocument document(
      u"<style>:invalid { left: 1px }</style><input id=test type=number>");
  TextControlElement& control = FocusedControl(document);
  const auto left = [&control] {
    return ValuesOf(*control.EnsureComputedStyle(), "left: 0px");
  };
  EXPECT_FALSE(control.Validity()->BadInput());
  EXPECT_EQ(left(), "left: auto");
  struct Step {
    std::u16string typed;
    bool bad_input;
    std::u16string value;
  };
  const Step kSteps[] = {
      {u"-", true, u""}, {u"1", false, u"-1"}, {u"e", true, u""}};
  for (const Step& step : kSteps) {
    Insert(document, step.typed);
    EXPECT_EQ(control.Validity()->BadInput(), step.bad_input);
    EXPECT_EQ(left(), step.bad_input ? "left: 1px" : "left: auto");
    EXPECT_EQ(control.Value(), step.value);
  }
  EXPECT_EQ(control.InnerEditorValue(), u"-1e");
  // A script's empty value clears the text, though the value was empty.
  control.SetValue(u"", TextControlSetValueSelection::kSetSelectionToEnd);
  EXPECT_FALSE(control.Validity()->BadInput());
  EXPECT_EQ(left(), "left: auto");
  EXPECT_EQ(control.InnerEditorValue(), u"");
}

// The same value again, but no longer one that a user typed.
TEST(TextControlTypingTest, StyleOfATooShortText) {
  const SelectedDocument document(
      u"<style>:invalid { left: 1px }</style><input id=test minlength=3>");
  TextControlElement& control = FocusedControl(document);
  const auto left = [&control] {
    return ValuesOf(*control.EnsureComputedStyle(), "left: 0px");
  };
  control.SetValue(u"a", TextControlSetValueSelection::kSetSelectionToEnd);
  EXPECT_EQ(left(), "left: auto");
  EditingState editing_state;
  TypingCommand::InsertText(
      *document, u"b", document->EnsureFrameSelection().GetSelectionInDomTree(),
      editing_state);
  EXPECT_FALSE(editing_state.IsAborted());
  EXPECT_EQ(control.Value(), u"ab");
  EXPECT_EQ(left(), "left: 1px");
  control.SetValue(u"ab", TextControlSetValueSelection::kSetSelectionToEnd);
  EXPECT_EQ(left(), "left: auto");
}

// The button that empties a search field shows once something is typed.
TEST(TextControlTypingTest, CancelButtonOfASearchField) {
  const SelectedDocument document(u"<input type=search id=test>");
  const TextControlElement& control = FocusedControl(document);
  Element* const button =
      control.UserAgentShadowRoot()->GetElementById(kIdSearchClearButton);
  ASSERT_TRUE(button);
  EXPECT_EQ(button->EnsureComputedStyle()->Opacity(), 0.0f);
  Insert(document, u"a");
  EXPECT_EQ(button->EnsureComputedStyle()->Opacity(), 1.0f);
  Execute(document, u"delete");
  EXPECT_EQ(control.Value(), u"");
  EXPECT_EQ(button->EnsureComputedStyle()->Opacity(), 0.0f);
}

// A text that the user types renews the styles that a rule asks for alone.
TEST(TextControlTypingTest, StylesOfOthers) {
  const SelectedDocument document(u"<input id=test><p id=other></p>");
  FocusedControl(document);
  Element& other = document.ById(u"other");
  Insert(document, u"a");
  const scoped_refptr<const ComputedStyle> before(other.EnsureComputedStyle());
  Insert(document, u"b");
  EXPECT_TRUE(other.EnsureComputedStyle() == before.get());
}

}  // namespace mitto
