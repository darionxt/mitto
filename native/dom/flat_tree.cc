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
#include "v8/include/cppgc/macros.h"

namespace mitto {

namespace {

// `node` as a slot that may take nodes, or null.
const HTMLSlotElement* AssignableSlot(const Node& node) {
  if (!node.IsElementNode() ||
      !static_cast<const Element&>(node).HasHTMLTagName(u"slot")) {
    return nullptr;
  }
  const auto& slot = static_cast<const HTMLSlotElement&>(node);
  return slot.SupportsAssignment() ? &slot : nullptr;
}

// The nodes that `node` takes as a slot, or none if it is no slot or takes
// none.
std::vector<Node*> AssignedNodesOf(const Node& node) {
  const HTMLSlotElement* const slot = AssignableSlot(node);
  return slot ? slot->AssignedNodes() : std::vector<Node*>();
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

bool IsChildOfShadowHost(const Node& node) {
  const Node* const parent = node.ParentNode();
  return parent && parent->IsElementNode() &&
         static_cast<const Element*>(parent)->GetShadowRoot();
}

}  // namespace

std::vector<Node*> FlatTreeChildren(const Element& element) {
  CPPGC_PLUGIN_IGNORE("The flat tree holds them.")
  std::vector<Node*> nodes = AssignedNodesOf(element);
  if (!nodes.empty()) {
    return nodes;
  }
  CPPGC_PLUGIN_IGNORE("The flat tree holds them.")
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
  if (const HTMLSlotElement* const slot = AssignableSlot(parent)) {
    if (Node* const first = slot_assignment::FirstSlottable(*slot)) {
      return first;
    }
  }
  const Node& dom_parent = ParentOfFlatTreeChildren(parent);
  return SkipHiddenForward(dom_parent, dom_parent.FirstChild());
}

// static
Node* FlatTreeTraversal::LastChild(const Node& parent) {
  DCHECK(!parent.IsShadowRoot());
  if (const HTMLSlotElement* const slot = AssignableSlot(parent)) {
    if (Node* const last = slot_assignment::LastSlottable(*slot)) {
      return last;
    }
  }
  const Node& dom_parent = ParentOfFlatTreeChildren(parent);
  return SkipHiddenBackward(dom_parent, dom_parent.LastChild());
}

// static
Node* FlatTreeTraversal::NextSibling(const Node& node) {
  DCHECK(!node.IsShadowRoot());
  if (IsChildOfShadowHost(node)) {
    return slot_assignment::NextSlottable(node);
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
    return slot_assignment::PreviousSlottable(node);
  }
  const Node* const parent = node.ParentNode();
  if (!parent || IsHiddenChild(*parent, node)) {
    return nullptr;
  }
  return SkipHiddenBackward(*parent, node.PreviousSibling());
}

// static
Node* FlatTreeTraversal::ChildAt(const Node& parent, uint32_t index) {
  CPPGC_PLUGIN_IGNORE("The flat tree holds them.")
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
  CPPGC_PLUGIN_IGNORE("The flat tree holds them.")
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
    const HTMLSlotElement* const slot = slot_assignment::FindSlot(node);
    if (!slot) {
      return 0;
    }
    CPPGC_PLUGIN_IGNORE("The flat tree holds them.")
    const std::vector<Node*> siblings = slot->AssignedNodes();
    return static_cast<uint32_t>(
        std::distance(siblings.begin(), std::ranges::find(siblings, &node)));
  }
  uint32_t index = 0;
  for (const Node* sibling = PreviousSibling(node); sibling;
       sibling = PreviousSibling(*sibling)) {
    ++index;
  }
  return index;
}

// static
Node* FlatTreeTraversal::NextSkippingChildren(const Node& node,
                                              const Node* stay_within) {
  for (const Node* ancestor = &node; ancestor && ancestor != stay_within;
       ancestor = Parent(*ancestor)) {
    if (Node* const sibling = NextSibling(*ancestor)) {
      return sibling;
    }
  }
  return nullptr;
}

// static
Node* FlatTreeTraversal::Next(const Node& node, const Node* stay_within) {
  if (Node* const child = FirstChild(node)) {
    return child;
  }
  for (const Node* runner = &node; runner && runner != stay_within;
       runner = Parent(*runner)) {
    if (Node* const next = NextSibling(*runner)) {
      return next;
    }
  }
  return nullptr;
}

// static
Node* FlatTreeTraversal::PreviousPostOrder(const Node& node,
                                           const Node* stay_within) {
  if (Node* const last_child = LastChild(node)) {
    return last_child;
  }
  for (const Node* ancestor = &node; ancestor && ancestor != stay_within;
       ancestor = Parent(*ancestor)) {
    if (Node* const sibling = PreviousSibling(*ancestor)) {
      return sibling;
    }
  }
  return nullptr;
}

Node* FlatTreeTraversal::Previous(const Node& node, const Node* stay_within) {
  if (&node == stay_within) {
    return nullptr;
  }
  Node* previous = PreviousSibling(node);
  if (!previous) {
    return Parent(node);
  }
  while (Node* const child = LastChild(*previous)) {
    previous = child;
  }
  return previous;
}

// static
Node* FlatTreeTraversal::CommonAncestor(const Node& a, const Node& b) {
  for (Node* ancestor = const_cast<Node*>(&a); ancestor;
       ancestor = Parent(*ancestor)) {
    if (Contains(*ancestor, b)) {
      return ancestor;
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
  CPPGC_PLUGIN_IGNORE("The flat tree holds them.")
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
  CPPGC_PLUGIN_IGNORE("The flat tree holds them.")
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
  CPPGC_PLUGIN_IGNORE("The flat tree holds them.")
  const std::vector<Node*> children = FlatChildren(node);
  if (!children.empty()) {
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
    CPPGC_PLUGIN_IGNORE("The flat tree holds them.")
    std::vector<Node*> children = FlatChildren(*previous);
    while (!children.empty()) {
      previous = children.back();
      children = FlatChildren(*previous);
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
