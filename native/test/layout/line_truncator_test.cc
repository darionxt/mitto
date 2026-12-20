// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of the ellipsis of `text-overflow` and of `-webkit-line-clamp`:
// which lines get it, where it goes, and what it hides. One is Blink's.
//
// Upstream: third_party/blink/renderer/core/layout/inline/fragment_item_test.cc

#include "mitto/layout/inline/line_truncator.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/inline/fragment_item.h"
#include "mitto/layout/inline/inline_cursor.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/style_variant.h"
#include "mitto/test/layout/inline_tree_for_test.h"
#include "mitto/test/unit_test.h"

namespace mitto {
namespace {

using Strings = std::vector<std::string>;

// A line as "#linebox", a text as its characters, the ellipsis as "#'…'", and
// a box as "#" and its element's id. What the ellipsis hides is in brackets.
std::string ToDebugString(const InlineCursor& cursor) {
  std::string item;
  if (cursor.Current().IsLineBox()) {
    item = "#linebox";
  } else if (cursor.Current().IsLayoutGeneratedText()) {
    item = "#'" + base::UTF16ToUTF8(cursor.CurrentText()) + "'";
  } else if (cursor.Current().IsText()) {
    item = base::UTF16ToUTF8(cursor.CurrentText());
  } else if (const LayoutObject* layout_object =
                 cursor.Current().GetLayoutObject()) {
    item = "#";
    if (const Node* node = layout_object->GetNode();
        node && node->IsElementNode()) {
      if (const std::optional<std::u16string> id =
              static_cast<const Element*>(node)->GetAttribute(u"id")) {
        item += base::UTF16ToUTF8(*id);
      }
    }
  }
  if (cursor.Current().IsHiddenDueToLayout()) {
    return "[" + item + "]";
  }
  return item;
}

Strings ItemsOf(const InlineTreeForTest& tree) {
  Strings list;
  for (InlineCursor cursor(tree.Block()); cursor; cursor.MoveToNext()) {
    list.push_back(ToDebugString(cursor));
  }
  return list;
}

// The ellipsis of the block's lines, of which there is one.
InlineCursor EllipsisOf(const InlineTreeForTest& tree) {
  std::optional<InlineCursor> ellipsis;
  for (InlineCursor cursor(tree.Block()); cursor; cursor.MoveToNext()) {
    if (cursor.Current().IsEllipsis()) {
      CHECK(!ellipsis);
      ellipsis = cursor;
    }
  }
  CHECK(ellipsis);
  return *ellipsis;
}

constexpr std::u16string_view kBlock =
    u"white-space: nowrap; overflow: hidden; text-overflow: ellipsis";

// A line that overflows its block keeps its text, hidden, beside the part of
// it that fits with the ellipsis.
TEST(LineTruncatorTest, TextOverflowEllipsis) {
  const InlineTreeForTest tree(
      base::StrCat({u"<div style='", kBlock, u"'>Hello world</div>"}));
  LayOut(&tree.Block(), 60);
  const Strings items = ItemsOf(tree);
  ASSERT_EQ(items.size(), 4u);
  EXPECT_EQ(items[0], "#linebox");
  EXPECT_EQ(items[1], "[Hello world]");
  EXPECT_FALSE(items[2].empty());
  EXPECT_TRUE(std::string_view("Hello world").starts_with(items[2]));
  EXPECT_NE(items[2], "Hello world");
  EXPECT_EQ(items[3], "#'\u2026'");

  const InlineCursor ellipsis = EllipsisOf(tree);
  EXPECT_EQ(ellipsis.Current().GetStyleVariant(),
            StyleVariant::kStandardEllipsis);
  EXPECT_TRUE(ellipsis.Current().GetLayoutObject()->IsText());
  EXPECT_TRUE(ellipsis.Current().RectInContainerFragment().Right() <=
              LayoutUnit(60));
}

// Text that fits, or that the block lets overflow, keeps to itself.
TEST(LineTruncatorTest, NoEllipsis) {
  const InlineTreeForTest fits(
      base::StrCat({u"<div style='", kBlock, u"'>Hello world</div>"}));
  LayOut(&fits.Block(), 800);
  EXPECT_EQ(ItemsOf(fits), Strings({"#linebox", "Hello world"}));

  const InlineTreeForTest visible(
      u"<div style='white-space: nowrap; text-overflow: ellipsis'>"
      u"Hello world</div>");
  LayOut(&visible.Block(), 60);
  EXPECT_EQ(ItemsOf(visible), Strings({"#linebox", "Hello world"}));

  const InlineTreeForTest clip(
      u"<div style='white-space: nowrap; overflow: hidden'>Hello world</div>");
  LayOut(&clip.Block(), 60);
  EXPECT_EQ(ItemsOf(clip), Strings({"#linebox", "Hello world"}));
}

// A string of `text-overflow` is the ellipsis.
TEST(LineTruncatorTest, TextOverflowString) {
  const InlineTreeForTest tree(
      u"<div style='white-space: nowrap; overflow: hidden; "
      u"text-overflow: \"--\"'>Hello world</div>");
  LayOut(&tree.Block(), 60);
  EXPECT_EQ(ItemsOf(tree).back(), "#'--'");
}

// In right-to-left text the ellipsis goes on the left of what it ends.
TEST(LineTruncatorTest, RightToLeft) {
  const InlineTreeForTest tree(base::StrCat(
      {u"<div style='direction: rtl; ", kBlock, u"'>שלום עולם שלום</div>"}));
  LayOut(&tree.Block(), 60);
  const Strings items = ItemsOf(tree);
  ASSERT_EQ(items.size(), 4u);
  EXPECT_EQ(items[1], "[שלום עולם שלום]");
  EXPECT_EQ(items[3], "#'\u2026'");

  InlineCursor truncated(tree.Block());
  truncated.MoveToNext();
  truncated.MoveToNext();
  const PhysicalRect ellipsis =
      EllipsisOf(tree).Current().RectInContainerFragment();
  EXPECT_TRUE(ellipsis.Right() <=
              truncated.Current().RectInContainerFragment().X());
  EXPECT_TRUE(ellipsis.X() >= LayoutUnit());
}

// The first character or atomic inline of a line is clipped rather than
// ellipsed, and the ellipsis is the atomic inline's, after it: Blink's
// FragmentItemTest.EllipsizedAtomicInline.
TEST(LineTruncatorTest, EllipsizedAtomicInline) {
  const InlineTreeForTest tree(
      u"<div style='width: 100px; white-space: pre; text-overflow: ellipsis; "
      u"overflow: hidden'><span id='atomic' style='display: inline-block; "
      u"width: 200px'> </span>XXXXXX</div>");
  LayOut(&tree.Block(), 800);
  EXPECT_EQ(ItemsOf(tree),
            Strings({"#linebox", "#atomic", "[XXXXXX]", "#'\u2026'"}));
  InlineCursor cursor(tree.Block());
  cursor.MoveToNext();
  EXPECT_EQ(cursor.Current().GetLayoutObject(), &tree.BoxOf(u"atomic"));
  EXPECT_EQ(cursor.Current()->Type(), FragmentItem::kBox);
  // When atomic inline is ellipsized, |IsLastForNode| should be set to the last
  // |kBox| item, even if ellipses follow.
  EXPECT_TRUE(cursor.Current()->IsLastForNode());
  cursor.MoveToNext();
  EXPECT_EQ(cursor.Current()->Type(), FragmentItem::kText);
  cursor.MoveToNext();
  EXPECT_EQ(cursor.Current().GetLayoutObject(), &tree.BoxOf(u"atomic"));
  EXPECT_EQ(cursor.Current()->Type(), FragmentItem::kGeneratedText);
  EXPECT_TRUE(cursor.Current()->IsLastForNode());
}

// An atomic inline that the ellipsis cuts is hidden as a whole, until a line
// holds it again.
TEST(LineTruncatorTest, TruncatedAtomicInline) {
  const InlineTreeForTest tree(base::StrCat(
      {u"<div style='", kBlock,
       u"'>XX<span id='atomic' style='display: inline-block; width: 200px'>"
       u"</span></div>"}));
  LayOut(&tree.Block(), 100);
  EXPECT_EQ(ItemsOf(tree),
            Strings({"#linebox", "XX", "[#atomic]", "#'\u2026'"}));
  EXPECT_TRUE(tree.BoxOf(u"atomic").IsTruncated());

  LayOut(&tree.Block(), 800);
  EXPECT_EQ(ItemsOf(tree), Strings({"#linebox", "XX", "#atomic"}));
  EXPECT_FALSE(tree.BoxOf(u"atomic").IsTruncated());
}

constexpr std::u16string_view kWords =
    u"Lorem ipsum dolor sit amet consectetur adipiscing elit sed do";

// The last line that `-webkit-line-clamp` shows ends in an ellipsis, though it
// fits, and the lines after it are laid out and shown, as Blink hides them only
// for `line-clamp`.
TEST(LineTruncatorTest, WebkitLineClamp) {
  const InlineTreeForTest tree(base::StrCat(
      {u"<div style='-webkit-line-clamp: 2'>", kWords, u"</div>"}));
  LayOut(&tree.Block(), 100);
  int lines = 0;
  int ellipsis_line = 0;
  for (InlineCursor cursor(tree.Block()); cursor; cursor.MoveToNext()) {
    if (cursor.Current().IsLineBox()) {
      ++lines;
    } else if (cursor.Current().IsEllipsis()) {
      ellipsis_line = lines;
    } else if (lines > 2) {
      EXPECT_FALSE(cursor.Current().IsHiddenDueToLayout());
    }
  }
  EXPECT_TRUE(lines > 2) << lines;
  EXPECT_EQ(ellipsis_line, 2);
  EXPECT_EQ(EllipsisOf(tree).CurrentText(), u"\u2026");
}

// The block's last line gets no ellipsis, as nothing is cut after it.
TEST(LineTruncatorTest, WebkitLineClampOfAllLines) {
  const InlineTreeForTest tree(
      u"<div style='-webkit-line-clamp: 2'>Hello<br>world</div>");
  LayOut(&tree.Block(), 800);
  for (InlineCursor cursor(tree.Block()); cursor; cursor.MoveToNext()) {
    EXPECT_FALSE(cursor.Current().IsEllipsis());
  }
}

}  // namespace
}  // namespace mitto
