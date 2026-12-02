// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The HTML Standard's ElementInternals, which attachInternals() gives a custom
// element, as Blink's: its target element, which it holds, the shadow root
// that it may give, the custom states that :state() matches, its ARIA strings
// and the elements of its ARIA attributes that take them. Its members of
// form-associated custom elements stay Known Gaps, with forms.
//
// Upstream: third_party/blink/renderer/core/html/custom/element_internals.cc

#ifndef MITTO_DOM_ELEMENT_INTERNALS_H_
#define MITTO_DOM_ELEMENT_INTERNALS_H_

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-traced-handle.h"

namespace mitto {

class CustomStateSet;
class Element;
class HTMLElement;
class ShadowRoot;

// The elements that a page set for one of the ARIA attributes that take
// elements, as an entry of Blink's explicitly_set_attr_elements_map_, which
// keeps a frozen array of them: the array, made when a getter first gives it,
// is the same until the next set.
class ExplicitlySetAttrElements final
    : public cppgc::GarbageCollected<ExplicitlySetAttrElements> {
 public:
  ExplicitlySetAttrElements(std::u16string_view name,
                            const std::vector<Element*>& elements);
  ~ExplicitlySetAttrElements();
  void Trace(cppgc::Visitor* visitor) const;

  const std::u16string name;
  HeapVector<Element> elements;
  v8::TracedReference<v8::Array> array;
};

class ElementInternals final : public bindings::ScriptWrappable {
 public:
  explicit ElementInternals(HTMLElement& target);
  ~ElementInternals() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  HTMLElement& Target() const { return *target_; }

  // The members of the interface. The target's shadow root, if it is
  // available to element internals: the type is named in full, as the method
  // takes its name.
  mitto::ShadowRoot* ShadowRoot() const;
  CustomStateSet* States();

  // The states, or null before states makes them.
  CustomStateSet* ExistingStates() const { return states_.Get(); }

  // Its reflected ARIA attributes, which keep their values apart from the
  // target's content attributes, as Blink's accessibility semantics map does:
  // null removes one.
  std::optional<std::u16string> ReflectedNullableStringAttribute(
      std::u16string_view name) const;
  void SetReflectedNullableStringAttribute(
      std::u16string_view name,
      const std::optional<std::u16string>& value);

  // The elements that a page set for an ARIA attribute that takes one, such
  // as aria-activedescendant, or null. Blink's GetElementAttribute() and
  // SetElementAttribute(): wherever the element is, connected or not, and
  // apart from the target's attributes.
  Element* GetElementAttribute(std::u16string_view name) const;
  void SetElementAttribute(std::u16string_view name, Element* element);
  // The same for one that takes several, as GetElementArrayAttribute() and
  // SetElementArrayAttribute(): a frozen array of them in the order given,
  // repeats too, the same array until the next set, or null.
  v8::Local<v8::Value> GetElementArrayAttribute(std::u16string_view name);
  void SetElementArrayAttribute(
      std::u16string_view name,
      const std::optional<std::vector<Element*>>& elements);

  // The members of AriaRelationshipAttributes.
  Element* AriaActiveDescendantElement() const {
    return GetElementAttribute(u"aria-activedescendant");
  }
  void SetAriaActiveDescendantElement(Element* element) {
    SetElementAttribute(u"aria-activedescendant", element);
  }
  v8::Local<v8::Value> AriaActionsElements() {
    return GetElementArrayAttribute(u"aria-actions");
  }
  void SetAriaActionsElements(
      const std::optional<std::vector<Element*>>& elements) {
    SetElementArrayAttribute(u"aria-actions", elements);
  }
  v8::Local<v8::Value> AriaControlsElements() {
    return GetElementArrayAttribute(u"aria-controls");
  }
  void SetAriaControlsElements(
      const std::optional<std::vector<Element*>>& elements) {
    SetElementArrayAttribute(u"aria-controls", elements);
  }
  v8::Local<v8::Value> AriaDescribedByElements() {
    return GetElementArrayAttribute(u"aria-describedby");
  }
  void SetAriaDescribedByElements(
      const std::optional<std::vector<Element*>>& elements) {
    SetElementArrayAttribute(u"aria-describedby", elements);
  }
  v8::Local<v8::Value> AriaDetailsElements() {
    return GetElementArrayAttribute(u"aria-details");
  }
  void SetAriaDetailsElements(
      const std::optional<std::vector<Element*>>& elements) {
    SetElementArrayAttribute(u"aria-details", elements);
  }
  v8::Local<v8::Value> AriaErrorMessageElements() {
    return GetElementArrayAttribute(u"aria-errormessage");
  }
  void SetAriaErrorMessageElements(
      const std::optional<std::vector<Element*>>& elements) {
    SetElementArrayAttribute(u"aria-errormessage", elements);
  }
  v8::Local<v8::Value> AriaFlowToElements() {
    return GetElementArrayAttribute(u"aria-flowto");
  }
  void SetAriaFlowToElements(
      const std::optional<std::vector<Element*>>& elements) {
    SetElementArrayAttribute(u"aria-flowto", elements);
  }
  v8::Local<v8::Value> AriaLabelledByElements() {
    return GetElementArrayAttribute(u"aria-labelledby");
  }
  void SetAriaLabelledByElements(
      const std::optional<std::vector<Element*>>& elements) {
    SetElementArrayAttribute(u"aria-labelledby", elements);
  }

 private:
  ExplicitlySetAttrElements* FindExplicitlySetAttrElements(
      std::u16string_view name) const;
  void ForgetExplicitlySetAttrElements(std::u16string_view name);

  const cppgc::Member<HTMLElement> target_;
  cppgc::Member<CustomStateSet> states_;
  std::map<std::u16string, std::u16string, std::less<>>
      accessibility_semantics_;
  HeapVector<ExplicitlySetAttrElements> explicitly_set_attr_elements_;
};

}  // namespace mitto

#endif  // MITTO_DOM_ELEMENT_INTERNALS_H_
