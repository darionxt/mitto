#include "mitto/dom/xpath_node_set.h"

#include <stdint.h>

#include <limits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "base/check_op.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/attr.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"

namespace mitto::xpath {

namespace {

// Past this many nodes, a walk of the whole tree sorts faster than comparing
// the nodes' ancestors.
constexpr size_t kTraversalSortCutoff = 10000;

// A node and its ancestors, the node first: an attribute's element comes
// right after the attribute.
using Ancestors = std::vector<Node*>;

Node* ParentWithDepth(size_t depth, const Ancestors& parents) {
  CHECK_GE(parents.size(), depth + 1);
  return parents[parents.size() - 1 - depth];
}

// Sorts the chains from `from` to `to` by the nodes they start with, as
// Blink's SortBlock() does. No script runs and nothing is allocated on the
// heap meanwhile, and every node is reachable from the set being sorted.
void SortBlock(size_t from,
               size_t to,
               std::vector<Ancestors>& parent_matrix,
               bool may_contain_attribute_nodes) {
  CHECK_LT(from + 1, to);
  size_t min_depth = std::numeric_limits<size_t>::max();
  for (size_t i = from; i < to; ++i) {
    const size_t depth = parent_matrix[i].size() - 1;
    if (min_depth > depth) {
      min_depth = depth;
    }
  }

  // The deepest ancestor that every chain shares.
  size_t common_ancestor_depth = min_depth;
  Node* common_ancestor;
  while (true) {
    common_ancestor =
        ParentWithDepth(common_ancestor_depth, parent_matrix[from]);
    if (common_ancestor_depth == 0) {
      break;
    }
    bool all_equal = true;
    for (size_t i = from + 1; i < to; ++i) {
      if (common_ancestor !=
          ParentWithDepth(common_ancestor_depth, parent_matrix[i])) {
        all_equal = false;
        break;
      }
    }
    if (all_equal) {
      break;
    }
    --common_ancestor_depth;
  }

  if (common_ancestor_depth == min_depth) {
    // One of the nodes is the common ancestor, which comes first.
    for (size_t i = from; i < to; ++i) {
      if (common_ancestor == parent_matrix[i][0]) {
        std::swap(parent_matrix[i], parent_matrix[from]);
        if (from + 2 < to) {
          SortBlock(from + 1, to, parent_matrix, may_contain_attribute_nodes);
        }
        return;
      }
    }
  }

  if (may_contain_attribute_nodes && common_ancestor->IsElementNode()) {
    // An element's attributes come before its children, in no order that
    // XPath sets: they keep the order they are in.
    size_t sorted_end = from;
    for (size_t i = sorted_end; i < to; ++i) {
      Node* const node = parent_matrix[i][0];
      if (node->GetNodeType() == Node::kAttributeNode &&
          static_cast<Attr*>(node)->OwnerElement() == common_ancestor) {
        std::swap(parent_matrix[i], parent_matrix[sorted_end++]);
      }
    }
    if (sorted_end != from) {
      if (to - sorted_end > 1) {
        SortBlock(sorted_end, to, parent_matrix, may_contain_attribute_nodes);
      }
      return;
    }
  }

  // The children of the common ancestor divide the chains into groups, in
  // the children's order, and each group sorts on its own.
  std::unordered_set<Node*> parent_nodes;
  for (size_t i = from; i < to; ++i) {
    parent_nodes.insert(
        ParentWithDepth(common_ancestor_depth + 1, parent_matrix[i]));
  }
  size_t previous_group_end = from;
  size_t group_end = from;
  for (Node* child = common_ancestor->FirstChild(); child;
       child = child->NextSibling()) {
    if (!parent_nodes.contains(child)) {
      continue;
    }
    for (size_t i = group_end; i < to; ++i) {
      if (ParentWithDepth(common_ancestor_depth + 1, parent_matrix[i]) ==
          child) {
        std::swap(parent_matrix[i], parent_matrix[group_end++]);
      }
    }
    if (group_end - previous_group_end > 1) {
      SortBlock(previous_group_end, group_end, parent_matrix,
                may_contain_attribute_nodes);
    }
    previous_group_end = group_end;
  }
}

// The root of the tree that holds `node`, as Blink's FindRootNode() has it.
Node* FindRootNode(Node* node) {
  if (node->GetNodeType() == Node::kAttributeNode) {
    node = static_cast<Attr*>(node)->OwnerElement();
  }
  return &node->TreeRoot();
}

}  // namespace

// static
NodeSet* NodeSet::Create() {
  return bindings::MakeGarbageCollected<NodeSet>();
}

// static
NodeSet* NodeSet::Create(const NodeSet& other) {
  NodeSet* const node_set = Create();
  node_set->ReplaceWith(other);
  return node_set;
}

NodeSet::NodeSet() = default;

void NodeSet::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(nodes_);
}

void NodeSet::ReplaceWith(const NodeSet& other) {
  if (&other == this) {
    return;
  }
  is_sorted_ = other.is_sorted_;
  subtrees_are_disjoint_ = other.subtrees_are_disjoint_;
  nodes_.clear();
  Append(other);
}

void NodeSet::Append(const NodeSet& other) {
  // Read first, in case `other` is this set.
  const std::vector<Node*> nodes = other.nodes_.ToVector();
  for (Node* const node : nodes) {
    nodes_.push_back(node);
  }
}

void NodeSet::Sort() const {
  if (is_sorted_) {
    return;
  }
  const size_t node_count = nodes_.size();
  if (node_count < 2) {
    is_sorted_ = true;
    return;
  }
  if (node_count > kTraversalSortCutoff) {
    TraversalSort();
    return;
  }

  bool contains_attribute_nodes = false;
  std::vector<Ancestors> parent_matrix(node_count);
  for (size_t i = 0; i < node_count; ++i) {
    Ancestors& parents = parent_matrix[i];
    Node* node = nodes_[i];
    parents.push_back(node);
    if (node->GetNodeType() == Node::kAttributeNode) {
      node = static_cast<Attr*>(node)->OwnerElement();
      parents.push_back(node);
      contains_attribute_nodes = true;
    }
    for (node = node->ParentNode(); node; node = node->ParentNode()) {
      parents.push_back(node);
    }
  }
  SortBlock(0, node_count, parent_matrix, contains_attribute_nodes);

  // The same nodes in a new order, so nothing is allocated.
  for (size_t i = 0; i < node_count; ++i) {
    nodes_.set(i, parent_matrix[i][0]);
  }
  // Blink leaves its flag as it was, so the next Sort() sorts again.
}

void NodeSet::TraversalSort() const {
  const size_t node_count = nodes_.size();
  CHECK_GT(node_count, 1u);
  std::unordered_set<Node*> nodes;
  // The attributes of the set, by their elements, which come right after
  // their element in the order of its attributes.
  std::unordered_map<Element*, std::vector<Attr*>> attributes;
  for (size_t i = 0; i < node_count; ++i) {
    Node* const node = nodes_[i];
    nodes.insert(node);
    if (node->GetNodeType() == Node::kAttributeNode) {
      Attr* const attr = static_cast<Attr*>(node);
      attributes[attr->OwnerElement()].push_back(attr);
    }
  }

  std::vector<Node*> sorted_nodes;
  sorted_nodes.reserve(node_count);
  Node* const root = FindRootNode(nodes_[0]);
  for (Node* node = root; node; node = node->NextInTree(root)) {
    if (nodes.contains(node)) {
      sorted_nodes.push_back(node);
    }
    if (!node->IsElementNode() || attributes.empty()) {
      continue;
    }
    auto* const element = static_cast<Element*>(node);
    const auto found = attributes.find(element);
    if (found == attributes.end()) {
      continue;
    }
    for (const Element::Attribute& attribute : element->attributes()) {
      for (Attr* const attr : found->second) {
        if (attr->LocalName() == attribute.name.local_name &&
            attr->NamespaceURI() == attribute.name.namespace_uri) {
          sorted_nodes.push_back(attr);
          break;
        }
      }
    }
  }

  if (sorted_nodes.size() == node_count) {
    for (size_t i = 0; i < node_count; ++i) {
      nodes_.set(i, sorted_nodes[i]);
    }
    return;
  }
  // A node outside the first node's tree is not found, and Blink's sort
  // drops it.
  nodes_.clear();
  for (Node* const node : sorted_nodes) {
    nodes_.push_back(node);
  }
}

Node* NodeSet::FirstNode() const {
  if (IsEmpty()) {
    return nullptr;
  }
  Sort();
  return nodes_[0];
}

Node* NodeSet::AnyNode() const {
  if (IsEmpty()) {
    return nullptr;
  }
  return nodes_[0];
}

}  // namespace mitto::xpath
