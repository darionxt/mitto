// Copyright 2015 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The selection that a page's user sees, and the steps to it: the order of
// positions, the tree scopes that hold them, and what keeps a selection in one
// scope. A document that no window shows has nothing editable, so what keeps
// one in an editing host is the Page tests'.
//
// Upstream: third_party/blink/renderer/core/editing/visible_selection_test.cc
// Upstream: third_party/blink/renderer/core/editing/selection_adjuster_test.cc
// Upstream: third_party/blink/renderer/core/editing/ephemeral_range_test.cc
// Upstream: third_party/blink/renderer/core/dom/tree_scope_test.cc

#include "mitto/dom/visible_selection.h"

#include <stdint.h>

#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "mitto/dom/compare_positions.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/selection_adjuster.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/tree_scope.h"
#include "mitto/test/dom/editing_document.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

// The ends of a range from one offset of `node` to another.
std::string OffsetsIn(const Node& node, uint32_t anchor, uint32_t focus) {
  return Dump(
      SelectionInDomTree{Position(node, anchor), Position(node, focus)});
}

// The visible selection of `selection`, as Dump() has one.
std::string Visible(const SelectionInDomTree& selection) {
  const VisibleSelection visible(selection);
  return Dump(SelectionInDomTree{visible.Anchor(), visible.Focus()});
}
std::string Visible(std::u16string_view body) {
  const EditingDocument document(body);
  return Visible(document.Selection());
}

std::string Visible(const SelectionInFlatTree& selection) {
  const VisibleSelectionInFlatTree visible(selection);
  return Dump(SelectionInFlatTree{visible.Anchor(), visible.Focus()});
}

// The selection in the flat tree from `anchor`'s start to `focus`'s end, once
// it crosses no editing boundary.
std::string InEditingBoundaries(const Node& anchor, const Node& focus) {
  return Dump(AdjustSelectionToAvoidCrossingEditingBoundaries(
      SelectionInFlatTree{PositionInFlatTree::FirstPositionInNode(anchor),
                          PositionInFlatTree::LastPositionInNode(focus)}));
}

std::string DumpRange(const EphemeralRange& range) {
  return base::StrCat(
      {Dump(range.StartPosition()), ", ", Dump(range.EndPosition())});
}

// A document's element that hosts a shadow tree with slots.
constexpr std::u16string_view kSlots =
    u"<p id=host><template shadowrootmode=open>"
    u"<a><span id=s4>44</span><slot name=two></slot><span id=s5>"
    u"<template shadowrootmode=open><span id=s7>77</span><slot></slot>"
    u"<span id=s8>88</span></template>55</span><slot name=one></slot>"
    u"<span id=s6>66</span></a></template>"
    u"00<b slot=one id=one>11</b><b slot=two id=two>22</b>33</p>";

TEST(SelectionInDomTreeTest, EquivalentPositions) {
  const EditingDocument document(u"<div id=first></div><div id=last></div>");
  const Position after_first = Position::AfterNode(document.ById(u"first"));
  const Position before_last = Position::BeforeNode(document.ById(u"last"));

  // Test ranges created with different but equivalent positions.
  EXPECT_FALSE(after_first == before_last);
  EXPECT_TRUE(after_first.IsEquivalent(before_last));

  const EphemeralRange range1(after_first, before_last);
  EXPECT_TRUE(range1.IsCollapsed());
  EXPECT_TRUE(range1.StartPosition() == after_first);
  EXPECT_TRUE(range1.EndPosition() == after_first);

  const EphemeralRange range2(before_last, after_first);
  EXPECT_TRUE(range2.IsCollapsed());
  EXPECT_TRUE(range2.StartPosition() == before_last);
  EXPECT_TRUE(range2.EndPosition() == before_last);
}

TEST(SelectionInDomTreeTest, Kinds) {
  const EditingDocument document(u"<p>a|b^c</p>");
  const SelectionInDomTree& selection = document.Selection();
  EXPECT_TRUE(selection.IsRange());
  EXPECT_FALSE(selection.IsAnchorFirst());
  EXPECT_TRUE(selection.ComputeStartPosition() == selection.focus);
  EXPECT_TRUE(selection.ComputeEndPosition() == selection.anchor);
  EXPECT_TRUE(selection.ComputeRange().StartPosition() == selection.focus);

  const SelectionInDomTree caret =
      SelectionInDomTree::Collapsed(selection.anchor);
  EXPECT_TRUE(caret.IsCaret());
  EXPECT_FALSE(caret.IsRange());
  EXPECT_TRUE(caret.IsAnchorFirst());
  EXPECT_TRUE(SelectionInDomTree::FromBaseAndExtent(selection.anchor,
                                                    Position()) == caret);
  EXPECT_TRUE(SelectionInDomTree::FromBaseAndExtent(Position(),
                                                    selection.anchor) == caret);

  // Two ways to name one point make a caret at the anchor's.
  const Position before = Position::BeforeNode(*selection.anchor.AnchorNode());
  EXPECT_FALSE(before == before.ToOffsetInAnchor());
  EXPECT_TRUE(SelectionInDomTree::FromBaseAndExtent(
                  before, before.ToOffsetInAnchor()) ==
              SelectionInDomTree::Collapsed(before));

  const SelectionInDomTree none =
      SelectionInDomTree::FromBaseAndExtent(Position(), Position());
  EXPECT_TRUE(none.IsNone());
  EXPECT_FALSE(none.IsCaret());
  EXPECT_FALSE(none.IsRange());
  EXPECT_TRUE(none == SelectionInDomTree());
}

TEST(ComparePositionsTest, InDomTree) {
  const EditingDocument document(
      u"<div id=a>x<b id=b>y</b>z</div><p id=p>w</p>");
  const Node& a = document.ById(u"a");
  const Node& b = document.ById(u"b");
  const Node& p = document.ById(u"p");
  const auto compare = [](const Position& first, const Position& second) {
    const int16_t order = ComparePositions(first, second);
    EXPECT_EQ(ComparePositions(second, first), -order);
    return order;
  };
  // In one node.
  EXPECT_EQ(compare(Position(a, 1), Position(a, 1)), 0);
  EXPECT_EQ(compare(Position(a, 1), Position(a, 2)), -1);
  // One node in the other: the second child is in between.
  EXPECT_EQ(compare(Position(a, 1), Position(b, 0)), -1);
  EXPECT_EQ(compare(Position(a, 2), Position(b, 1)), 1);
  EXPECT_EQ(compare(Position(a, 1), Position(*b.FirstChild(), 0)), -1);
  // Next to each other.
  EXPECT_EQ(compare(Position(b, 1), Position(p, 0)), -1);
  EXPECT_EQ(compare(Position(*a.LastChild(), 1), Position(b, 0)), 1);
  // Anchors of other kinds stand for such points.
  EXPECT_EQ(compare(Position::BeforeNode(b), Position(a, 1)), 0);
  EXPECT_EQ(compare(Position::AfterNode(b), Position(a, 1)), 1);

  bool disconnected = false;
  const EditingDocument other(u"<p id=p>");
  EXPECT_EQ(ComparePositionsInDomTree(a, 0, other.ById(u"p"), 0, &disconnected),
            0);
  EXPECT_TRUE(disconnected);
  EXPECT_EQ(ComparePositionsInDomTree(a, 0, p, 0, &disconnected), -1);
  EXPECT_FALSE(disconnected);
}

// What is in a shadow tree is at the start of its host, but past a point there.
TEST(ComparePositionsTest, AcrossShadowTrees) {
  const EditingDocument document(kSlots);
  const Node& host = document.ById(u"host");
  const Node& four = document.ById(u"host", u"s4");
  const Node& six = document.ById(u"host", u"s6");
  const Node& one = document.ById(u"one");
  EXPECT_EQ(ComparePositions(Position(four, 0), Position(host, 0)), 1);
  EXPECT_EQ(ComparePositions(Position(host, 0), Position(four, 0)), -1);
  EXPECT_EQ(ComparePositions(Position(six, 1), Position(host, 1)), -1);
  EXPECT_EQ(ComparePositions(Position(six, 1), Position(one, 0)), -1);
  EXPECT_EQ(ComparePositions(Position(one, 0), Position(six, 1)), 1);
  EXPECT_EQ(ComparePositions(Position(four, 1), Position(six, 0)), -1);
}

TEST(TreeScopeTest, CommonAncestors) {
  const EditingDocument document(
      u"<div id=y><template shadowrootmode=open>"
      u"<div id=in-y><template shadowrootmode=open><i id=i></i></template>"
      u"</div></template></div>"
      u"<div id=b><template shadowrootmode=open><i id=i></i></template></div>");
  Node& scope = *document;
  Element& in_y = document.ById(u"y", u"in-y");
  Node& root_y = TreeScopeOf(in_y);
  Node& root_b = TreeScopeOf(document.ById(u"b", u"i"));
  Node& root_a = *in_y.GetShadowRoot();
  EXPECT_TRUE(&root_y == document.ById(u"y").GetShadowRoot());
  EXPECT_TRUE(&TreeScopeOf(root_y) == &root_y);
  EXPECT_TRUE(&TreeScopeOf(document.ById(u"y")) == &scope);

  // Of one tree.
  EXPECT_TRUE(CommonAncestorTreeScope(scope, scope) == &scope);
  EXPECT_TRUE(CommonAncestorTreeScope(root_a, root_a) == &root_a);
  // Of a tree and one in it.
  EXPECT_TRUE(CommonAncestorTreeScope(scope, root_y) == &scope);
  EXPECT_TRUE(CommonAncestorTreeScope(root_y, scope) == &scope);
  EXPECT_TRUE(CommonAncestorTreeScope(root_a, root_y) == &root_y);
  // Of siblings, and at different depths.
  EXPECT_TRUE(CommonAncestorTreeScope(root_y, root_b) == &scope);
  EXPECT_TRUE(CommonAncestorTreeScope(root_a, root_b) == &scope);
  EXPECT_TRUE(CommonAncestorTreeScope(root_b, root_a) == &scope);
  // In different documents.
  const EditingDocument other(u"");
  EXPECT_TRUE(CommonAncestorTreeScope(scope, *other) == nullptr);

  Node* const i = root_a.FirstChild();
  EXPECT_TRUE(AncestorInTreeScope(root_a, i) == i);
  EXPECT_TRUE(AncestorInTreeScope(root_y, i) == &in_y);
  EXPECT_TRUE(AncestorInTreeScope(scope, i) == &document.ById(u"y"));
  EXPECT_TRUE(AncestorInTreeScope(root_b, i) == nullptr);
}

TEST(SelectionAdjusterTest, AdjustShadowToCollapsed) {
  const EditingDocument document(
      u"<span><template shadowrootmode=open>a|bc</template></span>^");
  const SelectionInDomTree result =
      AdjustSelectionToAvoidCrossingShadowBoundaries(document.Selection());
  EXPECT_EQ(Dump(result.anchor.ToOffsetInAnchor()), "BODY@offsetInAnchor[1]");
  EXPECT_EQ(Dump(result.focus.ToOffsetInAnchor()), "BODY@offsetInAnchor[1]");
}

TEST(SelectionAdjusterTest, ShadowRootAsRootBoundaryElement) {
  const EditingDocument document(
      u"<div id=host><template shadowrootmode=open>"
      u"<div id=foo>foo</div><div id=bar>bar</div></template></div>");
  const SelectionInDomTree selection{
      Position::FirstPositionInNode(document.ById(u"host", u"foo")),
      Position::LastPositionInNode(document.ById(u"host", u"bar"))};
  EXPECT_TRUE(AdjustSelectionToAvoidCrossingEditingBoundaries(selection) ==
              selection);
  EXPECT_TRUE(AdjustSelectionToAvoidCrossingShadowBoundaries(selection) ==
              selection);
}

TEST(SelectionAdjusterTest, ShadowRootAsRootBoundaryElementEditable) {
  const EditingDocument document(
      u"<div id=host><template shadowrootmode=open>"
      u"<i id=foo>foo</i><div id=bar contenteditable>bar</div></template>"
      u"</div>");
  const Element& foo = document.ById(u"host", u"foo");
  const Element& bar = document.ById(u"host", u"bar");
  EXPECT_EQ(Dump(AdjustSelectionToAvoidCrossingEditingBoundaries(
                     SelectionInDomTree{Position::FirstPositionInNode(foo),
                                        Position::LastPositionInNode(bar)})
                     .focus),
            "DIV id=\"bar\"@beforeAnchor");
  EXPECT_EQ(InEditingBoundaries(foo, bar),
            "I id=\"foo\"@offsetInAnchor[0], DIV id=\"bar\"@beforeAnchor");
}

// What the slots of an editing host's shadow tree take is of that host, and
// the shadow tree is not.
TEST(SelectionAdjusterTest, ShadowDistributedNodesWithEditingBoundary) {
  const EditingDocument document(
      u"<div contenteditable id=host><template shadowrootmode=open><div>"
      u"<div id=s1>111</div><slot name=foo></slot><div id=s2>222</div>"
      u"<slot name=bar></slot><div id=s3>333</div></div></template>"
      u"<div id=foo slot=foo>foo</div><div id=bar slot=bar>bar</div></div>");
  const Element& foo = document.ById(u"foo");
  const Element& s1 = document.ById(u"host", u"s1");
  EXPECT_EQ(InEditingBoundaries(s1, foo),
            "DIV id=\"s1\"@offsetInAnchor[0], SLOT@beforeAnchor");
  EXPECT_EQ(InEditingBoundaries(s1, document.ById(u"host", u"s2")),
            "DIV id=\"s1\"@offsetInAnchor[0], DIV id=\"s2\"@afterChildren");
  EXPECT_EQ(InEditingBoundaries(foo, document.ById(u"bar")),
            "DIV id=\"foo\"@offsetInAnchor[0], SLOT@afterChildren");
}

// With nothing that shows between its ends, a selection is a caret.
TEST(SelectionAdjusterTest, AdjustSelectionType) {
  const EditingDocument caret(u"<p>ab^<b><!--|--><i></i></b></p>");
  EXPECT_EQ(Dump(AdjustSelectionType(caret.Selection())),
            "#text \"ab\"@offsetInAnchor[2], #text \"ab\"@offsetInAnchor[2]");
  // The ends of others go as near to each other as they can.
  const EditingDocument range(u"<p>on ^<b>X</b>| of</p>");
  EXPECT_EQ(Dump(AdjustSelectionType(range.Selection())),
            "#text \"X\"@offsetInAnchor[0], #text \"X\"@offsetInAnchor[1]");
  const EditingDocument backward(u"<p>on |<b>X</b>^ of</p>");
  EXPECT_EQ(Dump(AdjustSelectionType(backward.Selection())),
            "#text \"X\"@offsetInAnchor[1], #text \"X\"@offsetInAnchor[0]");
}

TEST(VisibleSelectionTest, AnonymousPlaceholder) {
  const EditingDocument document(
      u"<style>img { display:block; width: 10px; height: 10px; }</style>"
      u"<div><img id=i><br id=b></div>");
  // Note: After:<img>, Before:<br>, DIV@1 are equivalent.
  EXPECT_EQ(
      Visible(SelectionInDomTree{Position::BeforeNode(document.ById(u"b")),
                                 Position::AfterNode(document.ById(u"i"))}),
      "BR id=\"b\"@beforeAnchor, BR id=\"b\"@beforeAnchor");
}

TEST(VisibleSelectionTest, Initialisation) {
  const VisibleSelection none;
  EXPECT_TRUE(none.IsNone());
  EXPECT_TRUE(FirstEphemeralRangeOf(none).IsNull());
  EXPECT_TRUE(none.ToNormalizedEphemeralRange().IsNull());
  EXPECT_TRUE(VisibleSelection(SelectionInDomTree()).IsNone());

  const EditingDocument document(u"|Lorem ipsum");
  const VisibleSelection caret(document.Selection());
  EXPECT_FALSE(caret.IsNone());
  EXPECT_TRUE(caret.IsCaret());
  EXPECT_FALSE(caret.IsRange());
  EXPECT_TRUE(caret.IsAnchorFirst());
  EXPECT_TRUE(caret.RootEditableElement() == nullptr);
  EXPECT_EQ(DumpRange(FirstEphemeralRangeOf(caret)),
            "#text \"Lorem ipsum\"@offsetInAnchor[0], "
            "#text \"Lorem ipsum\"@offsetInAnchor[0]");

  // Nothing in this document shows.
  const EditingDocument hidden(u"<p style='visibility: hidden'>a|b</p>");
  EXPECT_TRUE(VisibleSelection(hidden.Selection()).IsNone());
}

TEST(VisibleSelectionTest, FirstLetter) {
  const EditingDocument document(
      u"<style>p::first-letter { color: red; }</style>"
      u"<p id=a>abc def</p><p id=b>  abc def</p><p id=c>((a))bc def</p>");
  const Node& a = document.ChildOf(u"a");
  EXPECT_EQ(Visible({Position(a, 0), Position(a, 3)}), OffsetsIn(a, 0, 3));
  // VisibleSelection doesn't contain collapsed whitespaces
  const Node& b = document.ChildOf(u"b");
  EXPECT_EQ(Visible({Position(b, 0), Position(b, 5)}), OffsetsIn(b, 2, 5));
  // Select '(a)' of '((a))'
  const Node& c = document.ChildOf(u"c");
  EXPECT_EQ(Visible({Position(c, 1), Position(c, 4)}), OffsetsIn(c, 1, 4));
}

TEST(VisibleSelectionTest, FirstLetterTextTransform) {
  const EditingDocument document(
      u"<style>p::first-letter { text-transform: uppercase; }</style>"
      u"<p id=p>\u00DFbc def</p>");  // uppercase(U+00DF) = "SS"
  const Node& text = document.ChildOf(u"p");
  EXPECT_EQ(Visible({Position(text, 0), Position(text, 3)}),
            OffsetsIn(text, 0, 3));
}

// For http://crbug.com/695317
TEST(VisibleSelectionTest, SelectAllWithInputElement) {
  const EditingDocument document(u"<input>123");
  const Element& html_element = *document->DocumentElement();
  EXPECT_EQ(Visible({Position::FirstPositionInNode(html_element),
                     Position::LastPositionInNode(html_element)}),
            "INPUT@beforeAnchor, #text \"123\"@offsetInAnchor[3]");
}

TEST(VisibleSelectionTest, ShadowCrossing) {
  const EditingDocument document(kSlots);
  const Element& host = document.ById(u"host");
  const VisibleSelection selection(
      SelectionInDomTree{Position::FirstPositionInNode(document.ById(u"one")),
                         Position::LastPositionInNode(*host.GetShadowRoot())});
  EXPECT_EQ(Dump(selection.Start()), "P id=\"host\"@beforeAnchor");
  EXPECT_EQ(Dump(selection.End()), "#text \"11\"@offsetInAnchor[0]");
  EXPECT_FALSE(selection.IsAnchorFirst());

  // The flat tree has what the slots take in the order that it shows.
  EXPECT_EQ(Visible(SelectionInFlatTree{
                PositionInFlatTree::FirstPositionInNode(document.ById(u"one")),
                PositionInFlatTree::LastPositionInNode(host)}),
            "#text \"11\"@offsetInAnchor[0], #text \"66\"@offsetInAnchor[2]");
}

TEST(VisibleSelectionTest, ShadowNested) {
  const EditingDocument document(kSlots);
  const VisibleSelection selection(
      SelectionInDomTree{Position::FirstPositionInNode(document.ById(u"one")),
                         Position::LastPositionInNode(
                             *document.ById(u"host", u"s5").GetShadowRoot())});
  EXPECT_EQ(Dump(selection.Start()), "P id=\"host\"@beforeAnchor");
  EXPECT_EQ(Dump(selection.End()), "#text \"11\"@offsetInAnchor[0]");

  // Nothing is between "88" and "11" in the flat tree.
  const Node* const eight =
      document.ById(u"host", u"s5").GetShadowRoot()->LastChild();
  EXPECT_EQ(Visible(SelectionInFlatTree{
                PositionInFlatTree::FirstPositionInNode(document.ById(u"one")),
                PositionInFlatTree::AfterNode(*eight)}),
            "#text \"88\"@offsetInAnchor[2], #text \"88\"@offsetInAnchor[2]");
}

TEST(VisibleSelectionTest, Direction) {
  EXPECT_EQ(Visible(u"<p>a^b</p><p>c|d</p>"),
            "#text \"ab\"@offsetInAnchor[1], #text \"cd\"@offsetInAnchor[1]");
  EXPECT_EQ(Visible(u"<p>a|b</p><p>c^d</p>"),
            "#text \"cd\"@offsetInAnchor[1], #text \"ab\"@offsetInAnchor[1]");
}

TEST(VisibleSelectionTest, NormalizedRange) {
  // A caret goes to the character before it.
  const EditingDocument caret(u"<p>on <b>X</b>| of</p>");
  EXPECT_EQ(
      DumpRange(
          VisibleSelection(caret.Selection()).ToNormalizedEphemeralRange()),
      "#text \"X\"@offsetInAnchor[1], #text \"X\"@offsetInAnchor[1]");
  // A range goes to nothing but what it has.
  const EditingDocument range(u"<p>on ^<b>X</b>| of</p>");
  EXPECT_EQ(
      DumpRange(
          VisibleSelection(range.Selection()).ToNormalizedEphemeralRange()),
      "#text \"X\"@offsetInAnchor[0], #text \"X\"@offsetInAnchor[1]");
}

}  // namespace

}  // namespace mitto
