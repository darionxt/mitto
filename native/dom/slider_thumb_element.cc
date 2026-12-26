// Upstream: third_party/blink/renderer/core/html/forms/slider_thumb_element.cc

#include "mitto/dom/slider_thumb_element.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/layout_theme.h"
#include "mitto/dom/shadow_element_utils.h"
#include "mitto/layout/layout_object.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

// static
SliderThumbElement* SliderThumbElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<SliderThumbElement>(document);
}

SliderThumbElement::SliderThumbElement(Document& document)
    : HTMLDivElement(document) {
  SetShadowPseudoId(kPseudoSliderThumb);
}

void SliderThumbElement::SetPositionFromValue() {
  if (LayoutObject* const layout_object = GetLayoutObject()) {
    layout_object->SetNeedsLayout();
  }
}

void SliderThumbElement::AdjustStyle(ComputedStyleBuilder& builder) const {
  // The control has its style before its parts have theirs.
  const ComputedStyle& host_style = *OwnerShadowHost()->LastComputedStyle();
  switch (host_style.EffectiveAppearance()) {
    case AppearanceValue::kSliderVertical:
      builder.SetEffectiveAppearance(AppearanceValue::kSliderThumbVertical);
      break;
    case AppearanceValue::kSliderHorizontal:
      builder.SetEffectiveAppearance(AppearanceValue::kSliderThumbHorizontal);
      break;
    case AppearanceValue::kMediaSlider:
      builder.SetEffectiveAppearance(AppearanceValue::kMediaSliderThumb);
      break;
    case AppearanceValue::kMediaVolumeSlider:
      builder.SetEffectiveAppearance(AppearanceValue::kMediaVolumeSliderThumb);
      break;
    default:
      break;
  }
  AdjustSliderThumbSize(builder);
}

}  // namespace mitto
