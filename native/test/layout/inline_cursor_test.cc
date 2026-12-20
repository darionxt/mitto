// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of the cursor over the fragment items of a block's lines: how it
// walks them, finds the items of a box, culled inline boxes too, and the bidi
// levels and rects that it reads of them. Most are Blink's.
//
// Upstream: third_party/blink/renderer/core/layout/inline/inline_cursor_test.cc

#include "mitto/layout/inline/inline_cursor.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/inline/fragment_item.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_text.h"
#include "mitto/test/layout/inline_tree_for_test.h"
#include "mitto/test/unit_test.h"

namespace mitto {
namespace {

using Strings = std::vector<std::string>;

// A block laid out 800 pixels wide, or `width` wide. `position: relative`
// keeps an inline box from being culled: it has a fragment of its own in each
// line, which a culled one has not.
class LaidOutTree : public InlineTreeForTest {
 public:
  explicit LaidOutTree(std::u16string_view markup, int width = 800)
      : InlineTreeForTest(markup) {
    LayOut(&Block(), width);
  }

  InlineCursor Cursor() const { return InlineCursor(Block()); }
};

// A line as "#linebox", a text as its characters without the white space at
// its ends, and a box as "#" and its element's id, or its class's name.
std::string ToDebugString(const InlineCursor& cursor) {
  if (cursor.Current().IsLineBox()) {
    return "#linebox";
  }
  if (cursor.Current().IsLayoutGeneratedText()) {
    return "#'" + base::UTF16ToUTF8(cursor.CurrentText()) + "'";
  }
  if (cursor.Current().IsText()) {
    return base::UTF16ToUTF8(
        base::TrimWhitespace(cursor.CurrentText(), base::TRIM_ALL));
  }
  if (const LayoutObject* layout_object = cursor.Current().GetLayoutObject()) {
    if (const Node* node = layout_object->GetNode();
        node && node->IsElementNode()) {
      if (const std::optional<std::u16string> id =
              static_cast<const Element*>(node)->GetAttribute(u"id")) {
        return "#" + base::UTF16ToUTF8(*id);
      }
    }
    return layout_object->GetName();
  }
  return "#null";
}

Strings ToDebugStringList(const InlineCursor& start) {
  Strings list;
  for (InlineCursor cursor(start); cursor; cursor.MoveToNext()) {
    list.push_back(ToDebugString(cursor));
  }
  return list;
}

Strings SiblingsToDebugStringList(const InlineCursor& start) {
  Strings list;
  for (InlineCursor cursor(start); cursor;
       cursor.MoveToNextSkippingChildren()) {
    list.push_back(ToDebugString(cursor));
  }
  return list;
}

Strings LayoutObjectToDebugStringList(InlineCursor cursor) {
  Strings list;
  for (; cursor; cursor.MoveToNextForSameLayoutObject()) {
    list.push_back(ToDebugString(cursor));
  }
  return list;
}

Strings ToDebugStringListWithBidiLevel(const InlineCursor& start) {
  Strings list;
  for (InlineCursor cursor(start); cursor; cursor.MoveToNext()) {
    // Inline boxes do not have bidi level.
    if (cursor.Current().IsInlineBox()) {
      continue;
    }
    std::string item = ToDebugString(cursor);
    if (cursor.Current().IsText() || cursor.Current().IsAtomicInline()) {
      item += ":" + std::to_string(cursor.Current().BidiLevel());
    }
    list.push_back(item);
  }
  return list;
}

// Whether two positions are at most one unit of LayoutUnit apart, as a rounded
// one and one rounded up are.
bool IsNear(LayoutUnit a, LayoutUnit b) {
  return (a - b).Abs() <= LayoutUnit::FromRawValue(1);
}

// The siblings that the backward cursor visits are those that the cursor
// visits, the other way round.
void TestPreviousSibling(const InlineCursor& start) {
  ASSERT_TRUE(start.HasRoot());
  std::vector<const FragmentItem*> forwards;
  for (InlineCursor cursor(start); cursor;
       cursor.MoveToNextSkippingChildren()) {
    forwards.push_back(cursor.CurrentItem());
  }
  std::vector<const FragmentItem*> backwards;
  for (InlineBackwardCursor cursor(start); cursor;
       cursor.MoveToPreviousSibling()) {
    backwards.push_back(cursor.Current().Item());
  }
  EXPECT_EQ(backwards.size(), forwards.size());
  for (size_t i = 0; i < forwards.size() && i < backwards.size(); ++i) {
    EXPECT_TRUE(backwards[backwards.size() - 1 - i] == forwards[i]);
  }
}

TEST(InlineCursorTest, BidiLevelInlineBoxLTR) {
  const LaidOutTree tree(
      u"<div id=root dir=ltr>abc<b id=def style='display: inline-block'>def"
      u"</b><bdo dir=rtl><b id=ghi style='display: inline-block'>GHI</b></bdo>"
      u"jkl</div>");
  EXPECT_EQ(ToDebugStringListWithBidiLevel(tree.Cursor()),
            (Strings{"#linebox", "abc:0", "#def:0", "#ghi:3", "jkl:0"}));
}

TEST(InlineCursorTest, BidiLevelInlineBoxRTL) {
  const LaidOutTree tree(
      u"<div id=root dir=rtl>abc<b id=def style='display: inline-block'>def"
      u"</b><bdo dir=rtl><b id=ghi style='display: inline-block'>GHI</b></bdo>"
      u"jkl</div>");
  EXPECT_EQ(ToDebugStringListWithBidiLevel(tree.Cursor()),
            (Strings{"#linebox", "abc:2", "#def:2", "#ghi:3", "jkl:2"}));
}

TEST(InlineCursorTest, BidiLevelSimpleLTR) {
  const LaidOutTree tree(
      u"<div id=root dir=ltr><bdo dir=rtl>GHI<bdo dir=ltr>abc</bdo>DEF</bdo>"
      u"<br>123, jkl <bdo dir=rtl>MNO</bdo></div>");
  EXPECT_EQ(ToDebugStringListWithBidiLevel(tree.Cursor()),
            (Strings{"#linebox", "DEF:3", "abc:6", "GHI:3", ":0", "#linebox",
                     "123, jkl:0", "MNO:3"}));
}

TEST(InlineCursorTest, BidiLevelSimpleRTL) {
  const LaidOutTree tree(
      u"<div id=root dir=rtl><bdo dir=rtl>GHI<bdo dir=ltr>abc</bdo>DEF</bdo>"
      u"<br>123, jkl <bdo dir=rtl>MNO</bdo></div>");
  EXPECT_EQ(ToDebugStringListWithBidiLevel(tree.Cursor()),
            (Strings{"#linebox", ":0", "DEF:3", "abc:6", "GHI:3", "#linebox",
                     "MNO:3", ":1", "jkl:2", ",:1", "123:2"}));
}

TEST(InlineCursorTest, GetLayoutBlockFlowWithScopedCursor) {
  const LaidOutTree tree(u"<div id=root>line1<br>line2</div>");
  const InlineCursor line = tree.Cursor();
  ASSERT_TRUE(line.Current().IsLineBox());
  const InlineCursor cursor = line.CursorForDescendants();
  EXPECT_EQ(line.GetLayoutBlockFlow(), cursor.GetLayoutBlockFlow());
  EXPECT_EQ(line.GetLayoutBlockFlow(), &tree.Block());
}

TEST(InlineCursorTest, Parent) {
  const LaidOutTree tree(
      u"<div id=root>text1<span id=span1 style='position: relative'>span1"
      u"<span></span><span id=span2 style='position: relative'>span2"
      u"<span style='display: inline-block'></span>"
      u"<span id=span3 style='position: relative'>span3</span></span></span>"
      u"</div>");
  InlineCursor cursor = tree.Cursor();
  cursor.MoveTo(tree.BoxOf(u"span3"));
  ASSERT_TRUE(cursor);
  Strings ids;
  for (;;) {
    cursor.MoveToParent();
    if (!cursor) {
      break;
    }
    ids.push_back(ToDebugString(cursor));
  }
  EXPECT_EQ(ids, (Strings{"#span2", "#span1", "#linebox"}));
}

TEST(InlineCursorTest, ContainingLine) {
  const LaidOutTree tree(
      u"<div id=root>abc<a id=target style='position: relative'>def</a>ghi"
      u"<br>xyz</div>");
  InlineCursor cursor = tree.Cursor();
  const LayoutBlockFlow& block_flow = *cursor.GetLayoutBlockFlow();
  const InlineCursor line1(cursor);
  ASSERT_TRUE(line1.Current().IsLineBox());

  InlineCursor line2(line1);
  line2.MoveToNextSkippingChildren();
  ASSERT_TRUE(line2.Current().IsLineBox());

  cursor.MoveTo(*block_flow.FirstChild());
  cursor.MoveToContainingLine();
  EXPECT_TRUE(line1 == cursor);

  const auto& target = To<LayoutInline>(tree.BoxOf(u"target"));
  cursor.MoveTo(target);
  cursor.MoveToContainingLine();
  EXPECT_TRUE(line1 == cursor);

  cursor.MoveTo(*target.FirstChild());
  cursor.MoveToContainingLine();
  EXPECT_TRUE(line1 == cursor);

  cursor.MoveTo(*block_flow.LastChild());
  cursor.MoveToContainingLine();
  EXPECT_TRUE(line2 == cursor);
}

TEST(InlineCursorTest, CulledInlineWithAtomicInline) {
  const LaidOutTree tree(
      u"<div id=root><b id=culled>abc<div style='display: inline'>ABC<br>XYZ"
      u"</div>xyz</b></div>");
  InlineCursor cursor;
  cursor.MoveToIncludingCulledInline(tree.BoxOf(u"culled"));
  EXPECT_EQ(LayoutObjectToDebugStringList(cursor),
            (Strings{"abc", "ABC", "", "XYZ", "xyz"}));
}

// A float is no part of a culled inline box, as it is not in the flow of the
// lines (https://crbug.com/1026022).
TEST(InlineCursorTest, CulledInlineWithFloat) {
  const LaidOutTree tree(
      u"<div id=root><b id=culled>abc<div style='float: right'></div>xyz</b>"
      u"</div>");
  InlineCursor cursor;
  cursor.MoveToIncludingCulledInline(tree.BoxOf(u"culled"));
  EXPECT_EQ(LayoutObjectToDebugStringList(cursor), (Strings{"abc", "xyz"}));
}

TEST(InlineCursorTest, CulledInlineWithOOF) {
  const LaidOutTree tree(
      u"<div id=root><b id=culled>abc<span style='position: absolute'></span>"
      u"xyz</b></div>");
  InlineCursor cursor;
  cursor.MoveToIncludingCulledInline(tree.BoxOf(u"culled"));
  EXPECT_EQ(LayoutObjectToDebugStringList(cursor), (Strings{"abc", "xyz"}));
}

TEST(InlineCursorTest, CulledInlineNested) {
  const LaidOutTree tree(
      u"<div id=root><b id=culled><span>abc</span> xyz</b></div>");
  InlineCursor cursor;
  cursor.MoveToIncludingCulledInline(tree.BoxOf(u"culled"));
  EXPECT_EQ(LayoutObjectToDebugStringList(cursor), (Strings{"abc", "xyz"}));
}

TEST(InlineCursorTest, CulledInlineWithRoot) {
  const LaidOutTree tree(
      u"<div id=root><a id=a><b>abc</b><br><i>xyz</i></a></div>");
  InlineCursor cursor = tree.Cursor();
  cursor.MoveToIncludingCulledInline(tree.BoxOf(u"a"));
  EXPECT_EQ(LayoutObjectToDebugStringList(cursor), (Strings{"abc", "", "xyz"}));
}

TEST(InlineCursorTest, CulledInlineWithoutRoot) {
  const LaidOutTree tree(
      u"<div id=root><a id=a><b>abc</b><br><i>xyz</i></a></div>");
  InlineCursor cursor;
  cursor.MoveToIncludingCulledInline(tree.BoxOf(u"a"));
  EXPECT_EQ(LayoutObjectToDebugStringList(cursor), (Strings{"abc", "", "xyz"}));
}

// A cursor over one line finds only the items of a culled inline box in it.
TEST(InlineCursorTest, CulledInlineInDescendantsCursor) {
  const LaidOutTree tree(
      u"<div id=root><a id=a><b>abc</b><br><i>xyz</i></a></div>");
  InlineCursor cursor = tree.Cursor();
  cursor.MoveToNextLine();
  InlineCursor line2 = cursor.CursorForDescendants();
  line2.MoveToIncludingCulledInline(tree.BoxOf(u"a"));
  EXPECT_EQ(LayoutObjectToDebugStringList(line2), (Strings{"xyz"}));
}

TEST(InlineCursorTest, FirstChild) {
  const LaidOutTree tree(
      u"<div id=root>abc<a style='position: relative'>DEF"
      u"<b style='position: relative'>GHI</b></a>xyz</div>");
  InlineCursor cursor = tree.Cursor();
  cursor.MoveToFirstChild();
  EXPECT_EQ(ToDebugString(cursor), "abc");
  EXPECT_FALSE(cursor.TryMoveToFirstChild());
}

TEST(InlineCursorTest, FirstChild2) {
  const LaidOutTree tree(
      u"<div id=root><b id=first style='position: relative'>abc</b>"
      u"<a style='position: relative'>DEF<b style='position: relative'>GHI"
      u"</b></a><a id=last style='position: relative'>xyz</a></div>");
  InlineCursor cursor = tree.Cursor();
  cursor.MoveToFirstChild();
  EXPECT_EQ(ToDebugString(cursor), "#first");
  cursor.MoveToFirstChild();
  EXPECT_EQ(ToDebugString(cursor), "abc");
  EXPECT_FALSE(cursor.TryMoveToFirstChild());
}

TEST(InlineCursorTest, FirstLastLogicalLeafInSimpleText) {
  const LaidOutTree tree(
      u"<div id=root><b style='position: relative'>first</b>"
      u"<b style='position: relative'>middle</b>"
      u"<b style='position: relative'>last</b></div>");
  const InlineCursor cursor = tree.Cursor();

  InlineCursor first_logical_leaf(cursor);
  first_logical_leaf.MoveToFirstLogicalLeaf();
  EXPECT_EQ(ToDebugString(first_logical_leaf), "first");

  InlineCursor last_logical_leaf(cursor);
  last_logical_leaf.MoveToLastLogicalLeaf();
  EXPECT_EQ(ToDebugString(last_logical_leaf), "last");
}

TEST(InlineCursorTest, FirstLastLogicalLeafInRtlText) {
  const LaidOutTree tree(
      u"<bdo id=root dir=rtl style='display: block'>"
      u"<b style='position: relative'>first</b>"
      u"<b style='position: relative'>middle</b>"
      u"<b style='position: relative'>last</b></bdo>");
  const InlineCursor cursor = tree.Cursor();

  InlineCursor first_logical_leaf(cursor);
  first_logical_leaf.MoveToFirstLogicalLeaf();
  EXPECT_EQ(ToDebugString(first_logical_leaf), "first");

  InlineCursor last_logical_leaf(cursor);
  last_logical_leaf.MoveToLastLogicalLeaf();
  EXPECT_EQ(ToDebugString(last_logical_leaf), "last");
}

TEST(InlineCursorTest, FirstLastLogicalLeafInTextAsDeepDescendants) {
  const LaidOutTree tree(
      u"<div id=root><b style='position: relative'>"
      u"<b style='position: relative'>first</b>ABC</b>"
      u"<b style='position: relative'>middle</b>"
      u"<b style='position: relative'>DEF<b style='position: relative'>last"
      u"</b></b></div>");
  const InlineCursor cursor = tree.Cursor();

  InlineCursor first_logical_leaf(cursor);
  first_logical_leaf.MoveToFirstLogicalLeaf();
  EXPECT_EQ(ToDebugString(first_logical_leaf), "first");

  InlineCursor last_logical_leaf(cursor);
  last_logical_leaf.MoveToLastLogicalLeaf();
  EXPECT_EQ(ToDebugString(last_logical_leaf), "last");
}

TEST(InlineCursorTest, FirstLastNonPseudoLeaf) {
  const LaidOutTree tree(
      u"<div id=root>abc<b style='position: relative'>DEF</b>xyz<br></div>");
  InlineCursor first(tree.Cursor());
  first.MoveToFirstNonPseudoLeaf();
  EXPECT_EQ(ToDebugString(first), "abc");
  // A line break at the end of the line is no leaf of it here.
  InlineCursor last(tree.Cursor());
  last.MoveToLastNonPseudoLeaf();
  EXPECT_EQ(ToDebugString(last), "xyz");
}

TEST(InlineCursorTest, IsEmptyLineBox) {
  const LaidOutTree tree(
      u"<div id=root>abc<br><b style='margin-bottom: 1px'></b></div>");
  InlineCursor cursor = tree.Cursor();
  // "abc\n" is in a line that is not empty.
  EXPECT_FALSE(cursor.Current().IsEmptyLineBox());
  cursor.MoveToNextLine();
  // <b></b> with a margin makes an empty line.
  EXPECT_TRUE(cursor.Current().IsEmptyLineBox());
}

TEST(InlineCursorTest, LastChild) {
  const LaidOutTree tree(
      u"<div id=root>abc<a style='position: relative'>DEF"
      u"<b style='position: relative'>GHI</b></a>xyz</div>");
  InlineCursor cursor = tree.Cursor();
  cursor.MoveToLastChild();
  EXPECT_EQ(ToDebugString(cursor), "xyz");
  EXPECT_FALSE(cursor.TryMoveToLastChild());
}

TEST(InlineCursorTest, LastChild2) {
  const LaidOutTree tree(
      u"<div id=root><b id=first style='position: relative'>abc</b>"
      u"<a style='position: relative'>DEF<b style='position: relative'>GHI"
      u"</b></a><a id=last style='position: relative'>xyz</a></div>");
  InlineCursor cursor = tree.Cursor();
  cursor.MoveToLastChild();
  EXPECT_EQ(ToDebugString(cursor), "#last");
  cursor.MoveToLastChild();
  EXPECT_EQ(ToDebugString(cursor), "xyz");
  EXPECT_FALSE(cursor.TryMoveToLastChild());
}

TEST(InlineCursorTest, Next) {
  const LaidOutTree tree(
      u"<div id=root>text1 <span id=span1 style='position: relative'>text2 "
      u"<span id=span2 style='position: relative'>text3</span> text4</span> "
      u"text5</div>");
  EXPECT_EQ(ToDebugStringList(tree.Cursor()),
            (Strings{"#linebox", "text1", "#span1", "text2", "#span2", "text3",
                     "text4", "text5"}));
}

TEST(InlineCursorTest, NextInlineLeaf) {
  const LaidOutTree tree(
      u"<div id=root>abc<b style='position: relative'>DEF</b><br>xyz</div>");
  Strings list;
  for (InlineCursor cursor = tree.Cursor(); cursor;
       cursor.MoveToNextInlineLeaf()) {
    list.push_back(ToDebugString(cursor));
  }
  EXPECT_EQ(list, (Strings{"#linebox", "abc", "DEF", "", "xyz"}));
}

// For the next object on a line that accessibility asks for.
TEST(InlineCursorTest, NextInlineLeafOnLineFromLayoutInline) {
  const LaidOutTree tree(
      u"<div id=root><b id=start style='position: relative'>abc</b> def<br>"
      u"<b style='position: relative'>ABC</b> DEF<br></div>");
  InlineCursor cursor = tree.Cursor();
  cursor.MoveTo(tree.BoxOf(u"start"));
  Strings list;
  for (; cursor; cursor.MoveToNextInlineLeafOnLine()) {
    list.push_back(ToDebugString(cursor));
  }
  // Neither "abc" nor the items of the second line.
  EXPECT_EQ(list, (Strings{"#start", "def", ""}));
}

TEST(InlineCursorTest, NextInlineLeafOnLineFromNestedLayoutInline) {
  // The next one on a line after a box is the first one after what it holds.
  // #start has a fragment of its own, as the font of what it holds differs.
  const LaidOutTree tree(
      u"<div id=root><span id=start>Test<span style='font-size: 13px'>"
      u"descendant</span></span><span>next</span></div>");
  InlineCursor cursor;
  cursor.MoveToIncludingCulledInline(tree.BoxOf(u"start"));
  Strings list;
  for (; cursor; cursor.MoveToNextInlineLeafOnLine()) {
    list.push_back(ToDebugString(cursor));
  }
  EXPECT_EQ(list, (Strings{"#start", "next"}));
}

TEST(InlineCursorTest, NextInlineLeafOnLineFromLayoutText) {
  const LaidOutTree tree(
      u"<div id=root><b id=start style='position: relative'>abc</b> def<br>"
      u"<b style='position: relative'>ABC</b> DEF<br></div>");
  InlineCursor cursor = tree.Cursor();
  cursor.MoveTo(*tree.BoxOf(u"start").SlowFirstChild());
  Strings list;
  for (; cursor; cursor.MoveToNextInlineLeafOnLine()) {
    list.push_back(ToDebugString(cursor));
  }
  // No items of the second line.
  EXPECT_EQ(list, (Strings{"abc", "def", ""}));
}

TEST(InlineCursorTest, NextInlineLeafIgnoringLineBreak) {
  const LaidOutTree tree(
      u"<div id=root>abc<b style='position: relative'>DEF</b><br>xyz</div>");
  Strings list;
  for (InlineCursor cursor = tree.Cursor(); cursor;
       cursor.MoveToNextInlineLeafIgnoringLineBreak()) {
    list.push_back(ToDebugString(cursor));
  }
  EXPECT_EQ(list, (Strings{"#linebox", "abc", "DEF", "xyz"}));
}

TEST(InlineCursorTest, NextLine) {
  const LaidOutTree tree(u"<div id=root>abc<br>xyz</div>");
  InlineCursor line1 = tree.Cursor();
  while (line1 && !line1.Current().IsLineBox()) {
    line1.MoveToNext();
  }
  ASSERT_TRUE(line1.IsNotNull());
  InlineCursor line2(line1);
  line2.MoveToNext();
  while (line2 && !line2.Current().IsLineBox()) {
    line2.MoveToNext();
  }
  ASSERT_FALSE(line1 == line2);

  InlineCursor should_be_line2(line1);
  should_be_line2.MoveToNextLine();
  EXPECT_TRUE(line2 == should_be_line2);

  InlineCursor should_be_null(line2);
  should_be_null.MoveToNextLine();
  EXPECT_TRUE(should_be_null.IsNull());
}

TEST(InlineCursorTest, NextWithInlineBox) {
  const LaidOutTree tree(
      u"<div id=root>abc<b id=ib style='display: inline-block'>def</b>xyz"
      u"</div>");
  EXPECT_EQ(ToDebugStringList(tree.Cursor()),
            (Strings{"#linebox", "abc", "#ib", "xyz"}));

  InlineCursor cursor2;
  cursor2.MoveTo(*tree.BoxOf(u"ib").SlowFirstChild());
  EXPECT_EQ(cursor2.GetLayoutBlockFlow(), &tree.BoxOf(u"ib"));
}

TEST(InlineCursorTest, NextForSameLayoutObject) {
  const LaidOutTree tree(u"<pre id=root>abc\ndef\nghi</pre>");
  InlineCursor cursor = tree.Cursor();
  cursor.MoveTo(*tree.Block().FirstChild());
  EXPECT_EQ(LayoutObjectToDebugStringList(cursor),
            (Strings{"abc", "", "def", "", "ghi"}));
}

// A cursor over one line finds only the item of a box in that line, of the
// three that the box has.
TEST(InlineCursorTest, NextForSameLayoutObjectWithRange) {
  const LayoutUnit word = LaidOutTree(u"<div id=root>1111</div>")
                              .Cursor()
                              .CursorForDescendants()
                              .Current()
                              .Size()
                              .width;
  const LaidOutTree tree(
      u"<div id=root><span id=span1 style='position: relative'>1111 2222 3333"
      u"</span></div>",
      word.ToInt() + 1);
  InlineCursor cursor = tree.Cursor();
  cursor.MoveToFirstLine();
  cursor.MoveToNextLine();
  ASSERT_TRUE(cursor);
  InlineCursor line2 = cursor.CursorForDescendants();

  line2.MoveTo(tree.BoxOf(u"span1"));
  EXPECT_EQ(LayoutObjectToDebugStringList(line2), (Strings{"#span1"}));
}

TEST(InlineCursorTest, Sibling) {
  const LaidOutTree tree(
      u"<div id=root>abc<a id=a style='position: relative'>DEF"
      u"<b style='position: relative'>GHI</b></a>xyz</div>");
  InlineCursor cursor = tree.Cursor();
  TestPreviousSibling(cursor.CursorForDescendants());
  cursor.MoveToFirstChild();  // go to "abc"
  EXPECT_EQ(SiblingsToDebugStringList(cursor), (Strings{"abc", "#a", "xyz"}));
}

TEST(InlineCursorTest, Sibling2) {
  const LaidOutTree tree(
      u"<div id=root><a style='position: relative'>abc"
      u"<b id=b style='position: relative'>def</b>xyz</a></div>");
  InlineCursor cursor = tree.Cursor();
  cursor.MoveToFirstChild();  // go to <a>abc</a>
  TestPreviousSibling(cursor.CursorForDescendants());
  cursor.MoveToFirstChild();  // go to "abc"
  EXPECT_EQ(SiblingsToDebugStringList(cursor), (Strings{"abc", "#b", "xyz"}));
}

TEST(InlineCursorTest, NextSkippingChildren) {
  const LaidOutTree tree(
      u"<div id=root>text1 <span id=span1 style='position: relative'>text2 "
      u"<span id=span2 style='position: relative'>text3</span> text4</span> "
      u"text5</div>");
  InlineCursor cursor = tree.Cursor();
  for (unsigned i = 0; i < 3; ++i) {
    cursor.MoveToNext();
  }
  EXPECT_EQ(ToDebugString(cursor), "text2");
  Strings list;
  while (true) {
    cursor.MoveToNextSkippingChildren();
    if (!cursor) {
      break;
    }
    list.push_back(ToDebugString(cursor));
  }
  EXPECT_EQ(list, (Strings{"#span2", "text4", "text5"}));
}

TEST(InlineCursorTest, EmptyOutOfFlow) {
  const LaidOutTree tree(
      u"<div id=root><span style='position: absolute'></span></div>");
  EXPECT_EQ(ToDebugStringList(tree.Cursor()), Strings());
}

TEST(InlineCursorTest, Previous) {
  const LaidOutTree tree(
      u"<div id=root>abc<b id=b style='position: relative'>DEF</b><br>xyz"
      u"</div>");
  InlineCursor cursor = tree.Cursor();
  cursor.MoveTo(*cursor.GetLayoutBlockFlow()->LastChild());
  Strings list;
  for (; cursor; cursor.MoveToPrevious()) {
    list.push_back(ToDebugString(cursor));
  }
  EXPECT_EQ(list,
            (Strings{"xyz", "#linebox", "", "DEF", "#b", "abc", "#linebox"}));
}

TEST(InlineCursorTest, PreviousInlineLeaf) {
  const LaidOutTree tree(
      u"<div id=root>abc<b style='position: relative'>DEF</b><br>xyz</div>");
  InlineCursor cursor = tree.Cursor();
  cursor.MoveTo(*cursor.GetLayoutBlockFlow()->LastChild());
  Strings list;
  for (; cursor; cursor.MoveToPreviousInlineLeaf()) {
    list.push_back(ToDebugString(cursor));
  }
  EXPECT_EQ(list, (Strings{"xyz", "", "DEF", "abc"}));
}

TEST(InlineCursorTest, PreviousInlineLeafIgnoringLineBreak) {
  const LaidOutTree tree(
      u"<div id=root>abc<b style='position: relative'>DEF</b><br>xyz</div>");
  InlineCursor cursor = tree.Cursor();
  cursor.MoveTo(*cursor.GetLayoutBlockFlow()->LastChild());
  Strings list;
  for (; cursor; cursor.MoveToPreviousInlineLeafIgnoringLineBreak()) {
    list.push_back(ToDebugString(cursor));
  }
  EXPECT_EQ(list, (Strings{"xyz", "DEF", "abc"}));
}

TEST(InlineCursorTest, PreviousInlineLeafOnLineFromLayoutText) {
  const LaidOutTree tree(
      u"<div id=root><b style='position: relative'>abc</b> def<br>"
      u"<b style='position: relative'>ABC</b> <b id=start>DEF</b><br></div>");
  InlineCursor cursor = tree.Cursor();
  cursor.MoveTo(*tree.BoxOf(u"start").SlowFirstChild());
  Strings list;
  for (; cursor; cursor.MoveToPreviousInlineLeafOnLine()) {
    list.push_back(ToDebugString(cursor));
  }
  // No items of the first line.
  EXPECT_EQ(list, (Strings{"DEF", "", "ABC"}));
}

TEST(InlineCursorTest, PreviousLine) {
  const LaidOutTree tree(u"<div id=root>abc<br>xyz</div>");
  InlineCursor line1 = tree.Cursor();
  while (line1 && !line1.Current().IsLineBox()) {
    line1.MoveToNext();
  }
  ASSERT_TRUE(line1.IsNotNull());
  InlineCursor line2(line1);
  line2.MoveToNext();
  while (line2 && !line2.Current().IsLineBox()) {
    line2.MoveToNext();
  }
  ASSERT_FALSE(line1 == line2);

  InlineCursor should_be_null(line1);
  should_be_null.MoveToPreviousLine();
  EXPECT_TRUE(should_be_null.IsNull());

  InlineCursor should_be_line1(line2);
  should_be_line1.MoveToPreviousLine();
  EXPECT_TRUE(line1 == should_be_line1);
}

TEST(InlineCursorTest, CursorForDescendants) {
  const LaidOutTree tree(
      u"<div id=root>text1 <span id=span1 style='position: relative'>text2 "
      u"<span id=span2 style='position: relative'>text3</span> text4</span> "
      u"text5 <span id=span3 style='position: relative'>text6</span> text7"
      u"</div>");
  InlineCursor cursor = tree.Cursor();
  EXPECT_TRUE(cursor.Current().IsLineBox());
  cursor.MoveToNext();
  EXPECT_TRUE(cursor.Current().IsText());
  EXPECT_EQ(ToDebugStringList(cursor.CursorForDescendants()), Strings());
  cursor.MoveToNext();
  EXPECT_EQ(ToDebugString(cursor), "#span1");
  EXPECT_EQ(ToDebugStringList(cursor.CursorForDescendants()),
            (Strings{"text2", "#span2", "text3", "text4"}));
  cursor.MoveToNext();
  EXPECT_EQ(ToDebugString(cursor), "text2");
  EXPECT_EQ(ToDebugStringList(cursor.CursorForDescendants()), Strings());
  cursor.MoveToNext();
  EXPECT_EQ(ToDebugString(cursor), "#span2");
  EXPECT_EQ(ToDebugStringList(cursor.CursorForDescendants()),
            (Strings{"text3"}));
}

TEST(InlineCursorTest, MoveToVisualFirstOrLast) {
  //          _here_is_some_MIXED_TEXT_
  // visual:  _TXET_DEXIM_here_is_some_
  // in span:       ______        ____
  const LaidOutTree tree(
      u"<div id=root dir=rtl>here is <span id=span1>some <bdo dir=rtl>MIXED"
      u"</bdo></span> <bdo dir=rtl>TEXT</bdo></div>");

  InlineCursor cursor1;
  cursor1.MoveToIncludingCulledInline(tree.BoxOf(u"span1"));
  cursor1.MoveToVisualFirstForSameLayoutObject();
  EXPECT_EQ(ToDebugString(cursor1), "MIXED");

  InlineCursor cursor2;
  cursor2.MoveToIncludingCulledInline(tree.BoxOf(u"span1"));
  cursor2.MoveToVisualLastForSameLayoutObject();
  EXPECT_EQ(ToDebugString(cursor2), "some");
}

// The rects and caret positions of a text's characters in its item.
TEST(InlineCursorTest, LocalRectAndCaret) {
  const LaidOutTree tree(u"<div id=root>Hello</div>");
  InlineCursor cursor = tree.Cursor();
  cursor.MoveTo(*tree.Block().FirstChild());
  ASSERT_TRUE(cursor.Current().IsText());
  const PhysicalRect item_rect = cursor.Current().RectInContainerFragment();
  const LayoutUnit width = item_rect.size.width;

  // The caret positions are rounded, and the width of the item is not.
  EXPECT_EQ(cursor.CaretInlinePositionForOffset(0), LayoutUnit());
  EXPECT_TRUE(IsNear(cursor.CaretInlinePositionForOffset(5), width));
  const LayoutUnit middle = cursor.CaretInlinePositionForOffset(2);
  EXPECT_TRUE(middle > LayoutUnit() && middle < width);

  EXPECT_EQ(cursor.CurrentLocalRect(0, 5),
            PhysicalRect(PhysicalOffset(), item_rect.size));
  // The rects of parts take in all of their characters.
  const PhysicalRect start = cursor.CurrentLocalRect(0, 2);
  EXPECT_EQ(start.offset.left, LayoutUnit());
  EXPECT_EQ(start.size.height, item_rect.size.height);
  const PhysicalRect end = cursor.CurrentLocalRect(2, 5);
  EXPECT_TRUE(end.offset.left <= middle && middle <= start.Right());
  EXPECT_TRUE(IsNear(start.Right(), end.offset.left));
  EXPECT_TRUE(IsNear(end.Right(), width));
  EXPECT_EQ(cursor.CurrentRectInFirstContainerFragment(), item_rect);
}

// The caret goes from the right in a text that reads from the right.
TEST(InlineCursorTest, CaretInRtlText) {
  const LaidOutTree tree(u"<div id=root dir=rtl>\u05D0\u05D1\u05D2</div>");
  InlineCursor cursor = tree.Cursor();
  cursor.MoveTo(*tree.Block().FirstChild());
  ASSERT_TRUE(cursor.Current().IsText());
  const LayoutUnit width = cursor.Current().Size().width;
  EXPECT_TRUE(IsNear(cursor.CaretInlinePositionForOffset(0), width));
  EXPECT_EQ(cursor.CaretInlinePositionForOffset(3), LayoutUnit());
}

TEST(InlineCursorTest, TextLinesBoundingBox) {
  const LaidOutTree tree(u"<div id=root>Hello</div>");
  const LayoutUnit hello =
      tree.Cursor().CursorForDescendants().Current().Size().width;
  const LaidOutTree two_lines(u"<div id=root>Hello world</div>",
                              hello.ToInt() + 1);
  const auto& text = To<LayoutText>(*two_lines.Block().FirstChild());
  InlineCursor cursor;
  cursor.MoveTo(text);
  ASSERT_TRUE(cursor);
  PhysicalRect first = cursor.Current().RectInContainerFragment();
  cursor.MoveToNextForSameLayoutObject();
  ASSERT_TRUE(cursor);
  PhysicalRect union_rect = first;
  union_rect.Unite(cursor.Current().RectInContainerFragment());
  EXPECT_EQ(text.PhysicalLinesBoundingBox(), union_rect);
  EXPECT_EQ(text.FirstLineBoxTopLeft(), first.offset);
}

// A text that has no item in the lines is at the place of none.
TEST(InlineCursorTest, CollapsedTextLinesBoundingBox) {
  const LaidOutTree tree(u"<div id=root>Hello<span id=s> </span></div>");
  const auto& text = To<LayoutText>(*tree.BoxOf(u"s").SlowFirstChild());
  EXPECT_EQ(text.PhysicalLinesBoundingBox(), PhysicalRect());
}

TEST(InlineCursorTest, InlineLinesBoundingBox) {
  const LaidOutTree tree(
      u"<div id=root>abc <span id=box style='padding: 0 3px'>def</span> "
      u"<span id=culled>ghi <b>jkl</b></span></div>");
  const auto& box = To<LayoutInline>(tree.BoxOf(u"box"));
  ASSERT_TRUE(box.ShouldCreateBoxFragment());
  InlineCursor cursor;
  cursor.MoveTo(box);
  ASSERT_TRUE(cursor);
  EXPECT_EQ(box.PhysicalLinesBoundingBox(),
            cursor.Current().RectInContainerFragment());

  // A culled inline box spans the items of what it holds.
  const auto& culled = To<LayoutInline>(tree.BoxOf(u"culled"));
  ASSERT_FALSE(culled.ShouldCreateBoxFragment());
  PhysicalRect expected;
  for (cursor.MoveToIncludingCulledInline(culled); cursor;
       cursor.MoveToNextForSameLayoutObject()) {
    expected.UniteIfNonZero(cursor.Current().RectInContainerFragment());
  }
  EXPECT_EQ(culled.PhysicalLinesBoundingBox(), expected);
  const auto& ghi = To<LayoutText>(*culled.FirstChild());
  EXPECT_EQ(expected.offset, ghi.FirstLineBoxTopLeft());
  EXPECT_TRUE(expected.size.width > ghi.PhysicalLinesBoundingBox().size.width);
}

}  // namespace
}  // namespace mitto
