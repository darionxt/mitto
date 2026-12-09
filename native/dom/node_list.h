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
//
// The DOM's NodeList: a node's childNodes, a live view of its children, as
// Blink's ChildNodeList reads them on each access; a list that does not
// change, as Blink's StaticNodeList, which querySelectorAll() and a
// MutationRecord's addedNodes give; and the live list of getElementsByName(),
// as Blink's NameNodeList, which keeps the elements it found until a tree
// changes (dom_tree_version.h). LabelsNodeList and RadioNodeList inherit
// from it, live lists whose subclass finds their nodes, which it keeps the
// same way.
//
// Upstream: third_party/blink/renderer/core/dom/child_node_list.cc
// Upstream: third_party/blink/renderer/core/dom/node_list.h
// Upstream: third_party/blink/renderer/core/dom/static_node_list.h
// Upstream: third_party/blink/renderer/core/dom/name_node_list.cc

#ifndef MITTO_DOM_NODE_LIST_H_
#define MITTO_DOM_NODE_LIST_H_

#include <stdint.h>

#include <optional>
#include <string>
#include <vector>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/node.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class NodeList : public bindings::ScriptWrappable {
 public:
  enum class Type {
    kChildNodes,
    kStatic,
    kName,
    // The labels of an element (labels_node_list.h).
    kLabels,
    // A form's radio node list of a name, of its controls or of its images
    // (radio_node_list.h).
    kRadio,
    kRadioImg,
  };

  // The children of `root`.
  static NodeList* CreateChildNodes(Node* root);
  // `nodes`, which the list keeps as they are.
  static NodeList* CreateStatic(const std::vector<Node*>& nodes);
  // The HTML elements under `document` whose name attribute is `name`.
  static NodeList* CreateName(Node* document, const std::u16string& name);
  // An empty one, for a Known Gap that gives one.
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);

  NodeList(Type type, Node* root);
  ~NodeList() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  uint32_t Length() const;
  Node* Item(uint32_t index) const;

  Type type() const { return type_; }
  const std::u16string& name() const { return name_; }

 protected:
  // A live list's nodes, which a subclass finds, in order.
  virtual void CollectLiveNodes(HeapVector<Node>& nodes) const {}
  Node* root() const { return root_.Get(); }
  void set_name(const std::u16string& name) { name_ = name; }

 private:
  // The elements of a name list, or a subclass's nodes, found again if a tree
  // changed since the last time.
  const HeapVector<Node>& NamedElements() const;
  const HeapVector<Node>& LiveNodes() const;

  const Type type_;
  cppgc::Member<Node> root_;
  std::u16string name_;
  // A static list's nodes, or the elements a name list found.
  mutable HeapVector<Node> nodes_;
  mutable std::optional<uint64_t> nodes_version_;
};

}  // namespace mitto

#endif  // MITTO_DOM_NODE_LIST_H_
