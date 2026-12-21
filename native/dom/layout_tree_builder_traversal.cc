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
// Upstream: third_party/blink/renderer/core/dom/layout_tree_builder_traversal.h
// Upstream: third_party/blink/renderer/core/dom/layout_tree_builder_traversal.cc

#include "mitto/dom/layout_tree_builder_traversal.h"

#include <stddef.h>

#include "mitto/dom/element.h"
#include "mitto/dom/html_slot_element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/layout/layout_object.h"
#include "mitto/style/computed_style.h"

namespace mitto::layout_tree_builder_traversal {

namespace {

// `node` as a slot that takes slottables, whose children are in a list of its
// own, or null.
const HTMLSlotElement* AsSlotWithList(const Node& node) {
  if (!node.IsElementNode() ||
      !static_cast<const Element&>(node).HasHTMLTagName(u"slot")) {
    return nullptr;
  }
  const auto& slot = static_cast<const HTMLSlotElement&>(node);
  return slot.SupportsAssignment() ? &slot : nullptr;
}

// The first of `node` and its siblings in the DOM that is a child of `parent`
// in the flat tree. The others are comments, or hidden behind a shadow tree of
// the user agent's.
Node* FirstOf(Node* node, const Node& parent) {
  while (node && node->BoxState().parent.Get() != &parent) {
    node = node->NextSibling();
  }
  return node;
}

Node* FirstOf(const HTMLSlotElement& slot, size_t index) {
  const HeapVector<Node>& children = slot.BoxChildren();
  for (; index < children.size(); ++index) {
    if (children[index]->BoxState().parent.Get() == &slot) {
      return children[index];
    }
  }
  return nullptr;
}

Node* NextLayoutSiblingInternal(Node* node) {
  for (Node* sibling = node; sibling; sibling = NextSibling(*sibling)) {
    if (!HasDisplayContentsStyle(*sibling)) {
      return sibling;
    }
    if (Node* const inner = NextLayoutSiblingInternal(FirstChild(*sibling))) {
      return inner;
    }
  }
  return nullptr;
}

LayoutObject* NextSiblingLayoutObjectInternal(const Node& node) {
  for (Node* sibling = NextLayoutSibling(node); sibling;
       sibling = NextLayoutSibling(*sibling)) {
    // One that waits for its boxes may have an old one elsewhere.
    if (sibling->BoxState().needs_reattach) {
      continue;
    }
    LayoutObject* const layout_object = sibling->GetLayoutObject();
    // A box in the top layer is a child of the view.
    if (layout_object && !layout_object->IsInTopLayer()) {
      return layout_object;
    }
  }
  return nullptr;
}

bool IsAnonymousInline(const LayoutObject* object) {
  return object && object->IsAnonymous() && object->IsInline();
}

}  // namespace

bool HasDisplayContentsStyle(const Node& node) {
  if (!node.IsElementNode()) {
    return false;
  }
  const ComputedStyle* const style =
      static_cast<const Element&>(node).BoxStyle();
  return style && style->Display() == EDisplay::kContents;
}

Node* Parent(const Node& node) {
  return node.BoxState().parent.Get();
}

Element* ParentElement(const Node& node) {
  Node* const parent = Parent(node);
  return parent && parent->IsElementNode() ? static_cast<Element*>(parent)
                                           : nullptr;
}

std::vector<Node*> Children(const Element& element) {
  std::vector<Node*> children;
  if (const HTMLSlotElement* const slot = AsSlotWithList(element)) {
    for (Node* const child : slot->BoxChildren().ToVector()) {
      if (child->BoxState().parent.Get() == &element) {
        children.push_back(child);
      }
    }
    return children;
  }
  for (Node* child = FirstChild(element); child;
       child = FirstOf(child->NextSibling(), element)) {
    children.push_back(child);
  }
  return children;
}

Node* FirstChild(const Node& node) {
  if (const HTMLSlotElement* const slot = AsSlotWithList(node)) {
    return FirstOf(*slot, 0);
  }
  const Node* parent = &node;
  if (node.IsElementNode()) {
    if (const ShadowRoot* const shadow_root =
            static_cast<const Element&>(node).GetShadowRoot()) {
      parent = shadow_root;
    }
  }
  return FirstOf(parent->FirstChild(), node);
}

Node* NextSibling(const Node& node) {
  const Node* const parent = Parent(node);
  if (!parent) {
    return nullptr;
  }
  if (const HTMLSlotElement* const slot = AsSlotWithList(*parent)) {
    const HeapVector<Node>& children = slot->BoxChildren();
    for (size_t i = 0; i < children.size(); ++i) {
      if (children[i] == &node) {
        return FirstOf(*slot, i + 1);
      }
    }
    return nullptr;
  }
  return FirstOf(node.NextSibling(), *parent);
}

Node* LayoutParent(const Node& node) {
  Node* parent = Parent(node);
  while (parent && HasDisplayContentsStyle(*parent)) {
    parent = Parent(*parent);
  }
  return parent;
}

LayoutObject* ParentLayoutObject(const Node& node) {
  const Node* const parent = LayoutParent(node);
  return parent ? parent->GetLayoutObject() : nullptr;
}

Node* FirstLayoutChild(const Node& node) {
  return NextLayoutSiblingInternal(FirstChild(node));
}

Node* NextLayoutSibling(const Node& node) {
  if (Node* const sibling = NextLayoutSiblingInternal(NextSibling(node))) {
    return sibling;
  }
  const Node* parent = Parent(node);
  while (parent && HasDisplayContentsStyle(*parent)) {
    if (Node* const sibling = NextLayoutSiblingInternal(NextSibling(*parent))) {
      return sibling;
    }
    parent = Parent(*parent);
  }
  return nullptr;
}

LayoutObject* NextSiblingLayoutObject(const Node& node) {
  LayoutObject* const next = NextSiblingLayoutObjectInternal(node);
  // A text that is in an anonymous inline box for `display: contents`
  // (LayoutTreeBuilderForText) stands for that box. Otherwise every AddChild()
  // would have to walk up to find the right parent and siblings.
  if (!next || !next->IsText()) {
    return next;
  }
  LayoutObject* const parent = next->Parent();
  return IsAnonymousInline(parent) ? parent : next;
}

}  // namespace mitto::layout_tree_builder_traversal
