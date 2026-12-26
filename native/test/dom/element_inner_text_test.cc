// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The text of an element as it is rendered. tests/test_page_inner_text.py
// compares more of it, and what sets it, with Chrome's.
//
// Upstream: third_party/blink/renderer/core/editing/element_inner_text_test.cc

#include "mitto/dom/element_inner_text.h"

#include <optional>
#include <string>
#include <string_view>

#include "base/check.h"
#include "base/memory/stack_allocated.h"
#include "base/strings/utf_string_conversions.h"
#include "base/threading/platform_thread.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/node.h"
#include "mitto/dom/text.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/test/dom/styled_document.h"
#include "mitto/test/unit_test.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

namespace {

// Reads the text of an element on a thread with a stack of `stack_size` bytes.
class InnerTextThread final : public base::PlatformThread::Delegate {
  STACK_ALLOCATED();

 public:
  explicit InnerTextThread(Element& element) : element_(&element) {}

  std::u16string Run(size_t stack_size) {
    base::PlatformThreadHandle thread;
    CHECK(base::PlatformThread::Create(stack_size, this, &thread));
    base::PlatformThread::Join(thread);
    return text_;
  }

 private:
  // base::PlatformThread::Delegate:
  void ThreadMain() override { text_ = InnerTextOf(*element_); }

  Element* const element_;
  std::u16string text_;
};

// A document with boxes, which a document without a window does not make
// itself.
class LaidOutDocument {
 public:
  explicit LaidOutDocument(std::u16string_view markup)
      : document_(markup),
        tree_(bindings::MakeGarbageCollected<BoxTree>(*document_,
                                                      document_.Engine())) {}

  std::string InnerText(std::u16string_view id) const {
    UpdateLayout();
    return base::UTF16ToUTF8(InnerTextOf(document_.ById(id)));
  }

  std::string InnerTextOnStackOf(size_t stack_size,
                                 std::u16string_view id) const {
    UpdateLayout();
    return base::UTF16ToUTF8(
        InnerTextThread(document_.ById(id)).Run(stack_size));
  }

  void SetStyle(std::u16string_view id, std::u16string_view style) const {
    document_.ById(id).SetAttributeWithoutValidation(u"style",
                                                     std::u16string(style));
  }

  // getComputedStyle(), which gives a hidden element a style too.
  void AskForStyle(std::u16string_view id) const { document_.StyleOf(id); }

  // Puts `depth` elements, each in the one before, into the one with this id,
  // and `text` into the last. They go in by blocks, as each node that goes in
  // walks up what it goes into, so the time still grows as the square of
  // `depth`.
  void Nest(std::u16string_view id, int depth, std::u16string_view text) const {
    constexpr int kBlock = 500;
    Node* last = &document_.ById(id);
    for (int i = 0; i < depth; i += kBlock) {
      Node* const block = CreateSpan();
      Node* inner = block;
      for (int j = 1; j < kBlock; ++j) {
        Node* const child = CreateSpan();
        inner->ParserAppendChild(child);
        inner = child;
      }
      last->ParserAppendChild(block);
      last = inner;
    }
    last->ParserAppendChild(document_->CreateTextNode(std::u16string(text)));
  }

 private:
  void UpdateLayout() const {
    tree_->Update();
    tree_->Layout(PhysicalSize(LayoutUnit(800), LayoutUnit(600)));
  }

  Node* CreateSpan() const {
    return document_->CreateElement(html_names::kXhtmlNamespace, std::nullopt,
                                    u"span");
  }

  const StyledDocument document_;
  const cppgc::Persistent<BoxTree> tree_;
};

}  // namespace

// http://crbug.com/877498
TEST(ElementInnerTest, ListItemWithLeadingWhiteSpace) {
  const LaidOutDocument document(u"<body><li id=target> abc</li>");
  EXPECT_EQ(document.InnerText(u"target"), "abc");
}

// http://crbug.com/877470
TEST(ElementInnerTest, SVGElementAsTableCell) {
  const LaidOutDocument document(
      u"<body><div id=target>abc"
      u"<svg><rect style='display:table-cell'></rect></svg>"
      u"</div>");
  EXPECT_EQ(document.InnerText(u"target"), "abc");
}

// http://crbug.com/878725
TEST(ElementInnerTest, SVGElementAsTableRow) {
  const LaidOutDocument document(
      u"<body><div id=target>abc"
      u"<svg><rect style='display:table-row'></rect></svg>"
      u"</div>");
  EXPECT_EQ(document.InnerText(u"target"), "abc");
}

// https://crbug.com/947422
TEST(ElementInnerTest, OverflowingListItemWithFloatFirstLetter) {
  const LaidOutDocument document(
      u"<style>div { display: list-item; overflow: hidden; }"
      u"div::first-letter { float: right; }</style>"
      u"<body><div id=target>foo</div>");
  EXPECT_EQ(document.InnerText(u"target"), "foo");
}

// The letter stands in the lines of its own box or in those of the rest.
TEST(ElementInnerTest, FirstLetter) {
  const LaidOutDocument document(
      u"<style>div::first-letter { text-transform: uppercase; }"
      u".float::first-letter { float: left; }</style>"
      u"<body><div id=a> abc def</div><div id=b>a</div>"
      u"<div id=c class=float> abc def</div><div id=d class=float>a</div>"
      u"<div id=e class=float>x<b>y</b></div>");
  EXPECT_EQ(document.InnerText(u"a"), "Abc def");
  EXPECT_EQ(document.InnerText(u"b"), "A");
  EXPECT_EQ(document.InnerText(u"c"), "Abc def");
  EXPECT_EQ(document.InnerText(u"d"), "A");
  EXPECT_EQ(document.InnerText(u"e"), "Xy");
}

// https://crbug.com/1164747
TEST(ElementInnerTest, GetInnerTextWithoutUpdate) {
  const LaidOutDocument document(
      u"<body><div id=target>ab<span>c</span></div>");
  EXPECT_EQ(document.InnerText(u"target"), "abc");
}

// The rest are not Blink's. They ask what holds however a box is hidden: such
// an element, and what is in it, has no text, and one that comes to show has.

TEST(ElementInnerTest, HiddenContent) {
  const LaidOutDocument document(
      u"<body><div id=target>a<div id=hidden style='content-visibility: "
      u"hidden'>b<i id=inside>c</i></div></div>");
  EXPECT_EQ(document.InnerText(u"target"), "a");
  EXPECT_EQ(document.InnerText(u"hidden"), "");
  EXPECT_EQ(document.InnerText(u"inside"), "");
  document.SetStyle(u"hidden", u"");
  EXPECT_EQ(document.InnerText(u"target"), "a\nbc");
  EXPECT_EQ(document.InnerText(u"inside"), "c");
}

TEST(ElementInnerTest, ClosedDetails) {
  const LaidOutDocument document(
      u"<body><details id=target><summary id=summary>a</summary>"
      u"<p id=inside>b</p></details>");
  EXPECT_EQ(document.InnerText(u"target"), "a");
  EXPECT_EQ(document.InnerText(u"summary"), "a");
  EXPECT_EQ(document.InnerText(u"inside"), "");
}

TEST(ElementInnerTest, HiddenTreeWhoseStyleWasAskedFor) {
  const LaidOutDocument document(
      u"<body><div id=target>a<div id=hidden style='display: none'>b"
      u"<i id=inside>c</i></div>d</div>");
  EXPECT_EQ(document.InnerText(u"target"), "ad");
  document.AskForStyle(u"inside");
  EXPECT_EQ(document.InnerText(u"target"), "ad");
  EXPECT_EQ(document.InnerText(u"inside"), "c");
  document.SetStyle(u"hidden", u"");
  EXPECT_EQ(document.InnerText(u"target"), "a\nbc\nd");
}

// A call for each of its elements would take more than the thread's stack. A
// small one needs fewer elements for that.
TEST(ElementInnerTest, DeeplyNestedHiddenTree) {
  const LaidOutDocument document(
      u"<body><div id=target>a<div id=hidden style='display: none'></div>b"
      u"</div>");
  document.Nest(u"hidden", 10000, u"c");
  constexpr size_t kStackSize = 512 * 1024;
  EXPECT_EQ(document.InnerTextOnStackOf(kStackSize, u"target"), "ab");
  EXPECT_EQ(document.InnerTextOnStackOf(kStackSize, u"hidden"), "c");
}

}  // namespace mitto
