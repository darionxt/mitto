// The thumb of an <input type=range>. What dragging it does comes with input
// (roadmap, M9).
//
// Upstream: third_party/blink/renderer/core/html/forms/slider_thumb_element.h
// Upstream: third_party/blink/renderer/core/html/forms/slider_thumb_element.cc

#ifndef MITTO_DOM_SLIDER_THUMB_ELEMENT_H_
#define MITTO_DOM_SLIDER_THUMB_ELEMENT_H_

#include "mitto/dom/html_div_element.h"

namespace mitto {

class ComputedStyleBuilder;
class Document;

class SliderThumbElement final : public HTMLDivElement {
 public:
  static SliderThumbElement* Create(Document& document);

  explicit SliderThumbElement(Document& document);

  // Layout places the thumb by the value, so a new one asks for another layout
  // (block_layout_algorithm.cc).
  void SetPositionFromValue();

  // Element: the theme's look and size, unless a page gives the control another
  // look.
  void AdjustStyle(ComputedStyleBuilder& builder) const override;
};

}  // namespace mitto

#endif  // MITTO_DOM_SLIDER_THUMB_ELEMENT_H_
