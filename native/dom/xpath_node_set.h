// Copyright (C) 2007 Alexey Proskuryakov <ap@webkit.org>
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright (C) 2007 Alexey Proskuryakov <ap@webkit.org>
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
// IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
// OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
// IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
// INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
// NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// XPath's node-set, as Blink's xpath::NodeSet keeps one: nodes in the order a
// step found them, which it sorts into document order only when asked, and
// two facts that let a path skip work, whether they are sorted and whether no
// node is inside another.
//
// Upstream: third_party/blink/renderer/core/xml/xpath_node_set.h
// Upstream: third_party/blink/renderer/core/xml/xpath_node_set.cc

#ifndef MITTO_DOM_XPATH_NODE_SET_H_
#define MITTO_DOM_XPATH_NODE_SET_H_

#include <stddef.h>

#include "mitto/dom/heap_vector.h"
#include "mitto/dom/node.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto::xpath {

class NodeSet final : public cppgc::GarbageCollected<NodeSet> {
 public:
  static NodeSet* Create();
  static NodeSet* Create(const NodeSet& other);

  NodeSet();
  NodeSet(const NodeSet&) = delete;
  NodeSet& operator=(const NodeSet&) = delete;

  void Trace(cppgc::Visitor* visitor) const;

  size_t size() const { return nodes_->items.size(); }
  bool IsEmpty() const { return nodes_->items.empty(); }
  Node* operator[](size_t index) const { return nodes_->items[index]; }

  // Takes the nodes and the two facts of `other`, which is left as it was.
  void ReplaceWith(const NodeSet& other);
  // Exchanges the nodes and the two facts with `other`, at once, as Blink's
  // Swap() does for a set that a step has just made.
  void Swap(NodeSet& other);

  // The set does not check that its nodes are unique.
  void Append(Node* node) { nodes_->items.push_back(node); }
  void Append(const NodeSet& other);

  // The first node in document order, or null for an empty set.
  Node* FirstNode() const;
  // The first node as the set holds them, or null.
  Node* AnyNode() const;

  // The caller says whether the nodes are in document order.
  void MarkSorted(bool is_sorted) { is_sorted_ = is_sorted; }
  bool IsSorted() const { return is_sorted_ || size() < 2; }
  // Puts the nodes in document order, an element's attributes after it and
  // before its children.
  void Sort() const;

  // The caller says that no node is an ancestor of another, which a set is
  // not unless it says so.
  void MarkSubtreesDisjoint(bool disjoint) {
    subtrees_are_disjoint_ = disjoint;
  }
  bool SubtreesAreDisjoint() const {
    return subtrees_are_disjoint_ || size() < 2;
  }

 private:
  // The nodes, apart from the set so that a swap is one of two pointers.
  class Nodes final : public cppgc::GarbageCollected<Nodes> {
   public:
    Nodes();
    Nodes(const Nodes&) = delete;
    Nodes& operator=(const Nodes&) = delete;
    ~Nodes();
    void Trace(cppgc::Visitor* visitor) const;
    HeapVector<Node> items;
  };

  void TraversalSort() const;

  mutable bool is_sorted_ = true;
  bool subtrees_are_disjoint_ = false;
  cppgc::Member<Nodes> nodes_;
};

}  // namespace mitto::xpath

#endif  // MITTO_DOM_XPATH_NODE_SET_H_
