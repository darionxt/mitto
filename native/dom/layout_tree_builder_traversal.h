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
// Walks the flat tree as the last update of the boxes left it (NodeBoxState),
// in the order that the boxes come in. An element in `display: contents` has no
// box, so that its children are layout children of what is around it.
//
// Upstream: third_party/blink/renderer/core/dom/layout_tree_builder_traversal.h
// Upstream: third_party/blink/renderer/core/dom/layout_tree_builder_traversal.cc

#ifndef MITTO_DOM_LAYOUT_TREE_BUILDER_TRAVERSAL_H_
#define MITTO_DOM_LAYOUT_TREE_BUILDER_TRAVERSAL_H_

#include <vector>

namespace mitto {

class ComputedStyle;
class Element;
class LayoutObject;
class Node;

namespace layout_tree_builder_traversal {

bool HasDisplayContentsStyle(const Node& node);

// The document for the root element.
Node* Parent(const Node& node);
Element* ParentElement(const Node& node);
std::vector<Node*> Children(const Element& element);
Node* FirstChild(const Node& node);
Node* NextSibling(const Node& node);

// The nearest ancestor that is no element in `display: contents`.
Node* LayoutParent(const Node& node);
LayoutObject* ParentLayoutObject(const Node& node);
// They skip elements in `display: contents` and go through their children.
Node* FirstLayoutChild(const Node& node);
Node* NextLayoutSibling(const Node& node);
// The box that a new one of `node` goes in front of, or null for none.
LayoutObject* NextSiblingLayoutObject(const Node& node);

// ComputedStyle::IsRenderedInTopLayer(), for an element or a backdrop with
// `style`.
bool IsRenderedInTopLayer(const Element& element, const ComputedStyle& style);
// The same for the new box of one in the top layer.
LayoutObject* NextInTopLayer(const Element& element);

}  // namespace layout_tree_builder_traversal

}  // namespace mitto

#endif  // MITTO_DOM_LAYOUT_TREE_BUILDER_TRAVERSAL_H_
