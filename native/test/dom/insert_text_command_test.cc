// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/insert_text_command.h"

#include <string>

#include "mitto/dom/document.h"
#include "mitto/dom/edit_command.h"
#include "mitto/dom/frame_selection.h"
#include "mitto/dom/typing_command.h"
#include "mitto/test/dom/selected_document.h"
#include "mitto/test/unit_test.h"

// Upstream: third_party/blink/renderer/core/editing/commands/insert_text_command_test.cc

namespace mitto {
namespace {

// The markup that `text` in the place of the selection of `body` leaves.
std::string MarkupAfterInserting(std::u16string_view body,
                                 const std::u16string& text) {
  const SelectedDocument document(body);
  EditingState editing_state;
  TypingCommand::InsertText(
      *document, text, document->EnsureFrameSelection().GetSelectionInDomTree(),
      editing_state);
  return document.Markup();
}

}  // namespace

// http://crbug.com/741826
TEST(InsertTextCommandTest, InsertChar) {
  EXPECT_EQ(
      MarkupAfterInserting(u"<p contenteditable><span>\ta|c</span></p>", u"B"),
      "<p><span>\taB|c</span></p>");
}

// http://crbug.com/741826
TEST(InsertTextCommandTest, InsertCharToWhiteSpacePre) {
  // This is a just record current behavior. We should not split SPAN.
  EXPECT_EQ(MarkupAfterInserting(u"<p contenteditable>"
                                 u"<span style='white-space:pre'>\ta|c</span>"
                                 u"</p>",
                                 u"B"),
            "<p><span>\ta</span>B|<span>c</span></p>");
}

// http://crbug.com/741826
TEST(InsertTextCommandTest, InsertSpace) {
  // We should insert U+0020 without splitting SPAN
  EXPECT_EQ(
      MarkupAfterInserting(u"<p contenteditable><span>\ta|c</span></p>", u"  "),
      "<p><span>\ta\u00A0 |c</span></p>");
}

// http://crbug.com/741826
TEST(InsertTextCommandTest, InsertTab) {
  EXPECT_EQ(
      MarkupAfterInserting(u"<p contenteditable><span>\ta|c</span></p>", u"\t"),
      "<p><span>\ta<span>\t|</span>c</span></p>");
}

// http://crbug.com/741826
TEST(InsertTextCommandTest, InsertTabToWhiteSpacePre) {
  EXPECT_EQ(MarkupAfterInserting(u"<p contenteditable>"
                                 u"<span style='white-space:pre'>\ta|c</span>"
                                 u"</p>",
                                 u"\t"),
            "<p><span>\ta\t|c</span></p>");
}

// http://crbug.com/752860
TEST(InsertTextCommandTest, WhitespaceFixupBeforeParagraph) {
  // The space after "qux" should have been converted to a no-break space
  // (U+00A0) to prevent it from being collapsed.
  EXPECT_EQ(
      MarkupAfterInserting(u"<div contenteditable>qux ^bar|<p>baz</p>", u""),
      "<div>qux\u00A0|<p>baz</p></div>");
  // The newly-inserted space should have been converted to a no-break space
  // (U+00A0) to prevent it from being collapsed.
  EXPECT_EQ(
      MarkupAfterInserting(u"<div contenteditable>qux^ bar|<p>baz</p>", u" "),
      "<div>qux\u00A0|<p>baz</p></div>");
  // The space after "bar" was already being collapsed before the edit. It
  // should not have been converted to a no-break space.
  EXPECT_EQ(
      MarkupAfterInserting(u"<div contenteditable>qux^bar| <p>baz</p>", u""),
      "<div>qux|<p>baz</p></div>");
}

TEST(InsertTextCommandTest, WhitespaceFixupAfterParagraph) {
  // The space before "qux" should have been converted to a no-break space
  // (U+00A0) to prevent it from being collapsed.
  EXPECT_EQ(
      MarkupAfterInserting(u"<div contenteditable><p>baz</p>^bar| qux", u""),
      "<div><p>baz</p>|\u00A0qux</div>");
  // The newly-inserted space should have been converted to a no-break space
  // (U+00A0) to prevent it from being collapsed.
  EXPECT_EQ(
      MarkupAfterInserting(u"<div contenteditable><p>baz</p>^bar |qux", u" "),
      "<div><p>baz</p>\u00A0|qux</div>");
}

TEST(InsertTextCommandTest, TextGoesBesideALinkAtItsEnd) {
  EXPECT_EQ(MarkupAfterInserting(
                u"<p contenteditable><a href=\"x\">ab|</a></p>", u"c"),
            "<p><a>ab</a>c|</p>");
  EXPECT_EQ(MarkupAfterInserting(
                u"<p contenteditable><a href=\"x\">a|b</a></p>", u"c"),
            "<p><a>ac|b</a></p>");
}

}  // namespace mitto
