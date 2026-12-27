#include "mitto/layout/svg/svg_resource_targets.h"

#include "mitto/dom/document.h"
#include "mitto/dom/dom_tree_version.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/shadow_root.h"

namespace mitto {

SvgResourceTargets::SvgResourceTargets() = default;

SvgResourceTargets::~SvgResourceTargets() = default;

void SvgResourceTargets::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(elements_);
}

Element* SvgResourceTargets::Find(const Node& scope_root,
                                  const std::u16string& id) {
  if (dom_tree_version_ != DomTreeVersion()) {
    index_.clear();
    elements_.clear();
    dom_tree_version_ = DomTreeVersion();
  }
  const auto [entry, is_new] =
      index_.try_emplace({&scope_root, id}, elements_.size());
  if (is_new) {
    elements_.push_back(
        scope_root.IsDocumentNode()
            ? static_cast<const Document&>(scope_root).GetElementById(id)
            : static_cast<const ShadowRoot&>(scope_root).GetElementById(id));
  }
  return elements_[entry->second];
}

}  // namespace mitto
