// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2010 Apple Inc. All rights reserved.
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
// Copyright (C) 2007 Samuel Weinig (sam@webkit.org)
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
// Upstream: third_party/blink/renderer/core/html/forms/html_button_element.cc

#include "mitto/dom/html_button_element.h"

#include <optional>
#include <string_view>

#include "base/strings/string_util.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_button_element.h"
#include "mitto/dom/document.h"
#include "mitto/dom/event.h"
#include "mitto/dom/focus_params.h"
#include "mitto/dom/form_control_attributes.h"
#include "mitto/dom/form_data.h"
#include "mitto/dom/html_form_element.h"
#include "mitto/dom/html_select_element.h"
#include "mitto/dom/qualified_name.h"
#include "mitto/dom/window.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

namespace {

// A button's TypeFromString(): its type in lower case, or nothing.
std::optional<std::u16string_view> ButtonType(const std::u16string* value) {
  if (!value) {
    return std::nullopt;
  }
  for (const std::u16string_view type : {u"reset", u"button", u"submit"}) {
    if (base::EqualsCaseInsensitiveASCII(*value, type)) {
      return type;
    }
  }
  return std::nullopt;
}

}  // namespace

// static
HTMLButtonElement* HTMLButtonElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLButtonElement>(document);
}

HTMLButtonElement::HTMLButtonElement(Document& document)
    : HTMLFormControlElement(document, u"button") {}

HTMLButtonElement::~HTMLButtonElement() = default;

const bindings::WrapperTypeInfo* HTMLButtonElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLButtonElement::kWrapperTypeInfo;
}

void HTMLButtonElement::AccessKeyAction() {
  Focus(FocusParams(FocusTrigger::kUserGesture));
  HTMLFormControlElement::AccessKeyAction();
}

bool HTMLButtonElement::HasActivationBehavior() const {
  return true;
}

bool HTMLButtonElement::HandleButtonActivation(Event& event) {
  HTMLFormElement* const form = Form();
  if (form && !IsDisabledFormControl() && HandleFormActivation(*form, event)) {
    return true;
  }
  return HandleCommandForActivation();
}

bool HTMLButtonElement::HandleFormActivation(HTMLFormElement& form,
                                             Event& event) {
  const bool has_command_attr =
      FindAttribute(u"commandfor") || FindAttribute(u"command");
  const std::u16string* const type_attr = FindAttribute(u"type");
  Window* const window = GetDocument().DefaultView();
  const std::u16string type = Type();
  if (has_command_attr && type == u"button" &&
      !(type_attr && base::EqualsCaseInsensitiveASCII(*type_attr, u"button"))) {
    if (window) {
      window->AddConsoleMessage(
          ConsoleLevel::kWarning,
          "Buttons associated with forms that include command or commandfor "
          "attributes are ambiguous, and require a type=button attribute. No "
          "action will be taken.");
    }
    return true;
  }
  if (type == u"submit") {
    if (has_command_attr && type_attr &&
        base::EqualsCaseInsensitiveASCII(*type_attr, u"submit") && window) {
      window->AddConsoleMessage(
          ConsoleLevel::kWarning,
          "Buttons with an explicit type=submit will always submit a form, so "
          "command or commandfor attributes will be ignored.");
    }
    const cppgc::Persistent<HTMLButtonElement> self(this);
    form.PrepareForSubmission(&event, this);
    event.SetDefaultHandled();
    return true;
  }
  if (type == u"reset") {
    form.Reset();
    event.SetDefaultHandled();
    if (has_command_attr && window) {
      window->AddConsoleMessage(
          ConsoleLevel::kWarning,
          "Buttons with an explicit type=reset will always reset a form, so "
          "command or commandfor attributes will be ignored.");
    }
    return true;
  }
  return false;
}

void HTMLButtonElement::RunActivationBehavior(
    Event& event,
    EventDispatchHandlingState* state) {
  if (CleanUpActivationBehaviorEnabled()) {
    if (event.DefaultPrevented() || event.DefaultHandled()) {
      return;
    }
    if (HandleButtonActivation(event)) {
      return;
    }
  }
  HTMLFormControlElement::RunActivationBehavior(event, state);
}

void HTMLButtonElement::DefaultEventHandler(Event& event) {
  if (!CleanUpActivationBehaviorEnabled() && event.Type() == u"DOMActivate" &&
      HandleButtonActivation(event)) {
    return;
  }
  if (HandleKeyboardActivation(event)) {
    return;
  }
  HTMLFormControlElement::DefaultEventHandler(event);
}

void HTMLButtonElement::DispatchBlurEvent(
    Element* new_focused_element,
    FocusType type,
    InputDeviceCapabilities* source_capabilities) {
  // The button might be the control element of a label
  // that is in :active state. In that case the control should
  // remain :active to avoid crbug.com/40934455.
  if (!HasActiveLabel()) {
    SetActive(false);
  }
  HTMLFormControlElement::DispatchBlurEvent(new_focused_element, type,
                                            source_capabilities);
}

const HTMLSelectElement* HTMLButtonElement::OwnerSelect() const {
  const Element* const parent = ParentElement();
  if (parent && parent->HasHTMLTagName(u"select") &&
      parent->FirstElementChild() == this &&
      static_cast<const HTMLSelectElement*>(parent)->UsesMenuList()) {
    return static_cast<const HTMLSelectElement*>(parent);
  }
  return nullptr;
}

bool HTMLButtonElement::IsActivatedSubmit() const {
  return is_activated_submit_;
}

void HTMLButtonElement::SetActivatedSubmit(bool flag) {
  is_activated_submit_ = flag;
}

bool HTMLButtonElement::CanBeSuccessfulSubmitButton() const {
  return Type() == u"submit" && !OwnerSelect();
}

void HTMLButtonElement::AppendToFormData(FormData& form_data) {
  const std::u16string* const name = FindAttribute(u"name");
  if (Type() == u"submit" && name && !name->empty() && is_activated_submit_) {
    const std::u16string* const value = FindAttribute(u"value");
    form_data.AppendFromElement(*name, value ? *value : std::u16string());
  }
}

void HTMLButtonElement::AdjustStyle(ComputedStyleBuilder& builder) const {
  builder.SetShouldIgnoreOverflowPropertyForInlineBlockBaseline();
  builder.SetInlineBlockBaselineEdge(EInlineBlockBaselineEdge::kContentBox);
}

int32_t HTMLButtonElement::DefaultTabIndex() const {
  return 0;
}

std::u16string HTMLButtonElement::Type() const {
  if (const std::optional<std::u16string_view> type =
          ButtonType(FindAttribute(u"type"))) {
    return std::u16string(*type);
  }
  return command_seen_ || FindAttribute(u"command") ||
                 FindAttribute(u"commandfor")
             ? u"button"
             : u"submit";
}

void HTMLButtonElement::SetType(const std::u16string& type) {
  SetAttributeWithoutValidation(u"type", type);
}

std::u16string HTMLButtonElement::FormAction() const {
  return FormActionOf(*this, u"formaction");
}

void HTMLButtonElement::SetFormAction(const std::u16string& action) {
  SetAttributeWithoutValidation(u"formaction", action);
}

std::u16string HTMLButtonElement::FormEnctype() const {
  return FormEnctypeOf(*this);
}

void HTMLButtonElement::SetFormEnctype(const std::u16string& enctype) {
  SetAttributeWithoutValidation(u"formenctype", enctype);
}

std::u16string HTMLButtonElement::FormMethod() const {
  return FormMethodOf(*this);
}

void HTMLButtonElement::SetFormMethod(const std::u16string& method) {
  SetAttributeWithoutValidation(u"formmethod", method);
}

bool HTMLButtonElement::CanBeCommandInvoker() const {
  // IsFormAssociatedSubmitButton().
  return !(Form() && FindAttribute(u"type") && Type() == u"submit");
}

void HTMLButtonElement::SetCommand(const std::u16string& command) {
  SetAttributeWithoutValidation(u"command", command);
}

Element* HTMLButtonElement::CommandForElement() const {
  // [Reflect=commandfor]: the element, whatever the button is, as the
  // bindings give it in Blink, unlike HTMLElement::commandForElement(), which
  // a command's activation reads.
  return GetElementAttribute(u"commandfor");
}

void HTMLButtonElement::SetCommandForElement(Element* element) {
  SetElementAttribute(u"commandfor", element);
}

// A command or commandfor attribute makes a button of no valid type a button,
// which removing it leaves, until the type attribute changes, and a new type
// attribute that is not valid makes it a button while it has one, which
// removing it leaves too, as Blink's ParseAttribute() sets type_.
void HTMLButtonElement::AttributeChanged(const QualifiedName& name,
                                         const std::u16string* old_value,
                                         const std::u16string* new_value) {
  HTMLFormControlElement::AttributeChanged(name, old_value, new_value);
  if (name.namespace_uri) {
    return;
  }
  if (name.local_name == u"type") {
    command_seen_ = !ButtonType(new_value) &&
                    (FindAttribute(u"command") || FindAttribute(u"commandfor"));
  } else if ((name.local_name == u"command" ||
              name.local_name == u"commandfor") &&
             new_value && !ButtonType(FindAttribute(u"type"))) {
    command_seen_ = true;
  }
}

bool HTMLButtonElement::IsLabelable() const {
  return true;
}

bool HTMLButtonElement::IsInteractiveContent() const {
  return true;
}

bool HTMLButtonElement::SupportsPopoverTriggering() const {
  return true;
}

bool HTMLButtonElement::RecalcWillValidate() const {
  return Type() == u"submit" && HTMLFormControlElement::RecalcWillValidate();
}

}  // namespace mitto
