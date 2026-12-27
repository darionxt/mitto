// Copyright 2014 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The walk over the flat tree.
//
// Upstream: third_party/blink/renderer/core/dom/flat_tree_traversal_test.cc

#include "mitto/dom/flat_tree.h"

#include <stdint.h>

#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/test/dom/dom_test_helpers.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

// The id of an element, or the name of any other node.
std::string NameOf(const Node& node) {
  if (node.IsElementNode()) {
    return base::UTF16ToUTF8(
        static_cast<const Element&>(node).GetAttribute(u"id").value_or(
            node.NodeName()));
  }
  return base::UTF16ToUTF8(node.NodeName());
}

// `node` and what is in it in the flat tree, such as "host(a b(c))". Each way
// to walk must come by the same nodes.
std::string Walk(const Node& node) {
  std::string children;
  uint32_t count = 0;
  const Node* last = nullptr;
  for (const Node* child = FlatTreeTraversal::FirstChild(node); child;
       child = FlatTreeTraversal::NextSibling(*child)) {
    SCOPED_TRACE(NameOf(*child));
    EXPECT_TRUE(FlatTreeTraversal::Parent(*child) == &node);
    EXPECT_TRUE(FlatTreeTraversal::PreviousSibling(*child) == last);
    EXPECT_TRUE(FlatTreeTraversal::ChildAt(node, count) == child);
    EXPECT_EQ(FlatTreeTraversal::Index(*child), count);
    EXPECT_TRUE(FlatTreeTraversal::Contains(node, *child));
    base::StrAppend(&children, {count ? " " : "", Walk(*child)});
    last = child;
    ++count;
  }
  SCOPED_TRACE(NameOf(node));
  EXPECT_TRUE(FlatTreeTraversal::LastChild(node) == last);
  EXPECT_TRUE(FlatTreeTraversal::ChildAt(node, count) == nullptr);
  EXPECT_EQ(FlatTreeTraversal::CountChildren(node), count);
  EXPECT_EQ(FlatTreeTraversal::HasChildren(node), count != 0);
  return count ? base::StrCat({NameOf(node), "(", children, ")"})
               : NameOf(node);
}

// A node that is not in the flat tree has nothing around it there.
void ExpectOutside(const Node& node) {
  SCOPED_TRACE(NameOf(node));
  EXPECT_TRUE(FlatTreeTraversal::Parent(node) == nullptr);
  EXPECT_TRUE(FlatTreeTraversal::NextSibling(node) == nullptr);
  EXPECT_TRUE(FlatTreeTraversal::PreviousSibling(node) == nullptr);
  EXPECT_TRUE(FlatTreeTraversal::NextSkippingChildren(node) == nullptr);
}

TEST(FlatTreeTraversalTest, Simple) {
  const TestDocument document(
      u"<div id=host><template shadowrootmode=open>"
      u"<div id=shadow-child1></div><slot id=slot1 name=slot1></slot>"
      u"<slot id=slot2 name=slot2></slot><div id=shadow-child2></div>"
      u"</template>"
      u"<div id=child1 slot=slot1></div><div id=child2 slot=slot2></div>"
      u"</div>");
  EXPECT_EQ(Walk(document.ById(u"host")),
            "host(shadow-child1 slot1(child1) slot2(child2) shadow-child2)");
}

// Comments and texts are in it as elements are.
TEST(FlatTreeTraversalTest, ChildAt) {
  const TestDocument document(
      u"<div id=m0><template shadowrootmode=open>"
      u"<a id=s00>s00</a><slot id=t1 name=m01></slot><!-- -->"
      u"<a id=s03><slot id=t0 name=m00></slot></a>text</template>"
      u"<span slot=m00 id=m00>m00</span><span slot=m01 id=m01>m01</span>"
      u"</div>");
  EXPECT_EQ(Walk(document.ById(u"m0")),
            "m0(s00(#text) t1(m01(#text)) #comment s03(t0(m00(#text))) #text)");
}

TEST(FlatTreeTraversalTest, Redistribution) {
  const TestDocument document(
      u"<div id=d1><template shadowrootmode=open>"
      u"<div id=d1-1><template shadowrootmode=open>"
      u"<div id=d1-1-1></div><slot id=d1-1-s1 name=d1-1-s1></slot>"
      u"<slot id=d1-1-s2 name=d1-1-s2></slot><div id=d1-1-2></div></template>"
      u"<div id=d1-2></div><slot id=d1-s0></slot>"
      u"<slot id=d1-s1 name=d1-s1 slot=d1-1-s1></slot>"
      u"<slot id=d1-s2 name=d1-s2></slot><div id=d1-3></div>"
      u"<div id=d1-4 slot=d1-1-s1></div></div></template>"
      u"<div id=d2 slot=d1-s1></div><div id=d3 slot=d1-s2></div>"
      u"<div id=d4 slot=nonexistent></div><div id=d5></div></div>"
      u"<div id=d6></div>");
  const Element& d1 = document.ById(u"d1");
  EXPECT_EQ(Walk(d1),
            "d1(d1-1(d1-1-1 d1-1-s1(d1-s1(d2) d1-4) d1-1-s2 d1-1-2))");
  EXPECT_EQ(
      NameOf(*FlatTreeTraversal::NextSkippingChildren(document.ById(u"d2"))),
      "d1-4");
  EXPECT_EQ(NameOf(*FlatTreeTraversal::NextSkippingChildren(d1)), "d6");

  // A slot that is not in the flat tree still has its nodes.
  EXPECT_EQ(NameOf(*FlatTreeTraversal::Parent(document.ById(u"d3"))), "d1-s2");
  EXPECT_FALSE(FlatTreeTraversal::Contains(d1, document.ById(u"d3")));
  ExpectOutside(document.ById(u"d4"));
}

// A slot's nodes with those of another slot, one that no slot takes and a
// comment between them. The second slot of a name takes none.
TEST(FlatTreeTraversalTest, NodesOfSlotsAmongEachOther) {
  const TestDocument document(
      u"<div id=host><template shadowrootmode=open><slot id=s1></slot>"
      u"<slot id=s2 name=b></slot><slot id=s3 name=b></slot></template>"
      u"<i id=i1></i><!-- --><b id=b1 slot=b></b><u id=u1 slot=none></u>"
      u"<i id=i2></i><b id=b2 slot=b></b></div>");
  EXPECT_EQ(Walk(document.ById(u"host")), "host(s1(i1 i2) s2(b1 b2) s3)");
  ExpectOutside(document.ById(u"u1"));
}

// Next() and Previous() take the order that Walk() has.
TEST(FlatTreeTraversalTest, Order) {
  const TestDocument document(
      u"<div id=before></div>"
      u"<div id=host><template shadowrootmode=open>"
      u"<p id=p><slot id=slot></slot></p><b id=b></b></template>"
      u"<i id=i><u id=u></u></i><s id=s slot=none></s></div>"
      u"<div id=after></div>");
  const Element& host = document.ById(u"host");
  EXPECT_EQ(Walk(host), "host(p(slot(i(u))) b)");

  std::string names;
  const Node* last = nullptr;
  for (const Node* node = &host; node;
       node = FlatTreeTraversal::Next(*node, &host)) {
    base::StrAppend(&names, {last ? " " : "", NameOf(*node)});
    if (last) {
      EXPECT_TRUE(FlatTreeTraversal::Previous(*node) == last);
      EXPECT_TRUE(FlatTreeTraversal::Previous(*node, &host) == last);
    }
    EXPECT_EQ(FlatTreeTraversal::IsDescendantOf(*node, host), node != &host);
    last = node;
  }
  EXPECT_EQ(names, "host p slot i u b");
  EXPECT_EQ(NameOf(*FlatTreeTraversal::Next(*last)), "after");
  EXPECT_EQ(NameOf(*FlatTreeTraversal::Previous(host)), "before");
  EXPECT_TRUE(FlatTreeTraversal::Previous(host, &host) == nullptr);

  const Element& u = document.ById(u"u");
  EXPECT_TRUE(FlatTreeTraversal::CommonAncestor(
                  u, document.ById(u"host", u"b")) == &host);
  EXPECT_TRUE(FlatTreeTraversal::CommonAncestor(u, host) == &host);
  EXPECT_TRUE(FlatTreeTraversal::CommonAncestor(u, u) == &u);
  EXPECT_TRUE(FlatTreeTraversal::CommonAncestor(u, document.ById(u"s")) ==
              nullptr);
}

TEST(FlatTreeTraversalTest, SlotInDocumentTree) {
  const TestDocument document(
      u"<div id=parent><slot id=slot><div id=child1></div>"
      u"<div id=child2></div></slot></div>");
  EXPECT_EQ(Walk(document.ById(u"parent")), "parent(slot(child1 child2))");
}

TEST(FlatTreeTraversalTest, FallbackContent) {
  constexpr std::u16string_view kShadowTree =
      u"<div id=d1><template shadowrootmode=open>"
      u"<div id=before></div><slot id=slot><p id=p>fallback content</p></slot>"
      u"<div id=after></div></template>";
  const TestDocument shown(base::StrCat({kShadowTree, u"</div>"}));
  EXPECT_EQ(Walk(shown.ById(u"d1")), "d1(before slot(p(#text)) after)");

  const TestDocument skipped(
      base::StrCat({kShadowTree, u"<span id=span></span></div>"}));
  EXPECT_EQ(Walk(skipped.ById(u"d1")), "d1(before slot(span) after)");
  ExpectOutside(skipped.ById(u"d1", u"p"));
}

// Blink's user agent gives these a shadow tree, whose slot, if it has one,
// leaves nodes out. A textarea has it here too, with its text in it.
TEST(FlatTreeTraversalTest, HiddenByUserAgent) {
  const TestDocument document(
      u"<body><textarea id=textarea>a</textarea>"
      u"<select id=list size=4><option id=o1></option>\n<!-- -->"
      u"<option id=o2></option></select><meter id=meter><b id=b></b></meter>");
  EXPECT_EQ(Walk(document.ById(u"textarea")), "textarea(DIV(#text))");
  ExpectOutside(*document.ById(u"textarea").FirstChild());
  EXPECT_EQ(Walk(document.ById(u"list")), "list(o1 o2)");
  EXPECT_EQ(Walk(document.ById(u"meter")), "meter(DIV(DIV(DIV)))");
  ExpectOutside(document.ById(u"b"));
}

}  // namespace

}  // namespace mitto
