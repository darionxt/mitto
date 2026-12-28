#include "mitto/layout/parts_without_boxes.h"

#include "mitto/dom/element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/html_select_element.h"
#include "mitto/dom/input_type.h"
#include "mitto/layout/layout_box.h"

namespace mitto {

bool HasPartsWithoutBoxes(const LayoutBox& box) {
  const Node* const node = box.GetNode();
  if (!node || !node->IsElementNode()) {
    return false;
  }
  const auto& element = static_cast<const Element&>(*node);
  if (element.HasHTMLTagName(u"input")) {
    return static_cast<const HTMLInputElement&>(element)
        .GetInputType()
        .IsBaseTemporalInputType();
  }
  if (element.HasHTMLTagName(u"select")) {
    // A list box has only a slot for its options, as Blink's
    // ListBoxSelectType::CreateShadowSubtree() makes it.
    return static_cast<const HTMLSelectElement&>(element).UsesMenuList();
  }
  return element.HasHTMLTagName(u"details") ||
         element.HasHTMLTagName(u"marquee") ||
         element.HasHTMLTagName(u"option") ||
         element.HasHTMLTagName(u"optgroup");
}

}  // namespace mitto
