#include "mitto/layout/svg/svg_resource_targets.h"

#include <utility>

#include "mitto/dom/document.h"
#include "mitto/dom/dom_tree_version.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/shadow_root.h"

namespace mitto {

namespace {

// How many IDs that no element has are kept, as new styles can name ever more
// of them without a change of a tree.
constexpr size_t kMaxMissing = 1000;

}  // namespace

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
    missing_count_ = 0;
    dom_tree_version_ = DomTreeVersion();
  }
  std::pair<const Node*, std::u16string> key(&scope_root, id);
  if (const auto found = index_.find(key); found != index_.end()) {
    return elements_[found->second];
  }
  Element* const element =
      scope_root.IsDocumentNode()
          ? static_cast<const Document&>(scope_root).GetElementById(id)
          : static_cast<const ShadowRoot&>(scope_root).GetElementById(id);
  if (!element) {
    if (missing_count_ == kMaxMissing) {
      return nullptr;
    }
    ++missing_count_;
  }
  index_.emplace(std::move(key), elements_.size());
  elements_.push_back(element);
  return element;
}

}  // namespace mitto
