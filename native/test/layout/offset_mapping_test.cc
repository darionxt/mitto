// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The places of a text's characters in the text that its block lays out. The
// tests with a name that Blink has are Blink's. Here the white space that
// Chrome makes no box for has one, so that some cases are tests which Blink's
// leave out.
//
// Upstream: third_party/blink/renderer/core/layout/inline/offset_mapping_test.cc

#include "mitto/layout/inline/offset_mapping.h"

#include <stdint.h>

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/dom/element.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/node.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_text.h"
#include "mitto/style/computed_style.h"
#include "mitto/test/layout/box_tree_for_test.h"
#include "mitto/test/layout/inline_tree_for_test.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

// The characters of texts next to each other that collapse.
std::string Collapsing(const std::vector<std::u16string>& texts,
                       std::u16string_view white_space = u"normal") {
  std::u16string markup =
      base::StrCat({u"<div style='white-space: ", white_space, u"'>"});
  for (const std::u16string& text : texts) {
    base::StrAppend(&markup, {text, u"<!---->"});
  }
  markup += u"</div>";
  return InlineTreeForTest(markup).CollapsedOffsets();
}

// A place as the node's number among `nodes` and the offset in it.
std::string Dump(const std::optional<OffsetMapping::DOMPosition>& position,
                 const std::vector<const Node*>& nodes) {
  if (!position) {
    return "none";
  }
  for (size_t i = 0; i < nodes.size(); ++i) {
    if (nodes[i] == position->node) {
      return base::StrCat({base::NumberToString(i), ":",
                           base::NumberToString(position->offset)});
    }
  }
  return "another node";
}

TEST(OffsetMappingTest, CollapseSpaces) {
  const std::u16string input = u"text text  text   text";
  EXPECT_EQ(Collapsing({input}), "{10, 16, 17}");
  EXPECT_EQ(Collapsing({input}, u"nowrap"), "{10, 16, 17}");
  EXPECT_EQ(Collapsing({input}, u"pre-line"), "{10, 16, 17}");
  EXPECT_EQ(Collapsing({input}, u"pre"), "{}");
  EXPECT_EQ(Collapsing({input}, u"pre-wrap"), "{}");
}

TEST(OffsetMappingTest, CollapseTabs) {
  const std::u16string input = u"text text \ttext \t\ttext";
  EXPECT_EQ(Collapsing({input}), "{10, 16, 17}");
  EXPECT_EQ(Collapsing({input}, u"nowrap"), "{10, 16, 17}");
  EXPECT_EQ(Collapsing({input}, u"pre-line"), "{10, 16, 17}");
  EXPECT_EQ(Collapsing({input}, u"pre"), "{}");
  EXPECT_EQ(Collapsing({input}, u"pre-wrap"), "{}");
}

TEST(OffsetMappingTest, CollapseNewLines) {
  const std::u16string input = u"text\ntext \n text\n\ntext";
  EXPECT_EQ(Collapsing({input}), "{10, 11, 17}");
  EXPECT_EQ(Collapsing({input}, u"nowrap"), "{10, 11, 17}");
  EXPECT_EQ(Collapsing({input}, u"pre-line"), "{9, 11}");
  EXPECT_EQ(Collapsing({input}, u"pre"), "{}");
  EXPECT_EQ(Collapsing({input}, u"pre-wrap"), "{}");
}

TEST(OffsetMappingTest, CollapseNewlinesAsSpaces) {
  EXPECT_EQ(Collapsing({u"text\ntext"}), "{}");
  EXPECT_EQ(Collapsing({u"text\n\ntext"}), "{5}");
  EXPECT_EQ(Collapsing({u"text \n\n text"}), "{5, 6, 7}");
  EXPECT_EQ(Collapsing({u"text \n \n text"}), "{5, 6, 7, 8}");
}

TEST(OffsetMappingTest, CollapseAcrossElements) {
  EXPECT_EQ(Collapsing({u"text ", u" text"}), "{}{0}");
}

TEST(OffsetMappingTest, CollapseLeadingSpaces) {
  EXPECT_EQ(Collapsing({u"  text"}), "{0, 1}");
  EXPECT_EQ(Collapsing({u" ", u"text"}), "{0}{}");
  EXPECT_EQ(Collapsing({u" ", u" text"}), "{0}{0}");
}

TEST(OffsetMappingTest, CollapseTrailingSpaces) {
  EXPECT_EQ(Collapsing({u"text  "}), "{4, 5}");
  EXPECT_EQ(Collapsing({u"text", u" "}), "{}{0}");
  EXPECT_EQ(Collapsing({u"text ", u" "}), "{4}{0}");
}

TEST(OffsetMappingTest, CollapseAllSpaces) {
  EXPECT_EQ(Collapsing({u"  "}), "{0, 1}");
  EXPECT_EQ(Collapsing({u"  ", u"  "}), "{0, 1}{0, 1}");
  EXPECT_EQ(Collapsing({u"  ", u"\n"}), "{0, 1}{0}");
  EXPECT_EQ(Collapsing({u"\n", u"  "}), "{0}{0, 1}");
}

TEST(OffsetMappingTest, CollapseLeadingNewlines) {
  EXPECT_EQ(Collapsing({u"\ntext"}), "{0}");
  EXPECT_EQ(Collapsing({u"\n\ntext"}), "{0, 1}");
  EXPECT_EQ(Collapsing({u"\n", u"text"}), "{0}{}");
  EXPECT_EQ(Collapsing({u"\n\n", u"text"}), "{0, 1}{}");
  EXPECT_EQ(Collapsing({u" \n", u"text"}), "{0, 1}{}");
  EXPECT_EQ(Collapsing({u"\n", u" text"}), "{0}{0}");
  EXPECT_EQ(Collapsing({u"\n\n", u" text"}), "{0, 1}{0}");
  EXPECT_EQ(Collapsing({u" \n", u" text"}), "{0, 1}{0}");
  EXPECT_EQ(Collapsing({u"\n", u"\ntext"}), "{0}{0}");
  EXPECT_EQ(Collapsing({u"\n\n", u"\ntext"}), "{0, 1}{0}");
  EXPECT_EQ(Collapsing({u" \n", u"\ntext"}), "{0, 1}{0}");
}

TEST(OffsetMappingTest, CollapseTrailingNewlines) {
  EXPECT_EQ(Collapsing({u"text\n"}), "{4}");
  EXPECT_EQ(Collapsing({u"text", u"\n"}), "{}{0}");
  EXPECT_EQ(Collapsing({u"text\n", u"\n"}), "{4}{0}");
  EXPECT_EQ(Collapsing({u"text\n", u" "}), "{4}{0}");
  EXPECT_EQ(Collapsing({u"text ", u"\n"}), "{4}{0}");
}

TEST(OffsetMappingTest, CollapseNewlineAcrossElements) {
  EXPECT_EQ(Collapsing({u"text ", u"\ntext"}), "{}{0}");
  EXPECT_EQ(Collapsing({u"text ", u"\n text"}), "{}{0, 1}");
  EXPECT_EQ(Collapsing({u"text", u" ", u"\ntext"}), "{}{}{0}");
}

TEST(OffsetMappingTest, CollapseBeforeAndAfterNewline) {
  EXPECT_EQ(Collapsing({u"text  \n  text"}, u"pre-line"), "{4, 5, 7, 8}");
}

TEST(OffsetMappingTest,
     CollapsibleSpaceAfterNonCollapsibleSpaceAcrossElements) {
  InlineTreeForTest tree(
      u"<div><span style='white-space: pre-wrap'>text </span> text</div>");
  EXPECT_EQ(tree.CollapsedOffsets(), "{}{}");
}

TEST(OffsetMappingTest, CollapseZeroWidthSpaces) {
  EXPECT_EQ(Collapsing({u"text\u200B\ntext"}), "{5}");
  EXPECT_EQ(Collapsing({u"text\n\u200Btext"}), "{4}");
  EXPECT_EQ(Collapsing({u"text\u200B\n\u200Btext"}), "{5}");
  EXPECT_EQ(Collapsing({u"text\n", u"\u200Btext"}), "{4}{}");
  EXPECT_EQ(Collapsing({u"text\u200B", u"\ntext"}), "{}{0}");
  EXPECT_EQ(Collapsing({u"text \n", u"\u200Btext"}), "{4, 5}{}");
  EXPECT_EQ(Collapsing({u"text\u200B\n", u" text"}), "{5}{}");
  EXPECT_EQ(Collapsing({u"text\u200B ", u"\ntext"}), "{5}{0}");
}

TEST(OffsetMappingTest, OneTextNode) {
  InlineTreeForTest tree(u"<div>foo</div>");
  EXPECT_EQ(tree.Units(), "[0-3=0-3]");
  const OffsetMapping& mapping = tree.Mapping();
  const Node& node = *tree.Block().FirstChild()->GetNode();
  EXPECT_EQ(mapping.GetMappingUnitsForNode(node).size(), 1u);
  for (uint32_t offset = 0; offset <= 3; ++offset) {
    SCOPED_TRACE(base::NumberToString(offset));
    EXPECT_EQ(mapping.GetTextContentOffset(node, offset), offset);
    EXPECT_EQ(Dump(mapping.GetFirstPosition(offset), {&node}),
              "0:" + base::NumberToString(offset));
    EXPECT_EQ(Dump(mapping.GetLastPosition(offset), {&node}),
              "0:" + base::NumberToString(offset));
  }
  for (uint32_t offset = 0; offset < 3; ++offset) {
    EXPECT_EQ(mapping.StartOfNextNonCollapsedContent(node, offset), offset);
    EXPECT_EQ(mapping.EndOfLastNonCollapsedContent(node, offset + 1),
              offset + 1);
  }
  EXPECT_FALSE(mapping.StartOfNextNonCollapsedContent(node, 3));
  EXPECT_FALSE(mapping.EndOfLastNonCollapsedContent(node, 0));
  // The text has no such place.
  EXPECT_FALSE(mapping.GetTextContentOffset(node, 4));
  EXPECT_EQ(Dump(mapping.GetFirstPosition(4), {&node}), "none");
  EXPECT_EQ(Dump(mapping.GetLastPosition(4), {&node}), "none");
}

TEST(OffsetMappingTest, TwoTextNodes) {
  InlineTreeForTest tree(u"<div>foo<span id=s>bar</span></div>");
  EXPECT_EQ(tree.Units(), "[0-3=0-3] [0-3=3-6]");
  const OffsetMapping& mapping = tree.Mapping();
  const Node& foo = *tree.Block().FirstChild()->GetNode();
  const Node& bar = *tree.GetElement(u"s").FirstChild();
  EXPECT_EQ(mapping.GetTextContentOffset(foo, 3), 3u);
  EXPECT_EQ(mapping.GetTextContentOffset(bar, 0), 3u);
  EXPECT_EQ(mapping.GetTextContentOffset(bar, 2), 5u);
  EXPECT_EQ(Dump(mapping.GetFirstPosition(3), {&foo, &bar}), "0:3");
  EXPECT_EQ(Dump(mapping.GetLastPosition(3), {&foo, &bar}), "1:0");
  EXPECT_FALSE(mapping.StartOfNextNonCollapsedContent(foo, 3));
  EXPECT_FALSE(mapping.EndOfLastNonCollapsedContent(bar, 0));
}

TEST(OffsetMappingTest, BRBetweenTextNodes) {
  InlineTreeForTest tree(u"<div>foo<br id=br>bar</div>");
  EXPECT_EQ(tree.Text(), u"foo\nbar");
  EXPECT_EQ(tree.Units(), "[0-3=0-3] [0-1=3-4] [0-3=4-7]");
  const OffsetMapping& mapping = tree.Mapping();
  const Node& foo = *tree.Block().FirstChild()->GetNode();
  const Node& br = tree.GetElement(u"br");
  const Node& bar = *tree.Block().LastChild()->GetNode();
  // Before the <br> and after it.
  EXPECT_EQ(mapping.GetTextContentOffset(br, 0), 3u);
  EXPECT_EQ(mapping.GetTextContentOffset(br, 1), 4u);
  EXPECT_EQ(Dump(mapping.GetFirstPosition(3), {&foo, &br, &bar}), "0:3");
  EXPECT_EQ(Dump(mapping.GetLastPosition(3), {&foo, &br, &bar}), "1:0");
  EXPECT_EQ(Dump(mapping.GetFirstPosition(4), {&foo, &br, &bar}), "1:1");
  EXPECT_EQ(Dump(mapping.GetLastPosition(4), {&foo, &br, &bar}), "2:0");
}

TEST(OffsetMappingTest, OneTextNodeWithCollapsedSpace) {
  InlineTreeForTest tree(u"<div>foo  bar</div>");
  EXPECT_EQ(tree.Text(), u"foo bar");
  EXPECT_EQ(tree.Units(), "[0-4=0-4 4-5>4 5-8=4-7]");
  const OffsetMapping& mapping = tree.Mapping();
  const Node& node = *tree.Block().FirstChild()->GetNode();
  constexpr auto kOffsets =
      std::to_array<uint32_t>({0, 1, 2, 3, 4, 4, 5, 6, 7});
  for (uint32_t offset = 0; offset < kOffsets.size(); ++offset) {
    EXPECT_EQ(mapping.GetTextContentOffset(node, offset), kOffsets[offset])
        << offset;
  }
  // Of the units on both sides of a place, the later one counts.
  EXPECT_EQ(mapping.GetMappingUnitForPosition(node, 3)->DOMStart(), 0u);
  EXPECT_EQ(mapping.GetMappingUnitForPosition(node, 4)->DOMStart(), 4u);
  EXPECT_EQ(mapping.GetMappingUnitForPosition(node, 5)->DOMStart(), 5u);
  EXPECT_EQ(Dump(mapping.GetFirstPosition(4), {&node}), "0:4");
  EXPECT_EQ(Dump(mapping.GetLastPosition(4), {&node}), "0:5");
  EXPECT_EQ(mapping.StartOfNextNonCollapsedContent(node, 3), 3u);
  EXPECT_EQ(mapping.StartOfNextNonCollapsedContent(node, 4), 5u);
  EXPECT_EQ(mapping.StartOfNextNonCollapsedContent(node, 5), 5u);
  EXPECT_EQ(mapping.EndOfLastNonCollapsedContent(node, 3), 3u);
  EXPECT_EQ(mapping.EndOfLastNonCollapsedContent(node, 4), 4u);
  EXPECT_EQ(mapping.EndOfLastNonCollapsedContent(node, 5), 4u);

  // The units of a part of the node end with it.
  const HeapValueVector<OffsetMappingUnit> part =
      mapping.GetMappingUnitsForDOMRange(node, 2, 6);
  ASSERT_EQ(part.size(), 3u);
  EXPECT_EQ(part[0].DOMStart(), 2u);
  EXPECT_EQ(part[0].TextContentStart(), 2u);
  EXPECT_TRUE(part[1].IsCollapsed());
  EXPECT_EQ(part[2].DOMEnd(), 6u);
  EXPECT_EQ(part[2].TextContentEnd(), 5u);
}

TEST(OffsetMappingTest, FullyCollapsedWhiteSpaceNode) {
  InlineTreeForTest tree(
      u"<div><span id=s1>foo </span> <span id=s2>bar</span></div>");
  EXPECT_EQ(tree.Text(), u"foo bar");
  EXPECT_EQ(tree.Units(), "[0-4=0-4] [0-1>4] [0-3=4-7]");
  const OffsetMapping& mapping = tree.Mapping();
  const Node& foo = *tree.GetElement(u"s1").FirstChild();
  const Node& space = *tree.GetElement(u"s1").NextSibling();
  const Node& bar = *tree.GetElement(u"s2").FirstChild();
  EXPECT_EQ(mapping.GetTextContentOffset(space, 0), 4u);
  EXPECT_EQ(mapping.GetTextContentOffset(space, 1), 4u);
  EXPECT_EQ(Dump(mapping.GetFirstPosition(4), {&foo, &space, &bar}), "0:4");
  EXPECT_EQ(Dump(mapping.GetLastPosition(4), {&foo, &space, &bar}), "2:0");
  EXPECT_FALSE(mapping.EndOfLastNonCollapsedContent(space, 1));
  EXPECT_FALSE(mapping.StartOfNextNonCollapsedContent(space, 0));
}

TEST(OffsetMappingTest, ReplacedElement) {
  InlineTreeForTest tree(u"<div>foo <img id=img> bar</div>");
  EXPECT_EQ(tree.Units(), "[0-4=0-4] [0-1=4-5] [0-4=5-9]");
  const OffsetMapping& mapping = tree.Mapping();
  const Node& img = tree.GetElement(u"img");
  EXPECT_EQ(mapping.GetTextContentOffset(img, 0), 4u);
  EXPECT_EQ(mapping.GetTextContentOffset(img, 1), 5u);
  EXPECT_EQ(Dump(mapping.GetLastPosition(4), {&img}), "0:0");
  EXPECT_EQ(Dump(mapping.GetFirstPosition(5), {&img}), "0:1");
}

// A node that the lines do not hold has no place in the text.
TEST(OffsetMappingTest, NodesWithoutText) {
  InlineTreeForTest tree(
      u"<div>a<span id=span>b</span>"
      u"<span id=block style='display: inline-block'>c</span></div>");
  const OffsetMapping& mapping = tree.Mapping();
  const Element& span = tree.GetElement(u"span");
  const Node& inner = *tree.GetElement(u"block").FirstChild();
  for (const Node* node : {static_cast<const Node*>(&span), &inner}) {
    EXPECT_TRUE(mapping.GetMappingUnitsForNode(*node).empty());
    EXPECT_FALSE(mapping.GetMappingUnitForPosition(*node, 0));
    EXPECT_FALSE(mapping.GetTextContentOffset(*node, 0));
    EXPECT_FALSE(mapping.StartOfNextNonCollapsedContent(*node, 0));
    EXPECT_FALSE(mapping.EndOfLastNonCollapsedContent(*node, 1));
  }
}

// The text of a pseudo-element is in no node.
TEST(OffsetMappingTest, GeneratedContent) {
  InlineTreeForTest tree(u"<div>ab</div>");
  LayoutBlockFlow& block = tree.Block();
  const Node& node = *block.FirstChild()->GetNode();
  block.AddChild(LayoutText::CreateAnonymous(
      block.GetDocument(), BoxTreeForTest::Style(EDisplay::kInline), u"cd"));
  EXPECT_EQ(tree.Text(), u"abcd");
  EXPECT_EQ(tree.Units(), "[0-2=0-2] [0-2=2-4]");
  const OffsetMapping& mapping = tree.Mapping();
  EXPECT_EQ(Dump(mapping.GetFirstPosition(2), {&node}), "0:2");
  EXPECT_EQ(Dump(mapping.GetLastPosition(2), {&node}), "0:2");
  EXPECT_EQ(Dump(mapping.GetFirstPosition(3), {&node}), "none");
  EXPECT_EQ(Dump(mapping.GetLastPosition(3), {&node}), "none");
}

// No character of the document is the zero width space that lets the line end.
TEST(OffsetMappingTest, NoWrapSpaceAndCollapsibleSpace) {
  InlineTreeForTest tree(
      u"<div><span id=span style='white-space: nowrap'>foo </span> bar</div>");
  EXPECT_EQ(tree.Text(), u"foo \u200Bbar");
  EXPECT_EQ(tree.Units(), "[0-4=0-4] [0-1>5 1-4=5-8]");
  const OffsetMapping& mapping = tree.Mapping();
  const Node& foo = *tree.GetElement(u"span").FirstChild();
  const Node& bar = *tree.GetElement(u"span").NextSibling();
  EXPECT_EQ(Dump(mapping.GetLastPosition(4), {&foo, &bar}), "0:4");
  EXPECT_EQ(Dump(mapping.GetFirstPosition(5), {&foo, &bar}), "1:0");
  EXPECT_EQ(Dump(mapping.GetLastPosition(5), {&foo, &bar}), "1:1");
}

TEST(OffsetMappingTest, PreLine) {
  InlineTreeForTest tree(u"<div style='white-space: pre-line'>ab \n cd</div>");
  EXPECT_EQ(tree.Text(), u"ab\ncd");
  EXPECT_EQ(tree.Units(), "[0-2=0-2 2-3>2 3-4=2-3 4-5>3 5-7=3-5]");
  const OffsetMapping& mapping = tree.Mapping();
  const Node& node = *tree.Block().FirstChild()->GetNode();
  constexpr auto kFirst = std::to_array<std::string_view>(
      {"0:0", "0:1", "0:2", "0:4", "0:6", "0:7"});
  constexpr auto kLast = std::to_array<std::string_view>(
      {"0:0", "0:1", "0:3", "0:5", "0:6", "0:7"});
  for (uint32_t offset = 0; offset <= 5; ++offset) {
    SCOPED_TRACE(base::NumberToString(offset));
    EXPECT_EQ(Dump(mapping.GetFirstPosition(offset), {&node}), kFirst[offset]);
    EXPECT_EQ(Dump(mapping.GetLastPosition(offset), {&node}), kLast[offset]);
  }
}

// No character of the document is one of those that keep the directions apart.
TEST(OffsetMappingTest, BiDiAroundForcedBreak) {
  for (const std::u16string_view white_space :
       {u"pre-line", u"pre-wrap", u"pre"}) {
    SCOPED_TRACE(white_space);
    InlineTreeForTest tree(
        base::StrCat({u"<div style='white-space: ", white_space,
                      u"'><bdo dir=rtl>foo\nbar</bdo></div>"}));
    EXPECT_EQ(tree.Text(),
              u"\u2068\u202Efoo\u202C\u2069\n\u2068\u202Ebar\u202C\u2069");
    EXPECT_EQ(tree.Units(), "[0-3=2-5 3-4=7-8 4-7=10-13]");
  }
}

TEST(OffsetMappingTest, SoftHyphen) {
  InlineTreeForTest tree(u"<div>abc&shy;def</div>");
  EXPECT_EQ(tree.Units(), "[0-7=0-7]");
}

// The spaces at the start of a line have a zero width space after them once the
// text before them is gone.
TEST(OffsetMappingTest, PreWrapAndReusing) {
  InlineTreeForTest tree(u"<div style='white-space: pre-wrap'>abc</div>");
  EXPECT_EQ(tree.Units(), "[0-3=0-3]");
  tree.Add(tree.Block(), u" xyz");
  EXPECT_EQ(tree.Text(), u"abc xyz");
  tree.Block().FirstChild()->Destroy();
  EXPECT_EQ(tree.Text(), u" \u200Bxyz");
  EXPECT_EQ(tree.Units(), "[0-1=0-1 1-4=2-5]");
}

// The newline takes the space before it away, and gives it back as it goes
// away itself. At the end of the block that space collapses after all.
TEST(OffsetMappingTest, RestoreTrailingCollapsibleSpaceReplace) {
  InlineTreeForTest tree(
      u"<div><a style='white-space: pre-wrap'> </a><b> </b>\n<i> </i></div>");
  EXPECT_EQ(tree.Units(), "[0-1=0-1] [0-1>2] [0-1>2] [0-1>2]");
}

TEST(OffsetMappingTest, RestoreTrailingCollapsibleSpaceReplaceKeep) {
  InlineTreeForTest tree(
      u"<div><a style='white-space: pre-wrap'> </a><b> </b>\n<i>x</i></div>");
  EXPECT_EQ(tree.Units(), "[0-1=0-1] [0-1=2-3] [0-1>3] [0-1=3-4]");
}

TEST(OffsetMappingTest, RestoreTrailingCollapsibleSpaceNone) {
  InlineTreeForTest tree(u"<div><a>x</a><b>   </b>\n<i>y</i></div>");
  // The first one of the spaces stays.
  EXPECT_EQ(tree.Units(), "[0-1=0-1] [0-1=1-2 1-3>2] [0-1>2] [0-1=2-3]");
}

TEST(OffsetMappingTest, RestoreTrailingCollapsibleSpaceSplit) {
  InlineTreeForTest tree(
      u"<div><a style='white-space: pre-wrap'> </a><b>   </b>\n<i> </i>"
      u"</div>");
  EXPECT_EQ(tree.Units(), "[0-1=0-1] [0-3>2] [0-1>2] [0-1>2]");
}

TEST(OffsetMappingTest, RestoreTrailingCollapsibleSpaceSplitKeep) {
  InlineTreeForTest tree(
      u"<div><a style='white-space: pre-wrap'> </a><b>   </b>\n<i>x</i>"
      u"</div>");
  EXPECT_EQ(tree.Units(), "[0-1=0-1] [0-1=2-3 1-3>3] [0-1>3] [0-1=3-4]");
}

TEST(OffsetMappingTest, WordBreak) {
  InlineTreeForTest tree(u"<div>a<wbr>b</div>");
  EXPECT_EQ(tree.Text(), u"a\u200Bb");
  EXPECT_EQ(tree.Units(), "[0-1=0-1] [0-1=1-2] [0-1=2-3]");
}

// One character of the document is two in the text.
TEST(OffsetMappingTest, TextTransform) {
  InlineTreeForTest tree(
      u"<div style='text-transform: uppercase'>a\u00DF  b</div>");
  EXPECT_EQ(tree.Text(), u"ASS B");
  EXPECT_EQ(tree.Units(), "[0-1=0-1 1-2~1-3 2-3=3-4 3-4>4 4-5=4-5]");
  const OffsetMapping& mapping = tree.Mapping();
  const Node& node = *tree.Block().FirstChild()->GetNode();
  EXPECT_EQ(mapping.GetTextContentOffset(node, 1), 1u);
  EXPECT_EQ(mapping.GetTextContentOffset(node, 2), 3u);
  EXPECT_EQ(Dump(mapping.GetFirstPosition(3), {&node}), "0:2");
}

TEST(OffsetMappingTest, RangesOfTheText) {
  InlineTreeForTest tree(u"<div>foo  bar</div>");
  const OffsetMapping& mapping = tree.Mapping();
  const auto count = [&](uint32_t start, uint32_t end) {
    return mapping.GetMappingUnitsForTextContentOffsetRange(start, end).size();
  };
  EXPECT_EQ(count(0, 4), 1u);
  EXPECT_EQ(count(4, 7), 1u);
  // The collapsed one is between them.
  EXPECT_EQ(count(3, 5), 3u);
  EXPECT_EQ(count(7, 7), 0u);
}

// The mapping of a box is that of the block whose lines hold it, once the
// block is laid out.
TEST(OffsetMappingTest, GetForLayoutObject) {
  InlineTreeForTest tree(u"<div>foo <b id=b>bar</b></div>");
  LayoutObject* const foo = tree.Block().FirstChild();
  LayoutObject& b = tree.BoxOf(u"b");
  EXPECT_TRUE(OffsetMapping::GetFor(nullptr) == nullptr);
  EXPECT_TRUE(OffsetMapping::GetFor(foo) == nullptr);

  tree.Update();
  const OffsetMapping* const mapping = &tree.Mapping();
  EXPECT_TRUE(OffsetMapping::GetFor(foo) == mapping);
  EXPECT_TRUE(OffsetMapping::GetFor(&b) == mapping);
  EXPECT_TRUE(OffsetMapping::GetFor(b.SlowFirstChild()) == mapping);

  tree.Block().SetNeedsLayout();
  EXPECT_TRUE(OffsetMapping::GetFor(foo) == nullptr);
  tree.Update();
  EXPECT_TRUE(OffsetMapping::GetFor(foo) == &tree.Mapping());
}

// A box among blocks is in no lines, so it has no mapping, and the text in it
// has that of its own block.
TEST(OffsetMappingTest, GetForBlockLevelBox) {
  InlineTreeForTest tree(u"<div><div id=c>foo</div></div>");
  tree.Update();
  LayoutObject& c = tree.BoxOf(u"c");
  EXPECT_TRUE(OffsetMapping::GetFor(&c) == nullptr);
  const OffsetMapping* const mapping =
      OffsetMapping::GetFor(c.SlowFirstChild());
  ASSERT_TRUE(mapping != nullptr);
  EXPECT_EQ(mapping->GetUnits().size(), 1u);
}

}  // namespace

}  // namespace mitto
