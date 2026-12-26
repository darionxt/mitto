// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007 Apple Inc. All rights reserved.
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Upstream: third_party/blink/renderer/core/html/forms/listed_element.cc

#include "mitto/dom/listed_element.h"

#include <optional>

#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/css/css_selector.h"
#include "mitto/dom/document.h"
#include "mitto/dom/dom_tree_version.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event.h"
#include "mitto/dom/event_path.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_field_set_element.h"
#include "mitto/dom/html_form_element.h"
#include "mitto/dom/html_legend_element.h"
#include "mitto/dom/id_target_observer.h"
#include "mitto/dom/node.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/style_invalidation.h"
#include "mitto/dom/validity_state.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// TreeScope::getElementById() of the tree of a connected element: its shadow
// tree's, or its document's. The document counts the IDs of its tree, as
// Blink's map of them would answer, so an ID that no element has, such as
// that of a form the parser has yet to reach, costs no walk of the tree; and
// the controls whose form attribute a change of the ID tells walk it once
// for all of them.
Element* ElementByIdInTreeOf(const Element& element, const std::u16string& id) {
  IdTargetObserverRegistry* const registry = IdTargetObserverRegistry::Of(
      EventPath::TreeScopeRootOf(element), /*create=*/false);
  if (registry) {
    if (const std::optional<Element*> target =
            registry->TargetWhileNotifying(id)) {
      return *target;
    }
  }
  Element* target = nullptr;
  if (const ShadowRoot* const shadow_root = element.ContainingShadowRoot()) {
    target = shadow_root->GetElementById(id);
  } else if (const Document& document = element.GetDocument();
             document.HasElementWithId(id)) {
    target = document.GetElementById(id);
  }
  if (registry) {
    registry->RememberTargetWhileNotifying(id, target);
  }
  return target;
}

// Whether the Page's features have `feature`, as RuntimeEnabledFeatures says,
// which a stable feature is where an isolate has no PerIsolateData.
bool FeatureEnabled(bindings::RuntimeFeature feature) {
  v8::Isolate* const isolate = v8::Isolate::TryGetCurrent();
  const bindings::RuntimeFeatureSet* const features =
      isolate ? bindings::PerIsolateData::FeaturesOf(isolate) : nullptr;
  return !features || features->IsEnabled(feature);
}

// Traversal<HTMLDataListElement>::FirstAncestor(): a datalist ancestor in the
// element's tree.
bool HasDataListAncestor(const HTMLElement& element) {
  for (const Element* ancestor = element.ParentElement(); ancestor;
       ancestor = ancestor->ParentElement()) {
    if (ancestor->HasHTMLTagName(u"datalist")) {
      return true;
    }
  }
  return false;
}

// NormalizeLineEndingsToLf().
std::u16string NormalizeLineEndingsToLf(const std::u16string& text) {
  std::u16string result;
  result.reserve(text.size());
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] == '\r') {
      result.push_back('\n');
      if (i + 1 < text.size() && text[i + 1] == '\n') {
        ++i;
      }
    } else {
      result.push_back(text[i]);
    }
  }
  return result;
}

}  // namespace

class FormAttributeTargetObserver final : public IdTargetObserver {
 public:
  FormAttributeTargetObserver(const std::u16string& id, ListedElement& element)
      : IdTargetObserver(EventPath::TreeScopeRootOf(element.ToHTMLElement()),
                         id),
        element_(&element) {}

  void Trace(cppgc::Visitor* visitor) const override {
    IdTargetObserver::Trace(visitor);
    visitor->Trace(element_);
  }

  void IdTargetChanged() override { element_->FormAttributeTargetChanged(); }

 private:
  cppgc::Member<ListedElement> element_;
};

// static
ListedElement* ListedElement::From(Element& element) {
  if (!element.IsHTMLElement()) {
    return nullptr;
  }
  return static_cast<HTMLElement&>(element).ToListedElementOrNull();
}

ListedElement::ListedElement() = default;

ListedElement::~ListedElement() = default;

bool ListedElement::IsElementInternals() const {
  return false;
}

void ListedElement::AppendToFormData(FormData& form_data) {}

void ListedElement::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(form_attribute_target_observer_);
  visitor->Trace(form_);
  visitor->Trace(validity_state_);
}

ValidityState* ListedElement::Validity() {
  if (!validity_state_) {
    validity_state_ = bindings::MakeGarbageCollected<ValidityState>(this);
  }
  return validity_state_.Get();
}

HTMLElement* ListedElement::RetargetedForm() const {
  HTMLFormElement* const form = Form();
  if (!form) {
    return nullptr;
  }
  // ShadowRootReferenceTarget: retargeted, so that a form that the form
  // attribute found through a reference target stays hidden.
  const HTMLElement& element = ToHTMLElement();
  Node& retargeted =
      EventPath::Retarget(EventPath::TreeScopeRootOf(element), *form);
  return retargeted.IsElementNode() &&
                 static_cast<Element&>(retargeted).IsHTMLElement()
             ? static_cast<HTMLElement*>(&retargeted)
             : nullptr;
}

void ListedElement::DidMoveToNewDocument(Document& old_document) {
  if (ToHTMLElement().FindAttribute(u"form")) {
    SetFormAttributeTargetObserver(nullptr);
  }
}

void ListedElement::InsertedInto(Node& insertion_point) {
  ForgetAncestorDisabledState();
  if (!form_was_set_by_parser_ || !form_ ||
      &HighestAncestorOrSelf(insertion_point) !=
          &HighestAncestorOrSelf(*form_)) {
    ResetFormOwner();
  }
  HTMLElement& element = ToHTMLElement();
  if (insertion_point.IsConnected() && element.FindAttribute(u"form")) {
    ResetFormAttributeTargetObserver();
  }
  DisabledStateMightBeChanged();
}

void ListedElement::RemovedFrom(Node& insertion_point) {
  ForgetAncestorDisabledStateOnRemoval(insertion_point);
  HTMLElement& element = ToHTMLElement();
  if (insertion_point.IsConnected() && element.FindAttribute(u"form")) {
    SetFormAttributeTargetObserver(nullptr);
    ResetFormOwner();
  } else if (!form_ && insertion_point.IsConnected()) {
    // With no form owner there is none after the removal either.
    form_was_set_by_parser_ = false;
    SetForm(nullptr);
  } else if (form_ && &HighestAncestorOrSelf(element) !=
                          &HighestAncestorOrSelf(*form_)) {
    // A form owner of another tree goes; one of the same tree stays.
    ResetFormOwner();
  }
  DisabledStateMightBeChanged();
}

void ListedElement::FormRemovedFromTree(const Node& form_root) {
  if (&HighestAncestorOrSelf(ToHTMLElement()) == &form_root) {
    return;
  }
  ResetFormOwner();
}

void ListedElement::AssociateByParser(HTMLFormElement* form) {
  if (form && form->IsConnected()) {
    form_was_set_by_parser_ = true;
    SetForm(form);
    form->DidAssociateByParser();
  }
}

void ListedElement::SetForm(HTMLFormElement* new_form) {
  if (form_.Get() == new_form) {
    return;
  }
  // The form's elements collection and its radio node lists keep what they
  // found until the tree version changes.
  IncrementDomTreeVersion();
  style_invalidation::DidChangeForm(ToHTMLElement(), form_.Get(), new_form);
  WillChangeForm();
  if (form_) {
    form_->Disassociate(*this);
  }
  form_ = new_form;
  if (new_form) {
    new_form->Associate(*this);
  }
  DidChangeForm();
}

// https://html.spec.whatwg.org/multipage/C#reset-the-form-owner
void ListedElement::ResetFormOwner() {
  // 1. Unset element's parser inserted flag.
  form_was_set_by_parser_ = false;
  HTMLElement& element = ToHTMLElement();
  const std::u16string* const form_id = element.FindAttribute(u"form");
  HTMLFormElement* const nearest_form = element.FindFormAncestor();
  // 2. A form owner that is the nearest form ancestor of an element with no
  // form attribute stays.
  if (form_ && !form_id && form_.Get() == nearest_form) {
    return;
  }
  // 3. and 4. The form attribute of a connected element names the first
  // element of its ID in its tree, which, or the element that its shadow
  // root's reference target names, is the form owner if it is a form.
  HTMLFormElement* new_form = nullptr;
  if (form_id && element.IsConnected()) {
    Element* candidate = ElementByIdInTreeOf(element, *form_id);
    if (candidate) {
      candidate = candidate->GetShadowReferenceTargetOrSelf();
    }
    if (candidate && candidate->HasHTMLTagName(u"form")) {
      new_form = static_cast<HTMLFormElement*>(candidate);
    }
  } else {
    // 5. Otherwise, the nearest form ancestor.
    new_form = nearest_form;
  }
  SetForm(new_form);
}

void ListedElement::FormAttributeChanged() {
  ResetFormOwner();
  ResetFormAttributeTargetObserver();
}

void ListedElement::FormAttributeTargetChanged() {
  ResetFormOwner();
}

bool ListedElement::IsActuallyDisabled() const {
  return ToHTMLElement().FindAttribute(u"disabled") ||
         HasDisabledFieldSetAncestor();
}

bool ListedElement::HasDisabledFieldSetAncestor() const {
  const HTMLElement& element = ToHTMLElement();
  // UpdateAncestorDisabledState(): the HTML ancestors up to the tree's root.
  const Element* last_legend_ancestor = nullptr;
  for (const Node* node = element.ParentNode(); node;
       node = node->ParentNode()) {
    if (!node->IsElementNode() ||
        !static_cast<const Element*>(node)->IsHTMLElement()) {
      continue;
    }
    const auto* const ancestor = static_cast<const HTMLElement*>(node);
    if (ancestor->HasHTMLTagName(u"legend")) {
      last_legend_ancestor = ancestor;
      continue;
    }
    if (ancestor->HasHTMLTagName(u"fieldset") &&
        ancestor->FindAttribute(u"disabled")) {
      const auto* const fieldset =
          static_cast<const HTMLFieldSetElement*>(ancestor);
      if (last_legend_ancestor &&
          last_legend_ancestor ==
              static_cast<const Element*>(fieldset->Legend())) {
        continue;
      }
      return true;
    }
  }
  return false;
}

void ListedElement::ForgetAncestorDisabledStateOnRemoval(
    const Node& insertion_point) {
  ForgetAncestorDisabledState();
}

void ListedElement::DisabledAttributeChanged() {
  RememberDisabledAttribute();
  DisabledStateMightBeChanged();
}

void ListedElement::AncestorDisabledStateWasChanged() {
  ForgetAncestorDisabledState();
  DisabledAttributeChanged();
}

bool ListedElement::RecalcWillValidate() const {
  const HTMLElement& element = ToHTMLElement();
  return !HasDataListAncestor(element) && !element.IsDisabledFormControl() &&
         (!IsReadOnly() ||
          (FeatureEnabled(bindings::RuntimeFeature::
                              kElementSpecificReadOnlyConstraintValidation) &&
           !ReadOnlyPreventsConstraintValidation()));
}

bool ListedElement::ReadOnlyPreventsConstraintValidation() const {
  return false;
}

bool ListedElement::IsReadOnly() const {
  return ToHTMLElement().FindAttribute(u"readonly") != nullptr;
}

bool ListedElement::WillValidate() const {
  return RecalcWillValidate();
}

bool ListedElement::CustomError() const {
  return !custom_validation_message_.empty();
}

bool ListedElement::HasBadInput() const {
  return false;
}

bool ListedElement::PatternMismatch() const {
  return false;
}

bool ListedElement::RangeOverflow() const {
  return false;
}

bool ListedElement::RangeUnderflow() const {
  return false;
}

bool ListedElement::StepMismatch() const {
  return false;
}

bool ListedElement::TooLong() const {
  return false;
}

bool ListedElement::TooShort() const {
  return false;
}

bool ListedElement::TypeMismatch() const {
  return false;
}

bool ListedElement::Valid() const {
  bool some_error = TypeMismatch() || StepMismatch() || RangeUnderflow() ||
                    RangeOverflow() || TooLong() || TooShort() ||
                    PatternMismatch() || ValueMissing() || HasBadInput() ||
                    CustomError();
  return !some_error;
}

bool ListedElement::ValueMissing() const {
  return false;
}

std::u16string ListedElement::ValidationMessage() const {
  return WillValidate() && CustomError() ? custom_validation_message_
                                         : std::u16string();
}

void ListedElement::SetCustomValidationMessage(const std::u16string& message) {
  // \r\n and \r should be replaced with \n:
  // https://github.com/whatwg/html/pull/10350.
  custom_validation_message_ = NormalizeLineEndingsToLf(message);
  HTMLElement& element = ToHTMLElement();
  element.PseudoStateChanged(CssPseudoType::kValid);
  element.PseudoStateChanged(CssPseudoType::kInvalid);
}

void ListedElement::SetCustomValidity(const std::u16string& error) {
  SetCustomValidationMessage(error);
}

bool ListedElement::CheckValidity(List* unhandled_invalid_controls) {
  if (IsNotCandidateOrValid()) {
    return true;
  }
  HTMLElement& element = ToHTMLElement();
  const Document* const original_document = &element.GetDocument();
  bindings::EventInit init;
  init.cancelable = true;
  Event* const event = Event::Create(u"invalid", init);
  event->SetTrusted(true);
  const bool not_canceled = element.DispatchEvent(event);
  if (not_canceled && unhandled_invalid_controls && element.IsConnected() &&
      original_document == &element.GetDocument()) {
    unhandled_invalid_controls->emplace_back(this);
  }
  return false;
}

bool ListedElement::ReportValidity() {
  List unhandled_invalid_controls;
  const bool is_valid = CheckValidity(&unhandled_invalid_controls);
  if (is_valid || unhandled_invalid_controls.empty()) {
    return is_valid;
  }
  ShowValidationMessage();
  return false;
}

Element& ListedElement::ValidationAnchor() const {
  return const_cast<HTMLElement&>(ToHTMLElement());
}

Element& ListedElement::GetHostOrFocusDelegate() const {
  const HTMLElement& host = ToHTMLElement();
  if (host.IsShadowHostWithDelegatesFocus()) {
    if (Element* const focusable_area = host.GetFocusableArea()) {
      return *focusable_area;
    }
  }
  return const_cast<HTMLElement&>(host);
}

bool ListedElement::ValidationAnchorOrHostIsFocusable() const {
  const Element& anchor = ValidationAnchor();
  if (anchor.IsFocusable()) {
    return true;
  }
  const Element& host = GetHostOrFocusDelegate();
  return &anchor != &host && host.IsFocusable();
}

void ListedElement::ShowValidationMessage() {
  Element& anchor = ValidationAnchor();
  const cppgc::Persistent<Element> held(&anchor);
  anchor.ScrollIntoViewIfNeeded(/*center_if_needed=*/false);
  if (anchor.IsFocusable()) {
    anchor.Focus();
  } else {
    GetHostOrFocusDelegate().Focus();
  }
}

bool ListedElement::IsValidElement() const {
  return !WillValidate() || Valid();
}

bool ListedElement::ElementWillValidate() const {
  return WillValidate();
}

bool ListedElement::IsNotCandidateOrValid() const {
  return !ElementWillValidate() || IsValidElement();
}

void ListedElement::SetFormAttributeTargetObserver(
    FormAttributeTargetObserver* observer) {
  if (form_attribute_target_observer_) {
    form_attribute_target_observer_->Unregister();
  }
  form_attribute_target_observer_ = observer;
}

void ListedElement::ResetFormAttributeTargetObserver() {
  HTMLElement& element = ToHTMLElement();
  const std::u16string* const form_id = element.FindAttribute(u"form");
  if (form_id && element.IsConnected()) {
    SetFormAttributeTargetObserver(
        bindings::MakeGarbageCollected<FormAttributeTargetObserver>(*form_id,
                                                                    *this));
  } else {
    SetFormAttributeTargetObserver(nullptr);
  }
}

}  // namespace mitto
