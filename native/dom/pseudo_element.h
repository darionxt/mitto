// A pseudo-element that has a box, such as ::before: an element that stands in
// the tree of boxes beside the children of the element it is of, its
// originating element, and in no tree of the DOM. No script can see it.
// BoxTree makes it when the style of its originating element asks for one, and
// takes it away again.
//
// Upstream: third_party/blink/renderer/core/dom/pseudo_element.h
// Upstream: third_party/blink/renderer/core/dom/pseudo_element.cc
// Upstream: third_party/blink/renderer/core/dom/pseudo_element_data.h
// Upstream: third_party/blink/renderer/core/dom/node.h
// Upstream: third_party/blink/renderer/core/layout/generated_children.h
// Upstream: third_party/blink/renderer/core/style/content_data.cc

#ifndef MITTO_DOM_PSEUDO_ELEMENT_H_
#define MITTO_DOM_PSEUDO_ELEMENT_H_

#include <array>

#include "base/memory/scoped_refptr.h"
#include "mitto/dom/element.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class LayoutObject;

class PseudoElement final : public Element {
 public:
  PseudoElement(Element& originating_element, PseudoId pseudo_id);

  PseudoId GetPseudoId() const override;

  // The style of its box, for `style`, the one that it has itself. One in
  // `display: contents` has a box all the same, which no script sees, so that
  // the boxes of its content can be found.
  scoped_refptr<const ComputedStyle> LayoutStyle(
      const ComputedStyle& style) const;

  // Makes the boxes of what its `content` gives, in its own box.
  void AttachContent();

 private:
  const PseudoId pseudo_id_;
};

// Node::kElementChildPseudoOrder: where the boxes of an element's
// pseudo-elements are, with kPseudoIdNone for the element's children.
inline constexpr std::array kElementChildPseudoOrder = {
    kPseudoIdBefore,
    kPseudoIdNone,
    kPseudoIdAfter,
};

// The pseudo-elements of one element.
class PseudoElementData final
    : public cppgc::GarbageCollected<PseudoElementData> {
 public:
  PseudoElementData();
  PseudoElementData(const PseudoElementData&) = delete;
  PseudoElementData& operator=(const PseudoElementData&) = delete;
  ~PseudoElementData();

  void Trace(cppgc::Visitor* visitor) const;

  PseudoElement* Get(PseudoId pseudo_id) const;
  void Set(PseudoId pseudo_id, PseudoElement* pseudo_element);

 private:
  // By kElementChildPseudoOrder.
  std::array<cppgc::Member<PseudoElement>, kElementChildPseudoOrder.size()>
      elements_;
};

// Whether pseudo-elements can have their boxes in this one, which those of
// controls do not take.
bool CanHaveGeneratedChildren(const LayoutObject& layout_object);

}  // namespace mitto

#endif  // MITTO_DOM_PSEUDO_ELEMENT_H_
