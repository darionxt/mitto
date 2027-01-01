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

#include "mitto/dom/xpath_node_set.h"

#include <algorithm>
#include <limits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "base/check_op.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/attr.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_map.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_set.h"
#include "v8/include/cppgc/macros.h"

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
  absl::flat_hash_set<Node*> parent_nodes;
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

// The root of the tree that holds `node`, as Blink's FindRootNode() has it:
// an attribute's element's, or the attribute itself once it has none.
Node* FindRootNode(Node* node) {
  if (node->GetNodeType() == Node::kAttributeNode) {
    if (Element* const owner = static_cast<Attr*>(node)->OwnerElement()) {
      node = owner;
    }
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

NodeSet::NodeSet() : nodes_(bindings::MakeGarbageCollected<Nodes>()) {}

void NodeSet::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(nodes_);
}

NodeSet::Nodes::Nodes() = default;

NodeSet::Nodes::~Nodes() = default;

void NodeSet::Nodes::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(items);
}

void NodeSet::ReplaceWith(const NodeSet& other) {
  if (&other == this) {
    return;
  }
  is_sorted_ = other.is_sorted_;
  subtrees_are_disjoint_ = other.subtrees_are_disjoint_;
  nodes_->items.clear();
  Append(other);
}

void NodeSet::Swap(NodeSet& other) {
  std::swap(is_sorted_, other.is_sorted_);
  std::swap(subtrees_are_disjoint_, other.subtrees_are_disjoint_);
  nodes_.Swap(other.nodes_);
}

void NodeSet::Append(const NodeSet& other) {
  // Read first, in case `other` is this set.
  CPPGC_PLUGIN_IGNORE("|other| holds them.")
  const std::vector<Node*> nodes = other.nodes_->items.ToStdVector();
  for (Node* const node : nodes) {
    nodes_->items.push_back(node);
  }
}

void NodeSet::Sort() const {
  if (is_sorted_) {
    return;
  }
  const size_t node_count = nodes_->items.size();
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
    Node* node = nodes_->items[i];
    parents.push_back(node);
    if (node->GetNodeType() == Node::kAttributeNode) {
      contains_attribute_nodes = true;
      // An attribute that has left its element since the set was made is the
      // root of a tree of its own, where Blink's sort reads a null element.
      node = static_cast<Attr*>(node)->OwnerElement();
      if (!node) {
        continue;
      }
      parents.push_back(node);
    }
    for (node = node->ParentNode(); node; node = node->ParentNode()) {
      parents.push_back(node);
    }
  }

  // The nodes of each tree sort among themselves, the trees in the order of
  // their first nodes, where Blink's sort reads past the end of a chain, since
  // nodes of two trees share no ancestor. Within one evaluation that happens
  // only when id() finds an element of the document from a node of another
  // tree, or when nodes have moved since.
  absl::flat_hash_map<Node*, size_t> tree_of_root;
  std::vector<size_t> tree(node_count);
  for (size_t i = 0; i < node_count; ++i) {
    tree[i] =
        tree_of_root.try_emplace(parent_matrix[i].back(), tree_of_root.size())
            .first->second;
  }
  if (tree_of_root.size() > 1) {
    std::vector<size_t> order(node_count);
    for (size_t i = 0; i < node_count; ++i) {
      order[i] = i;
    }
    std::ranges::stable_sort(
        order, [&tree](size_t a, size_t b) { return tree[a] < tree[b]; });
    std::vector<Ancestors> grouped(node_count);
    for (size_t i = 0; i < node_count; ++i) {
      grouped[i] = std::move(parent_matrix[order[i]]);
    }
    parent_matrix = std::move(grouped);
    std::ranges::stable_sort(tree);
  }
  for (size_t start = 0; start < node_count;) {
    size_t end = start + 1;
    while (end < node_count && tree[end] == tree[start]) {
      ++end;
    }
    if (end - start > 1) {
      SortBlock(start, end, parent_matrix, contains_attribute_nodes);
    }
    start = end;
  }

  // The same nodes in a new order, so nothing is allocated.
  for (size_t i = 0; i < node_count; ++i) {
    nodes_->items.set(i, parent_matrix[i][0]);
  }
  // Blink leaves its flag as it was, so the next Sort() sorts again.
}

void NodeSet::TraversalSort() const {
  const size_t node_count = nodes_->items.size();
  CHECK_GT(node_count, 1u);
  absl::flat_hash_set<Node*> nodes;
  // The attributes of the set, by their elements, which come right after
  // their element in the order of its attributes.
  CPPGC_PLUGIN_IGNORE("This set holds them.")
  std::unordered_map<Element*, std::vector<Attr*>> attributes;
  for (size_t i = 0; i < node_count; ++i) {
    Node* const node = nodes_->items[i];
    nodes.insert(node);
    if (node->GetNodeType() == Node::kAttributeNode) {
      Attr* const attr = static_cast<Attr*>(node);
      attributes[attr->OwnerElement()].push_back(attr);
    }
  }

  CPPGC_PLUGIN_IGNORE("Each holds the tree that all of them are in.")
  std::vector<Node*> sorted_nodes;
  sorted_nodes.reserve(node_count);
  Node* const root = FindRootNode(nodes_->items[0]);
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
      nodes_->items.set(i, sorted_nodes[i]);
    }
    return;
  }
  // A node outside the first node's tree is not found, and Blink's sort
  // drops it.
  nodes_->items.clear();
  for (Node* const node : sorted_nodes) {
    nodes_->items.push_back(node);
  }
}

Node* NodeSet::FirstNode() const {
  if (IsEmpty()) {
    return nullptr;
  }
  Sort();
  return nodes_->items[0];
}

Node* NodeSet::AnyNode() const {
  if (IsEmpty()) {
    return nullptr;
  }
  return nodes_->items[0];
}

}  // namespace mitto::xpath
