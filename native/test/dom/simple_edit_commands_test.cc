// Copyright 2017 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/editing/commands/set_character_data_command_test.cc
// Upstream: third_party/blink/renderer/core/editing/commands/split_element_command_test.cc

#include "mitto/dom/simple_edit_commands.h"

#include <stdint.h>

#include <string>
#include <string_view>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/dom/edit_command.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/node_traversal.h"
#include "mitto/dom/text.h"
#include "mitto/test/dom/editing_document.h"
#include "mitto/test/dom/test_frame.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

// Applies `command`, takes it back and makes it again, in `host`: its markup is
// `after`, then as before, then `after` again.
void ExpectChange(const Element& host,
                  SimpleEditCommand& command,
                  std::u16string_view after) {
  const std::u16string before = host.InnerHTML();
  EditingState editing_state;
  command.DoApply(editing_state);
  EXPECT_FALSE(editing_state.IsAborted());
  EXPECT_EQ(host.InnerHTML(), after);
  command.DoUnapply();
  EXPECT_EQ(host.InnerHTML(), before);
  command.DoReapply();
  EXPECT_EQ(host.InnerHTML(), after);
}

void ExpectReplacedText(std::u16string_view data,
                        uint32_t offset,
                        uint32_t count,
                        const std::u16string& text,
                        std::u16string_view after) {
  const EditingDocument document(u"<div id=host contenteditable></div>");
  Element& host = document.ById(u"host");
  Text* const node = document->CreateTextNode(std::u16string(data));
  host.ParserAppendChild(node);
  document.UpdateLayout();
  ExpectChange(host,
               *bindings::MakeGarbageCollected<ReplaceTextCommand>(
                   *node, offset, count, text),
               after);
}

TEST(ReplaceTextCommandTest, SameLength) {
  ExpectReplacedText(u"This is a good test case", 10, 4, u"lame",
                     u"This is a lame test case");
}

TEST(ReplaceTextCommandTest, LongerText) {
  ExpectReplacedText(u"This is a good test case", 10, 4, u"lousy",
                     u"This is a lousy test case");
}

TEST(ReplaceTextCommandTest, ShorterText) {
  ExpectReplacedText(u"This is a good test case", 10, 4, u"meh",
                     u"This is a meh test case");
}

TEST(ReplaceTextCommandTest, EmptyNode) {
  ExpectReplacedText(u"", 0, 0, u"hello", u"hello");
}

TEST(ReplaceTextCommandTest, EndOfNode) {
  ExpectReplacedText(u"Hello", 5, 0, u", world!", u"Hello, world!");
}

TEST(ReplaceTextCommandTest, EntireNode) {
  ExpectReplacedText(u"Hello", 0, 5, u"Bye", u"Bye");
}

TEST(ReplaceTextCommandTest, NothingOutsideOfEditingHosts) {
  const EditingDocument document(u"<div id=div>Hello</div>");
  Text& text = static_cast<Text&>(document.ChildOf(u"div"));
  EditingState editing_state;
  bindings::MakeGarbageCollected<ReplaceTextCommand>(text, 0, 5, u"Bye")
      ->DoApply(editing_state);
  EXPECT_FALSE(editing_state.IsAborted());
  EXPECT_EQ(text.Data(), u"Hello");
}

TEST(SplitElementCommandTest, Basic) {
  const EditingDocument document(
      u"<div id=host contenteditable>"
      u"<blockquote>a<br>b<br></blockquote></div>");
  Element& host = document.ById(u"host");
  Element& blockquote = static_cast<Element&>(*host.FirstChild());
  ExpectChange(host,
               *bindings::MakeGarbageCollected<SplitElementCommand>(
                   blockquote, *NodeTraversal::ChildAt(blockquote, 2)),
               u"<blockquote>a<br></blockquote><blockquote>b<br></blockquote>");
  // The element itself is the second one.
  EXPECT_EQ(host.LastChild(), &blockquote);
}

TEST(SplitElementCommandTest, NotCloneElementWithoutChildren) {
  const EditingDocument document(
      u"<div id=host contenteditable>"
      u"<blockquote>a<br>b<br></blockquote></div>");
  Element& host = document.ById(u"host");
  Element& blockquote = static_cast<Element&>(*host.FirstChild());
  ExpectChange(host,
               *bindings::MakeGarbageCollected<SplitElementCommand>(
                   blockquote, *blockquote.FirstChild()),
               u"<blockquote>a<br>b<br></blockquote>");
}

TEST(SplitElementCommandTest, ShadowTreeStaysWithTheElement) {
  const EditingDocument document(
      u"<div id=host contenteditable><div id=split>"
      u"<template shadowrootmode=open shadowrootclonable><slot></slot>"
      u"</template>a<br>b</div></div>");
  Element& host = document.ById(u"host");
  Element& split = document.ById(u"split");
  ASSERT_TRUE(split.GetShadowRoot());
  EditingState editing_state;
  bindings::MakeGarbageCollected<SplitElementCommand>(split, *split.LastChild())
      ->DoApply(editing_state);
  EXPECT_FALSE(editing_state.IsAborted());
  EXPECT_EQ(host.InnerHTML(), u"<div id=\"split\">a<br></div><div>b</div>");
  EXPECT_FALSE(static_cast<Element&>(*host.FirstChild()).GetShadowRoot());
  EXPECT_TRUE(split.GetShadowRoot());
}

TEST(SplitElementCommandTest, IdGoesToTheFirstElement) {
  const EditingDocument document(
      u"<div id=host contenteditable>"
      u"<blockquote id=split a=1>a<br>b<br></blockquote></div>");
  Element& host = document.ById(u"host");
  Element& blockquote = static_cast<Element&>(*host.FirstChild());
  auto* const command = bindings::MakeGarbageCollected<SplitElementCommand>(
      blockquote, *NodeTraversal::ChildAt(blockquote, 2));
  const std::u16string_view split =
      u"<blockquote id=\"split\" a=\"1\">a<br></blockquote>"
      u"<blockquote a=\"1\">b<br></blockquote>";
  EditingState editing_state;
  command->DoApply(editing_state);
  EXPECT_FALSE(editing_state.IsAborted());
  EXPECT_EQ(host.InnerHTML(), split);
  // The second element, which gave up its ID, takes it back as a new attribute,
  // behind its others.
  command->DoUnapply();
  EXPECT_EQ(host.InnerHTML(),
            u"<blockquote a=\"1\" id=\"split\">a<br>b<br></blockquote>");
  command->DoReapply();
  EXPECT_EQ(host.InnerHTML(), split);
}

TEST(SplitTextNodeCommandTest, SecondNodeStays) {
  const EditingDocument document(
      u"<div id=host contenteditable>test1 test2 test3</div>");
  Element& host = document.ById(u"host");
  Text& text = static_cast<Text&>(*host.FirstChild());
  ExpectChange(host,
               *bindings::MakeGarbageCollected<SplitTextNodeCommand>(text, 8),
               u"test1 test2 test3");
  EXPECT_EQ(host.LastChild(), &text);
  EXPECT_EQ(text.Data(), u"st2 test3");
  ASSERT_TRUE(text.PreviousSibling());
  EXPECT_EQ(static_cast<const Text&>(*text.PreviousSibling()).Data(),
            u"test1 te");
}

TEST(AppendNodeCommandTest, Basic) {
  const EditingDocument document(u"<div id=host contenteditable>a</div>");
  Element& host = document.ById(u"host");
  ExpectChange(host,
               *bindings::MakeGarbageCollected<AppendNodeCommand>(
                   host, *document->CreateTextNode(u"b")),
               u"ab");
}

TEST(InsertNodeBeforeCommandTest, Basic) {
  const EditingDocument document(u"<div id=host contenteditable>b</div>");
  Element& host = document.ById(u"host");
  ExpectChange(host,
               *bindings::MakeGarbageCollected<InsertNodeBeforeCommand>(
                   *document->CreateTextNode(u"a"), *host.FirstChild()),
               u"ab");
}

TEST(RemoveNodeCommandTest, ComesBackWhereItWas) {
  const EditingDocument document(
      u"<div id=host contenteditable>a<b>b</b>c</div>");
  const TestFrame frame(*document);
  Element& host = document.ById(u"host");
  ExpectChange(host,
               *bindings::MakeGarbageCollected<RemoveNodeCommand>(
                   *NodeTraversal::ChildAt(host, 1)),
               u"ac");
}

// A script that a removed frame ran can take the document's own away.
TEST(RemoveNodeCommandTest, AbortsWithoutFrame) {
  const EditingDocument document(u"<div id=host contenteditable>a</div>");
  EditingState editing_state;
  bindings::MakeGarbageCollected<RemoveNodeCommand>(document.ChildOf(u"host"))
      ->DoApply(editing_state);
  EXPECT_TRUE(editing_state.IsAborted());
}

TEST(MergeIdenticalElementsCommandTest, SecondElementStays) {
  const EditingDocument document(
      u"<div id=host contenteditable><b>a<i>b</i></b><b>c</b></div>");
  Element& host = document.ById(u"host");
  Element& second = static_cast<Element&>(*host.LastChild());
  ExpectChange(host,
               *bindings::MakeGarbageCollected<MergeIdenticalElementsCommand>(
                   static_cast<Element&>(*host.FirstChild()), second),
               u"<b>a<i>b</i>c</b>");
  EXPECT_EQ(host.FirstChild(), &second);
}

TEST(WrapContentsInDummySpanCommandTest, Basic) {
  const EditingDocument document(
      u"<div id=host contenteditable><p>a<br></p></div>");
  Element& host = document.ById(u"host");
  ExpectChange(host,
               *bindings::MakeGarbageCollected<WrapContentsInDummySpanCommand>(
                   static_cast<Element&>(*host.FirstChild())),
               u"<p><span>a<br></span></p>");
}

}  // namespace

}  // namespace mitto
