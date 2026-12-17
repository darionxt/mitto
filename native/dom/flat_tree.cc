// Upstream: third_party/blink/renderer/core/dom/flat_tree_traversal.h
// Upstream: third_party/blink/renderer/core/dom/flat_tree_traversal.cc

#include "mitto/dom/flat_tree.h"

#include "mitto/dom/element.h"
#include "mitto/dom/html_slot_element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/user_agent_part.h"

namespace mitto {

std::vector<Node*> FlatTreeChildren(const Element& element) {
  if (element.HasHTMLTagName(u"slot")) {
    const auto& slot = static_cast<const HTMLSlotElement&>(element);
    if (slot.SupportsAssignment()) {
      std::vector<Node*> nodes = slot.AssignedNodes();
      if (!nodes.empty()) {
        return nodes;
      }
    }
  }
  std::vector<Node*> children;
  const Node* const shadow_root = element.GetShadowRoot();
  const Node& parent = shadow_root ? *shadow_root : element;
  for (Node* child = parent.FirstChild(); child; child = child->NextSibling()) {
    if ((child->IsElementNode() || child->IsTextNode()) &&
        (shadow_root || !IsHiddenByUserAgent(element, *child))) {
      children.push_back(child);
    }
  }
  return children;
}

}  // namespace mitto
