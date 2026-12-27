#include "mitto/layout/svg/svg_resource_targets.h"

#include "mitto/dom/dom_tree_version.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"

namespace mitto {

SvgResourceTargets::SvgResourceTargets() = default;

SvgResourceTargets::~SvgResourceTargets() = default;

void SvgResourceTargets::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(elements_);
}

Element* SvgResourceTargets::Find(const Node& scope_root,
                                  const std::u16string& id) {
  if (dom_tree_version_ != DomTreeVersion()) {
    roots_.clear();
    index_.clear();
    elements_.clear();
    dom_tree_version_ = DomTreeVersion();
  }
  if (roots_.insert(&scope_root).second) {
    AddElementsOf(scope_root);
  }
  const auto found = index_.find({&scope_root, id});
  return found == index_.end() ? nullptr : elements_[found->second];
}

void SvgResourceTargets::AddElementsOf(const Node& scope_root) {
  for (Node* node = scope_root.FirstChild(); node;
       node = node->NextInTree(&scope_root)) {
    if (!node->IsElementNode()) {
      continue;
    }
    auto* const element = static_cast<Element*>(node);
    const std::u16string* const id = element->FindAttribute(u"id");
    if (id && !id->empty() &&
        index_.try_emplace({&scope_root, *id}, elements_.size()).second) {
      elements_.push_back(element);
    }
  }
}

}  // namespace mitto
