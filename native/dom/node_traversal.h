// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011, 2012 Apple Inc.
// All rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2014 Samsung Electronics. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// The DOM's tree, as the templates of editing walk over it.
//
// Upstream: third_party/blink/renderer/core/dom/node.cc
// Upstream: third_party/blink/renderer/core/dom/node_traversal.h
// Upstream: third_party/blink/renderer/core/dom/node_traversal.cc

#ifndef MITTO_DOM_NODE_TRAVERSAL_H_
#define MITTO_DOM_NODE_TRAVERSAL_H_

#include <stdint.h>

#include "mitto/dom/node.h"

namespace mitto {

class NodeTraversal {
 public:
  NodeTraversal() = delete;

  static Node* Parent(const Node& node) { return node.ParentNode(); }
  static Node* FirstChild(const Node& parent) { return parent.FirstChild(); }
  static Node* LastChild(const Node& parent) { return parent.LastChild(); }
  static bool HasChildren(const Node& parent) { return parent.HasChildren(); }
  static Node* NextSibling(const Node& node) { return node.NextSibling(); }
  static Node* PreviousSibling(const Node& node) {
    return node.PreviousSibling();
  }
  // The child at `index`, or null.
  static Node* ChildAt(const Node& parent, uint32_t index);
  static uint32_t CountChildren(const Node& parent);
  // The index of `node` among its siblings.
  static uint32_t Index(const Node& node);
  // The nodes after and before `node` in the order of the tree, or null. They
  // stay in `stay_within`, if that is not null.
  static Node* NextSkippingChildren(const Node& node,
                                    const Node* stay_within = nullptr) {
    return node.NextInTreeSkippingChildren(stay_within);
  }
  static Node* Next(const Node& node, const Node* stay_within = nullptr) {
    return node.NextInTree(stay_within);
  }
  static Node* Previous(const Node& node, const Node* stay_within = nullptr);
  // The node before `node` where each comes after its children: its last child,
  // or else the previous sibling of the nearest of its ancestors that has one.
  static Node* PreviousPostOrder(const Node& node,
                                 const Node* stay_within = nullptr);
  // The innermost node that both are in or are, or null.
  static Node* CommonAncestor(const Node& a, const Node& b);
  // Whether `node` is in `ancestor`, and not `ancestor` itself.
  static bool IsDescendantOf(const Node& node, const Node& ancestor) {
    return &node != &ancestor && ancestor.IsInclusiveAncestorOf(node);
  }
};

}  // namespace mitto

#endif  // MITTO_DOM_NODE_TRAVERSAL_H_
