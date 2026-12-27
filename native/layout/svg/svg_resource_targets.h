// The elements that the url()s of a document's boxes in SVG name by ID, as the
// SVGTreeScopeResources of each of Blink's trees keep theirs. An ID is looked
// for once until a tree changes (dom_tree_version.h), as a hit test asks for
// the same few for each of many boxes.

#ifndef MITTO_LAYOUT_SVG_SVG_RESOURCE_TARGETS_H_
#define MITTO_LAYOUT_SVG_SVG_RESOURCE_TARGETS_H_

#include <stddef.h>
#include <stdint.h>

#include <map>
#include <string>
#include <utility>

#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Element;
class Node;

class SvgResourceTargets {
 public:
  SvgResourceTargets();
  SvgResourceTargets(const SvgResourceTargets&) = delete;
  SvgResourceTargets& operator=(const SvgResourceTargets&) = delete;
  ~SvgResourceTargets();

  void Trace(cppgc::Visitor* visitor) const;

  // The first element with the ID in the tree of `scope_root`, a document or a
  // shadow root, or null.
  Element* Find(const Node& scope_root, const std::u16string& id);

  size_t GetSizeForTesting() const { return elements_.size(); }

 private:
  // The number of the trees that the rest is of.
  uint64_t dom_tree_version_ = 0;
  // Where in `elements_` what a root and an ID give is. No root goes away
  // before a tree changes.
  std::map<std::pair<const Node*, std::u16string>, size_t> index_;
  WeakHeapVector<Element> elements_;
  // How many of `elements_` are null.
  size_t missing_count_ = 0;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SVG_SVG_RESOURCE_TARGETS_H_
