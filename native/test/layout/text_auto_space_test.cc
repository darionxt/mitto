// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of `text-autospace`: which texts may get it, where it goes, and
// how far it moves the characters after it. They are Blink's, with the widths
// of the fonts measured rather than written down.
//
// Upstream: third_party/blink/renderer/core/layout/inline/text_auto_space_test.cc

#include "mitto/layout/inline/text_auto_space.h"

#include <stdint.h>

#include <cmath>
#include <string>
#include <string_view>
#include <vector>

#include "base/containers/span.h"
#include "base/strings/strcat.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/shape_result.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/layout/inline/inline_item.h"
#include "mitto/layout/inline/inline_node.h"
#include "mitto/layout/inline/inline_node_data.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/style_font.h"
#include "mitto/test/layout/inline_tree_for_test.h"
#include "mitto/test/unit_test.h"

namespace mitto {
namespace {

struct AutoSpaceCallback : public TextAutoSpace::Callback {
  void DidApply(
      base::span<const fonts::OffsetWithSpacing> applied_offsets) final {
    for (const fonts::OffsetWithSpacing& offset : applied_offsets) {
      offsets.push_back(offset.offset);
    }
  }

  std::vector<uint32_t> offsets;
};

std::u16string ContainerMarkup(std::u16string_view html,
                               std::u16string_view container_css = {}) {
  return base::StrCat({u"<div style='text-autospace: normal; font-size: 10px; ",
                       container_css, u"'>", html, u"</div>"});
}

// The data of the block's text, once its layout has shaped it and added the
// spacing.
InlineNodeData& DataOf(const InlineTreeForTest& tree) {
  tree.Update();
  InlineNodeData* const data = tree.Block().GetInlineNodeData();
  CHECK(data);
  return *data;
}

std::vector<uint32_t> AutoSpaceOffsets(std::u16string_view html,
                                       std::u16string_view container_css) {
  const InlineTreeForTest tree(ContainerMarkup(html, container_css));
  InlineNodeData& node_data = DataOf(tree);
  TextAutoSpace auto_space(node_data);
  AutoSpaceCallback callback;
  auto_space.SetCallbackForTesting(&callback);
  auto_space.ApplyIfNeeded(InlineNode(&tree.Block()), node_data,
                           node_data.has_ruby);
  return callback.offsets;
}

// This tests: 1) how well the `MayApply` optimization can reject unapplicable
// data early, and 2) if it doesn't miss cases where it must apply.
struct MayApplyData {
  std::u16string_view string;
  bool may_apply;
};
constexpr MayApplyData kMayApplyData[] = {
    {u"English", false},
    {u"Caf\u00E9", false},
    // Common characters > U+00FF: ZWSP, ORC.
    {u"\u200B\uFFFC", false},
    // Curly quotation marks.
    {u"\u2018\u2019\u201C\u201D", false},
    // CJK ideographic characters.
    {u"水", true},
};

TEST(TextAutoSpaceTest, MayApply) {
  for (const MayApplyData& test : kMayApplyData) {
    SCOPED_TRACE(test.string);
    const InlineTreeForTest tree(ContainerMarkup(test.string));
    const TextAutoSpace auto_space(DataOf(tree));
    EXPECT_EQ(auto_space.MayApply(), test.may_apply);
  }
}

// End to end test for text-autospace. Blink's Ahem is 10 pixels wide for every
// character; here the places are those without the spacing, moved by it.
TEST(TextAutoSpaceTest, InsertSpacing) {
  constexpr std::u16string_view kText = u"AAAあああa";
  const InlineTreeForTest plain(
      ContainerMarkup(kText, u"text-autospace: no-autospace"));
  const InlineTreeForTest spaced(ContainerMarkup(kText));
  const InlineItems& plain_items = DataOf(plain).items;
  const InlineItems& spaced_items = DataOf(spaced).items;
  ASSERT_EQ(plain_items.size(), 1u);
  ASSERT_EQ(spaced_items.size(), 1u);
  const fonts::ShapeResult& plain_result =
      plain_items[0]->TextShapeResult()->data;
  const fonts::ShapeResult& spaced_result =
      spaced_items[0]->TextShapeResult()->data;
  const float spacing = spaced.Block()
                            .Style()
                            .GetFont()
                            ->GetFont()
                            .PrimaryFont()
                            .TextAutoSpaceInlineSize();
  const std::vector<float> expected_spacing{
      0, 0, 0, spacing, spacing, spacing, 2 * spacing};
  ASSERT_EQ(expected_spacing.size(), kText.size());
  for (uint32_t i = 0; i < kText.size(); i++) {
    const float added =
        spaced_result.PositionForOffset(i) - plain_result.PositionForOffset(i);
    EXPECT_TRUE(std::abs(added - expected_spacing[i]) <= 1e-4)
        << "unexpected width at position i of" << i << added;
  }
  EXPECT_TRUE(std::abs(spaced_result.Width() - plain_result.Width() -
                       2 * spacing) <= 1e-4);
}

struct HtmlData {
  std::u16string_view html;
  std::vector<uint32_t> offsets;
  std::u16string_view container_css = {};
};

TEST(TextAutoSpaceTest, Apply) {
  const HtmlData kHtmlData[] = {
      {u"ああああ", {}},
      {u"English only", {}},
      {u"Abcあああ", {3}},
      {u"123あああ", {3}},
      {u"あああAbc", {3}},
      {u"あああ123", {3}},
      {u"ああAああ", {2, 3}},
      {u"ああ1ああ", {2, 3}},
      {u"ああAbcああ", {2, 5}},
      {u"ああA12ああ", {2, 5}},
      // 10
      {u"ああ123ああ", {2, 5}},
      {u"あ\U000739AD", {}},
      {u"<span>ああ</span>Aああ", {2, 3}},
      {u"<span>ああA</span>ああ", {2, 3}},
      {u"ああ<span>A</span>ああ", {2, 3}},
      {u"ああ<span>Aああ</span>", {2, 3}},
      {u"ああ 12 ああ", {}},
      {u"あ<span style='text-autospace: no-autospace'>1</span>2", {}},
      {u"あ<span style='text-autospace: no-autospace'>あ</span>2", {}},
      {u"あAあ", {}, u"writing-mode: vertical-rl; text-orientation: upright"},
      // 20
      {u"あ1あ", {}, u"writing-mode: vertical-rl; text-orientation: upright"},
      {u"あ<span style='text-orientation: upright'>1</span>あ",
       {},
       u"writing-mode: vertical-rl"},
      // The following tests are testing the RTL/LTR mixed layout. Whether to
      // add spacing at the boundary would be determined after line breaking,
      // when the adjacent runs are determined. LTR RTL LTR
      {u"ああ\u05D0ああ", {2, 3}},
      {u"あ<span>あ\u05D0あ</span>あ", {2, 3}},
      // RTL LTR RTL
      {u"\u05D0ああ\u05D0あ", {1, 3, 4}},
      {u"ああ<span>\u05D0</span>ああ", {2, 3}},
      {u"\u05D0ああ\u05D0あ", {1, 3, 4}},
      // Marks
      {u"あ\u3099X", {2}},  // Combining Katakana-Hiragana Voiced Sound Mark
      {u"あ\u309BX", {2}},  // Katakana-Hiragana Voiced Sound Mark
      {u"\u8279\uFE00\u8279\uFE01X", {4}},          // VS
      {u"\u795E\U000E0100\u793E\U000E0101X", {6}},  // IVS
      {u"<ruby>\u6F22<rt>kan</rt></ruby>\u5B57", {}},
      {u"<ruby>\u6F22<rt>\u304B\u3093</rt></ruby>abc", {5}},
  };
  for (const HtmlData& test : kHtmlData) {
    SCOPED_TRACE(test.html);
    EXPECT_EQ(AutoSpaceOffsets(test.html, test.container_css), test.offsets);
  }
}

}  // namespace
}  // namespace mitto
