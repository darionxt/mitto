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
// Upstream: third_party/blink/renderer/core/html/forms/html_form_control_element.cc
// Upstream: third_party/blink/renderer/core/html/forms/html_form_control_element_with_state.cc

#include "mitto/dom/html_form_control_element.h"

#include <string>

#include "base/check.h"
#include "base/strings/string_util.h"

#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/css/css_selector.h"
#include "mitto/dom/event.h"
#include "mitto/dom/event_queue_scope.h"
#include "mitto/dom/event_target.h"
#include "mitto/dom/html_form_element.h"
#include "mitto/dom/qualified_name.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// Fires a trusted event that bubbles, as Blink's Event::CreateBubble() and
// DispatchScopedEvent() do: at the end of an edit that is on.
void FireBubblingEvent(Node& target,
                       const std::u16string& type,
                       bool composed) {
  bindings::EventInit init;
  init.bubbles = true;
  init.composed = composed;
  Event* const event = Event::Create(type, init);
  event->SetTrusted(true);
  DispatchScopedEvent(target, *event);
}

}  // namespace

HTMLFormControlElement::HTMLFormControlElement(Document& document,
                                               const std::u16string& local_name)
    : HTMLElement(document, local_name) {}

HTMLFormControlElement::~HTMLFormControlElement() = default;

void HTMLFormControlElement::Trace(cppgc::Visitor* visitor) const {
  HTMLElement::Trace(visitor);
  ListedElement::Trace(visitor);
}

Element* HTMLFormControlElement::FormOwner() const {
  return Form();
}

std::u16string HTMLFormControlElement::Autocapitalize() const {
  std::u16string own = HTMLElement::Autocapitalize();
  if (!own.empty()) {
    return own;
  }
  const HTMLFormElement* const form = Form();
  return form ? form->Autocapitalize() : std::u16string();
}

bool HTMLFormControlElement::IsFormControlElementWithState() const {
  return HasHTMLTagName(u"input") || HasHTMLTagName(u"select") ||
         HasHTMLTagName(u"textarea");
}

bool HTMLFormControlElement::MatchesUserInvalidPseudo() const {
  return CanMatchUserValidity() && IsFormControlElementWithState() &&
         MatchesValidityPseudoClasses() && !IsValidElement();
}

bool HTMLFormControlElement::MatchesUserValidPseudo() const {
  return CanMatchUserValidity() && IsFormControlElementWithState() &&
         MatchesValidityPseudoClasses() && IsValidElement();
}

bool HTMLFormControlElement::MatchesValidityPseudoClasses() const {
  return WillValidate();
}

bool HTMLFormControlElement::IsDisabledFormControl() const {
  return IsActuallyDisabled();
}

Node::InsertionNotificationRequest HTMLFormControlElement::InsertedInto(
    Node& insertion_point) {
  const InsertionNotificationRequest request =
      HTMLElement::InsertedInto(insertion_point);
  ListedElement::InsertedInto(insertion_point);
  return request;
}

void HTMLFormControlElement::RemovedFrom(Node& insertion_point) {
  HTMLElement::RemovedFrom(insertion_point);
  ListedElement::RemovedFrom(insertion_point);
}

void HTMLFormControlElement::DidMoveToNewDocument(Document& old_document) {
  ListedElement::DidMoveToNewDocument(old_document);
  HTMLElement::DidMoveToNewDocument(old_document);
}

void HTMLFormControlElement::AttributeChanged(const QualifiedName& name,
                                              const std::u16string* old_value,
                                              const std::u16string* new_value) {
  HTMLElement::AttributeChanged(name, old_value, new_value);
  // ParseAttribute().
  if (!name.namespace_uri && name.local_name == u"form") {
    FormAttributeChanged();
  }
}

bool CleanUpActivationBehaviorEnabled() {
  return bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
      ->features()
      .IsEnabled(bindings::RuntimeFeature::kCleanUpActivationBehavior);
}

bool HTMLFormControlElement::CanBeSuccessfulSubmitButton() const {
  return false;
}

bool HTMLFormControlElement::IsSuccessfulSubmitButton() const {
  return CanBeSuccessfulSubmitButton() && !IsDisabledFormControl();
}

std::optional<std::u16string> HTMLFormControlElement::ResultForDialogSubmit()
    const {
  const std::u16string* const value = FindAttribute(u"value");
  return value ? std::optional<std::u16string>(*value) : std::nullopt;
}

Element* HTMLFormControlElement::PopoverTargetElement() const {
  return GetElementAttribute(u"popovertarget");
}

void HTMLFormControlElement::SetPopoverTargetElement(Element* element) {
  SetElementAttribute(u"popovertarget", element);
}

bool HTMLFormControlElement::SupportsPopoverTriggering() const {
  return false;
}

bool HTMLFormControlElement::IsValidPopoverTrigger() const {
  // IsInTreeScope(): in a document or a shadow tree.
  if ((!IsConnected() && !IsInShadowTree()) || !SupportsPopoverTriggering() ||
      IsDisabledFormControl()) {
    return false;
  }
  return !(Form() && IsSuccessfulSubmitButton());
}

HTMLFormControlElement::PopoverTarget HTMLFormControlElement::GetPopoverTarget()
    const {
  if (!IsValidPopoverTrigger()) {
    return PopoverTarget();
  }
  // GetElementAttributeResolvingReferenceTarget().
  Element* target_element = GetElementAttribute(u"popovertarget");
  if (target_element) {
    target_element = target_element->GetShadowReferenceTargetOrSelf();
  }
  if (!target_element || !target_element->IsHTMLElement() ||
      !static_cast<HTMLElement*>(target_element)->IsPopover()) {
    return PopoverTarget();
  }
  // The default action is "toggle".
  CommandEventType action = CommandEventType::kTogglePopover;
  if (const std::u16string* const value =
          FindAttribute(u"popovertargetaction")) {
    const std::u16string lower = base::ToLowerASCII(*value);
    if (lower == u"show") {
      action = CommandEventType::kShowPopover;
    } else if (lower == u"hide") {
      action = CommandEventType::kHidePopover;
    }
  }
  return PopoverTarget{.popover = static_cast<HTMLElement*>(target_element),
                       .action = action};
}

void HTMLFormControlElement::HandlePopoverTriggering(Event& event) {
  // Buttons that aren't form participants might be invoker buttons or popover
  // buttons.
  if (!IsValidPopoverTrigger()) {
    return;
  }
  const PopoverTarget target = GetPopoverTarget();
  if (!target.popover) {
    return;
  }
  const cppgc::Persistent<HTMLElement> popover(target.popover);
  // RawTarget(): the click's own target, which the event has again once its
  // listeners have run.
  EventTarget* const raw_target = event.Target();
  if (Node* const target_node = raw_target ? raw_target->ToNode() : nullptr) {
    // IsShadowIncludingAncestorOf().
    if (popover.Get() != this &&
        IsShadowIncludingInclusiveAncestorOf(*popover) &&
        popover->IsShadowIncludingInclusiveAncestorOf(*target_node)) {
      return;
    }
  }
  // A popovertarget invokes its popover as a command of the popover's own
  // would, sans the CommandEvent, and popovertargetaction maps to one of the
  // popover commands alone, so that it cannot be something like show-modal.
  CHECK(popover->IsValidBuiltinCommand(*this, target.action));
  popover->HandleCommandInternal(*this, target.action);
}

void HTMLFormControlElement::RunActivationBehavior(
    Event& event,
    EventDispatchHandlingState* state) {
  if (CleanUpActivationBehaviorEnabled() && !event.DefaultPrevented() &&
      !event.DefaultHandled()) {
    HandlePopoverTriggering(event);
  }
  HTMLElement::RunActivationBehavior(event, state);
}

void HTMLFormControlElement::DefaultEventHandler(Event& event) {
  HTMLElement::DefaultEventHandler(event);
  if (!CleanUpActivationBehaviorEnabled() && !event.DefaultHandled() &&
      event.Type() == u"DOMActivate") {
    HandlePopoverTriggering(event);
  }
}

bool HTMLFormControlElement::IsActivatedSubmit() const {
  return false;
}

void HTMLFormControlElement::SetActivatedSubmit(bool flag) {}

bool HTMLFormControlElement::CanTriggerImplicitSubmission() const {
  return false;
}

const HTMLElement& HTMLFormControlElement::ToHTMLElement() const {
  return *this;
}

bool HTMLFormControlElement::IsEnumeratable() const {
  return true;
}

ListedElement* HTMLFormControlElement::ToListedElementOrNull() {
  return this;
}

bool HTMLFormControlElement::IsFormControlElement() const {
  return true;
}

void HTMLFormControlElement::ForceUserValid() {
  if (force_user_valid_) {
    return;
  }
  force_user_valid_ = true;
  UserValidityChanged();
}

void HTMLFormControlElement::SetUserHasEditedTheField() {
  if (interacted_state_ < InteractedState::kInteractedAndStillFocused) {
    interacted_state_ = InteractedState::kInteractedAndStillFocused;
  }
}

void HTMLFormControlElement::ClearUserHasEditedTheField() {
  const bool could_match = CanMatchUserValidity();
  interacted_state_ = InteractedState::kNotInteracted;
  force_user_valid_ = false;
  if (could_match) {
    UserValidityChanged();
  }
}

void HTMLFormControlElement::SetUserHasEditedTheFieldAndBlurred() {
  if (interacted_state_ >= InteractedState::kInteractedAndBlurred) {
    return;
  }
  interacted_state_ = InteractedState::kInteractedAndBlurred;
  UserValidityChanged();
}

void HTMLFormControlElement::UserValidityChanged() {
  PseudoStateChanged(CssPseudoType::kUserValid);
  PseudoStateChanged(CssPseudoType::kUserInvalid);
}

void HTMLFormControlElement::DispatchInputEvent() {
  FireBubblingEvent(*this, u"input", /*composed=*/true);
}

void HTMLFormControlElement::DispatchChangeEvent() {
  if (UserHasEditedTheField()) {
    // Start matching :user-valid, but only if the user has already edited the
    // field.
    SetUserHasEditedTheFieldAndBlurred();
  }
  FireBubblingEvent(*this, u"change", /*composed=*/false);
}

Element::FocusableState HTMLFormControlElement::SupportsFocus() const {
  return IsDisabledFormControl() ? FocusableState::kNotFocusable
                                 : FocusableState::kFocusable;
}

bool HTMLFormControlElement::IsKeyboardFocusable() const {
  return IsFocusable() && TabIndex() >= 0;
}

bool HTMLFormControlElement::MayTriggerVirtualKeyboard() const {
  return false;
}

}  // namespace mitto
