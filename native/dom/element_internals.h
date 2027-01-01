// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The HTML Standard's ElementInternals, which attachInternals() gives a custom
// element, as Blink's: its target element, which it holds, the shadow root
// that it may give, the custom states that :state() matches, its ARIA strings
// and the elements of its ARIA attributes that take them.
//
// For a form-associated custom element, one whose definition's formAssociated
// is true, it is also the listed element (listed_element.h) that the element
// is, as Blink's is, which the element makes once it is one, attached or not:
// its form owner, which formAssociatedCallback hears of, its disabled state,
// which formDisabledCallback hears of, the value and the state that
// setFormValue() gives, and the flags and the message of its validity that
// setValidity() gives, with willValidate, checkValidity() and the rest. Each
// of those members throws NotSupportedError for any other target. Its value
// goes into its form's entry list, its form's reset runs formResetCallback
// (html_form_element.h), and a form's state would come back with
// formStateRestoreCallback, which the Runtime does not restore (runtime.md).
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

#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/listed_element.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-traced-handle.h"

namespace mitto {

class CustomStateSet;
class Element;
class File;
class FormData;
class HTMLElement;
class NodeList;
class ShadowRoot;
class ValidityState;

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

// A value that setFormValue() gave, as Blink's V8ControlValue holds it: a
// string, a File or a FormData, or nothing.
class ControlValue final {
  CPPGC_DISALLOW_NEW();

 public:
  ControlValue();
  ControlValue(const ControlValue& other);
  ControlValue& operator=(const ControlValue& other);
  ~ControlValue();

  // What setFormValue() took: a FormData as a copy of its entries, as Blink
  // copies it, so that later changes to it change nothing here.
  static ControlValue From(
      const std::optional<bindings::FileOrUSVStringOrFormData>& value);

  void Trace(cppgc::Visitor* visitor) const;

  bool IsNull() const { return kind_ == Kind::kNull; }
  bool IsString() const { return kind_ == Kind::kString; }
  const std::u16string& GetAsString() const { return string_; }
  File* GetAsFile() const { return file_.Get(); }
  FormData* GetAsFormData() const { return form_data_.Get(); }

 private:
  enum class Kind { kNull, kString, kFile, kFormData };

  Kind kind_ = Kind::kNull;
  std::u16string string_;
  cppgc::Member<File> file_;
  cppgc::Member<FormData> form_data_;
};

class ElementInternals final : public bindings::ScriptWrappable,
                               public ListedElement {
 public:
  explicit ElementInternals(HTMLElement& target);
  ~ElementInternals() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  HTMLElement& Target() const { return *target_; }

  // The target has become a form-associated custom element by an upgrade,
  // in a tree: it is inserted there as a listed element, as Blink's
  // DidUpgrade() inserts it, and the lists of the form and the fieldsets
  // that may now list it find their elements again.
  void DidUpgrade();

  // The members of the interface. The target's shadow root, if it is
  // available to element internals: the type is named in full, as the method
  // takes its name.
  mitto::ShadowRoot* ShadowRoot() const;
  CustomStateSet* States();

  // The members of form-associated custom elements, which throw
  // NotSupportedError for a target that is not one. setFormValue() with one
  // argument gives the state the value too.
  void SetFormValue(
      const std::optional<bindings::FileOrUSVStringOrFormData>& value,
      const std::optional<std::optional<bindings::FileOrUSVStringOrFormData>>&
          state,
      bindings::ExceptionState& exception_state);
  HTMLElement* FormForBinding(bindings::ExceptionState& exception_state) const;
  // A message, which a flag that is set needs, and an anchor, which must be
  // the target or a shadow-including descendant of it, which the focus of
  // reportValidity() and of a form's submission goes to.
  void SetValidity(const bindings::ValidityStateFlags& flags,
                   const std::optional<std::u16string>& message,
                   const std::optional<HTMLElement*>& anchor,
                   bindings::ExceptionState& exception_state);
  using ListedElement::CheckValidity;
  using ListedElement::ReportValidity;
  using ListedElement::Validity;
  using ListedElement::WillValidate;
  bool WillValidate(bindings::ExceptionState& exception_state) const;
  ValidityState* Validity(bindings::ExceptionState& exception_state);
  std::u16string ValidationMessageForBinding(
      bindings::ExceptionState& exception_state) const;
  bool CheckValidity(bindings::ExceptionState& exception_state);
  bool ReportValidity(bindings::ExceptionState& exception_state);
  NodeList* Labels(bindings::ExceptionState& exception_state);

  // What setFormValue() gave last: the value that the form's entry list
  // takes, and the state that a restoration would give back.
  const ControlValue& Value() const { return value_; }
  const ControlValue& State() const { return state_; }

  // ListedElement's. The validity is the flags that setValidity() gave, and
  // the message is its message while a flag is set, whether the target is a
  // candidate or not, as Blink's validationMessage() gives it.
  const HTMLElement& ToHTMLElement() const override;
  // The anchor that setValidity() gave last, or else the target.
  Element& ValidationAnchor() const override;
  bool IsEnumeratable() const override;
  bool IsElementInternals() const override;
  // Its value, as Blink's AppendToFormData() gives it: a string or a File
  // with the target's name, which it needs, or the entries of a FormData.
  void AppendToFormData(FormData& form_data) override;
  bool CustomError() const override;
  bool HasBadInput() const override;
  bool PatternMismatch() const override;
  bool RangeOverflow() const override;
  bool RangeUnderflow() const override;
  bool StepMismatch() const override;
  bool TooLong() const override;
  bool TooShort() const override;
  bool TypeMismatch() const override;
  bool ValueMissing() const override;
  std::u16string ValidationMessage() const override;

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

 protected:
  // ListedElement's: a new form owner runs formAssociatedCallback with it,
  // and a change of the disabled state runs formDisabledCallback with it,
  // which the target keeps until the state changes again. The target is a
  // candidate for the element's willValidate only while it is
  // form-associated, and its readonly attribute bars it.
  void DidChangeForm() override;
  void DisabledStateMightBeChanged() override;
  void ForgetAncestorDisabledState() override;
  void RememberDisabledAttribute() override;
  void ForgetAncestorDisabledStateOnRemoval(
      const Node& insertion_point) override;
  bool ElementWillValidate() const override;
  bool ReadOnlyPreventsConstraintValidation() const override;
  bool IsReadOnly() const override;

 private:
  // Blink's IsTargetFormAssociated(): a form-associated custom element, or an
  // element whose constructor or upgrade runs now, of a definition whose
  // formAssociated is true, so that a constructor can call the members.
  bool IsTargetFormAssociated() const;
  // Throws NotSupportedError, and returns false, for any other target.
  bool CheckTargetFormAssociated(
      bindings::ExceptionState& exception_state) const;

  ExplicitlySetAttrElements* FindExplicitlySetAttrElements(
      std::u16string_view name) const;
  void ForgetExplicitlySetAttrElements(std::u16string_view name);

  const cppgc::Member<HTMLElement> target_;
  ControlValue value_;
  ControlValue state_;
  // What setValidity() gave last, or nothing.
  std::optional<bindings::ValidityStateFlags> validity_flags_;
  cppgc::Member<HTMLElement> validation_anchor_;
  // The disabled state that formDisabledCallback was last given.
  bool is_disabled_ = false;
  // Whether the target had its disabled attribute when the internals last
  // heard of it, as Blink keeps it: a customized form control's upgrade
  // tells the control of the attribute, not its internals.
  bool element_disabled_ = false;
  // Whether a fieldset ancestor disabled the target when the internals last
  // looked, as Blink keeps it until an insertion, a removal or a fieldset's
  // notice: a customized form control's internals hear of no fieldset, and
  // formDisabledCallback follows what they found, as in Chrome.
  std::optional<bool> ancestor_disabled_;
  cppgc::Member<CustomStateSet> states_;
  std::map<std::u16string, std::u16string, std::less<>>
      accessibility_semantics_;
  HeapVector<ExplicitlySetAttrElements> explicitly_set_attr_elements_;
};

}  // namespace mitto

#endif  // MITTO_DOM_ELEMENT_INTERNALS_H_
