// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2000 Frederik Holljen (frederik.holljen@hig.no)
// Copyright (C) 2001 Peter Kelly (pmk@post.com)
// Copyright (C) 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2004, 2008 Apple Inc. All rights reserved.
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
// The DOM's NodeIterator, as Blink's NodeIterator walks a tree in order from
// a reference node, which the document moves when a node that holds it is
// removed (Document::NodeWillBeRemoved()).
//
// Upstream: third_party/blink/renderer/core/dom/node_iterator.cc

#ifndef MITTO_DOM_NODE_ITERATOR_H_
#define MITTO_DOM_NODE_ITERATOR_H_

#include <stdint.h>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/node_iterator_base.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class NodeIterator final : public bindings::ScriptWrappable,
                           public NodeIteratorBase {
 public:
  // Made through Document::CreateNodeIterator(), which attaches it to its
  // root's document.
  static NodeIterator* Create(Node* root,
                              uint32_t what_to_show,
                              v8::Local<v8::Object> filter);

  NodeIterator(v8::Isolate* isolate,
               Node* root,
               uint32_t what_to_show,
               v8::Local<v8::Object> filter);
  ~NodeIterator() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  Node* ReferenceNode() const { return reference_.node.Get(); }
  bool PointerBeforeReferenceNode() const {
    return reference_.is_pointer_before_node;
  }
  Node* NextNode(bindings::ExceptionState& exception_state);
  Node* PreviousNode(bindings::ExceptionState& exception_state);
  void Detach() {}

  // The DOM standard's "NodeIterator pre-removing steps".
  void NodeWillBeRemoved(Node& removed);

 private:
  struct NodePointer {
    CPPGC_DISALLOW_NEW();

   public:
    void Trace(cppgc::Visitor* visitor) const { visitor->Trace(node); }

    bool MoveToNext(Node* root);
    bool MoveToPrevious(Node* root);

    cppgc::Member<Node> node;
    bool is_pointer_before_node = true;
  };

  void UpdateForNodeRemoval(Node& removed, NodePointer& pointer) const;

  NodePointer reference_;
  // Where a call to nextNode() or previousNode() is, while its filter runs.
  NodePointer candidate_;
};

}  // namespace mitto

#endif  // MITTO_DOM_NODE_ITERATOR_H_
