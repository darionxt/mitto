// The elements that the url()s of a document's boxes in SVG name by ID, as the
// SVGTreeScopeResources of each of Blink's trees keep theirs. The IDs of a tree
// are listed once and kept until a tree changes (dom_tree_version.h), as a hit
// test asks for those of many boxes, some of which may name nothing.

#ifndef MITTO_LAYOUT_SVG_SVG_RESOURCE_TARGETS_H_
#define MITTO_LAYOUT_SVG_SVG_RESOURCE_TARGETS_H_

#include <stddef.h>
#include <stdint.h>

#include <map>
#include <set>
#include <string>
#include <utility>

#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Element;
class Node;

class SvgResourceTargets {
  CPPGC_DISALLOW_NEW();

 public:
  SvgResourceTargets();
  SvgResourceTargets(const SvgResourceTargets&) = delete;
  SvgResourceTargets& operator=(const SvgResourceTargets&) = delete;
  ~SvgResourceTargets();

  void Trace(cppgc::Visitor* visitor) const;

  // The first element with the ID in the tree of `scope_root`, a document or a
  // shadow root, or null.
  Element* Find(const Node& scope_root, const std::u16string& id);

 private:
  void AddElementsOf(const Node& scope_root);

  // The number of the trees that the rest is of.
  uint64_t dom_tree_version_ = 0;
  // The roots of the trees that are listed.
  CPPGC_PLUGIN_IGNORE("None goes away before a tree changes, which empties it.")
  std::set<const Node*> roots_;
  // Where in `elements_` what a root and an ID give is.
  CPPGC_PLUGIN_IGNORE("None goes away before a tree changes, which empties it.")
  std::map<std::pair<const Node*, std::u16string>, size_t> index_;
  WeakHeapVector<Element> elements_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SVG_SVG_RESOURCE_TARGETS_H_
