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

#include "mitto/dom/node_traversal.h"

namespace mitto {

Node* NodeTraversal::ChildAt(const Node& parent, uint32_t index) {
  Node* child = parent.FirstChild();
  for (; child && index; --index) {
    child = child->NextSibling();
  }
  return child;
}

uint32_t NodeTraversal::CountChildren(const Node& parent) {
  uint32_t count = 0;
  for (const Node* child = parent.FirstChild(); child;
       child = child->NextSibling()) {
    ++count;
  }
  return count;
}

uint32_t NodeTraversal::Index(const Node& node) {
  uint32_t index = 0;
  for (const Node* sibling = node.PreviousSibling(); sibling;
       sibling = sibling->PreviousSibling()) {
    ++index;
  }
  return index;
}

Node* NodeTraversal::PreviousPostOrder(const Node& node,
                                       const Node* stay_within) {
  if (Node* const last_child = node.LastChild()) {
    return last_child;
  }
  for (const Node* ancestor = &node; ancestor && ancestor != stay_within;
       ancestor = ancestor->ParentNode()) {
    if (Node* const sibling = ancestor->PreviousSibling()) {
      return sibling;
    }
  }
  return nullptr;
}

Node* NodeTraversal::Previous(const Node& node, const Node* stay_within) {
  if (&node == stay_within) {
    return nullptr;
  }
  Node* previous = node.PreviousSibling();
  if (!previous) {
    return node.ParentNode();
  }
  while (Node* const child = previous->LastChild()) {
    previous = child;
  }
  return previous;
}

Node* NodeTraversal::CommonAncestor(const Node& a, const Node& b) {
  if (&a == &b) {
    return const_cast<Node*>(&a);
  }
  if (&a.GetDocument() != &b.GetDocument()) {
    return nullptr;
  }
  int depth_a = 0;
  for (const Node* node = &a; node; node = node->ParentNode()) {
    if (node == &b) {
      return const_cast<Node*>(node);
    }
    ++depth_a;
  }
  int depth_b = 0;
  for (const Node* node = &b; node; node = node->ParentNode()) {
    if (node == &a) {
      return const_cast<Node*>(node);
    }
    ++depth_b;
  }
  const Node* iterator_a = &a;
  const Node* iterator_b = &b;
  for (; depth_a > depth_b; --depth_a) {
    iterator_a = iterator_a->ParentNode();
  }
  for (; depth_b > depth_a; --depth_b) {
    iterator_b = iterator_b->ParentNode();
  }
  while (iterator_a) {
    if (iterator_a == iterator_b) {
      return const_cast<Node*>(iterator_a);
    }
    iterator_a = iterator_a->ParentNode();
    iterator_b = iterator_b->ParentNode();
  }
  return nullptr;
}

}  // namespace mitto
