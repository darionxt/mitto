// Copyright 2025 The Chromium Authors
// Copyright 2025 Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// CSSPseudoElement: a pseudo-element by its name, such as the ::before of an
// element, which Element.pseudo() gives whether the pseudo-element has a box or
// not, and in no document too. PseudoElement (pseudo_element.h) is the one that
// has a box, which no page sees.
//
// Upstream: third_party/blink/renderer/core/dom/css_pseudo_element.h
// Upstream: third_party/blink/renderer/core/dom/css_pseudo_element.cc

#ifndef MITTO_DOM_CSS_PSEUDO_ELEMENT_H_
#define MITTO_DOM_CSS_PSEUDO_ELEMENT_H_

#include <string>
#include <string_view>
#include <utility>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/style/computed_style_constants.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Element;
class PseudoElement;

// https://drafts.csswg.org/css-pseudo-4/#CSSPseudoElement-interface
class CSSPseudoElement final : public bindings::ScriptWrappable {
 public:
  // CSSPseudoElementsCacheData: the objects of what is on one element or
  // pseudo-element, each for as long as something else holds it.
  using Cache = WeakHeapVector<CSSPseudoElement>;

  // `parent` is `element`, or a CSSPseudoElement on it. `argument` is the name
  // in the parentheses of a view transition's pseudo-element, and else "".
  CSSPseudoElement(mitto::Element& element,
                   bindings::ScriptWrappable& parent,
                   PseudoId pseudo_id,
                   std::u16string_view argument);
  ~CSSPseudoElement() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  std::u16string Type() const;
  mitto::Element* Element() const;
  // An Element or a CSSPseudoElement.
  bindings::ScriptWrappable* Parent() const;
  CSSPseudoElement* Pseudo(const std::u16string& type);

  // The same by the pseudo-element and the name in its parentheses. Null for
  // one that has no object or, in a view transition, that is no child of this.
  CSSPseudoElement* Pseudo(PseudoId pseudo_id, std::u16string_view argument);

  // The object of `pseudo_element`, or null for one that has none or whose
  // element is in no document.
  static CSSPseudoElement* From(PseudoElement& pseudo_element);

  // ConvertTypeToSupportedPseudoId(): the pseudo-element that `type` names and
  // the name in its parentheses, or kPseudoIdNone.
  static std::pair<PseudoId, std::u16string> ParseType(
      std::u16string_view type);
  // IsSupportedTypeForCSSPseudoElement(): whether one has an object.
  static bool IsSupported(PseudoId pseudo_id);
  // GetViewTransitionParent(): what a view transition's pseudo-element is in,
  // or kPseudoIdNone for ::view-transition and for any other pseudo-element.
  static std::pair<PseudoId, std::u16string> ViewTransitionParentOf(
      PseudoId pseudo_id,
      std::u16string_view argument);
  // The object in `cache`, which is `parent`'s, or a new one that it keeps.
  static CSSPseudoElement* FindOrCreate(Cache& cache,
                                        mitto::Element& element,
                                        bindings::ScriptWrappable& parent,
                                        PseudoId pseudo_id,
                                        std::u16string_view argument);

 private:
  const PseudoId pseudo_id_;
  const std::u16string argument_;
  const cppgc::Member<mitto::Element> element_;
  const cppgc::Member<bindings::ScriptWrappable> parent_;
  Cache css_pseudo_elements_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CSS_PSEUDO_ELEMENT_H_
