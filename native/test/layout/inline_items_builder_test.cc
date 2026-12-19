// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of what collects the text of a block and its items, which are
// Blink's.
//
// Upstream: third_party/blink/renderer/core/layout/inline/inline_items_builder_test.cc

#include "mitto/layout/inline/inline_items_builder.h"

#include <string>
#include <string_view>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/inline/inline_item.h"
#include "mitto/layout/inline/inline_node_data.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/layout/layout_text.h"
#include "mitto/style/computed_style.h"
#include "mitto/test/layout/box_tree_for_test.h"
#include "mitto/test/layout/inline_tree_for_test.h"
#include "mitto/test/unit_test.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

namespace {

// A builder in a block, for boxes that are in no tree.
class BuilderForTest {
  CPPGC_STACK_ALLOCATED();

 public:
  explicit BuilderForTest(std::string_view block_declarations = {})
      : data_(bindings::MakeGarbageCollected<InlineNodeData>()),
        block_style_(StyleWith(EDisplay::kBlock, block_declarations)),
        builder_(data_->items) {
    builder_.EnterBlock(*block_style_);
  }

  InlineItemsBuilder* operator->() { return &builder_; }

  void AppendText(const std::u16string& data,
                  std::string_view declarations = {}) {
    builder_.AppendText(*To<LayoutText>(
        tree_.Text(data, [&](ComputedStyleBuilder& style_builder) {
          BoxTreeForTest::SetDeclarations(style_builder, declarations);
        })));
  }
  LayoutObject* Box(EDisplay display, std::string_view declarations = {}) {
    LayoutObject* const box = tree_.Box(display);
    box->SetStyle(StyleWith(display, declarations));
    return box;
  }
  LayoutInline& Inline(std::string_view declarations = {}) {
    return *To<LayoutInline>(Box(EDisplay::kInline, declarations));
  }

  // Ends the block, and gives its text.
  const std::u16string& Finish() {
    builder_.ExitBlock();
    builder_.DidFinishCollectInlines(*data_);
    uint32_t offset = 0;
    for (size_t i = 0; i < data_->items.size(); ++i) {
      EXPECT_EQ(data_->items[i]->StartOffset(), offset);
      offset = data_->items[i]->EndOffset();
    }
    EXPECT_EQ(offset, data_->text_content.size());
    return data_->text_content;
  }
  const InlineNodeData& Data() const { return *data_; }
  std::string Items() const {
    return InlineTreeForTest::DumpItems(data_->items);
  }

 private:
  static scoped_refptr<const ComputedStyle> StyleWith(
      EDisplay display,
      std::string_view declarations) {
    return BoxTreeForTest::Style(display, [&](ComputedStyleBuilder& builder) {
      BoxTreeForTest::SetDeclarations(builder, declarations);
    });
  }

  BoxTreeForTest tree_;
  InlineNodeData* const data_;
  const scoped_refptr<const ComputedStyle> block_style_;
  InlineItemsBuilder builder_;
};

constexpr std::string_view kNowrap = "white-space: nowrap";
constexpr std::string_view kPre = "white-space: pre";
constexpr std::string_view kPreLine = "white-space: pre-line";
constexpr std::string_view kPreWrap = "white-space: pre-wrap";

// What texts next to each other become, in a block with the same style.
std::u16string Collapse(const std::vector<std::u16string>& texts,
                        std::string_view declarations = {}) {
  BuilderForTest builder(declarations);
  for (const std::u16string& text : texts) {
    builder.AppendText(text, declarations);
  }
  return builder.Finish();
}

TEST(InlineItemsBuilderTest, CollapseSpaces) {
  const std::u16string input = u"text text  text   text";
  const std::u16string collapsed = u"text text text text";
  EXPECT_EQ(Collapse({input}), collapsed);
  EXPECT_EQ(Collapse({input}, kNowrap), collapsed);
  EXPECT_EQ(Collapse({input}, kPreLine), collapsed);
  EXPECT_EQ(Collapse({input}, kPre), input);
  EXPECT_EQ(Collapse({input}, kPreWrap), input);
}

TEST(InlineItemsBuilderTest, CollapseTabs) {
  const std::u16string input = u"text\ttext\t text \t text";
  const std::u16string collapsed = u"text text text text";
  EXPECT_EQ(Collapse({input}), collapsed);
  EXPECT_EQ(Collapse({input}, kNowrap), collapsed);
  EXPECT_EQ(Collapse({input}, kPreLine), collapsed);
  EXPECT_EQ(Collapse({input}, kPre), input);
  EXPECT_EQ(Collapse({input}, kPreWrap), input);
}

TEST(InlineItemsBuilderTest, CollapseNewLines) {
  const std::u16string input = u"text\ntext \ntext\n\ntext";
  const std::u16string collapsed = u"text text text text";
  EXPECT_EQ(Collapse({input}), collapsed);
  EXPECT_EQ(Collapse({input}, kNowrap), collapsed);
  EXPECT_EQ(Collapse({input}, kPreLine), u"text\ntext\ntext\n\ntext");
  EXPECT_EQ(Collapse({input}, kPre), input);
  EXPECT_EQ(Collapse({input}, kPreWrap), input);
}

TEST(InlineItemsBuilderTest, CollapseNewlinesAsSpaces) {
  EXPECT_EQ(Collapse({u"text\ntext"}), u"text text");
  EXPECT_EQ(Collapse({u"text\n\ntext"}), u"text text");
  EXPECT_EQ(Collapse({u"text \n\n text"}), u"text text");
  EXPECT_EQ(Collapse({u"text \n \n text"}), u"text text");
}

TEST(InlineItemsBuilderTest, CollapseAcrossElements) {
  EXPECT_EQ(Collapse({u"text ", u" text"}), u"text text");
}

TEST(InlineItemsBuilderTest, CollapseLeadingSpaces) {
  EXPECT_EQ(Collapse({u"  text"}), u"text");
  EXPECT_EQ(Collapse({u" ", u"text"}), u"text");
  EXPECT_EQ(Collapse({u" ", u" text"}), u"text");
}

TEST(InlineItemsBuilderTest, CollapseTrailingSpaces) {
  EXPECT_EQ(Collapse({u"text  "}), u"text");
  EXPECT_EQ(Collapse({u"text", u" "}), u"text");
  EXPECT_EQ(Collapse({u"text ", u" "}), u"text");
}

TEST(InlineItemsBuilderTest, CollapseAllSpaces) {
  EXPECT_EQ(Collapse({u"  "}), u"");
  EXPECT_EQ(Collapse({u"  ", u"  "}), u"");
  EXPECT_EQ(Collapse({u"  ", u"\n"}), u"");
  EXPECT_EQ(Collapse({u"\n", u"  "}), u"");
}

TEST(InlineItemsBuilderTest, CollapseLeadingNewlines) {
  EXPECT_EQ(Collapse({u"\ntext"}), u"text");
  EXPECT_EQ(Collapse({u"\n\ntext"}), u"text");
  for (const std::u16string first : {u"\n", u"\n\n", u" \n"}) {
    for (const std::u16string second : {u"text", u" text", u"\ntext"}) {
      EXPECT_EQ(Collapse({first, second}), u"text") << first << second;
    }
  }
}

TEST(InlineItemsBuilderTest, CollapseTrailingNewlines) {
  EXPECT_EQ(Collapse({u"text\n"}), u"text");
  EXPECT_EQ(Collapse({u"text", u"\n"}), u"text");
  EXPECT_EQ(Collapse({u"text\n", u"\n"}), u"text");
  EXPECT_EQ(Collapse({u"text\n", u" "}), u"text");
  EXPECT_EQ(Collapse({u"text ", u"\n"}), u"text");
}

TEST(InlineItemsBuilderTest, CollapseNewlineAcrossElements) {
  EXPECT_EQ(Collapse({u"text ", u"\ntext"}), u"text text");
  EXPECT_EQ(Collapse({u"text ", u"\n text"}), u"text text");
  EXPECT_EQ(Collapse({u"text", u" ", u"\ntext"}), u"text text");
}

TEST(InlineItemsBuilderTest, CollapseBeforeAndAfterNewline) {
  EXPECT_EQ(Collapse({u"text  \n  text"}, kPreLine), u"text\ntext");
}

// A collapsible space is not removed for one before it that does not collapse.
TEST(InlineItemsBuilderTest,
     CollapsibleSpaceAfterNonCollapsibleSpaceAcrossElements) {
  BuilderForTest builder;
  builder.AppendText(u"text ", kPreWrap);
  builder.AppendText(u" text");
  EXPECT_EQ(builder.Finish(), u"text  text");
}

TEST(InlineItemsBuilderTest, CollapseZeroWidthSpaces) {
  // A newline goes away beside a zero width space.
  EXPECT_EQ(Collapse({u"text\u200B\ntext"}), u"text\u200Btext");
  EXPECT_EQ(Collapse({u"text\n\u200Btext"}), u"text\u200Btext");
  EXPECT_EQ(Collapse({u"text\u200B\n\u200Btext"}), u"text\u200B\u200Btext");

  // It does so in another element too.
  EXPECT_EQ(Collapse({u"text\n", u"\u200Btext"}), u"text\u200Btext");
  EXPECT_EQ(Collapse({u"text\u200B", u"\ntext"}), u"text\u200Btext");

  // The spaces around the newline do not change that.
  EXPECT_EQ(Collapse({u"text \n", u"\u200Btext"}), u"text\u200Btext");
  EXPECT_EQ(Collapse({u"text\u200B\n", u" text"}), u"text\u200B text");
  EXPECT_EQ(Collapse({u"text\u200B ", u"\ntext"}), u"text\u200Btext");
}

TEST(InlineItemsBuilderTest, CollapseZeroWidthSpaceAndNewLineAtEnd) {
  BuilderForTest builder;
  builder.AppendText(u"\u200B\n");
  EXPECT_EQ(builder.Finish(), u"\u200B");
  EXPECT_EQ(builder.Data().items[0]->EndCollapseType(),
            InlineItem::kNotCollapsible);
}

TEST(InlineItemsBuilderTest, OpaqueToSpaceCollapsing) {
  BuilderForTest builder;
  LayoutInline& outer = builder.Inline("unicode-bidi: plaintext");
  LayoutInline& inner = builder.Inline("unicode-bidi: plaintext");
  builder.AppendText(u"Hello ");
  builder->EnterInline(outer);
  builder.AppendText(u" ");
  builder->EnterInline(inner);
  builder.AppendText(u" World");
  builder->ExitInline(inner);
  builder->ExitInline(outer);
  EXPECT_EQ(builder.Finish(), u"Hello \u2068\u2068World\u2069\u2069");
}

TEST(InlineItemsBuilderTest, CollapseAroundReplacedElement) {
  BuilderForTest builder;
  builder.AppendText(u"Hello ");
  builder->AppendAtomicInline(*builder.Box(EDisplay::kInlineBlock));
  builder.AppendText(u" World");
  EXPECT_EQ(builder.Finish(), u"Hello \uFFFC World");
}

TEST(InlineItemsBuilderTest, CollapseNewlineAfterObject) {
  BuilderForTest builder;
  builder->AppendAtomicInline(*builder.Box(EDisplay::kInlineBlock));
  builder.AppendText(u"\n");
  builder->AppendAtomicInline(*builder.Box(EDisplay::kInlineBlock));
  EXPECT_EQ(builder.Finish(), u"\uFFFC \uFFFC");
  EXPECT_EQ(builder.Items(), "atomic(0,1) text(1,2) atomic(2,3)");
}

TEST(InlineItemsBuilderTest, AppendEmptyString) {
  BuilderForTest builder;
  builder.AppendText(u"");
  EXPECT_EQ(builder.Finish(), u"");
  EXPECT_EQ(builder.Items(), "text(0,0)");
}

TEST(InlineItemsBuilderTest, NewLines) {
  BuilderForTest builder(kPre);
  builder.AppendText(u"apple\norange\ngrape\n", kPre);
  EXPECT_EQ(builder.Finish(), u"apple\norange\ngrape\n");
  EXPECT_EQ(builder.Items(),
            "text(0,5) control(5,6) text(6,12) control(12,13) text(13,18) "
            "control(18,19)");
}

TEST(InlineItemsBuilderTest, IgnorablePre) {
  BuilderForTest builder(kPre);
  builder.AppendText(u"apple\forange\ngrape", kPre);
  EXPECT_EQ(builder.Finish(), u"apple\forange\ngrape");
  EXPECT_EQ(builder.Items(),
            "text(0,5) control(5,6) text(6,12) control(12,13) text(13,18)");
}

TEST(InlineItemsBuilderTest, Empty) {
  BuilderForTest builder;
  EXPECT_EQ(builder.Finish(), u"");
  EXPECT_EQ(builder.Items(), "");
}

// A line may end after a space that collapsed into one where none may.
TEST(InlineItemsBuilderTest, CollapsedSpaceAfterNoWrap) {
  for (const char16_t space : {u' ', u'\t', u'\n'}) {
    BuilderForTest builder;
    builder.AppendText(std::u16string(u"nowrap") + space, kNowrap);
    builder.AppendText(u" wrap");
    EXPECT_EQ(builder.Finish(), u"nowrap \u200Bwrap");
  }
}

TEST(InlineItemsBuilderTest, GenerateBreakOpportunityAfterLeadingSpaces) {
  EXPECT_EQ(Collapse({u" a"}, kPreWrap), u" \u200Ba");
  EXPECT_EQ(Collapse({u"  a"}, kPreWrap), u"  \u200Ba");
  EXPECT_EQ(Collapse({u"a\n "}, kPreWrap), u"a\n \u200B");
}

// The characters are those of
// https://drafts.csswg.org/css-writing-modes-3/#bidi-control-codes-injection-table
TEST(InlineItemsBuilderTest, BidiBlockOverride) {
  BuilderForTest builder("unicode-bidi: bidi-override; direction: rtl");
  builder.AppendText(u"Hello");
  EXPECT_EQ(builder.Finish(), u"\u202EHello\u202C");
}

TEST(InlineItemsBuilderTest, BidiIsolate) {
  BuilderForTest builder;
  LayoutInline& isolate =
      builder.Inline("unicode-bidi: isolate; direction: rtl");
  builder.AppendText(u"Hello ");
  builder->EnterInline(isolate);
  builder.AppendText(u"\u05E2\u05D1\u05E8\u05D9\u05EA");
  builder->ExitInline(isolate);
  builder.AppendText(u" World");
  EXPECT_EQ(builder.Finish(),
            u"Hello \u2067\u05E2\u05D1\u05E8\u05D9\u05EA\u2069 World");
}

TEST(InlineItemsBuilderTest, BidiIsolateOverride) {
  BuilderForTest builder;
  LayoutInline& isolate =
      builder.Inline("unicode-bidi: isolate-override; direction: rtl");
  builder.AppendText(u"Hello ");
  builder->EnterInline(isolate);
  builder.AppendText(u"\u05E2\u05D1\u05E8\u05D9\u05EA");
  builder->ExitInline(isolate);
  builder.AppendText(u" World");
  EXPECT_EQ(
      builder.Finish(),
      u"Hello \u2068\u202E\u05E2\u05D1\u05E8\u05D9\u05EA\u202C\u2069 World");
}

// Collapsible spaces before and after a block among the lines are collapsed.
TEST(InlineItemsBuilderTest, BlockInInline) {
  BuilderForTest builder;
  builder.AppendText(u"Hello ");
  builder->AppendBlockInInline(*builder.Box(EDisplay::kBlock));
  builder.AppendText(u" World");
  EXPECT_EQ(builder.Finish(), u"Hello\uFFFCWorld");
}

TEST(InlineItemsBuilderTest, OpenCloseRubyColumns) {
  BuilderForTest builder;
  auto& ruby = *To<LayoutInline>(builder.Box(EDisplay::kRuby));
  auto& rt = *To<LayoutInline>(builder.Box(EDisplay::kRubyText));
  ruby.AddChild(&rt);
  LayoutObject* const block = builder.Box(EDisplay::kBlock);
  block->AddChild(&ruby);
  auto& orphan_rt = *To<LayoutInline>(builder.Box(EDisplay::kRubyText));
  block->AddChild(&orphan_rt);

  // <ruby>base1<rt>anno1</rt>base2<rt>anno2</rt></ruby><rt>anno3</rt>
  builder->EnterInline(ruby);
  builder.AppendText(u"base1");
  builder->EnterInline(rt);
  builder.AppendText(u"anno1");
  builder->ExitInline(rt);
  builder.AppendText(u"base2");
  builder->EnterInline(rt);
  builder.AppendText(u"anno2");
  builder->ExitInline(rt);
  builder->ExitInline(ruby);
  builder->EnterInline(orphan_rt);
  builder.AppendText(u"anno3");
  builder->ExitInline(orphan_rt);
  builder.Finish();

  EXPECT_TRUE(builder.Data().has_ruby);
  EXPECT_EQ(builder.Items(),
            "open(0,0) "
            // The first base with its text.
            "open-ruby(0,1) placeholder(1,1) text(1,6) placeholder(6,6) "
            "open(6,6) placeholder(6,6) text(6,11) placeholder(11,11) "
            "close(11,11) close-ruby(11,12) "
            // The second one.
            "open-ruby(12,13) placeholder(13,13) text(13,18) "
            "placeholder(18,18) open(18,18) placeholder(18,18) text(18,23) "
            "placeholder(23,23) close(23,23) close-ruby(23,24) "
            "close(24,24) "
            // The ruby text that is in no <ruby>.
            "open-ruby(24,25) placeholder(25,25) open(25,25) "
            "placeholder(25,25) text(25,30) placeholder(30,30) close(30,30) "
            "close-ruby(30,31)");
}

}  // namespace

}  // namespace mitto
