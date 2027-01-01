// Copyright (C) 2012 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// The flat tree: a shadow host has the nodes of its shadow tree as children,
// and a slot the nodes that are assigned to it. Node::FlatTreeParent() is the
// way up.
//
// Upstream: third_party/blink/renderer/core/dom/flat_tree_traversal.h
// Upstream: third_party/blink/renderer/core/dom/flat_tree_traversal.cc

#ifndef MITTO_DOM_FLAT_TREE_H_
#define MITTO_DOM_FLAT_TREE_H_

#include <stdint.h>

#include <vector>

#include "mitto/dom/node.h"

namespace mitto {

class Element;

// FlatTreeTraversal's children of `element`, without the comments and
// processing instructions, which nothing that asks has a use for. Only the tree
// holds them, so the list is good until the tree changes.
std::vector<Node*> FlatTreeChildren(const Element& element);

// FlatTreeTraversal's walks in the order of the flat tree, as
// FlatTreeChildren() gives each element's children and all of a document's:
// Next() and NextSkippingChildren(), which stay within `stay_within` if it is
// not null, Previous(), and PreviousAbsoluteSibling(), the previous sibling of
// the node or of its nearest ancestor that has one. Each gives null at the end.
Node* FlatTreeNext(const Node& node, const Node* stay_within = nullptr);
Node* FlatTreeNextSkippingChildren(const Node& node,
                                   const Node* stay_within = nullptr);
Node* FlatTreePrevious(const Node& node);
Node* FlatTreePreviousAbsoluteSibling(const Node& node);

// The flat tree with the comments and processing instructions, as the templates
// of editing walk over it. No node that these take is a shadow root, which is
// not in the flat tree. A child of a host that no slot takes, and one that the
// user agent hides, has no parent and no siblings there.
class FlatTreeTraversal {
 public:
  FlatTreeTraversal() = delete;

  static Node* Parent(const Node& node) { return node.FlatTreeParent(); }
  static Node* FirstChild(const Node& parent);
  static Node* LastChild(const Node& parent);
  static bool HasChildren(const Node& parent) { return FirstChild(parent); }
  static Node* NextSibling(const Node& node);
  static Node* PreviousSibling(const Node& node);
  // The child at `index`, or null.
  static Node* ChildAt(const Node& parent, uint32_t index);
  static uint32_t CountChildren(const Node& parent);
  // The index of `node` among its siblings.
  static uint32_t Index(const Node& node);
  // The nodes after and before `node` in the order of the tree, or null. They
  // stay in `stay_within`, if that is not null.
  static Node* NextSkippingChildren(const Node& node,
                                    const Node* stay_within = nullptr);
  static Node* Next(const Node& node, const Node* stay_within = nullptr);
  static Node* Previous(const Node& node, const Node* stay_within = nullptr);
  // The node before `node` where each comes after its children: its last child,
  // or else the previous sibling of the nearest of its ancestors that has one.
  static Node* PreviousPostOrder(const Node& node,
                                 const Node* stay_within = nullptr);
  // Whether `node` is `container` or in it.
  static bool Contains(const Node& container, const Node& node);
  // Whether `node` is in `ancestor`, and not `ancestor` itself.
  static bool IsDescendantOf(const Node& node, const Node& ancestor) {
    return &node != &ancestor && Contains(ancestor, node);
  }
  // The innermost node that both are in or are, or null.
  static Node* CommonAncestor(const Node& a, const Node& b);
};

}  // namespace mitto

#endif  // MITTO_DOM_FLAT_TREE_H_
