// The flat tree: a shadow host has the nodes of its shadow tree as children,
// and a slot the nodes that are assigned to it. Node::FlatTreeParent() is the
// way up.
//
// Upstream: third_party/blink/renderer/core/dom/flat_tree_traversal.h
// Upstream: third_party/blink/renderer/core/dom/flat_tree_traversal.cc

#ifndef MITTO_DOM_FLAT_TREE_H_
#define MITTO_DOM_FLAT_TREE_H_

#include <vector>

namespace mitto {

class Element;
class Node;

// FlatTreeTraversal's children of `element`, without the comments and
// processing instructions, which nothing that asks has a use for.
std::vector<Node*> FlatTreeChildren(const Element& element);

}  // namespace mitto

#endif  // MITTO_DOM_FLAT_TREE_H_
