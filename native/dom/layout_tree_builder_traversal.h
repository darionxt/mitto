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
// Walks the flat tree as the last update of the boxes left it (NodeBoxState),
// in the order that the boxes come in. An element in `display: contents` has no
// box, so that its children are layout children of what is around it.
//
// Upstream: third_party/blink/renderer/core/dom/layout_tree_builder_traversal.h
// Upstream: third_party/blink/renderer/core/dom/layout_tree_builder_traversal.cc
// Upstream: third_party/blink/renderer/core/style/computed_style.cc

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
// With the pseudo-elements. Only the tree holds them, so the list is good until
// one of them goes.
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
// What that is where `next`, which may be null, is the box of the next node.
LayoutObject* InsertionPointFor(LayoutObject* next);

// ComputedStyle::IsRenderedInTopLayer(), for an element or a backdrop with
// `style`.
bool IsRenderedInTopLayer(const Element& element, const ComputedStyle& style);
// The same for the new box of one in the top layer.
LayoutObject* NextInTopLayer(const Element& element);

}  // namespace layout_tree_builder_traversal

}  // namespace mitto

#endif  // MITTO_DOM_LAYOUT_TREE_BUILDER_TRAVERSAL_H_
