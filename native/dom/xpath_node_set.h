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

  size_t size() const { return nodes_.size(); }
  bool IsEmpty() const { return nodes_.empty(); }
  Node* operator[](size_t index) const { return nodes_[index]; }

  // Takes the nodes and the two facts of `other`, which is left as it was.
  void ReplaceWith(const NodeSet& other);

  // The set does not check that its nodes are unique.
  void Append(Node* node) { nodes_.push_back(node); }
  void Append(const NodeSet& other);

  // The first node in document order, or null for an empty set.
  Node* FirstNode() const;
  // The first node as the set holds them, or null.
  Node* AnyNode() const;

  // The caller says whether the nodes are in document order.
  void MarkSorted(bool is_sorted) { is_sorted_ = is_sorted; }
  bool IsSorted() const { return is_sorted_ || nodes_.size() < 2; }
  // Puts the nodes in document order, an element's attributes after it and
  // before its children.
  void Sort() const;

  // The caller says that no node is an ancestor of another, which a set is
  // not unless it says so.
  void MarkSubtreesDisjoint(bool disjoint) {
    subtrees_are_disjoint_ = disjoint;
  }
  bool SubtreesAreDisjoint() const {
    return subtrees_are_disjoint_ || nodes_.size() < 2;
  }

 private:
  void TraversalSort() const;

  mutable bool is_sorted_ = true;
  bool subtrees_are_disjoint_ = false;
  mutable HeapVector<Node> nodes_;
};

}  // namespace mitto::xpath

#endif  // MITTO_DOM_XPATH_NODE_SET_H_
