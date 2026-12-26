// Parts of a text, as `::first-letter` cuts it: where their text comes from,
// what `text-transform` makes of it, and which offsets of the node's data
// their characters have in the lines.

#include "mitto/layout/layout_text_fragment.h"

#include <stdint.h>

#include <string>

#include "base/memory/scoped_refptr.h"
#include "mitto/dom/node.h"
#include "mitto/dom/text.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/inline/offset_mapping.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_text.h"
#include "mitto/test/layout/inline_tree_for_test.h"
#include "mitto/test/unit_test.h"

namespace mitto {
namespace {

// Puts the rest of the block's first text from `start` in the place of its
// box, as `::first-letter` leaves it after the first letter.
LayoutTextFragment& CutFirstText(const InlineTreeForTest& tree,
                                 uint32_t start) {
  auto& text = To<LayoutText>(*tree.Block().FirstChild());
  const std::u16string data = text.OriginalText();
  Node* const node = text.GetNode();
  LayoutObject& parent = *text.Parent();
  LayoutObject* const next = text.NextSibling();
  text.Remove();
  LayoutTextFragment* const rest = LayoutTextFragment::Create(
      node, data, start, static_cast<uint32_t>(data.size()) - start);
  rest->SetIsRemainingTextLayoutObject(true);
  rest->SetStyle(base::WrapRefCounted(&parent.Style()));
  parent.AddChild(rest, next);
  return *rest;
}

TEST(LayoutTextFragmentTest, RestHasItsNodesOffsets) {
  const InlineTreeForTest tree(u"<div>abc def</div>");
  const LayoutTextFragment& rest = CutFirstText(tree, 1);
  EXPECT_EQ(rest.Start(), 1u);
  EXPECT_EQ(rest.FragmentLength(), 6u);
  EXPECT_EQ(rest.TextStartOffset(), 1u);
  EXPECT_EQ(rest.OriginalText(), u"bc def");
  EXPECT_EQ(rest.CompleteText(), u"abc def");
  const Node& node = *rest.GetNode();
  EXPECT_TRUE(rest.AssociatedTextNode() == &node);

  tree.Update();
  EXPECT_EQ(tree.Text(), u"bc def");
  EXPECT_EQ(tree.Units(), "[1-7=0-6]");
  const OffsetMapping& mapping = tree.Mapping();
  EXPECT_TRUE(mapping.GetMappingUnitForPosition(node, 0) == nullptr);
  const OffsetMappingUnit* const unit =
      mapping.GetMappingUnitForPosition(node, 4);
  ASSERT_TRUE(unit);
  EXPECT_EQ(unit->ConvertDOMOffsetToTextContent(4), 3u);
}

// The first letter's part has no node, and here no pseudo-element that would
// know its text node.
TEST(LayoutTextFragmentTest, AnonymousPartStartsAtZero) {
  const InlineTreeForTest tree(u"<div>bc</div>");
  LayoutTextFragment* const letter = LayoutTextFragment::CreateAnonymous(
      tree.Block().GetDocument(), u"abc", 0, 1);
  EXPECT_TRUE(letter->AssociatedTextNode() == nullptr);
  EXPECT_EQ(letter->OriginalText(), u"a");
  EXPECT_EQ(letter->CompleteText(), u"abc");
  EXPECT_EQ(letter->TextStartOffset(), 0u);

  letter->SetStyle(base::WrapRefCounted(&tree.Block().Style()));
  tree.Block().AddChild(letter, tree.Block().FirstChild());
  tree.Update();
  EXPECT_EQ(tree.Text(), u"abc");
  EXPECT_EQ(tree.Units(), "[0-1=0-1] [0-2=1-3]");
  const Node& node = *To<LayoutText>(*letter->NextSibling()).GetNode();
  EXPECT_EQ(tree.Mapping().GetMappingUnitsForNode(node).size(), 1u);
}

// `text-transform: capitalize` goes by the character before the part in the
// node's data, a supplementary one whole.
TEST(LayoutTextFragmentTest, CapitalizeLooksBeforeItsStart) {
  const InlineTreeForTest in_word(
      u"<div style='text-transform: capitalize'>ab cd</div>");
  EXPECT_EQ(CutFirstText(in_word, 1).TransformedText(), u"b Cd");
  const InlineTreeForTest after_space(
      u"<div style='text-transform: capitalize'>ab cd</div>");
  EXPECT_EQ(CutFirstText(after_space, 3).TransformedText(), u"Cd");
  // U+1D400 MATHEMATICAL BOLD CAPITAL A is a letter, unlike its low surrogate.
  const InlineTreeForTest supplementary(
      u"<div style='text-transform: capitalize'>\U0001D400b</div>");
  EXPECT_EQ(CutFirstText(supplementary, 2).TransformedText(), u"b");
}

// As in Blink, a part given its text again transforms it again, from where the
// part started until then.
TEST(LayoutTextFragmentTest, SameTextTransformsFromTheOldStart) {
  const InlineTreeForTest tree(
      u"<div style='text-transform: capitalize'>ab cd</div>");
  LayoutTextFragment& rest = CutFirstText(tree, 3);
  EXPECT_EQ(rest.TransformedText(), u"Cd");
  // From 3, after the space.
  rest.SetTextFragment(u"cd", 1, 2);
  EXPECT_EQ(rest.TransformedText(), u"Cd");
  // From 1, after the "a".
  rest.SetTextFragment(u"cd", 3, 2);
  EXPECT_EQ(rest.TransformedText(), u"cd");
}

// A part cut again keeps its new place, and a new text is all of it once there
// is no first letter to cut from it.
TEST(LayoutTextFragmentTest, NewTextIsAllOfIt) {
  const InlineTreeForTest tree(u"<div>abc def</div>");
  LayoutTextFragment& rest = CutFirstText(tree, 1);
  rest.SetTextFragment(u"c def", 2, 5);
  EXPECT_EQ(rest.Start(), 2u);
  EXPECT_EQ(rest.FragmentLength(), 5u);
  EXPECT_EQ(rest.OriginalText(), u"c def");

  rest.SetIsRemainingTextLayoutObject(false);
  rest.SetText(u"xyz");
  EXPECT_EQ(rest.Start(), 0u);
  EXPECT_EQ(rest.FragmentLength(), 3u);
  EXPECT_EQ(rest.OriginalText(), u"xyz");

  rest.SetContentString(u"uv");
  EXPECT_EQ(rest.ContentString(), u"uv");
  EXPECT_EQ(rest.OriginalText(), u"uv");
  EXPECT_EQ(rest.FragmentLength(), 2u);
}

}  // namespace
}  // namespace mitto
