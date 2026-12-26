// Upstream: third_party/blink/renderer/core/html/shadow/progress_shadow_element.cc

#include "mitto/dom/progress_shadow_element.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

// static
ProgressShadowElement* ProgressShadowElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<ProgressShadowElement>(document);
}

ProgressShadowElement::ProgressShadowElement(Document& document)
    : HTMLDivElement(document) {}

void ProgressShadowElement::AdjustStyle(ComputedStyleBuilder& builder) const {
  // The control has its style before its parts have theirs.
  if (OwnerShadowHost()->LastComputedStyle()->EffectiveAppearance() !=
      AppearanceValue::kNone) {
    builder.SetDisplay(EDisplay::kNone);
  }
}

}  // namespace mitto
