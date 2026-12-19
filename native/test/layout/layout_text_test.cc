// What `text-transform` and `-webkit-text-security` make of a text, and which
// of its characters is which of the original ones.

#include "mitto/layout/layout_text.h"

#include <stdint.h>

#include <string>
#include <string_view>

#include "mitto/layout/casting.h"
#include "mitto/layout/layout_object.h"
#include "mitto/test/layout/box_tree_for_test.h"
#include "mitto/test/layout/inline_tree_for_test.h"
#include "mitto/test/unit_test.h"
#include "mitto/text/text_offset_map.h"

namespace mitto {

namespace {

// The text of the block's first child.
LayoutText& FirstText(const InlineTreeForTest& tree) {
  return *To<LayoutText>(tree.Block().FirstChild());
}

TEST(LayoutTextTest, TextOfNoTransform) {
  InlineTreeForTest tree(u"<div>aB</div>");
  EXPECT_EQ(FirstText(tree).TransformedText(), u"aB");
  EXPECT_FALSE(FirstText(tree).GetTextOffsetMap());
}

TEST(LayoutTextTest, Uppercase) {
  InlineTreeForTest tree(
      u"<div style='text-transform: uppercase'>a\u00DFb<br></div>");
  LayoutText& text = FirstText(tree);
  EXPECT_EQ(text.OriginalText(), u"a\u00DFb");
  EXPECT_EQ(text.TransformedText(), u"ASSB");
  ASSERT_TRUE(text.GetTextOffsetMap());
  EXPECT_EQ(tree.Text(), u"ASSB\n");

  // Nothing maps where each letter stays one.
  text.SetText(u"abc");
  EXPECT_EQ(text.TransformedText(), u"ABC");
  EXPECT_FALSE(text.GetTextOffsetMap());

  // Another style gives the original text back.
  InlineTreeForTest::AddStyle(text, "text-transform: none");
  EXPECT_EQ(text.TransformedText(), u"abc");
}

// Georgian text in capitals has another meaning than the others'.
TEST(LayoutTextTest, UppercaseLeavesGeorgian) {
  InlineTreeForTest tree(
      u"<div style='text-transform: uppercase'>\u10D0a</div>");
  EXPECT_EQ(FirstText(tree).TransformedText(), u"\u10D0A");
}

// A word may go on in another element.
TEST(LayoutTextTest, CapitalizeAcrossElements) {
  InlineTreeForTest tree(
      u"<div style='text-transform: capitalize'>hel<span>lo wor</span>ld"
      u"<span style='display: inline-block'>in</span>side</div>");
  EXPECT_EQ(tree.Text(), u"Hello World\uFFFCside");
}

// The first letter of a text is that of a word or not by what is before it.
TEST(LayoutTextTest, CapitalizeAgainWithAnotherTextBefore) {
  InlineTreeForTest tree(
      u"<div style='text-transform: capitalize'>b<!---->c</div>");
  LayoutObject* const last = tree.Block().LastChild();
  EXPECT_EQ(tree.Text(), u"Bc");
  tree.Add(tree.Block(), u" ", last);
  To<LayoutText>(last)->PreviousTextMayHaveChanged();
  EXPECT_EQ(tree.Text(), u"B C");
}

TEST(LayoutTextTest, TextSecurity) {
  InlineTreeForTest tree(
      u"<div style='-webkit-text-security: disc'>a b\u0301<br></div>");
  LayoutText& text = FirstText(tree);
  // A letter with its accent is one.
  EXPECT_EQ(text.TransformedText(), u"\u2022\u2022\u2022");
  ASSERT_TRUE(text.GetTextOffsetMap());
  EXPECT_EQ(tree.Text(), u"\u2022\u2022\u2022\n");
  EXPECT_EQ(tree.Units(), "[0-2=0-2 2-4~2-3] [0-1=3-4]");

  InlineTreeForTest::AddStyle(text, "-webkit-text-security: circle");
  EXPECT_EQ(text.TransformedText(), u"\u25E6\u25E6\u25E6");
  InlineTreeForTest::AddStyle(text, "-webkit-text-security: square");
  EXPECT_EQ(text.TransformedText(), u"\u25A0\u25A0\u25A0");
}

// The two go one after the other.
TEST(LayoutTextTest, TextSecurityOfTransformedText) {
  InlineTreeForTest tree(
      u"<div style='text-transform: uppercase; -webkit-text-security: disc'>"
      u"\u00DFa</div>");
  EXPECT_EQ(FirstText(tree).TransformedText(), u"\u2022\u2022\u2022");
  EXPECT_EQ(tree.Units(), "[0-1~0-2 1-2=2-3]");
}

}  // namespace

}  // namespace mitto
