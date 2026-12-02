// The HTML Standard's HTMLInputElement, with the checkedness of a checkbox and
// a radio button and what a click does to them, as Blink's HTMLInputElement,
// CheckboxInputType and RadioInputType have it. The rest of a form control's
// behaviour comes with forms.
//
// Upstream: third_party/blink/renderer/core/html/forms/html_input_element.h
// Upstream: third_party/blink/renderer/core/html/forms/html_input_element.cc
// Upstream: third_party/blink/renderer/core/html/forms/checkbox_input_type.cc
// Upstream: third_party/blink/renderer/core/html/forms/radio_input_type.cc

#ifndef MITTO_DOM_HTML_INPUT_ELEMENT_H_
#define MITTO_DOM_HTML_INPUT_ELEMENT_H_

#include <stddef.h>

#include <string>
#include <vector>

#include "mitto/dom/html_form_control_element.h"
#include "mitto/dom/qualified_name.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class HTMLFormElement;

class HTMLInputElement final : public HTMLFormControlElement {
 public:
  static HTMLInputElement* Create(Document& document);

  explicit HTMLInputElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface beyond its reflected attributes.
  //
  // The checkedness: until a script or a click sets it, it is whether the
  // element has the checked content attribute, which defaultChecked reflects,
  // and from then on what was set, as Blink's dirty checkedness has it.
  // Checking a radio button unchecks the others of its group.
  bool CheckedForBinding() const { return Checked(); }
  void SetCheckedForBinding(bool checked) { SetChecked(checked); }
  // The type that its type attribute names, in lower case, or "text" for
  // none or one that Chrome does not have; setting it sets the attribute.
  std::u16string Type() const;
  void SetType(const std::u16string& type);
  bool Indeterminate() const { return is_indeterminate_; }
  void SetIndeterminate(bool indeterminate) {
    is_indeterminate_ = indeterminate;
  }
  // The content attribute's positive integer up to 2147483647, else 20;
  // setting 0 throws.
  uint32_t Size() const;
  void SetSize(uint32_t size, bindings::ExceptionState& exception_state);
  int32_t MaxLength() const;
  void SetMaxLength(int32_t length, bindings::ExceptionState& exception_state);
  int32_t MinLength() const;
  void SetMinLength(int32_t length, bindings::ExceptionState& exception_state);
  std::u16string FormAction() const;
  void SetFormAction(const std::u16string& action);
  std::u16string FormEnctype() const;
  void SetFormEnctype(const std::u16string& enctype);
  std::u16string FormMethod() const;
  void SetFormMethod(const std::u16string& method);
  std::u16string IDLExposedAutofillValue() const;
  void SetIDLExposedAutofillValue(const std::u16string& value);
  // An image button's size from its content attribute, as ImageInputType
  // gives it with no layout box, and 0 for any other type.
  uint32_t Width() const;
  void SetWidth(uint32_t width);
  uint32_t Height() const;
  void SetHeight(uint32_t height);

  // Node:
  bool HasActivationBehavior() const override;
  EventDispatchHandlingState* LegacyPreActivationBehavior(
      Event& event) override;
  void RunActivationBehaviorBeforeDOMActivate(
      Event& event,
      EventDispatchHandlingState* state) override;
  InsertionNotificationRequest InsertedInto(Node& insertion_point) override;
  void RemovedFrom(Node& insertion_point) override;
  // Element:
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;
  int32_t DefaultTabIndex() const override;

  // ListedElement: an image button is not in the elements collection.
  bool IsEnumeratable() const override;
  // HTMLElement: a hidden input is not labelable.
  bool IsLabelable() const override;

  // The value attribute, or "on" without one, the value of a checkbox or a
  // radio button in Blink's default/on mode, which the values of the other
  // types come with forms beside.
  std::u16string DefaultOnValue() const;

  // What the bindings, a click and the pseudo-classes read and set.
  bool Checked() const;
  void SetChecked(bool checked);
  // Whether it has been a password field since it last stopped being a text
  // field, which turns spellcheck off by default, as Blink's
  // HasBeenPasswordField() has it.
  bool HasBeenPasswordField() const { return has_been_password_field_; }
  // The radio buttons of its group, itself among them: those of the same
  // name of no namespace, not empty, that have joined the group of its form
  // owner, wherever they are, or of its connected tree for one of no form,
  // as Blink's RadioButtonGroupScope keeps them, so the radio buttons of an
  // insertion join it one by one in tree order; or those of its tree with no
  // form, for one of neither. Selectors read the same group.
  std::vector<HTMLInputElement*> RadioButtonGroup();

 protected:
  // Node: a copy keeps the checkedness, whether it is dirty, and the
  // indeterminate flag, as Blink's CloneNonAttributePropertiesFrom() has it.
  Node* CloneWithoutChildren(Document& document) const override;

 private:
  friend class HTMLFormElement;

  enum class CheckableType { kCheckbox, kRadio, kOther };

  // What its type attribute makes it, as far as checkedness goes.
  CheckableType GetCheckableType() const;
  // Blink's RadioInputType::CheckedRadioButtonForGroup().
  HTMLInputElement* CheckedRadioButtonForGroup();
  // The others of its group that are checked get unchecked, as Blink's
  // RadioButtonGroup::SetCheckedButton() and
  // RadioInputType::WillUpdateCheckedness() do once a radio button is checked.
  void UncheckOthersOfRadioButtonGroup();
  // Blink's AddToRadioButtonGroup(): a radio button joins the group of the
  // form it is in or of the tree it is connected to, on being inserted or on
  // a new name or type, and if it is checked, unchecks the one that was
  // checked there. Blink keeps no group for a radio button of neither.
  void AddToRadioButtonGroup();
  // Blink's RemoveFromRadioButtonGroup(): it leaves the group it joined, as
  // its form owner goes, or before a new name or type.
  void RemoveFromRadioButtonGroup();
  // ListedElement: it leaves its radio button group as its form owner goes,
  // and joins that of the new one, as Blink's WillChangeForm() and
  // DidChangeForm() have it.
  void WillChangeForm() override;
  void DidChangeForm() override;
  // Blink's DispatchInputAndChangeEventIfNeeded(): input, then change, at a
  // connected checkbox or a radio button that is checked.
  void DispatchInputAndChangeEventIfNeeded();
  // Blink's UpdateHasBeenPasswordField(), on a new type: a text field that
  // is or has been a password field.
  void UpdateHasBeenPasswordField();

  bool is_checked_ = false;
  bool dirty_checkedness_ = false;
  bool is_indeterminate_ = false;
  // Whether it has joined the group of its form or its connected tree, and
  // not left both since.
  bool in_radio_button_group_ = false;
  // The form whose radio button groups it has joined, and its place among
  // that form's radio buttons, which the form keeps.
  cppgc::Member<HTMLFormElement> radio_button_group_form_;
  size_t radio_button_place_ = 0;
  bool has_been_password_field_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_INPUT_ELEMENT_H_
