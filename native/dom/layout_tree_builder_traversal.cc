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
// Copyright (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2011 Adobe Systems Incorporated. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/dom/layout_tree_builder_traversal.h
// Upstream: third_party/blink/renderer/core/dom/layout_tree_builder_traversal.cc
// Upstream: third_party/blink/renderer/core/style/computed_style.cc

#include "mitto/dom/layout_tree_builder_traversal.h"

#include <stddef.h>

#include <algorithm>
#include <iterator>

#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_slot_element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/pseudo_class_state.h"
#include "mitto/dom/pseudo_element.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/layout/layout_object.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "v8/include/cppgc/macros.h"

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

Node* FirstFlatTreeChild(const Node& node) {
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

Node* NextFlatTreeSibling(const Node& node) {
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

void AppendFlatTreeChildren(const Element& element,
                            std::vector<Node*>& children) {
  if (const HTMLSlotElement* const slot = AsSlotWithList(element)) {
    for (Node* const child : slot->BoxChildren().ToVector()) {
      if (child->BoxState().parent.Get() == &element) {
        children.push_back(child);
      }
    }
    return;
  }
  for (Node* child = FirstFlatTreeChild(element); child;
       child = FirstOf(child->NextSibling(), element)) {
    children.push_back(child);
  }
}

// The first of the children and pseudo-elements of `parent` from `it` on, a
// place in kElementChildPseudoOrder.
template <typename Iterator>
Node* FirstChildFrom(const Element& parent, Iterator it) {
  for (; it != kElementChildPseudoOrder.end(); ++it) {
    Node* const child = *it == kPseudoIdNone
                            ? FirstFlatTreeChild(parent)
                            : static_cast<Node*>(parent.GetPseudoElement(*it));
    if (child) {
      return child;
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

// The box of `element` in the top layer, unless it waits for a new one.
LayoutObject* AttachedInTopLayer(const Element& element) {
  LayoutObject* const layout_object = element.GetLayoutObject();
  return layout_object && !element.BoxState().needs_reattach &&
                 layout_object->IsInTopLayer()
             ? layout_object
             : nullptr;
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
  CPPGC_PLUGIN_IGNORE("The flat tree or |element| holds them.")
  std::vector<Node*> children;
  const bool has_pseudo_elements = element.HasPseudoElements();
  for (const PseudoId pseudo_id : kElementChildPseudoOrder) {
    if (pseudo_id == kPseudoIdNone) {
      AppendFlatTreeChildren(element, children);
    } else if (has_pseudo_elements) {
      if (PseudoElement* const pseudo_element =
              element.GetPseudoElement(pseudo_id)) {
        children.push_back(pseudo_element);
      }
    }
  }
  return children;
}

Node* FirstChild(const Node& node) {
  if (!node.IsElementNode() ||
      !static_cast<const Element&>(node).HasPseudoElements()) {
    return FirstFlatTreeChild(node);
  }
  return FirstChildFrom(static_cast<const Element&>(node),
                        kElementChildPseudoOrder.begin());
}

Node* NextSibling(const Node& node) {
  const PseudoId pseudo_id = node.GetPseudoId();
  if (pseudo_id == kPseudoIdNone) {
    if (Node* const next = NextFlatTreeSibling(node)) {
      return next;
    }
  }
  const Element* const parent = ParentElement(node);
  if (!parent || !parent->HasPseudoElements()) {
    return nullptr;
  }
  return FirstChildFrom(*parent, std::next(std::ranges::find(
                                     kElementChildPseudoOrder, pseudo_id)));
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
  return InsertionPointFor(NextSiblingLayoutObjectInternal(node));
}

LayoutObject* InsertionPointFor(LayoutObject* next) {
  // A text that is in an anonymous inline box for `display: contents`
  // (LayoutTreeBuilderForText) stands for that box. Otherwise every AddChild()
  // would have to walk up to find the right parent and siblings.
  if (!next || !next->IsText()) {
    return next;
  }
  LayoutObject* const parent = next->Parent();
  if (!IsAnonymousInline(parent)) {
    return next;
  }
  // Should return a normal result for display:ruby though it can be an
  // anonymous inline.
  if (parent->IsInlineRuby()) [[unlikely]] {
    return next;
  }
  return parent;
}

bool IsRenderedInTopLayer(const Element& element, const ComputedStyle& style) {
  if (element.GetPseudoId() == kPseudoIdBackdrop) {
    const Element* const originating_element = ParentElement(element);
    return originating_element &&
           pseudo_class_state::IsInTopLayer(*originating_element);
  }
  return style.Overlay() == EOverlay::kAuto &&
         pseudo_class_state::IsInTopLayer(element);
}

LayoutObject* NextInTopLayer(const Element& element) {
  const bool is_backdrop = element.GetPseudoId() == kPseudoIdBackdrop;
  const Element* const owner = is_backdrop ? ParentElement(element) : &element;
  bool is_above = false;
  for (const Element* const other :
       element.GetDocument().TopLayerElements().ToVector()) {
    if (is_above) {
      if (const Element* const backdrop =
              other->GetPseudoElement(kPseudoIdBackdrop)) {
        if (LayoutObject* const box = AttachedInTopLayer(*backdrop)) {
          return box;
        }
      }
    }
    if (is_above || (is_backdrop && other == owner)) {
      if (LayoutObject* const box = AttachedInTopLayer(*other)) {
        return box;
      }
    }
    is_above = is_above || other == owner;
  }
  return nullptr;
}

}  // namespace mitto::layout_tree_builder_traversal
