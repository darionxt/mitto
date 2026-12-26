// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The text of a block: what it is collected from and when, where its direction
// changes, which of it is shaped as one, and whether its lines are laid out as
// Chrome's are. The tests with a name that Blink has are Blink's.
//
// Upstream: third_party/blink/renderer/core/layout/inline/inline_node_test.cc

#include "mitto/layout/inline/inline_node.h"

#include <stddef.h>
#include <stdint.h>

#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "base/functional/function_ref.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/dom/element.h"
#include "mitto/fonts/orientation_iterator.h"
#include "mitto/fonts/run_segmenter.h"
#include "mitto/fonts/shape_result.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/inline/hyphen_result.h"
#include "mitto/layout/inline/inline_item.h"
#include "mitto/layout/inline/inline_node_data.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_text.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/style_text_types.h"
#include "mitto/test/layout/box_tree_for_test.h"
#include "mitto/test/layout/inline_tree_for_test.h"
#include "mitto/test/unit_test.h"
#include "mitto/text/text_direction.h"
#include "third_party/icu/source/common/unicode/uscript.h"

namespace mitto {

namespace {

// The unit of a glyph's advance.
constexpr int32_t kPixel = 1 << 16;

// How wide the glyphs of all of the block's text are.
int32_t TextWidth(std::u16string_view markup) {
  InlineTreeForTest tree(markup);
  const InlineItems& items = tree.Data().items;
  int32_t width = 0;
  for (size_t i = 0; i < items.size(); ++i) {
    if (!items[i]->TextShapeResult()) {
      continue;
    }
    for (const fonts::ShapedRun& run :
         items[i]->TextShapeResult()->data.runs()) {
      for (const fonts::ShapedGlyph& glyph : run.glyphs) {
        width += glyph.advance;
      }
    }
  }
  return width;
}

constexpr std::u16string_view kSiblings =
    u"<div id=container><span id=previous></span><span id=parent>old</span>"
    u"<span id=next></span></div>";

// Which of the boxes with those ids need their text collected again.
std::u16string NeedCollecting(const InlineTreeForTest& tree) {
  std::u16string dirty;
  for (const std::u16string_view id :
       {u"container", u"previous", u"parent", u"next"}) {
    if (tree.BoxOf(id).NeedsCollectInlines()) {
      if (!dirty.empty()) {
        dirty += u' ';
      }
      dirty += id;
    }
  }
  return dirty;
}

// Restyles a box with what BoxTreeForTest does not declare.
void Restyle(LayoutObject& box,
             base::FunctionRef<void(ComputedStyleBuilder&)> set) {
  ComputedStyleBuilder builder(box.Style());
  set(builder);
  box.SetStyle(builder.BuildStyle());
}

// Restyles a box as Blink does one that begins or ends floating or being
// positioned out of flow: Element::RecalcOwnStyle() takes it out of the box
// tree, gives it the style and puts it back where it was.
void Reinsert(LayoutObject& box, std::string_view declarations) {
  LayoutObject* const parent = box.Parent();
  LayoutObject* const next = box.NextSibling();
  box.Remove();
  InlineTreeForTest::AddStyle(box, declarations);
  parent->AddChild(&box, next);
}

TEST(InlineNodeTest, CollectInlinesText) {
  InlineTreeForTest tree(u"<div>Hello <span>inline</span> world.</div>");
  EXPECT_FALSE(tree.Data().is_bidi_enabled);
  EXPECT_FALSE(tree.Data().has_non_latin1_characters);
  EXPECT_EQ(tree.Text(), u"Hello inline world.");
  EXPECT_EQ(tree.Items(),
            "text(0,6) open(6,6) text(6,12) close(12,12) text(12,19)");
}

TEST(InlineNodeTest, CollectInlinesBR) {
  InlineTreeForTest tree(u"<div>Hello<br>World</div>");
  EXPECT_EQ(tree.Text(), u"Hello\nWorld");
  EXPECT_FALSE(tree.Data().is_bidi_enabled);
  EXPECT_EQ(tree.Items(), "text(0,5) control(5,6) text(6,11)");
  EXPECT_TRUE(tree.Data().items[1]->IsForcedLineBreak());
}

TEST(InlineNodeTest, CollectInlinesFloat) {
  InlineTreeForTest tree(
      u"<div>abc<span style='float: right'>DEF</span>ghi"
      u"<span style='float: left'>JKL</span>mno</div>");
  EXPECT_EQ(tree.Text(), u"abcghimno");
  EXPECT_EQ(tree.Items(),
            "text(0,3) float(3,3) text(3,6) float(6,6) text(6,9)");
  EXPECT_TRUE(tree.Data().has_floats);
  EXPECT_FALSE(tree.Data().is_block_level);
}

TEST(InlineNodeTest, CollectInlinesInlineBlock) {
  InlineTreeForTest tree(
      u"<div>abc<span style='display: inline-block'>DEF</span>jkl</div>");
  EXPECT_EQ(tree.Text(), u"abc\uFFFCjkl");
  EXPECT_EQ(tree.Items(), "text(0,3) atomic(3,4) text(4,7)");
  // What stands for the box is none of the text's characters.
  EXPECT_FALSE(tree.Data().has_non_latin1_characters);
  EXPECT_FALSE(tree.Data().is_bidi_enabled);
}

TEST(InlineNodeTest, CollectInlinesUTF16) {
  InlineTreeForTest tree(u"<div>Hello \u3042</div>");
  EXPECT_FALSE(tree.Data().is_bidi_enabled);
  EXPECT_TRUE(tree.Data().has_non_latin1_characters);
}

// U+10000, of Linear B, reads from the left to the right. Only the whole text
// shows that, as either half of it may be one of a character that does not.
TEST(InlineNodeTest, CollectInlinesMaybeRtl) {
  InlineTreeForTest tree(u"<div>Hello \U00010000</div>");
  EXPECT_FALSE(tree.Data().is_bidi_enabled);
  EXPECT_EQ(tree.ItemsWithLevels(), "text(0,8):0");
}

TEST(InlineNodeTest, CollectInlinesRtl) {
  InlineTreeForTest tree(u"<div>Hello \u05E2</div>");
  EXPECT_TRUE(tree.Data().is_bidi_enabled);
  EXPECT_EQ(tree.Data().base_direction, TextDirection::kLtr);
}

TEST(InlineNodeTest, CollectInlinesRtlWithSpan) {
  InlineTreeForTest tree(
      u"<div dir=rtl>\u05E2 <span>\u05E2</span> \u05E2</div>");
  EXPECT_TRUE(tree.Data().is_bidi_enabled);
  EXPECT_EQ(tree.Data().base_direction, TextDirection::kRtl);
  EXPECT_EQ(tree.ItemsWithLevels(),
            "text(0,2):1 open(2,2):1 text(2,3):1 close(3,3):1 text(3,5):1");
}

TEST(InlineNodeTest, CollectInlinesMixedText) {
  InlineTreeForTest tree(u"<div>Hello, \u05E2 <span>\u05E2</span></div>");
  EXPECT_TRUE(tree.Data().is_bidi_enabled);
  EXPECT_EQ(tree.ItemsWithLevels(),
            "text(0,7):0 text(7,9):1 open(9,9):1 text(9,10):1 close(10,10):1");
}

TEST(InlineNodeTest, CollectInlinesMixedTextEndWithON) {
  InlineTreeForTest tree(u"<div>Hello, \u05E2 <span>\u05E2!</span></div>");
  EXPECT_EQ(tree.ItemsWithLevels(),
            "text(0,7):0 text(7,9):1 open(9,9):1 text(9,10):1 text(10,11):0 "
            "close(11,11):0");
}

TEST(InlineNodeTest, SegmentASCII) {
  InlineTreeForTest tree(u"<div>Hello</div>");
  EXPECT_EQ(tree.ItemsWithLevels(), "text(0,5):0");
}

TEST(InlineNodeTest, SegmentHebrew) {
  InlineTreeForTest tree(u"<div>\u05E2\u05D1\u05E8\u05D9\u05EA</div>");
  EXPECT_EQ(tree.ItemsWithLevels(), "text(0,5):1");
}

TEST(InlineNodeTest, SegmentSplit1To2) {
  InlineTreeForTest tree(u"<div>Hello \u05E2\u05D1\u05E8\u05D9\u05EA</div>");
  EXPECT_EQ(tree.ItemsWithLevels(), "text(0,6):0 text(6,11):1");
}

TEST(InlineNodeTest, SegmentSplit3To4) {
  InlineTreeForTest tree(
      u"<div>Hel<!---->lo \u05E2<!---->\u05D1\u05E8\u05D9\u05EA</div>");
  EXPECT_EQ(tree.ItemsWithLevels(),
            "text(0,3):0 text(3,6):0 text(6,7):1 text(7,11):1");
}

TEST(InlineNodeTest, SegmentBidiOverride) {
  InlineTreeForTest tree(
      u"<div>Hello <span style='unicode-bidi: bidi-override; "
      u"direction: rtl'>ABC</span></div>");
  EXPECT_EQ(tree.Text(), u"Hello \u202EABC\u202C");
  EXPECT_EQ(tree.ItemsWithLevels(),
            "text(0,6):0 bidi(6,7):1 open(7,7):1 text(7,10):1 close(10,10):1 "
            "bidi(10,11):0");
}

TEST(InlineNodeTest, SegmentBidiIsolate) {
  InlineTreeForTest tree(
      u"<div>Hello <span dir=rtl>\u05E2\u05D1\u05E8\u05D9\u05EA "
      u"<span dir=ltr>A</span>\u05E2\u05D1\u05E8\u05D9\u05EA</span> World"
      u"</div>");
  EXPECT_EQ(tree.ItemsWithLevels(),
            "text(0,6):0 bidi(6,7):0 open(7,7):1 text(7,13):1 bidi(13,14):1 "
            "open(14,14):2 text(14,15):2 close(15,15):2 bidi(15,16):1 "
            "text(16,21):1 close(21,21):1 bidi(21,22):0 text(22,28):0");
}

// A float is an object among the characters for the directions, though it is
// none in the text.
TEST(InlineNodeTest, SegmentBidiWithFloats) {
  InlineTreeForTest tree(
      u"<div>\u05E2<span style='float: left'></span>\u05E2"
      u"<span style='position: absolute'></span>abc</div>");
  EXPECT_EQ(tree.Text(), u"\u05E2\u05E2abc");
  EXPECT_EQ(tree.ItemsWithLevels(),
            "text(0,1):1 float(1,1):1 text(1,2):1 positioned(2,2):0 "
            "text(2,5):0");
}

TEST(InlineNodeTest, SegmentBidiPlaintext) {
  const std::u16string text =
      u"<div style='direction: rtl; unicode-bidi: plaintext'>";
  InlineTreeForTest latin(text + u"abc!</div>");
  EXPECT_FALSE(latin.Data().is_bidi_enabled);
  EXPECT_EQ(latin.Data().base_direction, TextDirection::kLtr);
  InlineTreeForTest hebrew(text + u"\u05E2!</div>");
  EXPECT_TRUE(hebrew.Data().is_bidi_enabled);
  EXPECT_EQ(hebrew.Data().base_direction, TextDirection::kRtl);
  EXPECT_EQ(hebrew.ItemsWithLevels(), "text(0,2):1");
}

// The overriding character is closed before a line ends, and opened after it.
TEST(InlineNodeTest, AssociatedItemsWithControlItem) {
  InlineTreeForTest tree(
      u"<pre style='unicode-bidi: bidi-override'>ab\nde</pre>");
  EXPECT_EQ(tree.Items(),
            "bidi(0,1) text(1,3) bidi(3,4) control(4,5) bidi(5,6) text(6,8) "
            "bidi(8,9)");
}

TEST(InlineNodeTest, NeedsCollectInlinesOnSetText) {
  InlineTreeForTest tree(kSiblings);
  tree.Update();
  EXPECT_EQ(NeedCollecting(tree), u"");
  auto* const text = To<LayoutText>(tree.BoxOf(u"parent").SlowFirstChild());
  EXPECT_FALSE(text->NeedsCollectInlines());

  text->SetText(u"new");
  EXPECT_TRUE(text->NeedsCollectInlines());
  EXPECT_EQ(NeedCollecting(tree), u"container parent");
  EXPECT_EQ(tree.Text(), u"new");
  EXPECT_FALSE(text->NeedsCollectInlines());
  EXPECT_EQ(NeedCollecting(tree), u"");
}

// The characters that a transform makes another number of keep their places.
TEST(InlineNodeTest, SetTextWithOffsetWithTextTransform) {
  InlineTreeForTest tree(
      u"<div style='text-transform: uppercase'>\u00DFX</div>");
  EXPECT_EQ(tree.Text(), u"SSX");
  To<LayoutText>(tree.Block().FirstChild())->SetText(u"\u00DF");
  EXPECT_EQ(tree.Text(), u"SS");
}

TEST(InlineNodeTest, NeedsCollectInlinesOnStyle) {
  InlineTreeForTest tree(kSiblings);
  tree.Update();
  InlineTreeForTest::AddStyle(tree.BoxOf(u"parent"), "font-size: 32px");
  EXPECT_EQ(NeedCollecting(tree), u"container parent");
  tree.Update();
  InlineTreeForTest::AddStyle(tree.Block(), "unicode-bidi: bidi-override");
  EXPECT_EQ(NeedCollecting(tree), u"container");
  EXPECT_EQ(tree.Text(), u"\u202Dold\u202C");
}

TEST(InlineNodeTest, NeedsCollectInlinesOnInsert) {
  for (const std::u16string_view markup :
       {u"new", u"<span></span>", u"<span style='position: absolute'></span>",
        u"<span style='float: left'></span>"}) {
    SCOPED_TRACE(markup);
    InlineTreeForTest tree(kSiblings);
    tree.Update();
    tree.Add(tree.BoxOf(u"parent"), markup);
    EXPECT_EQ(NeedCollecting(tree), u"container parent");
  }
}

// What a positioned box holds is not in the lines around it.
TEST(InlineNodeTest, NeedsCollectInlinesOnInsertToOutOfFlow) {
  InlineTreeForTest tree(
      u"<div id=container>a"
      u"<div id=positioned style='position: absolute'>b</div></div>");
  tree.Update();
  tree.Add(tree.BoxOf(u"positioned"), u"<div></div>");
  EXPECT_FALSE(tree.Block().NeedsCollectInlines());
}

TEST(InlineNodeTest, NeedsCollectInlinesOnRemove) {
  for (const std::u16string id :
       {u"span", u"positioned", u"float", u"inline-block", u"img"}) {
    SCOPED_TRACE(id);
    InlineTreeForTest tree(
        u"<div id=container><span id=previous></span><span id=parent>text"
        u"<span id=span>span</span>"
        u"<span id=positioned style='position: absolute'>positioned</span>"
        u"<span id=float style='float: left'>float</span>"
        u"<span id=inline-block style='display: inline-block'>block</span>"
        u"<img id=img></span><span id=next></span></div>");
    tree.Update();
    EXPECT_EQ(NeedCollecting(tree), u"");
    tree.BoxOf(id).Destroy();
    EXPECT_EQ(NeedCollecting(tree), u"container parent");
  }
}

// A box that begins to float, or to be positioned, leaves the text. Its display
// is then a block's, as style makes it.
TEST(InlineNodeTest, NeedsCollectInlinesOnLeavingTheFlow) {
  for (const std::string_view style :
       {"display: block; float: left", "display: block; position: absolute"}) {
    SCOPED_TRACE(style);
    InlineTreeForTest tree(
        u"<div>a<span id=box style='display: inline-block'>x</span>b</div>");
    EXPECT_EQ(tree.Text(), u"a\uFFFCb");
    Reinsert(tree.BoxOf(u"box"), style);
    EXPECT_TRUE(tree.Block().NeedsCollectInlines());
    EXPECT_TRUE(tree.Block().NeedsLayout());
    EXPECT_EQ(tree.Text(), u"ab");
  }
}

// A positioned block that comes back into the flow among lines puts the text
// before and after it in anonymous blocks.
TEST(InlineNodeTest, BlockReturningToTheFlowSplitsTheLines) {
  InlineTreeForTest tree(
      u"<div>a<div id=box style='position: absolute'>x</div>b</div>");
  EXPECT_EQ(tree.Text(), u"ab");
  Reinsert(tree.BoxOf(u"box"), "position: static");
  EXPECT_FALSE(tree.Block().ChildrenInline());
  tree.Update();
  const auto* const before =
      DynamicTo<LayoutBlockFlow>(tree.Block().FirstChild());
  ASSERT_TRUE(before);
  EXPECT_TRUE(before->IsAnonymousBlockFlow());
  ASSERT_TRUE(before->GetInlineNodeData());
  EXPECT_EQ(before->GetInlineNodeData()->text_content, u"a");
}

// Blink's text of the lines keeps a byte for each character while all are of
// Latin-1, and the character that stands for a box is not.
TEST(InlineNodeTest, TextContentIs8Bit) {
  EXPECT_TRUE(
      InlineTreeForTest(u"<div>caf\u00E9</div>").Data().text_content_is_8bit);
  EXPECT_FALSE(
      InlineTreeForTest(u"<div>\u05D0</div>").Data().text_content_is_8bit);
  EXPECT_FALSE(InlineTreeForTest(
                   u"<div>a<span style='display: inline-block'></span></div>")
                   .Data()
                   .text_content_is_8bit);
}

// For http://crbug.com/1116713
TEST(InlineNodeTest, MinMaxSizesNeedsLayout) {
  const InlineTreeForTest tree(u"<div style='width: 20px'> a <b>b</b></div>");
  tree.Update();
  auto& text = To<LayoutText>(*tree.Block().FirstChild());
  EXPECT_FALSE(text.NeedsLayout());

  text.SetText(u"Xa ");
  EXPECT_TRUE(text.NeedsLayout());

  tree.ContentSizes();
  EXPECT_TRUE(text.NeedsLayout());
}

TEST(InlineNodeTest, PlainLinesAreNoStandIn) {
  const InlineTreeForTest tree(
      u"<div>a <span>b</span> <span style='display: inline-block'>c</span>"
      u"<div style='float: left'>d</div></div>");
  EXPECT_FALSE(InlineNode(&tree.Block()).HasStandInLayout());
}

// What the lines are not laid out as Chrome's are for yet makes them a
// stand-in: the lines that `text-decoration` draws of a ruby base on the side
// of its annotations, whether the block, a box or a text asks for them.
TEST(InlineNodeTest, StandInLayoutOfDecoratedRubyBase) {
  for (const std::u16string_view markup : {
           u"<div style='text-decoration-line: overline'>"
           u"a<ruby>b<rt>c</rt></ruby></div>",
           u"<div><ruby><span style='text-decoration-line: overline'>b</span>"
           u"<rt>c</rt></ruby></div>",
           u"<div style='text-decoration-line: underline'>"
           u"<ruby style='ruby-position: under'>b<rt>c</rt></ruby></div>",
           u"<div style='writing-mode: vertical-rl; "
           u"text-decoration-line: underline'><ruby>b<rt>c</rt></ruby></div>",
           // The base of the outer ruby has an inner one.
           u"<div><ruby style='text-decoration-line: overline'>"
           u"<ruby style='ruby-position: under'>b<rt>c</rt></ruby>"
           u"<rt>d</rt></ruby></div>",
       }) {
    SCOPED_TRACE(markup);
    const InlineTreeForTest tree(markup);
    EXPECT_TRUE(InlineNode(&tree.Block()).HasStandInLayout());
  }
}

TEST(InlineNodeTest, RubyAndTextEmphasisAreNoStandIn) {
  for (const std::u16string_view markup : {
           u"<div>a<ruby>b<rt>c</rt></ruby></div>",
           u"<div>a<ruby>b</ruby></div>",
           u"<div>a<rt>b</rt></div>",
           u"<div style='text-emphasis-style: dot'>a</div>",
           u"<div>a<span style='text-emphasis-style: dot'>b</span></div>",
           // Lines on the other side, through the text, beside the ruby and in
           // the annotation move no annotation.
           u"<div style='text-decoration-line: underline'>"
           u"<ruby>b<rt>c</rt></ruby></div>",
           u"<div style='text-decoration-line: line-through'>"
           u"<ruby>b<rt>c</rt></ruby></div>",
           u"<div><span style='text-decoration-line: overline'>a</span>"
           u"<ruby>b<rt>c</rt></ruby></div>",
           u"<div><ruby>b<rt style='text-decoration-line: overline'>c</rt>"
           u"</ruby></div>",
       }) {
    SCOPED_TRACE(markup);
    const InlineTreeForTest tree(markup);
    EXPECT_FALSE(InlineNode(&tree.Block()).HasStandInLayout());
  }
}

// A text that changes its style is collected again, which the items tell.
TEST(InlineNodeTest, StandInLayoutOfRestyledText) {
  const InlineTreeForTest tree(u"<div>a</div>");
  const InlineNode node(&tree.Block());
  tree.Update();
  EXPECT_FALSE(node.HasStandInLayout());
  Restyle(*tree.Block().FirstChild(), [](ComputedStyleBuilder& builder) {
    builder.SetHyphens(Hyphens::kAuto);
  });
  EXPECT_TRUE(node.HasStandInLayout());
}

// ::first-line, ::first-letter and text-box-trim count from the block and from
// any box above the lines, when asked.
TEST(InlineNodeTest, StandInLayoutOfTheBlockAndAbove) {
  const auto pseudo = [](PseudoId pseudo_id) {
    PseudoIdFlags flags;
    flags.Set(pseudo_id);
    return flags.bits();
  };
  for (const uint32_t bits :
       {pseudo(kPseudoIdFirstLine), pseudo(kPseudoIdFirstLetter)}) {
    for (const bool on_block : {true, false}) {
      const InlineTreeForTest tree(u"<div>a</div>");
      const InlineNode node(&tree.Block());
      tree.Update();
      Restyle(on_block ? tree.Block() : *tree.Block().Parent(),
              [bits](ComputedStyleBuilder& builder) {
                builder.SetPseudoElementStyles(bits);
              });
      EXPECT_TRUE(node.HasStandInLayout());
    }
  }
  const InlineTreeForTest tree(u"<div>a</div>");
  tree.Update();
  Restyle(*tree.Block().Parent(), [](ComputedStyleBuilder& builder) {
    builder.SetTextBoxTrim(ETextBoxTrim::kTrimBoth);
  });
  EXPECT_TRUE(InlineNode(&tree.Block()).HasStandInLayout());
}

// `text-fit` counts from the block alone, as the blocks inside inherit it, and
// only where Chrome fits the text: in no block with a float or ruby.
TEST(InlineNodeTest, StandInLayoutOfTextFit) {
  const auto fit = [](LayoutObject& box, TextFitType type) {
    Restyle(box, [type](ComputedStyleBuilder& builder) {
      builder.SetTextFit({.type = type});
    });
  };
  for (const TextFitType type : {TextFitType::kGrow, TextFitType::kShrink}) {
    const InlineTreeForTest tree(u"<div>a</div>");
    const InlineNode node(&tree.Block());
    tree.Update();
    fit(tree.Block(), type);
    EXPECT_TRUE(node.HasStandInLayout());
    fit(tree.Block(), TextFitType::kNone);
    EXPECT_FALSE(node.HasStandInLayout());
    fit(*tree.Block().Parent(), type);
    EXPECT_FALSE(node.HasStandInLayout());
  }
  for (const std::u16string_view markup : {
           u"<div>a<div style='float: left'>b</div></div>",
           u"<div>a<ruby>b<rt>c</rt></ruby></div>",
       }) {
    SCOPED_TRACE(base::UTF16ToUTF8(markup));
    const InlineTreeForTest tree(markup);
    tree.Update();
    fit(tree.Block(), TextFitType::kGrow);
    EXPECT_FALSE(InlineNode(&tree.Block()).HasStandInLayout());
  }
}

// Vertical text is shaped as Blink's is, in the block and in a box of it.
TEST(InlineNodeTest, VerticalTextIsNoStandIn) {
  for (const std::u16string_view markup : {
           u"<div style='writing-mode: vertical-rl'>a</div>",
           u"<div>a <span style='writing-mode: vertical-lr'>b</span></div>",
           u"<div style='writing-mode: sideways-rl'>a</div>",
       }) {
    SCOPED_TRACE(base::UTF16ToUTF8(markup));
    const InlineTreeForTest tree(markup);
    EXPECT_FALSE(InlineNode(&tree.Block()).HasStandInLayout());
  }
}

// `text-wrap: balance` and `pretty` break lines as Blink's do.
TEST(InlineNodeTest, BalanceAndPrettyAreNoStandIn) {
  for (const std::u16string_view markup : {
           u"<div style='text-wrap: balance'>a b c</div>",
           u"<div style='text-wrap: pretty'>a b c</div>",
       }) {
    SCOPED_TRACE(base::UTF16ToUTF8(markup));
    const InlineTreeForTest tree(markup);
    EXPECT_FALSE(InlineNode(&tree.Block()).HasStandInLayout());
  }
}

TEST(InlineNodeTest, SpaceRestoredByInsertingWord) {
  InlineTreeForTest tree(u"<div>before <span id=x></span> after</div>");
  EXPECT_EQ(tree.Text(), u"before after");
  tree.Add(tree.BoxOf(u"x"), u"mid");
  EXPECT_EQ(tree.Text(), u"before mid after");
}

TEST(InlineNodeTest, RemoveInlineNodeDataIfBlockBecomesEmpty) {
  InlineTreeForTest tree(u"<div><b id=remove><i>foo</i></b></div>");
  tree.Update();
  EXPECT_TRUE(tree.Block().GetInlineNodeData());
  tree.BoxOf(u"remove").Destroy();
  tree.Update();
  EXPECT_FALSE(tree.Block().GetInlineNodeData());
}

TEST(InlineNodeTest, RemoveInlineNodeDataIfBlockObtainsBlockChild) {
  InlineTreeForTest tree(u"<div><b><i>foo</i></b></div>");
  tree.Update();
  EXPECT_TRUE(tree.Block().GetInlineNodeData());
  tree.Add(tree.Block(), u"<div></div>");
  EXPECT_FALSE(tree.Block().GetInlineNodeData());
}

// The isolate ends before the newline and begins again after it.
TEST(InlineNodeTest, PreservedNewlineWithBidiAndRelayout) {
  InlineTreeForTest tree(
      u"<pre>foo<span style='unicode-bidi: isolate'>\n</span>bar<br></pre>");
  EXPECT_EQ(tree.Text(), u"foo\u2066\u2069\n\u2066\u2069bar\n");
  tree.Add(tree.Block(), u"baz");
  EXPECT_EQ(tree.Text(), u"foo\u2066\u2069\n\u2066\u2069bar\nbaz");
}

TEST(InlineNodeTest, PreservedNewlineWithRemovedBidiAndRelayout) {
  for (const std::u16string direction : {u"rtl", u"ltr"}) {
    SCOPED_TRACE(direction);
    InlineTreeForTest tree(u"<pre>foo<span id=span dir=" + direction +
                           u">\nbar</span></pre>");
    const std::u16string isolate = direction == u"rtl" ? u"\u2067" : u"\u2066";
    EXPECT_EQ(tree.Text(),
              u"foo" + isolate + u"\u2069\n" + isolate + u"bar\u2069");
    InlineTreeForTest::AddStyle(tree.BoxOf(u"span"),
                                "direction: ltr; unicode-bidi: normal");
    EXPECT_EQ(tree.Text(), u"foo\nbar");
  }
}

// The newline goes away beside the new <wbr>.
TEST(InlineNodeTest, InsertedWBRWithLineBreakInRelayout) {
  InlineTreeForTest tree(u"<div><span>foo</span>\nbar</div>");
  EXPECT_EQ(tree.Text(), u"foo bar");
  tree.Add(tree.Block(), u"<wbr>", tree.Block().LastChild());
  EXPECT_EQ(tree.Text(), u"foo\u200Bbar");
}

TEST(InlineNodeTest, CollapsibleSpaceFollowingBRWithNoWrapStyle) {
  InlineTreeForTest tree(
      u"<div><span id=span style='white-space: pre'><br></span> </div>");
  EXPECT_EQ(tree.Text(), u"\n");
  LayoutObject& span = tree.BoxOf(u"span");
  InlineTreeForTest::AddStyle(span, "white-space: normal");
  InlineTreeForTest::AddStyle(*span.SlowFirstChild(), "white-space: normal");
  EXPECT_EQ(tree.Text(), u"\n");
}

TEST(InlineNodeTest, CollapsibleSpaceFollowingNewlineWithPreStyle) {
  InlineTreeForTest tree(
      u"<div><span id=span style='white-space: pre'>\n</span> </div>");
  EXPECT_EQ(tree.Text(), u"\n");
  LayoutObject& span = tree.BoxOf(u"span");
  InlineTreeForTest::AddStyle(span, "white-space: normal");
  InlineTreeForTest::AddStyle(*span.SlowFirstChild(), "white-space: normal");
  EXPECT_EQ(tree.Text(), u"");
}

TEST(InlineNodeTest, SegmentRanges) {
  InlineTreeForTest tree(u"<div>\u306Forange\u304C<span>text</span></div>");
  std::vector<uint32_t> ends;
  for (const fonts::RunSegmenter::Range& segment : tree.Data().segments) {
    ends.push_back(segment.end);
  }
  EXPECT_EQ(ends, std::vector<uint32_t>({1, 7, 8, 12}));
}

// Text without a script of its own is Latin as long as all is of Latin-1.
TEST(InlineNodeTest, SegmentsOfLatin1) {
  InlineTreeForTest latin(u"<div>1\u00D72</div>");
  ASSERT_EQ(latin.Data().segments.size(), 1u);
  EXPECT_EQ(latin.Data().segments[0].script, USCRIPT_LATIN);
  InlineTreeForTest other(u"<div>1\u2212 2</div>");
  ASSERT_EQ(other.Data().segments.size(), 1u);
  EXPECT_EQ(other.Data().segments[0].script, USCRIPT_COMMON);
  InlineTreeForTest none(u"<div><span></span></div>");
  EXPECT_TRUE(none.Data().segments.empty());
}

// Vertical text in `text-orientation: mixed` is cut where its characters stop
// standing upright, and so are the segments where each of its texts begins and
// ends. Text in other orientations is not cut by orientation. Each segment is
// written as its end and "k" for characters that stand as they are or "r" for
// those turned on their side.
TEST(InlineNodeTest, SegmentsOfMixedVerticalText) {
  for (const auto& [markup, segments] : {
           std::pair<std::u16string_view, std::string_view>{
               u"<div style='writing-mode: vertical-rl'>\u3042ab\u3044</div>",
               "1k 3r 4k"},
           {u"<div style='writing-mode: vertical-rl'>ab</div>", "2r"},
           {u"<div style='writing-mode: vertical-rl'>ab<span "
            u"style='text-orientation: upright'>cd</span>ef</div>",
            "2r 4r 6r"},
           {u"<div style='writing-mode: vertical-rl; "
            u"text-orientation: upright'>\u3042ab</div>",
            "1k 3k"},
           {u"<div style='writing-mode: sideways-rl'>\u3042ab</div>", "1k 3k"},
           {u"<div>\u3042ab</div>", "1k 3k"},
       }) {
    SCOPED_TRACE(base::UTF16ToUTF8(markup));
    const InlineTreeForTest tree(markup);
    std::vector<std::string> ends;
    for (const fonts::RunSegmenter::Range& segment : tree.Data().segments) {
      ends.push_back(base::StrCat(
          {base::NumberToString(segment.end),
           segment.render_orientation ==
                   fonts::OrientationIterator::kOrientationRotateSideways
               ? "r"
               : "k"}));
    }
    EXPECT_EQ(base::JoinString(ends, " "), segments);
  }
}

// A paragraph of vertical text is shaped by the orientation of its segments:
// in `text-orientation: mixed`, its characters that stand upright from top to
// bottom and the others as horizontal text turned on its side, and in the other
// orientations all alike. Each character is written "v" where it is shaped
// from top to bottom and "h" where it is shaped as horizontal text.
TEST(InlineNodeTest, ShapesByOrientation) {
  for (const auto& [markup, orientations] : {
           std::pair<std::u16string_view, std::string_view>{
               u"<div style='writing-mode: vertical-rl'>\u3042ab\u3044</div>",
               "vhhv"},
           {u"<div style='writing-mode: vertical-lr'>ab<span "
            u"style='text-orientation: upright'>cd</span><span "
            u"style='text-orientation: sideways'>\u3042</span>e\u3044</div>",
            "hhvvhhv"},
           {u"<div style='writing-mode: sideways-rl'>\u3042ab</div>", "hhh"},
           {u"<div>\u3042ab</div>", "hhh"},
       }) {
    SCOPED_TRACE(base::UTF16ToUTF8(markup));
    const InlineTreeForTest tree(markup);
    std::string shaped(tree.Text().size(), '?');
    const InlineItems& items = tree.Data().items;
    for (size_t index = 0; index < items.size(); ++index) {
      const InlineItem& item = *items[index];
      if (!item.TextShapeResult()) {
        continue;
      }
      for (const fonts::ShapedRun& run : item.TextShapeResult()->data.runs()) {
        for (uint32_t i = run.start; i < run.start + run.length; ++i) {
          shaped[i] = run.IsHorizontal() ? 'h' : 'v';
        }
      }
    }
    EXPECT_EQ(shaped, orientations);
  }
}

// A hyphen in vertical text in `text-orientation: mixed` takes the orientation
// of its characters, even when it is all of Latin-1, as Blink's
// HyphenVerticalOrientationFix makes it. In `text-orientation: upright` it
// stands upright whatever it is.
TEST(InlineNodeTest, HyphenInMixedVerticalText) {
  for (const auto& [markup, hyphen, is_horizontal] : {
           std::tuple<std::u16string_view, std::u16string_view, bool>{
               u"<div style='writing-mode: vertical-rl'>a</div>", u"-", true},
           {u"<div style='writing-mode: vertical-rl'>a</div>", u"\u2010", true},
           {u"<div style='writing-mode: vertical-rl'>a</div>", u"\u3042",
            false},
           {u"<div style='writing-mode: vertical-rl; "
            u"text-orientation: upright'>a</div>",
            u"-", false},
       }) {
    SCOPED_TRACE(base::UTF16ToUTF8(base::StrCat({markup, u" ", hyphen})));
    const InlineTreeForTest tree(markup);
    ComputedStyleBuilder builder(tree.Block().Style());
    builder.SetHyphenationString(std::u16string(hyphen));
    const HyphenResult result(*builder.BuildStyle());
    ASSERT_FALSE(result.GetShapeResult().runs().empty());
    EXPECT_EQ(result.GetShapeResult().runs()[0].IsHorizontal(), is_horizontal);
  }
}

TEST(InlineNodeTest, IsBlockLevel) {
  InlineTreeForTest floats(
      u"<div> <span style='float: left'></span> "
      u"<span style='position: absolute'></span></div>");
  EXPECT_TRUE(floats.Data().is_block_level);
  EXPECT_TRUE(floats.Data().has_floats);
  EXPECT_TRUE(floats.Data().has_out_of_flow_positioned);
  InlineTreeForTest inline_box(
      u"<div><span style='float: left'></span><span></span></div>");
  EXPECT_FALSE(inline_box.Data().is_block_level);
  InlineTreeForTest text(u"<div><span style='float: left'></span>a</div>");
  EXPECT_FALSE(text.Data().is_block_level);
}

// Characters in other elements are one text for the font, whose kerning brings
// an A and a V nearer to each other.
TEST(InlineNodeTest, ShapeAcrossElements) {
  const int32_t kerned = TextWidth(u"<div>AV</div>");
  const int32_t apart = TextWidth(u"<div>A</div>") + TextWidth(u"<div>V</div>");
  EXPECT_TRUE(kerned < apart);
  for (const std::u16string_view markup :
       {u"<div>A<!---->V</div>", u"<div>A<span>V</span></div>",
        u"<div>A<b><i>V</i></b></div>"}) {
    EXPECT_EQ(TextWidth(markup), kerned) << markup;
  }
  EXPECT_EQ(TextWidth(u"<div>A<span style='float: left'></span>V</div>"),
            apart);
}

// Space at the side of an inline box, or another baseline, keeps them apart.
TEST(InlineNodeTest, BoxesBreakShaping) {
  const int32_t apart = TextWidth(u"<div>A</div>") + TextWidth(u"<div>V</div>");
  for (const std::u16string_view style :
       {u"margin: 0 0 0 1px", u"padding: 0 0 0 1px", u"border-width: 1px",
        u"vertical-align: super"}) {
    EXPECT_EQ(TextWidth(u"<div>A<span style='" + std::u16string(style) +
                        u"'>V</span></div>"),
              apart)
        << style;
  }
  // Space at the other side does not.
  EXPECT_EQ(
      TextWidth(u"<div>A<span style='padding: 1px 1px 1px 0'>V</span></div>"),
      TextWidth(u"<div>AV</div>"));
  EXPECT_EQ(TextWidth(u"<div>A<wbr>V</div>"), apart);
  // ZWNJ ends an item only where spaces are kept. Elsewhere it is in the text
  // that is shaped as one, and kerning skips it.
  EXPECT_EQ(TextWidth(u"<div style='white-space: pre'>A\u200CV</div>"), apart);
  EXPECT_EQ(TextWidth(u"<div>A\u200CV</div>"), TextWidth(u"<div>AV</div>"));
}

TEST(InlineNodeTest, FontsBreakShaping) {
  const int32_t small = TextWidth(u"<div>V</div>");
  const int32_t large =
      TextWidth(u"<div><span style='font-size: 32px'>V</span></div>");
  EXPECT_TRUE(large > small);
  EXPECT_EQ(TextWidth(u"<div>V<span style='font-size: 32px'>V</span></div>"),
            small + large);
  // Another style with an equal font does not.
  EXPECT_EQ(TextWidth(u"<div>A<span style='font-size: 16px'>V</span></div>"),
            TextWidth(u"<div>AV</div>"));
}

TEST(InlineNodeTest, ShapeWithSpacing) {
  const int32_t width = TextWidth(u"<div>ab cd</div>");
  EXPECT_EQ(
      TextWidth(u"<div style='word-spacing: 10px'>ab <span>cd</span></div>"),
      width + 10 * kPixel);
  EXPECT_EQ(
      TextWidth(u"<div style='letter-spacing: 2px'>ab <span>cd</span></div>"),
      width + 5 * 2 * kPixel);
}

// Each item has the glyphs of its own characters.
TEST(InlineNodeTest, ShapeResultsOfItems) {
  InlineTreeForTest tree(u"<div>ab<span>cd</span><br>\u05E2<br>x</div>");
  EXPECT_EQ(tree.ItemsWithLevels(),
            "text(0,2):0 open(2,2):0 text(2,4):0 close(4,4):0 control(4,5):0 "
            "text(5,6):1 control(6,7):0 text(7,8):0");
  const InlineItems& items = tree.Data().items;
  for (size_t i = 0; i < items.size(); ++i) {
    const InlineItem& item = *items[i];
    if (item.Type() != InlineItem::kText) {
      EXPECT_FALSE(item.TextShapeResult());
      continue;
    }
    ASSERT_TRUE(item.TextShapeResult());
    const fonts::ShapeResult& result = item.TextShapeResult()->data;
    EXPECT_EQ(result.StartIndex(), item.StartOffset());
    EXPECT_EQ(result.EndIndex(), item.EndOffset());
    EXPECT_EQ(result.Direction(), item.Direction());
  }
}

// The flag says which inline boxes have a fragment of their own.
TEST(InlineNodeTest, ShouldCreateBoxFragment) {
  const auto has_fragment = [](std::u16string_view markup) {
    InlineTreeForTest tree(markup);
    tree.Update();
    return To<LayoutInline>(&tree.BoxOf(u"box"))->ShouldCreateBoxFragment();
  };
  EXPECT_FALSE(has_fragment(u"<div><span id=box>a</span></div>"));
  EXPECT_TRUE(
      has_fragment(u"<div><span id=box style='padding: 0 1px'>a</span></div>"));
  EXPECT_TRUE(has_fragment(
      u"<div><span id=box style='position: relative'>a</span></div>"));
  EXPECT_TRUE(
      has_fragment(u"<div><span id=box style='opacity: 0.5'>a</span></div>"));
}

// A box of another element can go by it without a name.
TEST(InlineNodeTest, ShouldCreateBoxFragmentForImplicitAnchor) {
  InlineTreeForTest tree(u"<div><span id=box>a</span></div>");
  tree.GetElement(u"box").SetMayBeImplicitAnchor();
  // Without a layout, as an anchor in a fragment must know its box, and an
  // element of this tree does not.
  tree.ContentSizes();
  EXPECT_TRUE(To<LayoutInline>(&tree.BoxOf(u"box"))->ShouldCreateBoxFragment());
}

TEST(InlineNodeTest, ShouldCreateBoxFragmentStays) {
  InlineTreeForTest tree(
      u"<div><span id=box style='position: relative'>a</span></div>");
  tree.Update();
  auto& box = *To<LayoutInline>(&tree.BoxOf(u"box"));
  InlineTreeForTest::AddStyle(box, "position: static");
  tree.Update();
  EXPECT_TRUE(box.ShouldCreateBoxFragment());
}

}  // namespace

}  // namespace mitto
