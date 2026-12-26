// A part of a <progress>, which has a box only where the page gives the control
// a look of its own.
//
// Upstream: third_party/blink/renderer/core/html/shadow/progress_shadow_element.h
// Upstream: third_party/blink/renderer/core/html/shadow/progress_shadow_element.cc

#ifndef MITTO_DOM_PROGRESS_SHADOW_ELEMENT_H_
#define MITTO_DOM_PROGRESS_SHADOW_ELEMENT_H_

#include "mitto/dom/html_div_element.h"

namespace mitto {

class ComputedStyleBuilder;
class Document;

class ProgressShadowElement final : public HTMLDivElement {
 public:
  static ProgressShadowElement* Create(Document& document);

  explicit ProgressShadowElement(Document& document);

  // Element:
  void AdjustStyle(ComputedStyleBuilder& builder) const override;
};

}  // namespace mitto

#endif  // MITTO_DOM_PROGRESS_SHADOW_ELEMENT_H_
