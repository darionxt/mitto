// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/html/custom/element_internals.cc

#include "mitto/dom/element_internals.h"

#include <variant>
#include <vector>

#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_element_internals.h"
#include "mitto/dom/custom_element.h"
#include "mitto/dom/custom_element_definition.h"
#include "mitto/dom/custom_element_registry.h"
#include "mitto/dom/custom_state_set.h"
#include "mitto/dom/dom_tree_version.h"
#include "mitto/dom/element.h"
#include "mitto/dom/file.h"
#include "mitto/dom/form_data.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_form_element.h"
#include "mitto/dom/script_values.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/style_invalidation.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

namespace {

constexpr char kNotFormAssociated[] =
    "The target element is not a form-associated custom element.";

// Blink's IsValidityStateFlagsValid(): no flag is set.
bool IsValidityStateFlagsValid(
    const std::optional<bindings::ValidityStateFlags>& flags) {
  return !flags ||
         !(flags->bad_input || flags->custom_error || flags->pattern_mismatch ||
           flags->range_overflow || flags->range_underflow ||
           flags->step_mismatch || flags->too_long || flags->too_short ||
           flags->type_mismatch || flags->value_missing);
}

}  // namespace

ControlValue::ControlValue() = default;

ControlValue::ControlValue(const ControlValue& other) = default;

ControlValue& ControlValue::operator=(const ControlValue& other) = default;

ControlValue::~ControlValue() = default;

// static
ControlValue ControlValue::From(
    const std::optional<bindings::FileOrUSVStringOrFormData>& value) {
  ControlValue result;
  if (!value) {
    return result;
  }
  if (const auto* const string = std::get_if<std::u16string>(&*value)) {
    result.kind_ = Kind::kString;
    result.string_ = *string;
  } else if (File* const* const file = std::get_if<File*>(&*value)) {
    result.kind_ = Kind::kFile;
    result.file_ = *file;
  } else {
    result.kind_ = Kind::kFormData;
    result.form_data_ = FormData::CreateCopy(*std::get<FormData*>(*value));
  }
  return result;
}

void ControlValue::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(file_);
  visitor->Trace(form_data_);
}

ExplicitlySetAttrElements::ExplicitlySetAttrElements(
    std::u16string_view name,
    const std::vector<Element*>& elements)
    : name(name) {
  for (Element* element : elements) {
    this->elements.push_back(element);
  }
}

ExplicitlySetAttrElements::~ExplicitlySetAttrElements() = default;

void ExplicitlySetAttrElements::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(elements);
  visitor->Trace(array);
}

ElementInternals::ElementInternals(HTMLElement& target) : target_(&target) {}

ElementInternals::~ElementInternals() = default;

const bindings::WrapperTypeInfo* ElementInternals::GetWrapperTypeInfo() const {
  return &bindings::V8ElementInternals::kWrapperTypeInfo;
}

void ElementInternals::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  ListedElement::Trace(visitor);
  visitor->Trace(target_);
  visitor->Trace(validation_anchor_);
  visitor->Trace(value_);
  visitor->Trace(state_);
  visitor->Trace(states_);
  visitor->Trace(explicitly_set_attr_elements_);
}

void ElementInternals::DidUpgrade() {
  Node* const parent = target_->ParentNode();
  if (!parent) {
    return;
  }
  InsertedInto(*parent);
  // Blink invalidates the caches of the form's lists and of the fieldsets'
  // above it; a Page's lists find their elements again once the tree's
  // version changes.
  IncrementDomTreeVersion();
  style_invalidation::DidChangeDocument(target_->GetDocument());
}

bool ElementInternals::IsTargetFormAssociated() const {
  if (target_->IsFormAssociatedCustomElement()) {
    return true;
  }
  // An element is undefined while its constructor runs, and failed or
  // precustomized while an upgrade runs it.
  const CustomElementState state = target_->GetCustomElementState();
  if (state != CustomElementState::kUndefined &&
      state != CustomElementState::kFailed &&
      state != CustomElementState::kPreCustomized) {
    return false;
  }
  CustomElementRegistry* const registry = custom_element::RegistryOf(*target_);
  if (!registry) {
    return false;
  }
  const CustomElementDefinition* const definition =
      registry->DefinitionForName(target_->LocalName());
  return definition && definition->IsFormAssociated();
}

bool ElementInternals::CheckTargetFormAssociated(
    bindings::ExceptionState& exception_state) const {
  if (IsTargetFormAssociated()) {
    return true;
  }
  exception_state.ThrowDOMException("NotSupportedError", kNotFormAssociated);
  return false;
}

void ElementInternals::SetFormValue(
    const std::optional<bindings::FileOrUSVStringOrFormData>& value,
    const std::optional<std::optional<bindings::FileOrUSVStringOrFormData>>&
        state,
    bindings::ExceptionState& exception_state) {
  if (!CheckTargetFormAssociated(exception_state)) {
    return;
  }
  value_ = ControlValue::From(value);
  // With one argument the state is the value, its FormData the same copy.
  state_ = state ? ControlValue::From(*state) : value_;
}

HTMLElement* ElementInternals::FormForBinding(
    bindings::ExceptionState& exception_state) const {
  if (!CheckTargetFormAssociated(exception_state)) {
    return nullptr;
  }
  return RetargetedForm();
}

void ElementInternals::SetValidity(const bindings::ValidityStateFlags& flags,
                                   const std::optional<std::u16string>& message,
                                   const std::optional<HTMLElement*>& anchor,
                                   bindings::ExceptionState& exception_state) {
  if (!CheckTargetFormAssociated(exception_state)) {
    return;
  }
  // Custom element authors should provide a message. They can omit the
  // message argument only if nothing in `flags` is true.
  if (!IsValidityStateFlagsValid(flags) && (!message || message->empty())) {
    exception_state.ThrowTypeError(
        "The second argument should not be empty if one or more flags in the "
        "first argument are true.");
    return;
  }
  if (anchor && !target_->IsShadowIncludingInclusiveAncestorOf(**anchor)) {
    exception_state.ThrowDOMException(
        "NotFoundError",
        "The Element argument should be a shadow-including inclusive "
        "descendant of the target element.");
    return;
  }
  validity_flags_ = flags;
  SetCustomValidationMessage(message.value_or(std::u16string()));
  validation_anchor_ = anchor.value_or(nullptr);
}

Element& ElementInternals::ValidationAnchor() const {
  return validation_anchor_ ? static_cast<Element&>(*validation_anchor_)
                            : static_cast<Element&>(*target_);
}

bool ElementInternals::WillValidate(
    bindings::ExceptionState& exception_state) const {
  if (!CheckTargetFormAssociated(exception_state)) {
    return false;
  }
  return WillValidate();
}

ValidityState* ElementInternals::Validity(
    bindings::ExceptionState& exception_state) {
  if (!CheckTargetFormAssociated(exception_state)) {
    return nullptr;
  }
  return Validity();
}

std::u16string ElementInternals::ValidationMessageForBinding(
    bindings::ExceptionState& exception_state) const {
  if (!CheckTargetFormAssociated(exception_state)) {
    return std::u16string();
  }
  return ValidationMessage();
}

bool ElementInternals::CheckValidity(
    bindings::ExceptionState& exception_state) {
  if (!CheckTargetFormAssociated(exception_state)) {
    return false;
  }
  return CheckValidity();
}

bool ElementInternals::ReportValidity(
    bindings::ExceptionState& exception_state) {
  if (!CheckTargetFormAssociated(exception_state)) {
    return false;
  }
  return ReportValidity();
}

NodeList* ElementInternals::Labels(bindings::ExceptionState& exception_state) {
  if (!CheckTargetFormAssociated(exception_state)) {
    return nullptr;
  }
  return target_->Labels();
}

const HTMLElement& ElementInternals::ToHTMLElement() const {
  return *target_;
}

bool ElementInternals::IsEnumeratable() const {
  return true;
}

bool ElementInternals::IsElementInternals() const {
  return true;
}

void ElementInternals::AppendToFormData(FormData& form_data) {
  if (target_->IsDisabledFormControl() || value_.IsNull()) {
    return;
  }
  const std::u16string* const name = target_->FindAttribute(u"name");
  if (FormData* const entries = value_.GetAsFormData()) {
    for (size_t i = 0; i < entries->size(); ++i) {
      const FormData::Entry& entry = *entries->EntryAt(i);
      if (entry.IsFile()) {
        form_data.Append(entry.name(), entry.file(), std::nullopt);
      } else {
        form_data.Append(entry.name(), entry.value());
      }
    }
    return;
  }
  if (!name || name->empty()) {
    return;
  }
  if (File* const file = value_.GetAsFile()) {
    form_data.AppendFromElement(*name, file);
  } else {
    form_data.AppendFromElement(*name, value_.GetAsString());
  }
}

bool ElementInternals::CustomError() const {
  return validity_flags_ && validity_flags_->custom_error;
}

bool ElementInternals::HasBadInput() const {
  return validity_flags_ && validity_flags_->bad_input;
}

bool ElementInternals::PatternMismatch() const {
  return validity_flags_ && validity_flags_->pattern_mismatch;
}

bool ElementInternals::RangeOverflow() const {
  return validity_flags_ && validity_flags_->range_overflow;
}

bool ElementInternals::RangeUnderflow() const {
  return validity_flags_ && validity_flags_->range_underflow;
}

bool ElementInternals::StepMismatch() const {
  return validity_flags_ && validity_flags_->step_mismatch;
}

bool ElementInternals::TooLong() const {
  return validity_flags_ && validity_flags_->too_long;
}

bool ElementInternals::TooShort() const {
  return validity_flags_ && validity_flags_->too_short;
}

bool ElementInternals::TypeMismatch() const {
  return validity_flags_ && validity_flags_->type_mismatch;
}

bool ElementInternals::ValueMissing() const {
  return validity_flags_ && validity_flags_->value_missing;
}

std::u16string ElementInternals::ValidationMessage() const {
  if (IsValidityStateFlagsValid(validity_flags_)) {
    return std::u16string();
  }
  return CustomValidationMessage();
}

void ElementInternals::DidChangeForm() {
  ListedElement::DidChangeForm();
  custom_element::EnqueueFormAssociatedCallback(*target_, Form());
}

void ElementInternals::DisabledStateMightBeChanged() {
  // Blink's IsActuallyDisabled(): the target's own attribute first, so that
  // the fieldsets are looked at, and kept, only without it.
  bool new_disabled = element_disabled_;
  if (!new_disabled) {
    if (!ancestor_disabled_) {
      ancestor_disabled_ = HasDisabledFieldSetAncestor();
    }
    new_disabled = *ancestor_disabled_;
  }
  if (is_disabled_ == new_disabled) {
    return;
  }
  is_disabled_ = new_disabled;
  custom_element::EnqueueFormDisabledCallback(*target_, new_disabled);
}

void ElementInternals::RememberDisabledAttribute() {
  element_disabled_ = target_->FindAttribute(u"disabled");
}

void ElementInternals::ForgetAncestorDisabledState() {
  ancestor_disabled_.reset();
}

void ElementInternals::ForgetAncestorDisabledStateOnRemoval(
    const Node& insertion_point) {
  // A removal adds no fieldset ancestor, so Blink keeps what it knew of an
  // enabled element that was in no datalist: one among the ancestors it
  // keeps, or at the point it left and above.
  if (ancestor_disabled_ == false) {
    bool was_in_data_list = false;
    for (const Node* node = target_->ParentNode(); node && !was_in_data_list;
         node = node->ParentNode()) {
      was_in_data_list =
          node->IsElementNode() &&
          static_cast<const Element*>(node)->HasHTMLTagName(u"datalist");
    }
    for (const Node* node = &insertion_point; node && !was_in_data_list;
         node = node->ParentNode()) {
      was_in_data_list =
          node->IsElementNode() &&
          static_cast<const Element*>(node)->HasHTMLTagName(u"datalist");
    }
    if (!was_in_data_list) {
      return;
    }
  }
  ancestor_disabled_.reset();
}

bool ElementInternals::ElementWillValidate() const {
  return target_->IsFormAssociatedCustomElement() && WillValidate();
}

bool ElementInternals::ReadOnlyPreventsConstraintValidation() const {
  return true;
}

bool ElementInternals::IsReadOnly() const {
  return target_->IsFormAssociatedCustomElement() &&
         ListedElement::IsReadOnly();
}

mitto::ShadowRoot* ElementInternals::ShadowRoot() const {
  mitto::ShadowRoot* const shadow_root = target_->GetShadowRoot();
  return shadow_root && shadow_root->IsAvailableToElementInternals()
             ? shadow_root
             : nullptr;
}

std::optional<std::u16string>
ElementInternals::ReflectedNullableStringAttribute(
    std::u16string_view name) const {
  const auto found = accessibility_semantics_.find(name);
  if (found == accessibility_semantics_.end()) {
    return std::nullopt;
  }
  return found->second;
}

void ElementInternals::SetReflectedNullableStringAttribute(
    std::u16string_view name,
    const std::optional<std::u16string>& value) {
  if (!value) {
    if (const auto found = accessibility_semantics_.find(name);
        found != accessibility_semantics_.end()) {
      accessibility_semantics_.erase(found);
    }
    return;
  }
  accessibility_semantics_.insert_or_assign(std::u16string(name), *value);
}

ExplicitlySetAttrElements* ElementInternals::FindExplicitlySetAttrElements(
    std::u16string_view name) const {
  for (size_t i = 0; i < explicitly_set_attr_elements_.size(); ++i) {
    if (explicitly_set_attr_elements_[i]->name == name) {
      return explicitly_set_attr_elements_[i];
    }
  }
  return nullptr;
}

void ElementInternals::ForgetExplicitlySetAttrElements(
    std::u16string_view name) {
  explicitly_set_attr_elements_.EraseIf(
      [name](ExplicitlySetAttrElements* entry) { return entry->name == name; });
}

// Blink's setters also write the attribute into the internals' map of ARIA
// semantics, null for an element of none and "" otherwise, for the
// accessibility tree, which a Page has not; no reflected string reads them.
Element* ElementInternals::GetElementAttribute(std::u16string_view name) const {
  const ExplicitlySetAttrElements* entry = FindExplicitlySetAttrElements(name);
  return entry ? entry->elements[0] : nullptr;
}

void ElementInternals::SetElementAttribute(std::u16string_view name,
                                           Element* element) {
  ForgetExplicitlySetAttrElements(name);
  if (element) {
    explicitly_set_attr_elements_.push_back(
        bindings::MakeGarbageCollected<ExplicitlySetAttrElements>(
            name, std::vector<Element*>{element}));
  }
}

v8::Local<v8::Value> ElementInternals::GetElementArrayAttribute(
    std::u16string_view name) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  ExplicitlySetAttrElements* const entry = FindExplicitlySetAttrElements(name);
  if (!entry) {
    return v8::Null(isolate);
  }
  if (entry->array.IsEmpty()) {
    // Of the receiver's realm, as Blink's bindings convert the frozen array
    // with its ScriptState, even through another window's getter.
    const v8::Context::Scope realm_scope(
        bindings::ReceiverRealmScope::CreationContext(isolate));
    std::vector<v8::Local<v8::Value>> wrappers;
    for (size_t i = 0; i < entry->elements.size(); ++i) {
      wrappers.push_back(entry->elements[i]->ToV8(isolate));
    }
    entry->array.Reset(isolate, FrozenArray(isolate, wrappers));
  }
  return entry->array.Get(isolate);
}

void ElementInternals::SetElementArrayAttribute(
    std::u16string_view name,
    const std::optional<std::vector<Element*>>& elements) {
  ForgetExplicitlySetAttrElements(name);
  if (elements) {
    explicitly_set_attr_elements_.push_back(
        bindings::MakeGarbageCollected<ExplicitlySetAttrElements>(name,
                                                                  *elements));
  }
}

CustomStateSet* ElementInternals::States() {
  if (!states_) {
    states_ = bindings::MakeGarbageCollected<CustomStateSet>(*target_);
  }
  return states_.Get();
}

}  // namespace mitto
