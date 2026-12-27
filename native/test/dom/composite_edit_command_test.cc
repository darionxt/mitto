// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/editing/commands/composite_edit_command_test.cc

#include "mitto/dom/composite_edit_command.h"

#include <stdint.h>

#include <optional>
#include <string>
#include <string_view>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/compare_positions.h"
#include "mitto/dom/document.h"
#include "mitto/dom/edit_command.h"
#include "mitto/dom/editing_commands_utilities.h"
#include "mitto/dom/editor.h"
#include "mitto/dom/element.h"
#include "mitto/dom/frame_selection.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/input_event.h"
#include "mitto/dom/node.h"
#include "mitto/dom/node_traversal.h"
#include "mitto/dom/position.h"
#include "mitto/dom/selection_for_undo_step.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/stored_position.h"
#include "mitto/dom/text.h"
#include "mitto/dom/visible_position.h"
#include "mitto/dom/visible_units.h"
#include "mitto/test/dom/editing_document.h"
#include "mitto/test/dom/test_frame.h"
#include "mitto/test/unit_test.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

namespace {

// Has the parts of an edit for the tests to make one at a time. As an edit of
// its own, it types `text` at the start of the selection.
class SampleCommand final : public CompositeEditCommand {
 public:
  explicit SampleCommand(Document& document,
                         const std::u16string& text = std::u16string())
      : CompositeEditCommand(document), text_(text) {}
  ~SampleCommand() override = default;

  using CompositeEditCommand::AddBlockPlaceholderIfNeeded;
  using CompositeEditCommand::DeleteInsignificantText;
  using CompositeEditCommand::DeleteInsignificantTextDownstream;
  using CompositeEditCommand::InsertBlockPlaceholder;
  using CompositeEditCommand::InsertNodeAfter;
  using CompositeEditCommand::InsertNodeAt;
  using CompositeEditCommand::InsertNodeAtTabSpanPosition;
  using CompositeEditCommand::InsertNodeBefore;
  using CompositeEditCommand::IsRemovableBlock;
  using CompositeEditCommand::MergeIdenticalElements;
  using CompositeEditCommand::MoveParagraph;
  using CompositeEditCommand::MoveRemainingSiblingsToNewParent;
  using CompositeEditCommand::PositionOutsideTabSpan;
  using CompositeEditCommand::RebalanceWhitespaceAt;
  using CompositeEditCommand::RemoveAllChildrenIfPossible;
  using CompositeEditCommand::RemoveChildrenInRange;
  using CompositeEditCommand::RemoveNodeAndPruneAncestors;
  using CompositeEditCommand::RemoveNodePreservingChildren;
  using CompositeEditCommand::RemovePlaceholderAt;
  using CompositeEditCommand::ReplaceSelectedTextInNode;
  using CompositeEditCommand::SplitTextNodeContainingElement;
  using CompositeEditCommand::SplitTreeToNode;

  void DoApply(EditingState& editing_state) override {
    const Position start = EndingSelection().Start();
    if (start.IsNull() || !start.AnchorNode()->IsTextNode()) {
      editing_state.Abort();
      return;
    }
    Text& node = static_cast<Text&>(*start.AnchorNode());
    const uint32_t offset = start.OffsetInContainerNode();
    InsertTextIntoNode(node, offset, text_);
    const Position end(node, offset + static_cast<uint32_t>(text_.size()));
    SetEndingSelection(SelectionForUndoStep(SelectionInDomTree{end, end}));
  }
  InputEvent::Kind GetInputType() const override {
    return InputEvent::Kind::kInsertText;
  }
  std::optional<std::u16string> TextDataForInputEvent() const override {
    return text_;
  }

 private:
  const std::u16string text_;
};

// A document in a frame, whose selection is the one of its markup, and an edit
// of it.
class EditedDocument {
  CPPGC_STACK_ALLOCATED();

 public:
  explicit EditedDocument(std::u16string_view body)
      : document_(body), frame_(*document_) {
    document_->EnsureFrameSelection().SetSelection(document_.Selection(),
                                                   SelectionFocus::kDoNotSet);
    sample_ = bindings::MakeGarbageCollected<SampleCommand>(*document_);
  }
  EditedDocument(const EditedDocument&) = delete;
  EditedDocument& operator=(const EditedDocument&) = delete;
  ~EditedDocument() = default;

  Document& operator*() const { return *document_; }
  Document* operator->() const { return &*document_; }
  SampleCommand& Sample() const { return *sample_; }
  EditingState& State() { return state_; }

  Element& ById(std::u16string_view id) const { return document_.ById(id); }
  Node& ChildOf(std::u16string_view id) const { return document_.ChildOf(id); }
  Text& TextOf(std::u16string_view id) const {
    return static_cast<Text&>(document_.ChildOf(id));
  }
  const Position& Caret() const { return document_.Focus(); }
  std::u16string Body() const { return document_->Body()->InnerHTML(); }
  std::u16string Host() const { return ById(u"host").InnerHTML(); }
  // The markup of the body with the document's selection.
  std::string Selected() const {
    return document_.Markup(
        document_->EnsureFrameSelection().GetSelectionInDomTree());
  }

  // Types `text` as an edit of its own.
  SampleCommand& Type(const std::u16string& text) const {
    SampleCommand& command =
        *bindings::MakeGarbageCollected<SampleCommand>(*document_, text);
    EXPECT_TRUE(command.Apply());
    return command;
  }

 private:
  const EditingDocument document_;
  const TestFrame frame_;
  SampleCommand* sample_ = nullptr;
  EditingState state_;
};

TEST(CompositeEditCommandTest, InsertNodeBefore) {
  EditedDocument document(u"<div id=host contenteditable><b id=b></b></div>");
  document.Sample().InsertNodeBefore(*document->CreateTextNode(u"foo"),
                                     document.ById(u"b"), document.State());
  EXPECT_FALSE(document.State().IsAborted());
  EXPECT_EQ(document.Host(), u"foo<b id=\"b\"></b>");
}

TEST(CompositeEditCommandTest, InsertNodeBeforeInUneditable) {
  EditedDocument document(u"<div><b id=b></b></div>");
  document.Sample().InsertNodeBefore(*document->CreateTextNode(u"foo"),
                                     document.ById(u"b"), document.State());
  EXPECT_TRUE(document.State().IsAborted());
}

TEST(CompositeEditCommandTest, InsertNodeBeforeDisconnectedNode) {
  EditedDocument document(u"<div id=div><b id=b></b></div>");
  Element& div = document.ById(u"div");
  Element& b = document.ById(u"b");
  document->Body()->ParserRemoveChild(div);
  document.Sample().InsertNodeBefore(*document->CreateTextNode(u"foo"), b,
                                     document.State());
  EXPECT_FALSE(document.State().IsAborted());
  // The command does nothing for a disconnected node.
  EXPECT_EQ(div.InnerHTML(), u"<b id=\"b\"></b>");
}

TEST(CompositeEditCommandTest, InsertNodeBeforeWithDirtyLayoutTree) {
  EditedDocument document(u"<div id=host><b id=b></b></div>");
  document.ById(u"host").SetAttributeWithoutValidation(u"contenteditable",
                                                       u"true");
  document.Sample().InsertNodeBefore(*document->CreateTextNode(u"foo"),
                                     document.ById(u"b"), document.State());
  EXPECT_FALSE(document.State().IsAborted());
  EXPECT_EQ(document.Host(), u"foo<b id=\"b\"></b>");
}

TEST(CompositeEditCommandTest, InsertNodeOnDisconnectedParent) {
  EditedDocument document(u"<p id=p><b id=b></b></p>");
  Element& p = document.ById(u"p");
  Element& b = document.ById(u"b");
  document->Body()->ParserRemoveChild(p);
  document.Sample().InsertNodeBefore(b, p, document.State());
  EXPECT_TRUE(document.State().IsAborted());

  EditingState state_after;
  document.Sample().InsertNodeAfter(b, p, state_after);
  EXPECT_TRUE(state_after.IsAborted());
}

// The markup of the host with a `<br>` at the caret of `body`.
std::u16string WithLineBreak(std::u16string_view body) {
  EditedDocument document(body);
  document.Sample().InsertBlockPlaceholder(document.Caret(), document.State());
  EXPECT_FALSE(document.State().IsAborted());
  return document.Host();
}

TEST(CompositeEditCommandTest, InsertNodeAt) {
  EXPECT_EQ(WithLineBreak(u"<div id=host contenteditable>ab|cd</div>"),
            u"ab<br>cd");
  EXPECT_EQ(WithLineBreak(u"<div id=host contenteditable>|abcd</div>"),
            u"<br>abcd");
  EXPECT_EQ(WithLineBreak(u"<div id=host contenteditable>abcd|</div>"),
            u"abcd<br>");
  EXPECT_EQ(WithLineBreak(u"<div id=host contenteditable><!--|--></div>"),
            u"<br>");
  EXPECT_EQ(WithLineBreak(
                u"<div id=host contenteditable><b>a</b><!--|--><b>b</b></div>"),
            u"<b>a</b><br><b>b</b>");
}

TEST(CompositeEditCommandTest, RemoveNodePreservingChildren) {
  EditedDocument document(
      u"<div id=host contenteditable>a<b id=b>b<i>c</i></b>d</div>");
  document.Sample().RemoveNodePreservingChildren(document.ById(u"b"),
                                                 document.State());
  EXPECT_FALSE(document.State().IsAborted());
  EXPECT_EQ(document.Host(), u"ab<i>c</i>d");
}

TEST(CompositeEditCommandTest, RemoveNodeAndPruneAncestors) {
  EditedDocument document(
      u"<div id=host contenteditable>x<p><b id=b>a</b></p></div>");
  document.Sample().RemoveNodeAndPruneAncestors(document.ChildOf(u"b"),
                                                document.State());
  EXPECT_FALSE(document.State().IsAborted());
  EXPECT_EQ(document.Host(), u"x");
}

TEST(CompositeEditCommandTest, RemoveNodeAndPruneAncestorsUpToOne) {
  EditedDocument document(
      u"<div id=host contenteditable>x<p id=p><b id=b>a</b></p></div>");
  document.Sample().RemoveNodeAndPruneAncestors(
      document.ChildOf(u"b"), document.State(), &document.ById(u"p"));
  EXPECT_FALSE(document.State().IsAborted());
  EXPECT_EQ(document.Host(), u"x<p id=\"p\"></p>");
}

// An editing host stays, and so does what shows more.
TEST(CompositeEditCommandTest, PruneKeepsWhatShows) {
  EditedDocument document(
      u"<div id=host contenteditable><p>x<b id=b>a</b></p></div>");
  document.Sample().RemoveNodeAndPruneAncestors(document.ChildOf(u"b"),
                                                document.State());
  EXPECT_EQ(document.Host(), u"<p>x</p>");
  document.Sample().RemoveNodeAndPruneAncestors(
      *document.ChildOf(u"host").FirstChild(), document.State());
  EXPECT_FALSE(document.State().IsAborted());
  EXPECT_EQ(document.Host(), u"");
}

TEST(CompositeEditCommandTest, RemoveChildren) {
  EditedDocument document(
      u"<div id=host contenteditable>a<b>b</b>c<i>d</i></div>");
  Element& host = document.ById(u"host");
  document.Sample().RemoveChildrenInRange(host, 1, 3, document.State());
  EXPECT_EQ(document.Host(), u"a<i>d</i>");
  document.Sample().RemoveAllChildrenIfPossible(host, document.State());
  EXPECT_FALSE(document.State().IsAborted());
  EXPECT_EQ(document.Host(), u"");
}

TEST(CompositeEditCommandTest, IsRemovableBlock) {
  const EditedDocument document(
      u"<div contenteditable><div id=one></div></div>"
      u"<section><div></div></section><section><div></div>a</section>"
      u"<section><p></p></section>");
  EXPECT_FALSE(SampleCommand::IsRemovableBlock(document.ById(u"one")));
  const Node* section = NodeTraversal::ChildAt(*document->Body(), 1);
  EXPECT_TRUE(SampleCommand::IsRemovableBlock(*section->FirstChild()));
  section = section->NextSibling();
  EXPECT_FALSE(SampleCommand::IsRemovableBlock(*section->FirstChild()));
  section = section->NextSibling();
  EXPECT_FALSE(SampleCommand::IsRemovableBlock(*section->FirstChild()));
}

TEST(CompositeEditCommandTest, MoveRemainingSiblingsToNewParent) {
  EditedDocument document(
      u"<div contenteditable><p id=from>a<b id=b>b</b>c</p>"
      u"<p id=to>d</p></div>");
  document.Sample().MoveRemainingSiblingsToNewParent(
      &document.ById(u"b"), nullptr, document.ById(u"to"), document.State());
  EXPECT_FALSE(document.State().IsAborted());
  EXPECT_EQ(document.ById(u"from").InnerHTML(), u"a");
  EXPECT_EQ(document.ById(u"to").InnerHTML(), u"d<b id=\"b\">b</b>c");
}

// The second element comes beside the first one for it.
TEST(CompositeEditCommandTest, MergeIdenticalElements) {
  EditedDocument document(
      u"<div id=host contenteditable><b>a</b>x<b>b</b></div>");
  Element& host = document.ById(u"host");
  document.Sample().MergeIdenticalElements(
      static_cast<Element&>(*host.FirstChild()),
      static_cast<Element&>(*host.LastChild()), document.State());
  EXPECT_FALSE(document.State().IsAborted());
  EXPECT_EQ(document.Host(), u"<b>ab</b>x");
}

TEST(CompositeEditCommandTest, SplitTreeToNode) {
  EditedDocument document(
      u"<div id=host contenteditable><p>a<b>b<i id=i>c</i></b></p></div>");
  Element& host = document.ById(u"host");
  const Node& last =
      document.Sample().SplitTreeToNode(document.ById(u"i"), host);
  EXPECT_EQ(document.Host(),
            u"<p>a<b>b</b></p><p><b><i id=\"i\">c</i></b></p>");
  EXPECT_EQ(&last, host.LastChild());
}

TEST(CompositeEditCommandTest, SplitTextNodeContainingElement) {
  const EditedDocument in_inline(
      u"<div id=host contenteditable><b id=b>abcd</b></div>");
  in_inline.Sample().SplitTextNodeContainingElement(in_inline.TextOf(u"b"), 2);
  EXPECT_EQ(in_inline.Host(), u"<b id=\"b\">ab</b><b>cd</b>");

  const EditedDocument in_block(
      u"<div id=host contenteditable><p id=p>abcd</p></div>");
  in_block.Sample().SplitTextNodeContainingElement(in_block.TextOf(u"p"), 2);
  EXPECT_EQ(in_block.Host(), u"<p id=\"p\"><span>ab</span><span>cd</span></p>");
}

TEST(CompositeEditCommandTest, PositionOutsideTabSpan) {
  const EditedDocument document(
      u"<div id=host contenteditable>a"
      u"<span id=tabs style='white-space:pre'>\t\t</span>b</div>");
  const Element& host = document.ById(u"host");
  Text& tabs = document.TextOf(u"tabs");
  SampleCommand& sample = document.Sample();
  EXPECT_EQ(sample.PositionOutsideTabSpan(Position(tabs, 0)),
            Position(host, 1));
  EXPECT_EQ(sample.PositionOutsideTabSpan(Position(tabs, 2)),
            Position(host, 2));
  EXPECT_EQ(sample.PositionOutsideTabSpan(Position(host, 0)),
            Position(host, 0));
  // One between two tabs splits the span.
  EXPECT_EQ(sample.PositionOutsideTabSpan(Position(tabs, 1)),
            Position(host, 2));
  EXPECT_EQ(document.Host(),
            u"a<span id=\"tabs\" style=\"white-space:pre\">\t</span>"
            u"<span style=\"white-space:pre\">\t</span>b");
}

TEST(CompositeEditCommandTest, InsertNodeAtTabSpanPosition) {
  EditedDocument document(
      u"<div id=host contenteditable>"
      u"<span id=tabs style='white-space:pre'>\t</span></div>");
  document.Sample().InsertNodeAtTabSpanPosition(
      *document->CreateTextNode(u"a"), Position(document.TextOf(u"tabs"), 1),
      document.State());
  EXPECT_FALSE(document.State().IsAborted());
  EXPECT_EQ(document.Host(),
            u"<span id=\"tabs\" style=\"white-space:pre\">\t</span>a");
}

// The markup of the host once the white space around the caret is rebalanced.
std::u16string Rebalanced(std::u16string_view body) {
  const EditedDocument document(body);
  document.Sample().RebalanceWhitespaceAt(document.Caret());
  return document.Host();
}

TEST(CompositeEditCommandTest, RebalanceWhitespace) {
  EXPECT_EQ(Rebalanced(u"<div id=host contenteditable>a |b</div>"), u"a b");
  EXPECT_EQ(Rebalanced(u"<div id=host contenteditable>a |  b</div>"),
            u"a&nbsp; &nbsp;b");
  // At an end of the text it would not show.
  EXPECT_EQ(Rebalanced(u"<div id=host contenteditable>ab |</div>"),
            u"ab&nbsp;");
  EXPECT_EQ(Rebalanced(u"<div id=host contenteditable> |ab</div>"),
            u"&nbsp;ab");
  // No white space is beside the caret.
  EXPECT_EQ(Rebalanced(u"<div id=host contenteditable>a|b </div>"), u"ab ");
}

TEST(CompositeEditCommandTest, RebalanceWhitespaceBeforeText) {
  const EditedDocument document(u"<div id=host contenteditable>ab </div>");
  Element& host = document.ById(u"host");
  host.ParserAppendChild(document->CreateTextNode(u"c"));
  document.Sample().RebalanceWhitespaceAt(
      Position(document.TextOf(u"host"), 3));
  EXPECT_EQ(document.Host(), u"ab c");
}

TEST(CompositeEditCommandTest, NoRebalanceOfWhatKeepsWhitespace) {
  EXPECT_EQ(Rebalanced(u"<div id=host contenteditable style='white-space:pre'>"
                       u"a |  b</div>"),
            u"a   b");
  EXPECT_EQ(
      Rebalanced(u"<div id=host contenteditable=plaintext-only>a |  b</div>"),
      u"a   b");
}

TEST(CompositeEditCommandTest, DeleteInsignificantText) {
  const EditedDocument document(
      u"<div id=host contenteditable>a   b <b id=b> </b>c</div>");
  Text& text = document.TextOf(u"host");
  document.Sample().DeleteInsignificantText(text, 0, 6);
  EXPECT_EQ(document.Host(), u"a b <b id=\"b\"> </b>c");
  // Nothing of this one shows.
  document.Sample().DeleteInsignificantText(document.TextOf(u"b"), 0, 1);
  EXPECT_EQ(document.Host(), u"a b <b id=\"b\"></b>c");
}

TEST(CompositeEditCommandTest, DeleteInsignificantTextDownstream) {
  const EditedDocument document(
      u"<div id=host contenteditable>a|   b   c</div>");
  document.Sample().DeleteInsignificantTextDownstream(document.Caret());
  EXPECT_EQ(document.Host(), u"a b   c");
}

TEST(CompositeEditCommandTest, AddBlockPlaceholderIfNeeded) {
  EditedDocument document(
      u"<div id=host contenteditable><p id=empty></p><p id=full>a</p></div>");
  SampleCommand& sample = document.Sample();
  EXPECT_TRUE(sample.AddBlockPlaceholderIfNeeded(&document.ById(u"empty"),
                                                 document.State()));
  EXPECT_FALSE(sample.AddBlockPlaceholderIfNeeded(&document.ById(u"full"),
                                                  document.State()));
  EXPECT_FALSE(document.State().IsAborted());
  EXPECT_EQ(document.Host(), u"<p id=\"empty\"><br></p><p id=\"full\">a</p>");
}

TEST(CompositeEditCommandTest, RemovePlaceholder) {
  const EditedDocument document(
      u"<div id=host contenteditable>a<br id=br></div>");
  document.Sample().RemovePlaceholderAt(
      Position::BeforeNode(document.ById(u"br")));
  EXPECT_EQ(document.Host(), u"a");

  const EditedDocument pre(u"<pre id=host contenteditable>a|\nb</pre>");
  pre.Sample().RemovePlaceholderAt(pre.Caret());
  EXPECT_EQ(pre.Host(), u"ab");
}

TEST(CompositeEditCommandTest, ReplaceSelectedTextInNode) {
  const EditedDocument document(
      u"<div id=host contenteditable>a^bc|d<b>e</b></div>");
  EXPECT_EQ(document.Sample().ReplaceSelectedTextInNode(u"xyz"),
            Position(document.TextOf(u"host"), 4));
  EXPECT_EQ(document.Host(), u"axyzd<b>e</b>");

  const EditedDocument across(
      u"<div id=host contenteditable>a^b<b>c|d</b></div>");
  EXPECT_TRUE(across.Sample().ReplaceSelectedTextInNode(u"xyz").IsNull());
  EXPECT_EQ(across.Host(), u"ab<b>cd</b>");
}

// Edits, and what the editor keeps of them.

TEST(CompositeEditCommandTest, MoveParagraphWithBr) {
  EditedDocument document(
      u"<ol><li id=li><span><br id=br1></span></li></ol><br id=br2>");
  const Element& li = document.ById(u"li");
  Element& br1 = document.ById(u"br1");
  br1.ParserAppendChild(Text::Create(*document, u"x"));
  document->UpdateStyleAndLayout();

  // The start precedes the end, but when using MostFor/BackwardCaretPosition
  // to constrain the range, the resulting end would precede the start.
  const Position start =
      CreateVisiblePosition(Position::FirstPositionInNode(li)).GetPosition();
  const Position end =
      CreateVisiblePosition(Position::LastPositionInNode(li)).GetPosition();
  const Position destination =
      CreateVisiblePosition(Position::BeforeNode(document.ById(u"br2")))
          .GetPosition();
  EXPECT_TRUE(start == Position::BeforeNode(br1));
  EXPECT_TRUE(end == Position(&br1, 0u));
  EXPECT_TRUE(ComparePositions(start, end) < 0);
  EXPECT_TRUE(ComparePositions(MostForwardCaretPosition(start),
                               MostBackwardCaretPosition(end)) > 0);

  // Should not crash
  document.Sample().MoveParagraph(start, end, destination, document.State());
  EXPECT_FALSE(document.State().IsAborted());
  EXPECT_EQ(document.Body(),
            u"<ol><li id=\"li\"><span><br id=\"br1\"></span></li></ol>"
            u"<br id=\"br2\">");
}

TEST(CompositeEditCommandTest, MoveParagraphWithInlineBlocks) {
  EditedDocument document(
      u"<style>span {display: inline-block; width: 0; height: 10px}</style>"
      u"<div id=div><span id=a></span><span id=b></span>&#x20;</div>"
      u"<br id=br>");
  document->UpdateStyleAndLayout();
  const std::u16string before = document.Body();
  const Element& div = document.ById(u"div");
  const Position start =
      CreateVisiblePosition(Position::FirstPositionInNode(div)).GetPosition();
  const Position end =
      CreateVisiblePosition(Position::LastPositionInNode(div)).GetPosition();
  EXPECT_TRUE(start == Position::BeforeNode(document.ById(u"a")));
  EXPECT_TRUE(end == Position::BeforeNode(document.ById(u"b")));

  // Should not crash
  document.Sample().MoveParagraph(
      start, end,
      CreateVisiblePosition(Position::BeforeNode(document.ById(u"br")))
          .GetPosition(),
      document.State());
  EXPECT_FALSE(document.State().IsAborted());
  EXPECT_EQ(document.Body(), before);
}

// http://crbug.com/1310613
TEST(CompositeEditCommandTest, MoveParagraphWithTableAndCaption) {
  EditedDocument document(
      u"<style>table { writing-mode: vertical-lr; }"
      u"caption { appearance: radio; }</style>"
      u"<table><caption id=host><div><br id=br></div><input id=input></caption>"
      u"</table>");
  document->SetDesignMode(u"on");
  document->UpdateStyleAndLayout();
  const Element& input = document.ById(u"input");
  const Position start =
      CreateVisiblePosition(Position::FirstPositionInNode(input)).GetPosition();
  const Position end =
      CreateVisiblePosition(Position::AfterNode(input)).GetPosition();
  EXPECT_TRUE(start == Position::BeforeNode(input));
  EXPECT_TRUE(end == Position::AfterNode(input));

  // Should not crash.
  document.Sample().MoveParagraph(
      start, end,
      CreateVisiblePosition(Position::BeforeNode(document.ById(u"br")))
          .GetPosition(),
      document.State());
  EXPECT_FALSE(document.State().IsAborted());
  EXPECT_EQ(document.Host(), u"<div><input id=\"input\"></div>");
}

TEST(EditorTest, UndoAndRedo) {
  const EditedDocument document(
      u"<div id=host contenteditable>One|</div>"
      u"<div id=other contenteditable>Two</div>");
  Editor& editor = document->EnsureEditor();
  EXPECT_FALSE(editor.CanUndo());
  editor.Undo();
  editor.Redo();

  SampleCommand& command = document.Type(u"ABC");
  EXPECT_EQ(document.Selected(), "<div>OneABC|</div><div>Two</div>");
  EXPECT_EQ(document->FocusedElement(), &document.ById(u"host"));
  EXPECT_EQ(editor.LastEditCommand(), &command);
  EXPECT_TRUE(editor.CanUndo());
  EXPECT_FALSE(editor.CanRedo());

  editor.Undo();
  EXPECT_EQ(document.Selected(), "<div>One|</div><div>Two</div>");
  EXPECT_FALSE(editor.LastEditCommand());
  EXPECT_FALSE(editor.CanUndo());
  EXPECT_TRUE(editor.CanRedo());

  editor.Redo();
  EXPECT_EQ(document.Selected(), "<div>OneABC|</div><div>Two</div>");
  EXPECT_FALSE(editor.LastEditCommand());
  EXPECT_TRUE(editor.CanUndo());
  EXPECT_FALSE(editor.CanRedo());
}

TEST(EditorTest, StepsGoBackOneByOne) {
  const EditedDocument document(u"<div id=host contenteditable>a|</div>");
  Editor& editor = document->EnsureEditor();
  document.Type(u"b");
  document.Type(u"c");
  EXPECT_EQ(document.Host(), u"abc");
  editor.Undo();
  EXPECT_EQ(document.Host(), u"ab");
  editor.Undo();
  EXPECT_EQ(document.Host(), u"a");
  editor.Redo();
  EXPECT_EQ(document.Host(), u"ab");
  editor.Redo();
  EXPECT_EQ(document.Host(), u"abc");
}

TEST(EditorTest, AnEditLeavesNothingToRedo) {
  const EditedDocument document(u"<div id=host contenteditable>a|</div>");
  Editor& editor = document->EnsureEditor();
  document.Type(u"b");
  editor.Undo();
  document.Type(u"c");
  EXPECT_EQ(document.Host(), u"ac");
  EXPECT_FALSE(editor.CanRedo());
  editor.Undo();
  EXPECT_EQ(document.Host(), u"a");
}

TEST(EditorTest, StepsGoWithTheirHost) {
  const EditedDocument document(
      u"<div id=host contenteditable>a|</div><p id=other "
      u"contenteditable>b</p>");
  Editor& editor = document->EnsureEditor();
  document.Type(u"b");
  Element& host = document.ById(u"host");
  EXPECT_TRUE(host.HasUndoStack());
  document->Body()->ParserRemoveChild(document.ById(u"other"));
  EXPECT_TRUE(editor.CanUndo());
  EXPECT_TRUE(editor.LastEditCommand());
  document->Body()->ParserRemoveChild(host);
  EXPECT_FALSE(editor.CanUndo());
  EXPECT_FALSE(host.HasUndoStack());
  // Text typed once it is back is an edit of its own.
  EXPECT_FALSE(editor.LastEditCommand());
}

TEST(EditorTest, StepsStayInDesignMode) {
  const EditingDocument document(u"<p>a|</p>");
  const TestFrame frame(*document);
  document->SetDesignMode(u"on");
  document->EnsureFrameSelection().SetSelection(document.Selection(),
                                                SelectionFocus::kDoNotSet);
  EXPECT_TRUE(
      bindings::MakeGarbageCollected<SampleCommand>(*document, u"b")->Apply());
  HTMLElement& body = *document->Body();
  EXPECT_EQ(body.InnerHTML(), u"<p>ab</p>");
  EXPECT_TRUE(body.HasUndoStack());
  document->DocumentElement()->ParserRemoveChild(body);
  EXPECT_TRUE(document->EnsureEditor().CanUndo());
  EXPECT_FALSE(document->EnsureEditor().LastEditCommand());
}

TEST(EditorTest, AbortedCommand) {
  // Nothing is selected.
  const EditedDocument document(u"<div id=host contenteditable>a</div>");
  EXPECT_FALSE(
      bindings::MakeGarbageCollected<SampleCommand>(*document, u"b")->Apply());
  EXPECT_EQ(document.Host(), u"a");
}

// A place after a node is none once the node has left its parent.
TEST(SelectionForUndoStepTest, EndThatLeft) {
  const EditedDocument document(
      u"<div id=host contenteditable>a<br id=br></div>");
  Element& line_break = document.ById(u"br");
  const SelectionForUndoStep selection(SelectionInDomTree{
      Position(document.ChildOf(u"host"), 0), Position::AfterNode(line_break)});
  EXPECT_TRUE(selection.IsValidFor(*document));
  EXPECT_FALSE(selection.AsSelection().IsNone());
  document.ById(u"host").ParserRemoveChild(line_break);
  EXPECT_FALSE(selection.IsValidFor(*document));
  EXPECT_TRUE(selection.AsSelection().IsNone());
  EXPECT_FALSE(selection.IsNone());

  EXPECT_TRUE(SelectionForUndoStep().IsValidFor(*document));
  EXPECT_TRUE(SelectionForUndoStep().AsSelection().IsNone());
}

// A command that keeps a place after a node may remove the node, as deleting an
// image does, and asks later whether the place is still in the document.
TEST(StoredPositionTest, NodeThatLeft) {
  const EditedDocument document(
      u"<div id=host contenteditable>a<br id=br></div>");
  Element& line_break = document.ById(u"br");
  const StoredPosition stored(Position::AfterNode(line_break));
  EXPECT_TRUE(stored.ToPosition() == Position::AfterNode(line_break));
  document.ById(u"host").ParserRemoveChild(line_break);
  EXPECT_FALSE(stored.IsConnected());
  EXPECT_FALSE(stored.ToPosition().IsConnected());
  EXPECT_TRUE(stored.ToPosition().IsAfterAnchor());
  EXPECT_TRUE(stored.ToPosition().AnchorNode() == &line_break);
}

TEST(EditingCommandsUtilitiesTest, LineBreakExistsAtPosition) {
  const EditingDocument document(
      u"<p id=p>a\nb<br id=br></p><pre id=pre>a\nb</pre>");
  EXPECT_FALSE(LineBreakExistsAtPosition(Position()));
  EXPECT_TRUE(
      LineBreakExistsAtPosition(Position::BeforeNode(document.ById(u"br"))));
  EXPECT_FALSE(LineBreakExistsAtPosition(Position(document.ChildOf(u"p"), 1)));
  const Node& text = document.ChildOf(u"pre");
  EXPECT_FALSE(LineBreakExistsAtPosition(Position(text, 0)));
  EXPECT_TRUE(LineBreakExistsAtPosition(Position(text, 1)));
  EXPECT_FALSE(LineBreakExistsAtPosition(Position(text, 3)));
}

}  // namespace

}  // namespace mitto
