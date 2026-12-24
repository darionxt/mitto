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
// Upstream: third_party/blink/renderer/core/dom/flat_tree_traversal.h
// Upstream: third_party/blink/renderer/core/dom/flat_tree_traversal.cc

#include "mitto/dom/flat_tree.h"

#include <algorithm>

#include "mitto/dom/element.h"
#include "mitto/dom/html_slot_element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/user_agent_part.h"

namespace mitto {

std::vector<Node*> FlatTreeChildren(const Element& element) {
  if (element.HasHTMLTagName(u"slot")) {
    const auto& slot = static_cast<const HTMLSlotElement&>(element);
    if (slot.SupportsAssignment()) {
      std::vector<Node*> nodes = slot.AssignedNodes();
      if (!nodes.empty()) {
        return nodes;
      }
    }
  }
  std::vector<Node*> children;
  const Node* const shadow_root = element.GetShadowRoot();
  const Node& parent = shadow_root ? *shadow_root : element;
  for (Node* child = parent.FirstChild(); child; child = child->NextSibling()) {
    if ((child->IsElementNode() || child->IsTextNode()) &&
        (shadow_root || !IsHiddenByUserAgent(element, *child))) {
      children.push_back(child);
    }
  }
  return children;
}

namespace {

// Whether `node`, a child of `parent` or of its shadow root, is one that
// FlatChildren() gives it.
bool IsFlatChildOf(const Node& node, const Node& parent) {
  return parent.IsDocumentNode() ||
         ((node.IsElementNode() || node.IsTextNode()) &&
          node.FlatTreeParent() == &parent);
}

std::vector<Node*> FlatChildren(const Node& node) {
  if (node.IsElementNode()) {
    return FlatTreeChildren(static_cast<const Element&>(node));
  }
  std::vector<Node*> children;
  for (Node* child = node.FirstChild(); child; child = child->NextSibling()) {
    children.push_back(child);
  }
  return children;
}

Node* FlatSibling(const Node& node, bool next) {
  const Node* const parent = node.FlatTreeParent();
  if (!parent) {
    return nullptr;
  }
  // Its siblings in the DOM that have the same parent in the flat tree, but for
  // what a slot takes, whose order the slot has.
  if (node.ParentNode() == parent || node.ParentNode()->IsShadowRoot()) {
    Node* sibling = next ? node.NextSibling() : node.PreviousSibling();
    while (sibling && !IsFlatChildOf(*sibling, *parent)) {
      sibling = next ? sibling->NextSibling() : sibling->PreviousSibling();
    }
    return sibling;
  }
  const std::vector<Node*> children = FlatChildren(*parent);
  const auto it = std::find(children.begin(), children.end(), &node);
  if (it == children.end()) {
    return nullptr;
  }
  if (next) {
    return it + 1 == children.end() ? nullptr : *(it + 1);
  }
  return it == children.begin() ? nullptr : *(it - 1);
}

}  // namespace

Node* FlatTreeNext(const Node& node, const Node* stay_within) {
  if (const std::vector<Node*> children = FlatChildren(node);
      !children.empty()) {
    return children.front();
  }
  return FlatTreeNextSkippingChildren(node, stay_within);
}

Node* FlatTreeNextSkippingChildren(const Node& node, const Node* stay_within) {
  for (const Node* current = &node; current && current != stay_within;
       current = current->FlatTreeParent()) {
    if (Node* const sibling = FlatSibling(*current, /*next=*/true)) {
      return sibling;
    }
  }
  return nullptr;
}

Node* FlatTreePrevious(const Node& node) {
  if (Node* previous = FlatSibling(node, /*next=*/false)) {
    for (std::vector<Node*> children = FlatChildren(*previous);
         !children.empty(); children = FlatChildren(*previous)) {
      previous = children.back();
    }
    return previous;
  }
  return node.FlatTreeParent();
}

Node* FlatTreePreviousAbsoluteSibling(const Node& node) {
  for (const Node* current = &node; current;
       current = current->FlatTreeParent()) {
    if (Node* const sibling = FlatSibling(*current, /*next=*/false)) {
      return sibling;
    }
  }
  return nullptr;
}

}  // namespace mitto
