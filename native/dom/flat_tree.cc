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
#include <iterator>

#include "base/check.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_slot_element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/slot_assignment.h"
#include "mitto/dom/user_agent_part.h"

namespace mitto {

namespace {

// The nodes that `node` takes as a slot, or none if it is no slot or takes
// none.
std::vector<Node*> AssignedNodesOf(const Node& node) {
  if (!node.IsElementNode() ||
      !static_cast<const Element&>(node).HasHTMLTagName(u"slot")) {
    return {};
  }
  const auto& slot = static_cast<const HTMLSlotElement&>(node);
  return slot.SupportsAssignment() ? slot.AssignedNodes()
                                   : std::vector<Node*>();
}

// The node whose children in the DOM's tree are those of `node` in the flat
// tree, unless it is a slot that takes nodes.
const Node& ParentOfFlatTreeChildren(const Node& node) {
  if (node.IsElementNode()) {
    if (const Node* const shadow_root =
            static_cast<const Element&>(node).GetShadowRoot()) {
      return *shadow_root;
    }
  }
  return node;
}

// Whether the user agent keeps `child` out of the flat tree, as no slot of
// `parent`'s shadow tree would take it. `parent` has no shadow root of a
// page's.
bool IsHiddenChild(const Node& parent, const Node& child) {
  return parent.IsElementNode() &&
         IsHiddenByUserAgent(static_cast<const Element&>(parent), child);
}

// `child`, a child of `parent` or null, or the nearest of its siblings that is
// in the flat tree, past it or before it.
Node* SkipHiddenForward(const Node& parent, Node* child) {
  while (child && IsHiddenChild(parent, *child)) {
    child = child->NextSibling();
  }
  return child;
}
Node* SkipHiddenBackward(const Node& parent, Node* child) {
  while (child && IsHiddenChild(parent, *child)) {
    child = child->PreviousSibling();
  }
  return child;
}

// FlatTreeTraversal::TraverseSiblingsForHostChild(): the nodes that the slot
// which takes `node`, a host's child, takes, or none if none does.
std::vector<Node*> AssignedNodesWith(const Node& node) {
  const HTMLSlotElement* const slot = slot_assignment::FindSlot(node);
  return slot ? slot->AssignedNodes() : std::vector<Node*>();
}

bool IsChildOfShadowHost(const Node& node) {
  const Node* const parent = node.ParentNode();
  return parent && parent->IsElementNode() &&
         static_cast<const Element*>(parent)->GetShadowRoot();
}

}  // namespace

std::vector<Node*> FlatTreeChildren(const Element& element) {
  std::vector<Node*> nodes = AssignedNodesOf(element);
  if (!nodes.empty()) {
    return nodes;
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

// static
Node* FlatTreeTraversal::FirstChild(const Node& parent) {
  DCHECK(!parent.IsShadowRoot());
  const std::vector<Node*> assigned_nodes = AssignedNodesOf(parent);
  if (!assigned_nodes.empty()) {
    return assigned_nodes.front();
  }
  const Node& dom_parent = ParentOfFlatTreeChildren(parent);
  return SkipHiddenForward(dom_parent, dom_parent.FirstChild());
}

// static
Node* FlatTreeTraversal::LastChild(const Node& parent) {
  DCHECK(!parent.IsShadowRoot());
  const std::vector<Node*> assigned_nodes = AssignedNodesOf(parent);
  if (!assigned_nodes.empty()) {
    return assigned_nodes.back();
  }
  const Node& dom_parent = ParentOfFlatTreeChildren(parent);
  return SkipHiddenBackward(dom_parent, dom_parent.LastChild());
}

// static
Node* FlatTreeTraversal::NextSibling(const Node& node) {
  DCHECK(!node.IsShadowRoot());
  if (IsChildOfShadowHost(node)) {
    const std::vector<Node*> siblings = AssignedNodesWith(node);
    auto next = std::ranges::find(siblings, &node);
    if (next == siblings.end() || ++next == siblings.end()) {
      return nullptr;
    }
    return *next;
  }
  const Node* const parent = node.ParentNode();
  if (!parent || IsHiddenChild(*parent, node)) {
    return nullptr;
  }
  return SkipHiddenForward(*parent, node.NextSibling());
}

// static
Node* FlatTreeTraversal::PreviousSibling(const Node& node) {
  DCHECK(!node.IsShadowRoot());
  if (IsChildOfShadowHost(node)) {
    const std::vector<Node*> siblings = AssignedNodesWith(node);
    const auto it = std::ranges::find(siblings, &node);
    if (it == siblings.end() || it == siblings.begin()) {
      return nullptr;
    }
    return *std::prev(it);
  }
  const Node* const parent = node.ParentNode();
  if (!parent || IsHiddenChild(*parent, node)) {
    return nullptr;
  }
  return SkipHiddenBackward(*parent, node.PreviousSibling());
}

// static
Node* FlatTreeTraversal::ChildAt(const Node& parent, uint32_t index) {
  const std::vector<Node*> assigned_nodes = AssignedNodesOf(parent);
  if (!assigned_nodes.empty()) {
    return index < assigned_nodes.size() ? assigned_nodes[index] : nullptr;
  }
  Node* child = FirstChild(parent);
  for (; child && index; --index) {
    child = NextSibling(*child);
  }
  return child;
}

// static
uint32_t FlatTreeTraversal::CountChildren(const Node& parent) {
  const std::vector<Node*> assigned_nodes = AssignedNodesOf(parent);
  if (!assigned_nodes.empty()) {
    return static_cast<uint32_t>(assigned_nodes.size());
  }
  uint32_t count = 0;
  for (const Node* child = FirstChild(parent); child;
       child = NextSibling(*child)) {
    ++count;
  }
  return count;
}

// static
uint32_t FlatTreeTraversal::Index(const Node& node) {
  if (IsChildOfShadowHost(node)) {
    const std::vector<Node*> siblings = AssignedNodesWith(node);
    const auto it = std::ranges::find(siblings, &node);
    return it == siblings.end()
               ? 0
               : static_cast<uint32_t>(std::distance(siblings.begin(), it));
  }
  uint32_t index = 0;
  for (const Node* sibling = PreviousSibling(node); sibling;
       sibling = PreviousSibling(*sibling)) {
    ++index;
  }
  return index;
}

// static
Node* FlatTreeTraversal::NextSkippingChildren(const Node& node) {
  for (const Node* ancestor = &node; ancestor; ancestor = Parent(*ancestor)) {
    if (Node* const sibling = NextSibling(*ancestor)) {
      return sibling;
    }
  }
  return nullptr;
}

// static
bool FlatTreeTraversal::Contains(const Node& container, const Node& node) {
  for (const Node* ancestor = &node; ancestor; ancestor = Parent(*ancestor)) {
    if (ancestor == &container) {
      return true;
    }
  }
  return false;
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
