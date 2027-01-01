// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2007, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2014 Samsung Electronics. All rights reserved.
// Copyright (C) 2004, 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2007 Apple Inc. All rights reserved.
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
// Copyright (C) 2007, 2008 Apple Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1.  Redistributions of source code must retain the above copyright
//     notice, this list of conditions and the following disclaimer.
// 2.  Redistributions in binary form must reproduce the above copyright
//     notice, this list of conditions and the following disclaimer in the
//     documentation and/or other materials provided with the distribution.
// 3.  Neither the name of Apple Computer, Inc. ("Apple") nor the names of
//     its contributors may be used to endorse or promote products derived
//     from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL APPLE OR ITS CONTRIBUTORS BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
// ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/node_list.h"

#include "mitto/bindings/v8_node_list.h"
#include "mitto/dom/dom_tree_version.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"

namespace mitto {

// static
NodeList* NodeList::CreateChildNodes(Node* root) {
  return bindings::MakeGarbageCollected<NodeList>(Type::kChildNodes, root);
}

// static
NodeList* NodeList::CreateStatic(const std::vector<Node*>& nodes) {
  NodeList* const list =
      bindings::MakeGarbageCollected<NodeList>(Type::kStatic, nullptr);
  for (Node* node : nodes) {
    list->nodes_.push_back(node);
  }
  return list;
}

// static
NodeList* NodeList::CreateName(Node* document, const std::u16string& name) {
  NodeList* const list =
      bindings::MakeGarbageCollected<NodeList>(Type::kName, document);
  list->name_ = name;
  return list;
}

// static
bindings::ScriptWrappable* NodeList::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  return bindings::MakeForKnownGap<NodeList>(
      info, bindings::V8NodeList::kWrapperTypeInfo, Type::kStatic, nullptr);
}

NodeList::NodeList(Type type, Node* root) : type_(type), root_(root) {}

NodeList::~NodeList() = default;

const bindings::WrapperTypeInfo* NodeList::GetWrapperTypeInfo() const {
  return &bindings::V8NodeList::kWrapperTypeInfo;
}

void NodeList::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(root_);
  visitor->Trace(nodes_);
}

// Blink's NameNodeList::ElementMatches(), with
// GetElementsByNameOnlyHTMLElements, which is stable.
const HeapVector<Node>& NodeList::NamedElements() const {
  if (nodes_version_ == DomTreeVersion()) {
    return nodes_;
  }
  nodes_.clear();
  nodes_version_ = DomTreeVersion();
  for (Node* node = root_ ? root_->FirstChild() : nullptr; node;
       node = node->NextInTree(root_.Get())) {
    if (!node->IsElementNode()) {
      continue;
    }
    const auto& element = static_cast<const Element&>(*node);
    const std::u16string* name = element.FindAttribute(u"name");
    if (element.IsHTMLElement() && name && *name == name_) {
      nodes_.push_back(node);
    }
  }
  return nodes_;
}

const HeapVector<Node>& NodeList::LiveNodes() const {
  if (nodes_version_ == DomTreeVersion()) {
    return nodes_;
  }
  nodes_.clear();
  CollectLiveNodes(nodes_);
  // What a subclass reads may change no version, so the version is taken
  // after it, as the tree it read is then.
  nodes_version_ = DomTreeVersion();
  return nodes_;
}

uint32_t NodeList::Length() const {
  switch (type_) {
    case Type::kChildNodes: {
      uint32_t length = 0;
      for (Node* child = root_ ? root_->FirstChild() : nullptr; child;
           child = child->NextSibling()) {
        ++length;
      }
      return length;
    }
    case Type::kStatic:
      return static_cast<uint32_t>(nodes_.size());
    case Type::kName:
      return static_cast<uint32_t>(NamedElements().size());
    case Type::kLabels:
    case Type::kRadio:
    case Type::kRadioImg:
      return static_cast<uint32_t>(LiveNodes().size());
  }
}

Node* NodeList::Item(uint32_t index) const {
  switch (type_) {
    case Type::kChildNodes:
      for (Node* child = root_ ? root_->FirstChild() : nullptr; child;
           child = child->NextSibling()) {
        if (index-- == 0) {
          return child;
        }
      }
      return nullptr;
    case Type::kStatic:
      return index < nodes_.size() ? nodes_[index] : nullptr;
    case Type::kName: {
      const HeapVector<Node>& nodes = NamedElements();
      return index < nodes.size() ? nodes[index] : nullptr;
    }
    case Type::kLabels:
    case Type::kRadio:
    case Type::kRadioImg: {
      const HeapVector<Node>& nodes = LiveNodes();
      return index < nodes.size() ? nodes[index] : nullptr;
    }
  }
}

}  // namespace mitto
