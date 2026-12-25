#include "mitto/layout/parts_without_boxes.h"

#include "mitto/dom/element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/html_select_element.h"
#include "mitto/dom/input_type.h"
#include "mitto/layout/layout_box.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

bool HasPartsWithoutBoxes(const LayoutBox& box) {
  const Node* const node = box.GetNode();
  if (!node || !node->IsElementNode()) {
    return false;
  }
  const auto& element = static_cast<const Element&>(*node);
  if (element.HasHTMLTagName(u"input")) {
    const InputType::Type type =
        static_cast<const HTMLInputElement&>(element).GetInputType().type();
    if (type != InputType::Type::kCheckbox && type != InputType::Type::kRadio) {
      return true;
    }
    // Chrome sizes it by the theme's part, as
    // LayoutBox::DefaultIntrinsicContentInlineSize() gives it.
    const AppearanceValue appearance = box.Style().EffectiveAppearance();
    return appearance == AppearanceValue::kCheckbox ||
           appearance == AppearanceValue::kRadio;
  }
  if (element.HasHTMLTagName(u"select")) {
    // A list box has only a slot for its options, as Blink's
    // ListBoxSelectType::CreateShadowSubtree() makes it.
    return static_cast<const HTMLSelectElement&>(element).UsesMenuList();
  }
  return element.HasHTMLTagName(u"meter") ||
         element.HasHTMLTagName(u"progress") ||
         element.HasHTMLTagName(u"details") ||
         element.HasHTMLTagName(u"marquee") ||
         element.HasHTMLTagName(u"option") ||
         element.HasHTMLTagName(u"optgroup");
}

}  // namespace mitto
