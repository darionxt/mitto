// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The ends of the line that a caret is on. The lines break wherever they can,
// so no font matters.
//
// Upstream: third_party/blink/renderer/core/editing/visible_units_line_test.cc

#include <stdint.h>

#include <string>
#include <string_view>

#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/position_units.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/visible_position.h"
#include "mitto/test/dom/editing_document.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

constexpr auto kUpstream = TextAffinity::kUpstream;
constexpr auto kDownstream = TextAffinity::kDownstream;

using LineFunction =
    PositionInFlatTreeWithAffinity (*)(const PositionInFlatTreeWithAffinity&);

PositionInFlatTreeWithAffinity FlatPosition(
    const Node& node,
    uint32_t offset,
    TextAffinity affinity = kDownstream) {
  return PositionInFlatTreeWithAffinity(PositionInFlatTree(node, offset),
                                        affinity);
}

// Where a caret stands that `function` moves from `position`.
std::string Go(LineFunction function,
               const PositionInFlatTreeWithAffinity& position) {
  return Dump(CreateVisiblePosition(function(CreateVisiblePosition(position)))
                  .GetPosition());
}

// The markup of `body` with the caret where `function` puts it.
std::string Go(LineFunction function, std::u16string_view body) {
  const EditingDocument document(body);
  return document.Markup(
      CreateVisiblePosition(function(CreateVisiblePosition(
                                ToPositionInFlatTree(document.Focus()))))
          .GetPosition());
}

// 5555522
// 666666
// 117777777
// 3334444
constexpr std::u16string_view kShadow =
    u"<span id=host><template shadowrootmode=open><div><u id=five>55555</u>"
    u"<slot name=two></slot><br><u id=six>666666</u><br><slot name=one></slot>"
    u"<u id=seven>7777777</u></div></template><b slot=one id=one>11</b>"
    u"<b slot=two id=two>22</b></span><i id=three>333</i><i id=four>4444</i>"
    u"<br>";

TEST(PositionUnitsLineTest, Shadow) {
  const EditingDocument document(kShadow);
  const Node& one = document.ChildOf(u"one");
  const Node& two = document.ChildOf(u"two");
  const Node& three = document.ChildOf(u"three");
  const Node& four = document.ChildOf(u"four");
  const Node& five = *document.ById(u"host", u"five").FirstChild();
  const Node& six = *document.ById(u"host", u"six").FirstChild();
  const Node& seven = *document.ById(u"host", u"seven").FirstChild();
  const auto expect_line_from = [](const Node& node, const Node& first,
                                   const Node& last, uint32_t length) {
    const std::string start = Dump(PositionInFlatTree(first, 0));
    const std::string end = Dump(PositionInFlatTree(last, length));
    for (const uint32_t offset : {0u, 1u}) {
      const PositionInFlatTreeWithAffinity position =
          FlatPosition(node, offset);
      EXPECT_EQ(Go(StartOfLine, position), start);
      EXPECT_EQ(Go(LogicalStartOfLine, position), start);
      EXPECT_EQ(Go(LogicalEndOfLine, position), end);
    }
  };
  expect_line_from(one, one, seven, 7);
  expect_line_from(two, five, two, 2);
  expect_line_from(three, three, four, 4);
  expect_line_from(four, three, four, 4);
  expect_line_from(five, five, two, 2);
  expect_line_from(six, six, six, 6);
  expect_line_from(seven, one, seven, 7);

  const auto in_same_line = [](const Node& first, const Node& second) {
    return InSameLine(FlatPosition(first, 0), FlatPosition(second, 0));
  };
  EXPECT_TRUE(in_same_line(one, one));
  EXPECT_FALSE(in_same_line(one, two));
  EXPECT_TRUE(in_same_line(one, seven));
  EXPECT_TRUE(in_same_line(two, five));
  EXPECT_FALSE(in_same_line(two, six));
  EXPECT_TRUE(in_same_line(three, four));
  EXPECT_FALSE(in_same_line(four, seven));
}

TEST(PositionUnitsLineTest, LogicalEndOfLineWithSoftLineWrap) {
  static constexpr std::u16string_view kStyle =
      u"<style>div {width: 0; overflow-wrap: normal !important}</style>";
  const auto end_of_line = [](const std::u16string& body) {
    return Go(LogicalEndOfLine, std::u16string(kStyle) + body);
  };
  EXPECT_EQ(end_of_line(u"<div>|abc def ghi</div>"), "<div>abc| def ghi</div>");
  EXPECT_EQ(end_of_line(u"<div>ab|c def ghi</div>"), "<div>abc| def ghi</div>");
  EXPECT_EQ(end_of_line(u"<div>abc| def ghi</div>"), "<div>abc| def ghi</div>");
  EXPECT_EQ(end_of_line(u"<div>abc |def ghi</div>"), "<div>abc def| ghi</div>");

  // On content editable, caret is after a space.
  EXPECT_EQ(end_of_line(u"<div contenteditable>|abc def ghi</div>"),
            "<div>abc |def ghi</div>");
  EXPECT_EQ(end_of_line(u"<div contenteditable>ab|c def ghi</div>"),
            "<div>abc |def ghi</div>");
  EXPECT_EQ(end_of_line(u"<div contenteditable>abc| def ghi</div>"),
            "<div>abc |def ghi</div>");
  EXPECT_EQ(end_of_line(u"<div contenteditable>abc |def ghi</div>"),
            "<div>abc def |ghi</div>");
}

// At a line break the affinity says which line's.
TEST(PositionUnitsLineTest, SoftLineWrapWithinWord) {
  const EditingDocument document(
      u"<div id=t style='width: 0; word-break: break-all'>abc</div>");
  const Node& text = document.ChildOf(u"t");
  const auto offset_of = [&text](LineFunction function, TextAffinity affinity) {
    return function(FlatPosition(text, 1, affinity))
        .GetPosition()
        .ComputeOffsetInContainerNode();
  };
  EXPECT_EQ(offset_of(LogicalStartOfLine, kDownstream), 1u);
  EXPECT_EQ(offset_of(LogicalEndOfLine, kDownstream), 2u);
  EXPECT_EQ(offset_of(LogicalStartOfLine, kUpstream), 0u);
  EXPECT_EQ(offset_of(LogicalEndOfLine, kUpstream), 1u);
  EXPECT_EQ(LogicalEndOfLine(FlatPosition(text, 1)).Affinity(), kUpstream);
  EXPECT_FALSE(InSameLine(FlatPosition(text, 1, kUpstream),
                          FlatPosition(text, 1, kDownstream)));
  EXPECT_TRUE(
      InSameLine(FlatPosition(text, 0), FlatPosition(text, 1, kUpstream)));
}

TEST(PositionUnitsLineTest, WhiteSpacePre) {
  EXPECT_EQ(
      Go(LogicalEndOfLine, u"<pre><bdo dir=rtl>ABC| DEF\nGHI JKL</bdo></pre>"),
      "<pre><bdo>ABC DEF|\nGHI JKL</bdo></pre>");
  EXPECT_EQ(Go(LogicalStartOfLine,
               u"<pre dir=rtl><bdo dir=rtl>ABC DEF\nGHI| JKL</bdo></pre>"),
            "<pre><bdo>ABC DEF\n|GHI JKL</bdo></pre>");
}

TEST(PositionUnitsLineTest, StartOfLineBeforeEmptyLine) {
  EXPECT_EQ(Go(StartOfLine, u"<p>abc<br>|<br>xyz<br></p>"),
            "<p>abc<br>|<br>xyz<br></p>");
  EXPECT_EQ(Go(StartOfLine, u"<p dir=rtl>abc<br><br>|<br>xyz<br></p>"),
            "<p>abc<br><br>|<br>xyz<br></p>");
}

TEST(PositionUnitsLineTest, EditingHost) {
  // The line goes on past the host.
  EXPECT_EQ(Go(LogicalEndOfLine, u"ab<span contenteditable>c|d</span>ef"),
            "ab<span>cd|</span>ef");
  EXPECT_EQ(Go(LogicalStartOfLine, u"ab<span contenteditable>c|d</span>ef"),
            "ab<span>|cd</span>ef");
  // "Same line" is restricted by editability boundaries.
  const EditingDocument document(u"<span contenteditable>f^oo</span>b|ar");
  EXPECT_FALSE(InSameLine(PositionInFlatTreeWithAffinity(ToPositionInFlatTree(
                              document.Selection().anchor)),
                          PositionInFlatTreeWithAffinity(ToPositionInFlatTree(
                              document.Selection().focus))));
}

TEST(PositionUnitsLineTest, Wbr) {
  // The spans must be atomic inlines (inline-block, inline-flex, ...) so they
  // establish a nested inline formatting context. Two spans are needed: with a
  // single span, the end of the nested inner line coincides with the end of the
  // div's line.
  const EditingDocument document(
      u"<style>.code {display: inline-flex}</style>"
      u"<div id=leading contenteditable>"
      u"<wbr><span class=code contenteditable=false>1</span>"
      u"<span class=code contenteditable=false>2</span></div>"
      u"<div id=trailing contenteditable>"
      u"<span class=code contenteditable=false>1</span>"
      u"<span class=code contenteditable=false>2</span><wbr></div>");
  const Element& leading = document.ById(u"leading");
  EXPECT_EQ(Go(LogicalEndOfLine,
               PositionInFlatTreeWithAffinity(
                   PositionInFlatTree::BeforeNode(*leading.FirstChild()))),
            Dump(PositionInFlatTree::LastPositionInNode(leading)));
  const Element& trailing = document.ById(u"trailing");
  EXPECT_EQ(Go(LogicalStartOfLine,
               PositionInFlatTreeWithAffinity(
                   PositionInFlatTree::AfterNode(*trailing.LastChild()))),
            Dump(PositionInFlatTree::FirstPositionInNode(trailing)));
}

TEST(PositionUnitsLineTest, InSameLineSkippingEmptyEditableDiv) {
  const EditingDocument document(
      u"<p id=foo>foo</p><div contenteditable></div><p id=bar>bar</p>");
  const Node& foo = document.ChildOf(u"foo");
  const Node& bar = document.ChildOf(u"bar");
  EXPECT_TRUE(InSameLine(FlatPosition(foo, 3, kDownstream),
                         FlatPosition(foo, 3, kUpstream)));
  EXPECT_FALSE(InSameLine(FlatPosition(bar, 0), FlatPosition(foo, 3)));
  EXPECT_TRUE(InSameLine(FlatPosition(bar, 3, kDownstream),
                         FlatPosition(bar, 3, kUpstream)));
  EXPECT_FALSE(InSameLine(FlatPosition(foo, 0), FlatPosition(bar, 0)));
}

TEST(PositionUnitsLineTest, InSameLineWithInlineBlock) {
  const EditingDocument document(
      u"<span id=one>start</span>"
      u"<span id=two style='display: inline-block'>test</span>"
      u"<span id=three>end</span>");
  const PositionInFlatTreeWithAffinity position =
      FlatPosition(document.ChildOf(u"two"), 0, kUpstream);
  EXPECT_TRUE(InSameLine(position,
                         FlatPosition(document.ChildOf(u"one"), 0, kUpstream)));
  EXPECT_TRUE(InSameLine(
      position, FlatPosition(document.ChildOf(u"three"), 0, kUpstream)));
}

}  // namespace

}  // namespace mitto
