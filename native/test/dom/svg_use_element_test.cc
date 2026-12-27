// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The shadow trees of <use>. Blink's cases, and ours.
//
// Upstream: third_party/blink/renderer/core/svg/svg_use_element_test.cc

#include "mitto/dom/svg_use_element.h"

#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/svg_element.h"
#include "mitto/layout/layout_object.h"
#include "mitto/test/dom/shown_document.h"
#include "mitto/test/unit_test.h"
#include "ui/gfx/geometry/rect_f.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// The document of a window, as a <use> shows something in no other. That of the
// markup has its window only once it is parsed.
class UseDocument : public ShownDocument {
 public:
  explicit UseDocument(std::u16string_view markup) : ShownDocument(markup) {
    Document& document = **this;
    for (Node* node = &document; node; node = node->NextInTree(&document)) {
      if (IsSVGElementNamed(node, u"use")) {
        static_cast<SVGUseElement&>(*node).InvalidateShadowTree();
      }
    }
    LayOut();
  }

  void LayOut() const { (**this).UpdateStyleAndLayout(); }

  void Remove(std::u16string_view id) const {
    Element& element = ById(id);
    bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
    element.ParentNode()->RemoveChild(&element, exception_state);
  }

  void Move(std::u16string_view id, std::u16string_view parent) const {
    bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
    ById(parent).InsertBefore(&ById(id), nullptr, exception_state);
  }

  SVGUseElement& Use(std::u16string_view id) const {
    return static_cast<SVGUseElement&>(ById(id));
  }

  // The names of the elements in the shadow tree of a <use>, with those in
  // each in brackets, or "none" where it has no instance.
  std::string TreeOf(std::u16string_view id) const {
    const SVGElement* const instance = Use(id).InstanceRoot();
    return instance ? Describe(*instance) : "none";
  }

  std::string BoundsOf(std::u16string_view id) const {
    return ById(id).GetLayoutObject()->ObjectBoundingBox().ToString();
  }

 private:
  static std::string Describe(const Element& element) {
    std::string text = base::UTF16ToUTF8(element.LocalName());
    const Element* child = element.FirstElementChild();
    if (const ShadowRoot* const root = element.GetShadowRoot()) {
      child = root->FirstElementChild();
    }
    if (child) {
      text += "(";
      for (; child; child = child->NextElementSibling()) {
        base::StrAppend(
            &text, {Describe(*child), child->NextElementSibling() ? " " : ""});
      }
      text += ")";
    }
    return text;
  }
};

}  // namespace

TEST(SvgUseElementTest, InstanceInvalidatedWhenNonAttachedTargetRemoved) {
  const UseDocument document(
      uR"HTML(
    <style></style>
    <svg>
        <unknown>
          <g id="parent">
            <a id="target">
          </g>
          <use id="use" href="#parent">
        </unknown>
    </svg>
  )HTML");
  EXPECT_EQ(document.TreeOf(u"use"), "g(a)");
  document.Remove(u"target");
  // This should cause a rebuild of the <use> shadow tree.
  document.LayOut();
  // There should be no instance for #target anymore, since that element was
  // removed.
  EXPECT_EQ(document.TreeOf(u"use"), "g");
}

TEST(SvgUseElementTest,
     InstanceInvalidatedWhenNonAttachedTargetMovedInDocument) {
  const UseDocument document(
      uR"HTML(
    <body id="body"><svg>
      <use id="use" href="#path"/>
      <textPath id="path">
        <textPath>
          <a id="target" systemLanguage="th"></a>
        </textPath>
      </textPath>
    </svg>
  )HTML");
  EXPECT_EQ(document.TreeOf(u"use"), "textPath(textPath(a))");
  // Move #target in the document (leaving it still "connected").
  document.Move(u"target", u"body");
  // This should cause a rebuild of the <use> shadow tree.
  document.LayOut();
  // There should be no instance for #target anymore, since that element was
  // removed.
  EXPECT_EQ(document.TreeOf(u"use"), "textPath(textPath)");
}

TEST(SvgUseElementTest, NullInstanceRootWhenNotConnectedToDocument) {
  const UseDocument document(
      uR"HTML(
    <svg>
      <defs>
        <rect id="r" width="100" height="100" fill="blue"/>
      </defs>
      <use id="target" href="#r"/>
    </svg>
  )HTML");
  SVGUseElement& target = document.Use(u"target");
  EXPECT_TRUE(target.InstanceRoot() != nullptr);
  document.Remove(u"target");
  EXPECT_TRUE(target.InstanceRoot() == nullptr);
}

TEST(SvgUseElementTest, NullInstanceRootWhenShadowTreePendingRebuild) {
  const UseDocument document(
      uR"HTML(
    <svg>
      <defs>
        <g id="g"/>
      </defs>
      <use id="target" href="#g"/>
    </svg>
    <svg><text id="text"></text></svg>
  )HTML");
  EXPECT_TRUE(document.Use(u"target").InstanceRoot() != nullptr);
  document.Move(u"text", u"g");
  EXPECT_TRUE(document.Use(u"target").InstanceRoot() == nullptr);
}

// Each element of the tree knows the one that it is a copy of, and that one
// its copies, for as long as they stand for it.
TEST(SvgUseElementTest, InstancesAndTheirElements) {
  const UseDocument document(
      uR"HTML(
    <svg>
      <g id="g"><rect id="rect" width="10" height="10"/></g>
      <use id="one" href="#g"/><use id="two" href="#one"/>
    </svg>
  )HTML");
  EXPECT_EQ(document.TreeOf(u"one"), "g(rect)");
  EXPECT_EQ(document.TreeOf(u"two"), "use(g(rect))");

  const SVGElement* const instance = document.Use(u"one").InstanceRoot();
  ASSERT_TRUE(instance != nullptr);
  EXPECT_TRUE(instance->CorrespondingElement() == &document.ById(u"g"));
  EXPECT_TRUE(instance->GeneratingUseElement() == &document.Use(u"one"));
  const auto& rect = static_cast<const SVGElement&>(document.ById(u"rect"));
  EXPECT_EQ(rect.InstancesForElement().size(), size_t{2});

  document.Remove(u"two");
  document.LayOut();
  EXPECT_EQ(rect.InstancesForElement().size(), size_t{1});
  document.Remove(u"one");
  EXPECT_EQ(rect.InstancesForElement().size(), size_t{0});
}

// What closes a circle is left out, and what is no element of SVG, or one
// that Blink's list does not have, does not come into the tree.
TEST(SvgUseElementTest, WhatIsNotShown) {
  const UseDocument document(
      uR"HTML(
    <svg>
      <g id="g"><rect/><script></script><animate/><foreignObject><p></p>
        </foreignObject><linearGradient/><title>t</title><path/></g>
      <use id="use" href="#g"/>
      <g id="parent"><use id="in_parent" href="#parent"/></g>
      <use id="itself" href="#itself"/>
      <use id="none" href="#nothing"/>
    </svg>
  )HTML");
  EXPECT_EQ(document.TreeOf(u"use"), "g(rect title path)");
  EXPECT_EQ(document.TreeOf(u"in_parent"), "none");
  EXPECT_EQ(document.TreeOf(u"itself"), "none");
  EXPECT_EQ(document.TreeOf(u"none"), "none");
}

TEST(SvgUseElementTest, AttributesReachTheInstances) {
  const UseDocument document(
      uR"HTML(
    <svg>
      <rect id="rect" width="10" height="10"/>
      <use id="use" href="#rect" x="5"/>
    </svg>
  )HTML");
  EXPECT_EQ(document.BoundsOf(u"use"), "0,0 10x10");
  document.ById(u"rect").SetAttributeWithoutValidation(u"width", u"30");
  document.SetStyle(u"rect", u"height: 40px");
  document.LayOut();
  EXPECT_EQ(document.BoundsOf(u"use"), "0,0 30x40");
}

}  // namespace mitto
