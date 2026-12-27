// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/editing/commands/delete_selection_command_test.cc

#include "mitto/dom/delete_selection_command.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/input_event.h"
#include "mitto/dom/position.h"
#include "mitto/dom/selection_template.h"
#include "mitto/test/dom/selected_document.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

bool Delete(const SelectedDocument& document) {
  return bindings::MakeGarbageCollected<DeleteSelectionCommand>(
             *document,
             DeleteSelectionOptions{.merge_blocks_after_delete = true,
                                    .sanitize_markup = true},
             InputEvent::Kind::kDeleteByCut)
      ->Apply();
}

}  // namespace

// This is a regression test for https://crbug.com/668765
TEST(DeleteSelectionCommandTest, DeleteListFromTable) {
  const SelectedDocument document(
      u"<div contenteditable=true>"
      u"<table id=table><tr><td><ol>"
      u"<li><br id=br></li>"
      u"<li>foo</li>"
      u"</ol></td></tr></table>"
      u"</div>");
  document.Select({Position::BeforeNode(document.ById(u"br")),
                   Position::AfterNode(document.ById(u"table"))});
  EXPECT_TRUE(Delete(document));
  EXPECT_EQ(document.Markup(), "<div>|<br></div>");
}

// http://crbug.com/1273266
TEST(DeleteSelectionCommandTest, FixupWhitespace) {
  // Note: To make |RendersInDifferentPosition()| works correctly, font size
  // should not be 1px.
  const SelectedDocument document(
      u"<style>body { font-size: 10px; }</style>"
      u"<p contenteditable>a<b>&#32;^X|</b>&#32;Y</p>");
  EXPECT_TRUE(Delete(document));
  EXPECT_EQ(document.Markup(), "<p>a<b> |</b>\u00A0Y</p>");
}

TEST(DeleteSelectionCommandTest, ForwardDeleteWithFirstLetter) {
  const SelectedDocument document(
      u"<style>p::first-letter {font-size:200%;}</style>"
      u"<p contenteditable>a^b|c</p>");
  EXPECT_TRUE(Delete(document));
  EXPECT_EQ(document.Markup(), "<p>a|c</p>");
}

// This is a regression test for https://crbug.com/1172439
TEST(DeleteSelectionCommandTest, DeleteWithEditabilityChange) {
  const SelectedDocument document(
      u"^<style>body{-webkit-user-modify:read-write}</style>x|");
  EXPECT_TRUE(IsEditable(*document->Body()));
  // Should not crash.
  // Editing state is aborted after the body stops being editable.
  EXPECT_FALSE(Delete(document));
  // The command removes the <style>, so the <body> stops being editable,
  // and then "x" is not removed.
  EXPECT_FALSE(IsEditable(*document->Body()));
  EXPECT_EQ(document.Markup(), "^x|");
}

}  // namespace mitto
