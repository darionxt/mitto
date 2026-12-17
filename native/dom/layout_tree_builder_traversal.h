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

}  // namespace layout_tree_builder_traversal

}  // namespace mitto

#endif  // MITTO_DOM_LAYOUT_TREE_BUILDER_TRAVERSAL_H_
