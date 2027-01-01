// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2004-2008, 2013, 2014 Apple Inc. All rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2011 Motorola Mobility. All rights reserved.
// Copyright (C) 2004-2007, 2009, 2014 Apple Inc. All rights reserved.
// Copyright (C) 2011 Nokia Corporation and/or its subsidiary(-ies)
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

#include "mitto/dom/html_element.h"

#include <cmath>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <variant>

#include "base/functional/bind.h"
#include "base/functional/function_ref.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_html_element.h"
#include "mitto/css/css_selector.h"
#include "mitto/dom/close_watcher.h"
#include "mitto/dom/command_event.h"
#include "mitto/dom/custom_element.h"
#include "mitto/dom/custom_element_definition.h"
#include "mitto/dom/custom_element_registry.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element_inner_text.h"
#include "mitto/dom/element_internals.h"
#include "mitto/dom/event.h"
#include "mitto/dom/event_dispatcher.h"
#include "mitto/dom/event_handler_attributes.h"
#include "mitto/dom/event_target.h"
#include "mitto/dom/focus_params.h"
#include "mitto/dom/html_details_element.h"
#include "mitto/dom/html_dialog_element.h"
#include "mitto/dom/html_form_control_element.h"
#include "mitto/dom/html_form_element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/html_label_element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/keyboard_event.h"
#include "mitto/dom/node_lists_node_data.h"
#include "mitto/dom/toggle_event.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_tasks.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

// static
HTMLElement* HTMLElement::Create(Document& document,
                                 const std::u16string& local_name) {
  return bindings::MakeGarbageCollected<HTMLElement>(document, local_name);
}

HTMLElement::HTMLElement(Document& document, const std::u16string& local_name)
    : Element(document, html_names::kXhtmlNamespace, std::nullopt, local_name) {
}

HTMLElement::~HTMLElement() = default;

Element* HTMLElement::FormOwner() const {
  // A form-associated custom element that has no ElementInternals yet has
  // never been inserted, and has no form owner.
  return IsFormAssociatedCustomElement() && internals_ ? internals_->Form()
                                                       : nullptr;
}

ListedElement* HTMLElement::ToListedElementOrNull() {
  return IsFormAssociatedCustomElement() ? &EnsureElementInternals() : nullptr;
}

bool HTMLElement::HasFormAssociatedDefinition() const {
  const CustomElementDefinition* const definition =
      GetCustomElementDefinition();
  return definition && definition->IsFormAssociated();
}

bool HTMLElement::IsDisabledFormControl() const {
  return IsFormAssociatedCustomElement() && const_cast<HTMLElement*>(this)
                                                ->EnsureElementInternals()
                                                .IsActuallyDisabled();
}

ElementInternals& HTMLElement::EnsureElementInternals() {
  if (!internals_) {
    internals_ = bindings::MakeGarbageCollected<ElementInternals>(*this);
  }
  return *internals_;
}

void HTMLElement::AccessKeyAction() {
  EventDispatcher::DispatchSimulatedClickFromUserAgent(*this);
}

bool HTMLElement::IsFormControlElement() const {
  return false;
}

HTMLFormElement* HTMLElement::FindFormAncestor() const {
  // Traversal<HTMLFormElement>::FirstAncestor(): the parents, up to the root
  // of its tree.
  for (Node* node = ParentNode(); node; node = node->ParentNode()) {
    if (node->IsElementNode() &&
        static_cast<Element*>(node)->HasHTMLTagName(u"form")) {
      return static_cast<HTMLFormElement*>(node);
    }
  }
  return nullptr;
}

bool HTMLElement::IsLabelable() const {
  if (const Element* const target = GetShadowReferenceTarget();
      target && target->IsHTMLElement()) {
    return static_cast<const HTMLElement*>(target)->IsLabelable();
  }
  return IsFormAssociatedCustomElement();
}

bool HTMLElement::HasActiveLabel() const {
  // No key holds a label down, so that one is around the pressed element.
  for (const Element* element = GetDocument().GetActiveElement(); element;
       element = element->UserActionElementParent()) {
    if (element->IsActive() && element->HasHTMLTagName(u"label") &&
        static_cast<const HTMLLabelElement*>(element)->Control() == this) {
      return true;
    }
  }
  return false;
}

NodeList* HTMLElement::Labels() {
  if (!IsLabelable()) {
    return nullptr;
  }
  return EnsureNodeLists().Labels(*this);
}

bool HTMLElement::Autocorrect() const {
  // 1. An input of the URL, Email or Password state: off.
  if (HasHTMLTagName(u"input")) {
    const std::u16string type =
        static_cast<const HTMLInputElement*>(this)->Type();
    if (type == u"url" || type == u"email" || type == u"password") {
      return false;
    }
  }
  // 2. The autocorrect attribute's state, on for any value but "off".
  if (const std::u16string* const value = FindAttribute(u"autocorrect")) {
    return !base::EqualsCaseInsensitiveASCII(*value, u"off");
  }
  // 3. A form control's form owner's.
  if (IsFormControlElement()) {
    if (const Element* const form = FormOwner()) {
      return static_cast<const HTMLElement*>(form)->Autocorrect();
    }
  }
  // 4. On.
  return true;
}

void HTMLElement::SetAutocorrect(bool enable) {
  SetAttributeWithoutValidation(u"autocorrect", enable ? u"on" : u"off");
}

std::u16string_view HTMLElement::WindowEventNameForAttributeName(
    const QualifiedName& name) const {
  return {};
}

void HTMLElement::AttributeChanged(const QualifiedName& name,
                                   const std::u16string* old_value,
                                   const std::u16string* new_value) {
  Element::AttributeChanged(name, old_value, new_value);
  ParseEventHandlerAttribute(name, new_value);
  if (!name.namespace_uri && name.local_name == u"popover") {
    UpdatePopoverAttribute(new_value);
  }
  if (IsFormAssociatedCustomElement()) {
    FormAssociatedAttributeChanged(name, old_value, new_value);
  }
  if (name.namespace_uri) {
    return;
  }
  // An element that becomes hidden loses the focus, and so does one that can't
  // have it without the attribute that made it an editing host.
  if (name.local_name == u"hidden") {
    if (new_value && AdjustedFocusedElementInTreeScope() == this) {
      Blur();
    }
  } else if (name.local_name == u"contenteditable" &&
             AdjustedFocusedElementInTreeScope() == this) {
    GetDocument().UpdateStyleAndLayoutTreeForElement(*this);
    if (!IsFocusable()) {
      Blur();
    }
  }
}

void HTMLElement::FormAssociatedAttributeChanged(
    const QualifiedName& name,
    const std::u16string* old_value,
    const std::u16string* new_value) {
  if (name.namespace_uri) {
    return;
  }
  if (name.local_name == u"disabled" && !old_value != !new_value) {
    EnsureElementInternals().DisabledAttributeChanged();
    // At once, where a form control waits for the next frame's check.
    if (IsDisabledFormControl() &&
        AdjustedFocusedElementInTreeScope() == this) {
      Blur();
    }
  } else if (name.local_name == u"form" && !IsFormControlElement() &&
             !HasHTMLTagName(u"object")) {
    // A form control or an object, customized, takes its form attribute
    // itself, as Blink's ParseAttribute() does, and its internals never hear
    // of it.
    EnsureElementInternals().FormAttributeChanged();
  }
}

void HTMLElement::DidCloneAttributes() {
  for (const Attribute& attribute : attributes()) {
    ParseEventHandlerAttribute(attribute.name, &attribute.value);
    if (!attribute.name.namespace_uri &&
        attribute.name.local_name == u"popover") {
      UpdatePopoverAttribute(&attribute.value);
    }
  }
}

void HTMLElement::Trace(cppgc::Visitor* visitor) const {
  Element::Trace(visitor);
  visitor->Trace(popover_data_);
  visitor->Trace(internals_);
}

ElementInternals* HTMLElement::AttachInternals(
    const std::optional<bindings::AttachInternalsOptions>& options,
    bindings::ExceptionState& exception_state) {
  if (IsValue()) {
    exception_state.ThrowDOMException(
        "NotSupportedError",
        "Unable to attach ElementInternals to a customized built-in element.");
    return nullptr;
  }
  mitto::CustomElementRegistry* const registry =
      custom_element::RegistryOf(*this);
  CustomElementDefinition* const definition =
      registry ? registry->DefinitionForName(LocalName()) : nullptr;
  if (!definition) {
    exception_state.ThrowDOMException(
        "NotSupportedError",
        "Unable to attach ElementInternals to non-custom elements.");
    return nullptr;
  }
  if (definition->DisableInternals()) {
    exception_state.ThrowDOMException(
        "NotSupportedError",
        "ElementInternals is disabled by disabledFeature static field.");
    return nullptr;
  }
  if (did_attach_internals_) {
    exception_state.ThrowDOMException(
        "NotSupportedError",
        "ElementInternals for the specified element was already attached.");
    return nullptr;
  }
  if (GetCustomElementState() != CustomElementState::kCustom &&
      GetCustomElementState() != CustomElementState::kPreCustomized) {
    exception_state.ThrowDOMException(
        "NotSupportedError",
        "The attachInternals() function cannot be called prior to the "
        "execution of the custom element constructor.");
    return nullptr;
  }
  did_attach_internals_ = true;
  return &EnsureElementInternals();
}

void HTMLElement::ParseEventHandlerAttribute(const QualifiedName& name,
                                             const std::u16string* value) {
  // Blink's HTMLBodyElement's and HTMLFrameSetElement's ParseAttribute() set
  // the window's handlers, before HTMLElement::ParseAttribute() sets the
  // element's.
  if (const std::u16string_view event = WindowEventNameForAttributeName(name);
      !event.empty()) {
    SetWindowAttributeEventListenerFromScriptBody(*this, event, name, value);
    return;
  }
  if (const std::u16string_view event = EventNameForAttributeName(name);
      !event.empty()) {
    SetElementAttributeEventListenerFromScriptBody(*this, event, name, value);
  }
}

const bindings::WrapperTypeInfo* HTMLElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLElement::kWrapperTypeInfo;
}

std::u16string HTMLElement::Autocapitalize() const {
  const std::u16string value = ReflectedStringAttribute(u"autocapitalize");
  if (value.empty()) {
    return std::u16string();
  }
  if (base::EqualsCaseInsensitiveASCII(value, u"none") ||
      base::EqualsCaseInsensitiveASCII(value, u"off")) {
    return u"none";
  }
  if (base::EqualsCaseInsensitiveASCII(value, u"characters")) {
    return u"characters";
  }
  if (base::EqualsCaseInsensitiveASCII(value, u"words")) {
    return u"words";
  }
  // "sentences", "on", or any other value.
  return u"sentences";
}

void HTMLElement::SetAutocapitalize(const std::u16string& value) {
  SetReflectedStringAttribute(u"autocapitalize", value);
}

namespace {

// Blink's contentEditableNormalized(): "true", "false", "plaintext-only",
// or "inherit" for a missing or another value.
std::u16string_view ContentEditableState(const Element& element) {
  const std::u16string* value = element.FindAttribute(u"contenteditable");
  if (!value) {
    return u"inherit";
  }
  if (value->empty() || base::EqualsCaseInsensitiveASCII(*value, u"true")) {
    return u"true";
  }
  if (base::EqualsCaseInsensitiveASCII(*value, u"false")) {
    return u"false";
  }
  if (base::EqualsCaseInsensitiveASCII(*value, u"plaintext-only")) {
    return u"plaintext-only";
  }
  return u"inherit";
}

// Blink's IsEditableOrEditingHost(): an HTML element whose contenteditable is
// true or plaintext-only, or one in a connected document in design mode, is an
// editing host; otherwise a node is editable when its parent is, unless it is
// an HTML element whose contenteditable is false, or an element that is none
// of an HTML element, an SVG svg element and a MathML math element.
bool IsEditableOrEditingHost(const Node& node) {
  const auto* element =
      node.IsElementNode() ? static_cast<const Element*>(&node) : nullptr;
  const bool is_html = element && element->IsHTMLElement();
  if (is_html) {
    const std::u16string_view state = ContentEditableState(*element);
    if (state == u"true" || state == u"plaintext-only") {
      return true;
    }
    if (element->IsConnected() &&
        element->GetDocument().DesignMode() == u"on") {
      return true;
    }
    if (state == u"false") {
      return false;
    }
  }
  const Node* parent = node.ParentNode();
  if (!parent || !IsEditableOrEditingHost(*parent)) {
    return false;
  }
  if (is_html) {
    return true;
  }
  if (element) {
    const QualifiedName& name = element->TagQName();
    return (name.namespace_uri == html_names::kSvgNamespace &&
            name.local_name == u"svg") ||
           (name.namespace_uri == html_names::kMathMlNamespace &&
            name.local_name == u"math");
  }
  return parent->IsElementNode() &&
         static_cast<const Element*>(parent)->IsHTMLElement();
}

// HTMLSummaryElement::DetailsElement(): the <details> that has `summary` as a
// child or in its shadow tree, or null.
HTMLDetailsElement* DetailsOfSummary(const HTMLElement& summary) {
  for (Element* const element :
       {summary.ParentElement(), summary.OwnerShadowHost()}) {
    if (element && element->HasHTMLTagName(u"details")) {
      return static_cast<HTMLDetailsElement*>(element);
    }
  }
  return nullptr;
}

bool IsFormControl(const Element* element) {
  return element && element->IsHTMLElement() &&
         static_cast<const HTMLElement*>(element)->IsFormControlElement();
}

// Blink's Element::IsClickableControl(): whether a click at `node` is one
// on a control of its own, a form control or an element of its shadow tree,
// such as the inner editor of a text field, or a node between it and `summary`
// with activation behaviour, an embed or a label.
bool IsClickableControl(const Element& summary, const Node* node) {
  if (!node || !node->IsElementNode()) {
    return false;
  }
  if (IsFormControl(static_cast<const Element*>(node)) ||
      IsFormControl(node->OwnerShadowHost())) {
    return true;
  }
  for (; node && node != &summary; node = node->ParentOrShadowHostNode()) {
    if (node->HasActivationBehavior()) {
      return true;
    }
    if (node->IsElementNode() &&
        (static_cast<const Element*>(node)->HasHTMLTagName(u"embed") ||
         static_cast<const Element*>(node)->HasHTMLTagName(u"label"))) {
      return true;
    }
  }
  return false;
}

}  // namespace

int32_t HTMLElement::DefaultTabIndex() const {
  return IsMainSummary() ? 0 : -1;
}

bool HTMLElement::HasActivationBehavior() const {
  return HasHTMLTagName(u"summary");
}

void HTMLElement::RunActivationBehavior(Event& event,
                                        EventDispatchHandlingState* state) {
  if (event.DefaultPrevented() || event.DefaultHandled() || !IsMainSummary()) {
    return;
  }
  EventTarget* const target = event.Target();
  if (IsClickableControl(*this, target ? target->ToNode() : nullptr)) {
    return;
  }
  DetailsOfSummary(*this)->ToggleOpen();
  event.SetDefaultHandled();
}

void HTMLElement::DefaultEventHandler(Event& event) {
  if (IsMainSummary() && HandleKeyboardActivation(event)) {
    return;
  }
  Element::DefaultEventHandler(event);
}

bool HTMLElement::HandleKeyboardActivation(Event& event) {
  if (!event.IsKeyboardEvent()) {
    return false;
  }
  const auto& keyboard_event = static_cast<const KeyboardEvent&>(event);
  if (event.Type() == u"keydown" && keyboard_event.Key() == u" ") {
    SetActive(true);
    // No SetDefaultHandled() - IE dispatches a keypress in this case.
    return true;
  }
  if (event.Type() == u"keypress") {
    switch (keyboard_event.CharCode()) {
      case '\r':
        DispatchSimulatedClick(event);
        event.SetDefaultHandled();
        return true;
      case ' ':
        // Prevent scrolling down the page.
        event.SetDefaultHandled();
        return true;
    }
  }
  if (event.Type() == u"keyup" && keyboard_event.Key() == u" ") {
    if (IsActive()) {
      DispatchSimulatedClick(event);
    }
    event.SetDefaultHandled();
    return true;
  }
  return false;
}

bool HTMLElement::IsMainSummary() const {
  if (!HasHTMLTagName(u"summary")) {
    return false;
  }
  const HTMLDetailsElement* const details = DetailsOfSummary(*this);
  return details && details->MainSummary() == this;
}

v8::Local<v8::Value> HTMLElement::Hidden() const {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const std::u16string* const value = FindAttribute(u"hidden");
  if (!value) {
    return v8::False(isolate);
  }
  if (base::EqualsCaseInsensitiveASCII(*value, u"until-found")) {
    return bindings::ToV8String(isolate, u"until-found");
  }
  return v8::True(isolate);
}

void HTMLElement::SetHidden(
    const std::optional<bindings::BooleanOrUnrestrictedDoubleOrDOMString>&
        value) {
  bool present = false;
  std::u16string attribute_value;
  if (!value) {
    present = false;
  } else if (const bool* const boolean = std::get_if<bool>(&*value)) {
    present = *boolean;
  } else if (const double* const number = std::get_if<double>(&*value)) {
    present = *number != 0 && !std::isnan(*number);
  } else {
    const std::u16string& string = std::get<std::u16string>(*value);
    present = !string.empty();
    if (base::EqualsCaseInsensitiveASCII(string, u"until-found")) {
      attribute_value = u"until-found";
    }
  }
  if (present) {
    SetAttributeWithoutValidation(u"hidden", attribute_value);
  } else {
    RemoveAttribute(QualifiedName{.local_name = u"hidden"});
  }
}

std::u16string HTMLElement::Dir() const {
  const std::u16string* value = FindAttribute(u"dir");
  if (value) {
    for (const std::u16string_view keyword : {u"ltr", u"rtl", u"auto"}) {
      if (base::EqualsCaseInsensitiveASCII(*value, keyword)) {
        return std::u16string(keyword);
      }
    }
  }
  return std::u16string();
}

void HTMLElement::SetDir(const std::u16string& value) {
  SetAttributeWithoutValidation(u"dir", value);
}

bool HTMLElement::Translate() const {
  for (const Element* element = this; element;
       element = element->ParentElement()) {
    if (!element->IsHTMLElement()) {
      continue;
    }
    const std::u16string* value = element->FindAttribute(u"translate");
    if (!value) {
      continue;
    }
    if (value->empty() || base::EqualsCaseInsensitiveASCII(*value, u"yes")) {
      return true;
    }
    if (base::EqualsCaseInsensitiveASCII(*value, u"no")) {
      return false;
    }
  }
  return true;
}

void HTMLElement::SetTranslate(bool value) {
  SetAttributeWithoutValidation(u"translate", value ? u"yes" : u"no");
}

bool HTMLElement::Draggable() const {
  const std::u16string* value = FindAttribute(u"draggable");
  return value && base::EqualsCaseInsensitiveASCII(*value, u"true");
}

std::optional<std::u16string> HTMLElement::AltText() const {
  return std::nullopt;
}

void HTMLElement::SetDraggable(bool value) {
  SetAttributeWithoutValidation(u"draggable", value ? u"true" : u"false");
}

bool HTMLElement::Spellcheck() const {
  // Blink's IsSpellCheckingEnabled(), with Chrome's setting on by default,
  // through the hosts of shadow roots.
  for (const Element* element = this; element;
       element = element->ParentOrShadowHostElement()) {
    const std::u16string* value = element->FindAttribute(u"spellcheck");
    if (value &&
        (value->empty() || base::EqualsCaseInsensitiveASCII(*value, u"true"))) {
      return true;
    }
    if (value && base::EqualsCaseInsensitiveASCII(*value, u"false")) {
      return false;
    }
    // The default state: off in an input that has been a password field.
    if (element->HasHTMLTagName(u"input") &&
        static_cast<const HTMLInputElement*>(element)->HasBeenPasswordField()) {
      return false;
    }
  }
  return true;
}

void HTMLElement::SetSpellcheck(bool value) {
  SetAttributeWithoutValidation(u"spellcheck", value ? u"true" : u"false");
}

std::u16string HTMLElement::WritingSuggestions() const {
  // Through the hosts of shadow roots, as Blink's.
  for (const Element* element = this; element;
       element = element->ParentOrShadowHostElement()) {
    const std::u16string* const value =
        element->FindAttribute(u"writingsuggestions");
    if (!value) {
      continue;
    }
    // The invalid value default is "true".
    return base::EqualsCaseInsensitiveASCII(*value, u"false") ? u"false"
                                                              : u"true";
  }
  return u"true";
}

void HTMLElement::SetWritingSuggestions(const std::u16string& value) {
  SetAttributeWithoutValidation(u"writingsuggestions", value);
}

std::u16string HTMLElement::ContentEditable() const {
  return std::u16string(ContentEditableState(*this));
}

void HTMLElement::SetContentEditable(
    const std::u16string& value,
    bindings::ExceptionState& exception_state) {
  const std::u16string lower = base::ToLowerASCII(value);
  if (lower == u"true" || lower == u"false" || lower == u"plaintext-only") {
    SetAttributeWithoutValidation(u"contenteditable", lower);
  } else if (lower == u"inherit") {
    RemoveAttribute(QualifiedName{.local_name = u"contenteditable"});
  } else {
    exception_state.ThrowDOMException(
        "SyntaxError",
        base::StrCat({"The value provided ('", base::UTF16ToUTF8(value),
                      "') is not one of 'true', 'false', 'plaintext-only', "
                      "or 'inherit'."}));
  }
}

bool HTMLElement::IsContentEditableForBinding() const {
  return IsEditableOrEditingHost(*this);
}

std::u16string HTMLElement::InnerTextForBinding() {
  GetDocument().UpdateStyleAndLayout();
  return InnerTextOf(*this);
}

void HTMLElement::SetInnerTextForBinding(
    const bindings::TrustedString& value,
    bindings::ExceptionState& exception_state) {
  SetInnerTextOf(*this, value.value);
}

void HTMLElement::SetOuterText(const std::u16string& text,
                               bindings::ExceptionState& exception_state) {
  SetOuterTextOf(*this, text, exception_state);
}

// The Popover API.

namespace {

using PopoverStack = HeapVector<HTMLElement>;

bool StackContains(const PopoverStack& stack, const HTMLElement* element) {
  for (size_t i = 0; i < stack.size(); ++i) {
    if (stack[i] == element) {
      return true;
    }
  }
  return false;
}

// The position of `element` in the stack, as Blink's Find(), or none.
std::optional<size_t> StackFind(const PopoverStack& stack,
                                const HTMLElement* element) {
  for (size_t i = 0; i < stack.size(); ++i) {
    if (stack[i] == element) {
      return i;
    }
  }
  return std::nullopt;
}

void StackErase(PopoverStack& stack, const HTMLElement* element) {
  stack.EraseIf([element](HTMLElement* item) { return item == element; });
}

PopoverValueType PopoverTypeFromAttributeValue(const std::u16string* value) {
  if (!value) {
    return PopoverValueType::kNone;
  }
  if (value->empty() || base::EqualsCaseInsensitiveASCII(*value, u"auto")) {
    return PopoverValueType::kAuto;
  }
  if (base::EqualsCaseInsensitiveASCII(*value, u"hint")) {
    return PopoverValueType::kHint;
  }
  // Invalid values default to popover=manual.
  return PopoverValueType::kManual;
}

// The task that a popover's toggle event goes in, which a later one cancels.
uint64_t NextToggleEventTask() {
  static uint64_t last_task = 0;
  return ++last_task;
}

// Queues `event` at `popover` in a task of the DOM manipulation source of
// `document`, which `data` cancels by its number if `cancelable`, as Blink's
// PostCancellableTask() handle.
void QueueToggleEvent(Document& document,
                      HTMLElement& popover,
                      PopoverData* data,
                      ToggleEvent* event,
                      bool cancelable) {
  const uint64_t task = NextToggleEventTask();
  if (cancelable) {
    data->set_pending_toggle_event_task(task);
  }
  WindowTasks* const tasks = document.GetTasks();
  if (!tasks) {
    return;
  }
  tasks->PostTask(TaskType::kDOMManipulation,
                  base::BindOnce(
                      [](const cppgc::Persistent<HTMLElement>& popover,
                         const cppgc::Persistent<PopoverData>& data,
                         const cppgc::Persistent<ToggleEvent>& event,
                         uint64_t task, bool cancelable) {
                        if (cancelable) {
                          if (data->pending_toggle_event_task() != task) {
                            return;
                          }
                          data->cancel_pending_toggle_event_task();
                        }
                        popover->DispatchEvent(event.Get());
                      },
                      cppgc::Persistent<HTMLElement>(&popover),
                      cppgc::Persistent<PopoverData>(data),
                      cppgc::Persistent<ToggleEvent>(event), task, cancelable));
}

// Blink's ScopedPopoverShowing, with PopoverHintNewBehavior: the document is
// showing a popover meanwhile.
class ScopedPopoverShowing {
  CPPGC_STACK_ALLOCATED();

 public:
  explicit ScopedPopoverShowing(Document& document)
      : document_(document), was_being_shown_(document.PopoverShowing()) {
    document_.SetPopoverShowing(true);
  }
  ScopedPopoverShowing(const ScopedPopoverShowing&) = delete;
  ScopedPopoverShowing& operator=(const ScopedPopoverShowing&) = delete;
  ~ScopedPopoverShowing() { document_.SetPopoverShowing(was_being_shown_); }

 private:
  Document& document_;
  const bool was_being_shown_;
};

// Hides the popover as its close watcher closes. It does nothing in response to
// the watcher's cancel event, as per the HTML spec.
class PopoverCloseWatcherEventListener final : public NativeEventListener {
 public:
  explicit PopoverCloseWatcherEventListener(HTMLElement* popover)
      : popover_(popover) {}

  void Invoke(ExecutionContext* target_context, Event* event) override {
    if (popover_) {
      popover_->HidePopoverInternal(
          /*invoker=*/nullptr,
          HTMLElement::HidePopoverFocusBehavior::kFocusPreviousElement,
          HTMLElement::HidePopoverTransitionBehavior::
              kFireEventsAndWaitForTransitions,
          /*exception_state=*/nullptr);
    }
  }

  void Trace(cppgc::Visitor* visitor) const override {
    visitor->Trace(popover_);
    NativeEventListener::Trace(visitor);
  }

 private:
  const cppgc::WeakMember<HTMLElement> popover_;
};

// Blink's ScopedPopoverHiding: the document is hiding one more popover, and
// the popover is being hidden, meanwhile.
class ScopedPopoverHiding {
  CPPGC_STACK_ALLOCATED();

 public:
  explicit ScopedPopoverHiding(HTMLElement& popover)
      : popover_(popover),
        document_(popover.GetDocument()),
        was_hiding_(popover.GetPopoverData()->hiding_this_popover()) {
    document_.IncrementPopoverHidingNestingCount();
    if (!was_hiding_) {
      popover_.GetPopoverData()->set_hiding_this_popover(true);
    }
  }
  ScopedPopoverHiding(const ScopedPopoverHiding&) = delete;
  ScopedPopoverHiding& operator=(const ScopedPopoverHiding&) = delete;
  ~ScopedPopoverHiding() {
    document_.DecrementPopoverHidingNestingCount();
    if (!was_hiding_ && popover_.GetPopoverData()) {
      popover_.GetPopoverData()->set_hiding_this_popover(false);
    }
  }
  bool WasHiding() const { return was_hiding_; }

 private:
  HTMLElement& popover_;
  Document& document_;
  const bool was_hiding_;
};

// NearestMatchingAncestor(): of the popovers that `get_candidate_popover` gives
// for `node` and its ancestors in the flat tree, the nearest that is open and
// of the auto or hint type.
const HTMLElement* NearestMatchingAncestor(
    const Node* node,
    base::FunctionRef<const HTMLElement*(const HTMLElement&)>
        get_candidate_popover) {
  for (; node; node = node->FlatTreeParent()) {
    if (!node->IsElementNode() ||
        !static_cast<const Element*>(node)->IsHTMLElement()) {
      continue;
    }
    const HTMLElement* const candidate =
        get_candidate_popover(static_cast<const HTMLElement&>(*node));
    if (candidate && candidate->PopoverOpen() &&
        candidate->PopoverType() != PopoverValueType::kManual) {
      return candidate;
    }
  }
  return nullptr;
}

const HTMLElement* NearestOpenPopover(const Node* node) {
  return NearestMatchingAncestor(
      node, [](const HTMLElement& element) { return &element; });
}

// A Page has no interest invokers and no pickers that are popovers, which count
// too in Blink.
const HTMLElement* NearestTargetPopoverForInvoker(const Node* node) {
  return NearestMatchingAncestor(
      node, [](const HTMLElement& element) -> const HTMLElement* {
        // A <button> element with the `commandfor` attribute.
        if (const Element* const target = element.ResolvedCommandForElement();
            target && target->IsHTMLElement() &&
            static_cast<const HTMLElement*>(target)->IsPopover()) {
          return static_cast<const HTMLElement*>(target);
        }
        // An HTMLFormControlElement with the `popovertarget` attribute.
        return element.IsFormControlElement()
                   ? static_cast<const HTMLFormControlElement&>(element)
                         .TriggeredPopover()
                   : nullptr;
      });
}

const HTMLElement* FindTopmostRelatedPopover(const Node& node) {
  Document& document = node.GetDocument();
  // Check if we're in an invoking element or a popover, and choose
  // the higher popover on the stack.
  const HTMLElement* const direct_popover_ancestor = NearestOpenPopover(&node);
  const HTMLElement* const invoker_popover_ancestor =
      NearestTargetPopoverForInvoker(&node);
  const auto get_stack_position = [&document](const HTMLElement* popover) {
    const PopoverStack& auto_stack = document.PopoverAutoStack();
    if (const std::optional<size_t> position =
            StackFind(document.PopoverHintStack(), popover)) {
      return *position + auto_stack.size() + 1;
    }
    const std::optional<size_t> position = StackFind(auto_stack, popover);
    return position ? *position + 1 : 0;
  };
  if (!invoker_popover_ancestor ||
      get_stack_position(direct_popover_ancestor) >
          get_stack_position(invoker_popover_ancestor)) {
    return direct_popover_ancestor;
  }
  return invoker_popover_ancestor;
}

// Blink's FindTopmostPopoverAncestor() with PopoverHintNewBehavior: of the
// open popovers that the element's parent and the invoker are in, the one
// highest in the auto stack then the hint stack.
HTMLElement* FindTopmostPopoverAncestor(
    Element& new_popover_or_top_layer_element,
    Element* new_popovers_invoker,
    bool is_popover) {
  Document& document = new_popover_or_top_layer_element.GetDocument();
  CPPGC_PLUGIN_IGNORE("The document's stacks and the caller hold them.")
  std::vector<const HTMLElement*> positions;
  for (size_t i = 0; i < document.PopoverAutoStack().size(); ++i) {
    positions.push_back(document.PopoverAutoStack()[i]);
  }
  for (size_t i = 0; i < document.PopoverHintStack().size(); ++i) {
    positions.push_back(document.PopoverHintStack()[i]);
  }
  if (is_popover) {
    positions.push_back(
        static_cast<HTMLElement*>(&new_popover_or_top_layer_element));
  }
  const auto position_of =
      [&positions](const HTMLElement* popover) -> std::optional<size_t> {
    // The last, as Blink's map keeps the last position it set.
    for (size_t i = positions.size(); i > 0; --i) {
      if (positions[i - 1] == popover) {
        return i - 1;
      }
    }
    return std::nullopt;
  };
  const HTMLElement* topmost = nullptr;
  const auto check_ancestor = [&](const Element* to_check) {
    const HTMLElement* const candidate = NearestOpenPopover(to_check);
    if (!candidate) {
      return;
    }
    const std::optional<size_t> position = position_of(candidate);
    if (!position) {
      return;
    }
    if (!topmost || *position_of(topmost) < *position) {
      topmost = candidate;
    }
  };
  check_ancestor(new_popover_or_top_layer_element.FlatTreeParentElement());
  check_ancestor(new_popovers_invoker);
  return const_cast<HTMLElement*>(topmost);
}

// CloseEntirePopoverStack(): hides the stack's popovers, the topmost first.
void CloseEntirePopoverStack(
    PopoverStack& stack,
    HTMLElement::HidePopoverFocusBehavior focus_behavior,
    HTMLElement::HidePopoverTransitionBehavior transition_behavior) {
  while (!stack.empty()) {
    HTMLElement* const stack_top = stack.back();
    stack_top->HidePopoverInternal(/*invoker=*/nullptr, focus_behavior,
                                   transition_behavior,
                                   /*exception_state=*/nullptr);
    // One that could not hide stays: stop rather than loop.
    if (!stack.empty() && stack.back() == stack_top) {
      return;
    }
  }
}

}  // namespace

PopoverValueType HTMLElement::PopoverType() const {
  return popover_data_ ? popover_data_->type() : PopoverValueType::kNone;
}

bool HTMLElement::PopoverOpen() const {
  return popover_data_ &&
         popover_data_->visibility_state() == PopoverVisibilityState::kShowing;
}

void HTMLElement::UpdatePopoverAttribute(const std::u16string* value) {
  PopoverValueType type = PopoverTypeFromAttributeValue(value);
  if (IsPopover()) {
    if (PopoverType() == type) {
      return;
    }
    // If the popover type is changing, hide it.
    if (PopoverOpen()) {
      HidePopoverInternal(
          /*invoker=*/nullptr, HidePopoverFocusBehavior::kFocusPreviousElement,
          HidePopoverTransitionBehavior::kFireEventsAndWaitForTransitions,
          /*exception_state=*/nullptr);
      // Event handlers could have changed the popover attribute.
      type = PopoverTypeFromAttributeValue(FindAttribute(u"popover"));
    }
  }
  if (type == PopoverValueType::kNone) {
    // If the popover attribute is being removed, remove the PopoverData.
    popover_data_ = nullptr;
    return;
  }
  if (popover_data_) {
    popover_data_->set_type(type);
  } else {
    popover_data_ = bindings::MakeGarbageCollected<PopoverData>(type);
  }
}

bool HTMLElement::IsPopoverReady(PopoverTriggerAction action,
                                 bindings::ExceptionState* exception_state,
                                 bool include_event_handler_text,
                                 Document* expected_document) const {
  const auto maybe_throw = [&](const char* name, std::string_view message) {
    if (exception_state) {
      exception_state->ThrowDOMException(
          name, base::StrCat({message, include_event_handler_text
                                           ? " This might have been the result "
                                             "of the \"beforetoggle\" event "
                                             "handler changing the state of "
                                             "this popover."
                                           : ""}));
    }
  };
  if (!IsPopover()) {
    maybe_throw("NotSupportedError",
                "Not supported on elements that are not popovers.");
    return false;
  }
  // Document::IsActive(): a document of a window whose context the Page still
  // runs, as the back/forward cache and a Page that runs a script keep it;
  // a document that its frame left is not, nor is one of no window.
  const Window* const window = GetDocument().DefaultView();
  if (!window || !window->HasContext()) {
    maybe_throw(
        "InvalidStateError",
        "Invalid for popovers within documents that are not fully active.");
    return false;
  }
  if (action == PopoverTriggerAction::kShow &&
      popover_data_->visibility_state() != PopoverVisibilityState::kHidden) {
    return false;
  }
  if (action == PopoverTriggerAction::kHide &&
      popover_data_->visibility_state() != PopoverVisibilityState::kShowing) {
    return false;
  }
  // A subtree that is leaving the document counts as connected while its
  // popovers hide, as Blink's nodes do until their own RemovedFrom().
  Node* const removal_root = GetDocument().PopoverRemovalRoot();
  if (!IsConnected() && !(removal_root && &TreeRoot() == removal_root)) {
    maybe_throw("InvalidStateError",
                "Invalid on disconnected popover elements.");
    return false;
  }
  if (expected_document && &GetDocument() != expected_document) {
    maybe_throw("InvalidStateError",
                "Invalid when the document changes while showing or hiding a "
                "popover element.");
    return false;
  }
  if (action == PopoverTriggerAction::kShow && HasHTMLTagName(u"dialog") &&
      static_cast<const HTMLDialogElement*>(this)->IsModal()) {
    maybe_throw("InvalidStateError",
                "The dialog is already open as a dialog, and therefore cannot "
                "be opened as a popover.");
    return false;
  }
  // PopoverHintNewBehavior and PopoverHintNestedShowException: a popover
  // cannot show while another shows or hides, but for the check again after
  // its own beforetoggle.
  if (!expected_document && action == PopoverTriggerAction::kShow &&
      (GetDocument().PopoverShowing() ||
       GetDocument().PopoverHidingNestingCount())) {
    maybe_throw("InvalidStateError",
                "Invalid to show a popover during another show operation");
    return false;
  }
  return true;
}

bool HTMLElement::TogglePopover(
    const std::optional<bindings::TogglePopoverOptionsOrBoolean>& options,
    bindings::ExceptionState& exception_state) {
  const bool popover_was_open = PopoverOpen();
  bool force = !popover_was_open;
  Element* invoker = nullptr;
  if (options) {
    if (const bool* value = std::get_if<bool>(&*options)) {
      force = *value;
    } else {
      const auto& dictionary =
          std::get<bindings::TogglePopoverOptions>(*options);
      if (dictionary.force) {
        force = *dictionary.force;
      }
      invoker = dictionary.source.value_or(nullptr);
    }
  }
  if (!force && popover_was_open) {
    HidePopover(exception_state);
  } else if (force && !popover_was_open) {
    ShowPopoverInternal(invoker, &exception_state);
  } else {
    // The state already lines up; the other exceptions still throw.
    IsPopoverReady(PopoverTriggerAction::kToggle, &exception_state,
                   /*include_event_handler_text=*/false,
                   /*expected_document=*/nullptr);
  }
  return PopoverOpen();
}

void HTMLElement::ShowPopover(
    const std::optional<bindings::ShowPopoverOptions>& options,
    bindings::ExceptionState& exception_state) {
  ShowPopoverInternal(options ? options->source.value_or(nullptr) : nullptr,
                      &exception_state);
}

void HTMLElement::HidePopover(bindings::ExceptionState& exception_state) {
  HidePopoverInternal(
      /*invoker=*/nullptr, HidePopoverFocusBehavior::kFocusPreviousElement,
      HidePopoverTransitionBehavior::kFireEventsAndWaitForTransitions,
      &exception_state);
}

void HTMLElement::ShowPopoverInternal(
    Element* invoker,
    bindings::ExceptionState* exception_state) {
  if (!IsPopoverReady(PopoverTriggerAction::kShow, exception_state,
                      /*include_event_handler_text=*/false,
                      /*expected_document=*/nullptr)) {
    return;
  }
  ScopedPopoverShowing scoped_showing(GetDocument());
  const cppgc::Persistent<HTMLElement> self(this);
  Document& original_document = GetDocument();

  // Fire the "opening" beforetoggle event.
  ToggleEvent* const event =
      ToggleEvent::CreateTrusted(u"beforetoggle", u"closed", u"open",
                                 /*cancelable=*/true, invoker);
  // ShadowRootReferenceTarget makes an invoker's events composed.
  event->SetComposed(invoker && ShadowRootReferenceTargetEnabled());
  if (!DispatchEvent(event)) {
    return;
  }
  // The beforetoggle event handler could have changed this popover.
  if (!IsPopoverReady(PopoverTriggerAction::kShow, exception_state,
                      /*include_event_handler_text=*/true,
                      &original_document)) {
    return;
  }

  bool should_restore_focus = false;
  const PopoverValueType original_type = PopoverType();
  bool new_popover_is_auto = original_type == PopoverValueType::kAuto;
  if (new_popover_is_auto || original_type == PopoverValueType::kHint) {
    PopoverStack& auto_stack = original_document.PopoverAutoStack();
    PopoverStack& hint_stack = original_document.PopoverHintStack();
    PopoverStack* append_to_stack = nullptr;
    const auto check_popover_validity = [&](const char* message) {
      if (PopoverType() != original_type) {
        if (exception_state) {
          exception_state->ThrowDOMException("InvalidStateError", message);
        }
        return false;
      }
      return IsPopoverReady(PopoverTriggerAction::kShow, exception_state,
                            /*include_event_handler_text=*/true,
                            &original_document);
    };
    constexpr auto kFocus = HidePopoverFocusBehavior::kNone;
    constexpr auto kTransition =
        HidePopoverTransitionBehavior::kFireEventsAndWaitForTransitions;
    HTMLElement* parent = FindTopmostPopoverAncestor(*this, invoker,
                                                     /*is_popover=*/true);
    if (parent && StackContains(hint_stack, parent)) {
      // An auto popover nested in a hint is demoted to a hint.
      new_popover_is_auto = false;
      HideAllPopoversUntil(parent, original_document, kFocus, kTransition);
      append_to_stack = &hint_stack;
    } else {
      CloseEntirePopoverStack(hint_stack, kFocus, kTransition);
      original_document.SetPopoverHintStackParent(nullptr);
      if (!check_popover_validity("The value of the popover attribute was "
                                  "changed while hiding hint popovers.")) {
        return;
      }
      parent = FindTopmostPopoverAncestor(*this, invoker, /*is_popover=*/true);
      if (new_popover_is_auto) {
        HideAllPopoversUntil(parent, original_document, kFocus, kTransition);
        if (!check_popover_validity(
                "The popover attribute changed while hiding other "
                "popovers.")) {
          return;
        }
        append_to_stack = &auto_stack;
      } else {
        if (parent && hint_stack.empty()) {
          original_document.SetPopoverHintStackParent(parent);
        }
        append_to_stack = &hint_stack;
      }
    }
    // The beforetoggle event handlers could have changed this popover.
    if (!check_popover_validity("The value of the popover attribute was "
                                "changed while hiding popovers.")) {
      return;
    }
    // Only the first popover of the stacks gives the focus back when it
    // hides, as there is no other open now.
    should_restore_focus = original_document.PopoverHintStack().empty() &&
                           original_document.PopoverAutoStack().empty();
    // Add this popover to the appropriate popover stack.
    append_to_stack->push_back(this);

    CloseWatcher* close_watcher = nullptr;
    if (Window* const window = GetDocument().DefaultView()) {
      close_watcher = CloseWatcher::Create(*window);
    }
    if (close_watcher) {
      close_watcher->AddNativeEventListener(
          u"close",
          bindings::MakeGarbageCollected<PopoverCloseWatcherEventListener>(
              this),
          /*capture=*/false, /*passive=*/std::nullopt, /*signal=*/nullptr);
    }
    popover_data_->set_close_watcher(close_watcher);
  }

  popover_data_->set_previously_focused_element(nullptr);
  const cppgc::Persistent<Element> originally_focused_element(
      original_document.FocusedElement());
  original_document.AddToTopLayer(*this);
  original_document.ChangeIsInTopLayer(*this, [this] {
    popover_data_->set_visibility_state(PopoverVisibilityState::kShowing);
  });
  PseudoStateChanged(CssPseudoType::kPopoverOpen);
  SetPopoverInvoker(invoker);
  popover_data_->set_implicit_anchor(invoker);
  if (invoker) {
    invoker->SetMayBeImplicitAnchor();
  }

  // The focus's listeners may change the popover, which the steps after see.
  SetPopoverFocusOnShow();
  if (should_restore_focus && IsPopover() && PopoverOpen()) {
    popover_data_->set_previously_focused_element(
        originally_focused_element.Get());
  }

  // Queue the "opening" toggle event, keeping the old state of one that is
  // queued already, which no newer one replaces if the focus's listeners
  // hid the popover.
  std::u16string old_state = u"closed";
  const bool open = PopoverOpen();
  if (open) {
    if (popover_data_->has_pending_toggle_event_task()) {
      old_state = popover_data_->pending_toggle_event_started_closed()
                      ? u"closed"
                      : u"open";
      popover_data_->cancel_pending_toggle_event_task();
    } else {
      popover_data_->set_pending_toggle_event_started_closed(true);
    }
  }
  ToggleEvent* const after_event = ToggleEvent::CreateTrusted(
      u"toggle", old_state, u"open", /*cancelable=*/false, invoker);
  after_event->SetComposed(invoker && ShadowRootReferenceTargetEnabled());
  // In the document that it showed in, though a listener may have moved it.
  QueueToggleEvent(original_document, *this,
                   open ? popover_data_.Get() : nullptr, after_event,
                   /*cancelable=*/open);
}

void HTMLElement::HidePopoverInternal(
    Element* invoker,
    HidePopoverFocusBehavior focus_behavior,
    HidePopoverTransitionBehavior transition_behavior,
    bindings::ExceptionState* exception_state) {
  if (!IsPopoverReady(PopoverTriggerAction::kHide, exception_state,
                      /*include_event_handler_text=*/true,
                      /*expected_document=*/nullptr)) {
    return;
  }
  const cppgc::Persistent<HTMLElement> self(this);
  Document& document = GetDocument();
  ScopedPopoverHiding scoped_hiding(*this);
  if (scoped_hiding.WasHiding()) {
    transition_behavior = HidePopoverTransitionBehavior::kNoEventsNoWaiting;
  }

  PopoverStack& hint_stack = document.PopoverHintStack();
  PopoverStack& auto_stack = document.PopoverAutoStack();
  PopoverStack* stack_containing_this = nullptr;
  if (PopoverType() == PopoverValueType::kAuto ||
      PopoverType() == PopoverValueType::kHint) {
    // Hide any popovers above us in the stack.
    if (document.PopoverHintStackParent() == this) {
      CloseEntirePopoverStack(hint_stack, focus_behavior, transition_behavior);
      document.SetPopoverHintStackParent(nullptr);
    }
    HideAllPopoversUntil(this, document, focus_behavior, transition_behavior);
    // The 'beforetoggle' event handlers could have changed this popover.
    if (!IsPopoverReady(PopoverTriggerAction::kHide, exception_state,
                        /*include_event_handler_text=*/true, &document)) {
      return;
    }
    stack_containing_this = !auto_stack.empty() && auto_stack.back() == this
                                ? &auto_stack
                                : &hint_stack;
  }

  if (transition_behavior ==
      HidePopoverTransitionBehavior::kFireEventsAndWaitForTransitions) {
    // Fire the "closing" beforetoggle event, which cannot be canceled.
    ToggleEvent* const event =
        ToggleEvent::CreateTrusted(u"beforetoggle", u"open", u"closed",
                                   /*cancelable=*/false, invoker);
    event->SetComposed(invoker && ShadowRootReferenceTargetEnabled());
    DispatchEvent(event);
    if (!IsPopoverReady(PopoverTriggerAction::kHide, exception_state,
                        /*include_event_handler_text=*/true, &document)) {
      return;
    }
    // A beforetoggle event handler that showed another popover above this
    // one: it hides again, with no events.
    if (stack_containing_this && !stack_containing_this->empty() &&
        stack_containing_this->back() != this) {
      HideAllPopoversUntil(this, document, focus_behavior,
                           HidePopoverTransitionBehavior::kNoEventsNoWaiting);
      if (!IsPopoverReady(PopoverTriggerAction::kHide, exception_state,
                          /*include_event_handler_text=*/true, &document)) {
        return;
      }
    }

    // Queue the "closing" toggle event, keeping the old state of one that is
    // queued already.
    std::u16string old_state = u"open";
    if (popover_data_->has_pending_toggle_event_task()) {
      old_state = popover_data_->pending_toggle_event_started_closed()
                      ? u"closed"
                      : u"open";
      popover_data_->cancel_pending_toggle_event_task();
    } else {
      popover_data_->set_pending_toggle_event_started_closed(false);
    }
    ToggleEvent* const after_event = ToggleEvent::CreateTrusted(
        u"toggle", old_state, u"closed", /*cancelable=*/false, invoker);
    after_event->SetComposed(invoker && ShadowRootReferenceTargetEnabled());
    QueueToggleEvent(document, *this, popover_data_, after_event,
                     /*cancelable=*/true);
  }

  if (PopoverType() != PopoverValueType::kManual) {
    if (StackContains(hint_stack, this)) {
      StackErase(hint_stack, this);
      if (hint_stack.empty()) {
        document.SetPopoverHintStackParent(nullptr);
      }
    } else if (StackContains(auto_stack, this)) {
      StackErase(auto_stack, this);
    }
  }
  SetPopoverInvoker(nullptr);
  document.ChangeIsInTopLayer(*this, [&] {
    if (transition_behavior ==
        HidePopoverTransitionBehavior::kFireEventsAndWaitForTransitions) {
      document.ScheduleForTopLayerRemoval(*this, TopLayerReason::kPopover);
    } else {
      document.RemoveFromTopLayer(*this);
    }
    popover_data_->set_visibility_state(PopoverVisibilityState::kHidden);
  });
  PseudoStateChanged(CssPseudoType::kPopoverOpen);

  // The element that had the focus before the popover showed gets it back,
  // if the focus is in the popover and the hiding asks for it. A Page has
  // no interest invokers, whose next focus Blink would suppress.
  const cppgc::Persistent<Element> previously_focused_element(
      popover_data_->previously_focused_element());
  if (previously_focused_element) {
    popover_data_->set_previously_focused_element(nullptr);
    if (focus_behavior == HidePopoverFocusBehavior::kFocusPreviousElement &&
        Contains(document.AdjustedFocusedElementIn(document))) {
      bindings::FocusOptions options;
      options.prevent_scroll = true;
      previously_focused_element->Focus(FocusParams(
          SelectionBehaviorOnFocus::kRestore, FocusType::kScript, options));
    }
  }

  // The focus's listeners may have removed the popover attribute from this
  // element, and its data with it.
  if (popover_data_) {
    if (CloseWatcher* const close_watcher = popover_data_->close_watcher()) {
      close_watcher->Destroy();
      popover_data_->set_close_watcher(nullptr);
    }
  }
}

// static
void HTMLElement::HideAllPopoversUntil(
    const HTMLElement* endpoint,
    Document& document,
    HidePopoverFocusBehavior focus_behavior,
    HidePopoverTransitionBehavior transition_behavior) {
  if (endpoint && !endpoint->PopoverOpen()) {
    return;
  }
  if (!endpoint) {
    CloseEntirePopoverStack(document.PopoverHintStack(), focus_behavior,
                            transition_behavior);
    document.SetPopoverHintStackParent(nullptr);
    CloseEntirePopoverStack(document.PopoverAutoStack(), focus_behavior,
                            transition_behavior);
    return;
  }

  // Hides the popovers above `until` in `stack`, the topmost first, as
  // Blink's hide_stack_until with PopoverHintNewBehavior.
  const auto hide_stack_until = [focus_behavior, transition_behavior](
                                    const HTMLElement* until,
                                    PopoverStack& stack) {
    if (!StackContains(stack, until)) {
      CloseEntirePopoverStack(stack, focus_behavior, transition_behavior);
      return;
    }
    // The popover just above `until`, which is the last to hide.
    const std::optional<size_t> position = StackFind(stack, until);
    if (*position + 1 >= stack.size()) {
      return;
    }
    const HTMLElement* const last_to_hide = stack[*position + 1];
    while (last_to_hide && last_to_hide->PopoverOpen() && !stack.empty()) {
      HTMLElement* const stack_top = stack.back();
      stack_top->HidePopoverInternal(/*invoker=*/nullptr, focus_behavior,
                                     transition_behavior,
                                     /*exception_state=*/nullptr);
      // One that could not hide stays: stop rather than loop.
      if (!stack.empty() && stack.back() == stack_top) {
        return;
      }
    }
  };

  PopoverStack& hint_stack = document.PopoverHintStack();
  PopoverStack& auto_stack = document.PopoverAutoStack();
  if (StackContains(hint_stack, endpoint)) {
    hide_stack_until(endpoint, hint_stack);
    if (document.PopoverHidingNestingCount() == 0) {
      HTMLElement* const hint_parent = document.PopoverHintStackParent();
      if (hint_parent && StackContains(auto_stack, hint_parent)) {
        hide_stack_until(hint_parent, auto_stack);
      } else {
        CloseEntirePopoverStack(auto_stack, focus_behavior,
                                transition_behavior);
      }
    }
    return;
  }
  if (!StackContains(auto_stack, endpoint)) {
    return;
  }
  if (document.PopoverHidingNestingCount() == 0) {
    CloseEntirePopoverStack(hint_stack, focus_behavior, transition_behavior);
    document.SetPopoverHintStackParent(nullptr);
  }
  if (!StackContains(auto_stack, endpoint)) {
    return;
  }
  hide_stack_until(endpoint, auto_stack);
}

void HTMLElement::SetPopoverFocusOnShow() {
  GetDocument().UpdateStyleAndLayoutTreeForElement(*this);
  if (HasHTMLTagName(u"dialog")) {
    static_cast<HTMLDialogElement*>(this)->SetFocusForDialog();
    return;
  }
  Element* const control = IsAutofocusable() ? this : GetAutofocusDelegate();
  if (!control) {
    return;
  }
  const cppgc::Persistent<Element> held(control);
  control->Focus();
  control->GetDocument().FinalizeAutofocusAfterFocusingSteps();
}

// static
void HTMLElement::HandlePopoverLightDismissForClick(
    const Node& pointer_down_target,
    const Node& pointer_up_target) {
  const HTMLElement* const pointer_down_popover =
      FindTopmostRelatedPopover(pointer_down_target);
  const HTMLElement* const pointer_up_popover =
      FindTopmostRelatedPopover(pointer_up_target);
  if (pointer_down_popover == pointer_up_popover) {
    HideAllPopoversUntil(
        pointer_up_popover, pointer_down_target.GetDocument(),
        HidePopoverFocusBehavior::kNone,
        HidePopoverTransitionBehavior::kFireEventsAndWaitForTransitions);
  }
}

// static
const HTMLElement* HTMLElement::TopLayerElementPopoverAncestor(
    Element& top_layer_element) {
  return FindTopmostPopoverAncestor(top_layer_element,
                                    /*new_popovers_invoker=*/nullptr,
                                    /*is_popover=*/false);
}

void HTMLElement::SetPopoverInvoker(Element* invoker) {
  // An invoker points to the popover that it invoked last, and to none once any
  // of its popovers has let go of it.
  Element* const old_invoker = popover_data_->invoker();
  HeapVector<HTMLElement>& invoked = GetDocument().InvokedPopovers();
  invoked.EraseIf([old_invoker, invoker](HTMLElement* popover) {
    Element* const its_invoker = popover->GetPopoverData()->invoker();
    return its_invoker == old_invoker || its_invoker == invoker;
  });
  popover_data_->set_invoker(invoker);
  if (invoker) {
    invoked.push_back(this);
  }
}

void HTMLElement::InvokePopover(Element& invoker) {
  CHECK(IsPopover());
  if (!PopoverOpen()) {
    ShowPopoverInternal(&invoker, /*exception_state=*/nullptr);
  } else {
    SetPopoverInvoker(&invoker);
  }
}

// Commands.

// static
CommandEventType HTMLElement::GetCommandEventType(
    const std::u16string& action) {
  if (action.empty()) {
    return CommandEventType::kNone;
  }
  if (action.starts_with(u"--")) {
    return CommandEventType::kCustom;
  }
  static constexpr struct {
    std::u16string_view keyword;
    CommandEventType type;
  } kCommands[] = {
      {u"toggle-popover", CommandEventType::kTogglePopover},
      {u"show-popover", CommandEventType::kShowPopover},
      {u"hide-popover", CommandEventType::kHidePopover},
      {u"close", CommandEventType::kClose},
      {u"show-modal", CommandEventType::kShowModal},
      {u"request-close", CommandEventType::kRequestClose},
  };
  for (const auto& command : kCommands) {
    if (base::EqualsCaseInsensitiveASCII(action, command.keyword)) {
      return command.type;
    }
  }
  return CommandEventType::kNone;
}

bool HTMLElement::CanBeCommandInvoker() const {
  return false;
}

std::u16string HTMLElement::Command() const {
  if (!CanBeCommandInvoker()) {
    return std::u16string();
  }
  const std::u16string* const action = FindAttribute(u"command");
  if (!action) {
    return std::u16string();
  }
  switch (GetCommandEventType(*action)) {
    case CommandEventType::kNone:
      return std::u16string();
    case CommandEventType::kCustom:
      return *action;
    default:
      return base::ToLowerASCII(*action);
  }
}

Element* HTMLElement::ResolvedCommandForElement() const {
  // IsInTreeScope(): in a document or a shadow tree.
  if ((!IsConnected() && !IsInShadowTree()) || IsDisabledFormControl() ||
      !CanBeCommandInvoker()) {
    return nullptr;
  }
  // GetElementAttributeResolvingReferenceTarget().
  Element* const element = GetElementAttribute(u"commandfor");
  return element ? element->GetShadowReferenceTargetOrSelf() : nullptr;
}

bool HTMLElement::HandleCommandForActivation() {
  if (!CanBeCommandInvoker()) {
    return false;
  }
  // Buttons with a commandfor dispatch a CommandEvent at the target of the
  // invoker, and run its HandleCommandInternal() to perform default logic.
  const cppgc::Persistent<Element> command_target(ResolvedCommandForElement());
  if (!command_target) {
    return false;
  }
  const std::u16string action = Command();
  if (action.empty()) {
    return false;
  }
  const CommandEventType command_event_type = GetCommandEventType(action);
  // Element's IsValidBuiltinCommand() takes none of the commands that Chrome
  // 157 enables.
  HTMLElement* const html_target =
      command_target->IsHTMLElement()
          ? static_cast<HTMLElement*>(command_target.Get())
          : nullptr;
  const bool is_valid_builtin =
      html_target &&
      html_target->IsValidBuiltinCommand(*this, command_event_type);
  if (!is_valid_builtin && command_event_type != CommandEventType::kCustom) {
    return false;
  }
  // commandfor and popovertarget shouldn't be combined, so warn. This comes
  // after the early returns above, which are the cases where no command runs
  // and popovertarget is therefore honored, not ignored.
  if (FindAttribute(u"popovertarget")) {
    if (Window* const window = GetDocument().DefaultView()) {
      window->AddConsoleMessage(
          ConsoleLevel::kWarning,
          "popovertarget is ignored on elements with commandfor.");
    }
  }
  bindings::CommandEventInit init;
  init.cancelable = true;
  init.composed = ShadowRootReferenceTargetEnabled();
  init.command = action;
  init.source = this;
  CommandEvent* const command_event = CommandEvent::Create(u"command", init);
  command_event->SetTrusted(true);
  command_target->DispatchEvent(command_event);
  if (!command_event->DefaultPrevented() &&
      command_event_type != CommandEventType::kCustom) {
    // The target was an HTML element when the command was valid, and an
    // element stays of its namespace.
    html_target->HandleCommandInternal(*this, command_event_type);
  }
  return true;
}

bool HTMLElement::IsValidBuiltinCommand(HTMLElement& invoker,
                                        CommandEventType command) {
  // IsValidBuiltinPopoverCommand().
  return command == CommandEventType::kTogglePopover ||
         command == CommandEventType::kHidePopover ||
         command == CommandEventType::kShowPopover;
}

bool HTMLElement::HandleCommandInternal(HTMLElement& invoker,
                                        CommandEventType command) {
  if (!IsValidBuiltinCommand(invoker, command)) {
    return false;
  }
  if (PopoverType() == PopoverValueType::kNone) {
    return false;
  }
  const cppgc::Persistent<HTMLElement> self(this);
  Document& document = GetDocument();
  // A click's light dismiss came first, and leaves a popover open whose button
  // was clicked.
  const bool can_show =
      IsPopoverReady(PopoverTriggerAction::kShow, /*exception_state=*/nullptr,
                     /*include_event_handler_text=*/true, &document) &&
      (command == CommandEventType::kTogglePopover ||
       command == CommandEventType::kShowPopover);
  const bool can_hide =
      IsPopoverReady(PopoverTriggerAction::kHide, /*exception_state=*/nullptr,
                     /*include_event_handler_text=*/true, &document) &&
      (command == CommandEventType::kTogglePopover ||
       command == CommandEventType::kHidePopover);
  if (can_hide) {
    HidePopoverInternal(
        &invoker, HidePopoverFocusBehavior::kFocusPreviousElement,
        HidePopoverTransitionBehavior::kFireEventsAndWaitForTransitions,
        /*exception_state=*/nullptr);
    return true;
  }
  if (can_show) {
    InvokePopover(invoker);
    return true;
  }
  if (command == CommandEventType::kShowPopover && PopoverOpen()) {
    // A show-popover command invoker "upgrades" to a command invoker.
    SetPopoverInvoker(&invoker);
    return true;
  }
  // The fullscreen commands that follow in Blink are behind
  // HTMLCommandActionsV2.
  return false;
}

// static
bool HTMLElement::ShadowRootReferenceTargetEnabled() {
  return bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
      ->features()
      .IsEnabled(bindings::RuntimeFeature::kShadowRootReferenceTarget);
}

bool HTMLElement::IsInteractiveContent() const {
  // HTMLEmbedElement's and HTMLIFrameElement's.
  return HasHTMLTagName(u"embed") || HasHTMLTagName(u"iframe");
}

Node::InsertionNotificationRequest HTMLElement::InsertedInto(
    Node& insertion_point) {
  const InsertionNotificationRequest request =
      Element::InsertedInto(insertion_point);
  HideNonce();
  if (IsFormAssociatedCustomElement()) {
    EnsureElementInternals().InsertedInto(insertion_point);
  }
  return request;
}

void HTMLElement::RemovedFrom(Node& insertion_point) {
  // If a popover is removed from the document, it hides with no events, as
  // Blink does before Element::RemovedFrom().
  if (IsPopover() && insertion_point.IsConnected() &&
      !GetDocument().StatePreservingAtomicMoveInProgress()) {
    Document& document = GetDocument();
    Node* const previous_root = document.PopoverRemovalRoot();
    document.SetPopoverRemovalRoot(&TreeRoot());
    HidePopoverInternal(/*invoker=*/nullptr, HidePopoverFocusBehavior::kNone,
                        HidePopoverTransitionBehavior::kNoEventsNoWaiting,
                        /*exception_state=*/nullptr);
    document.SetPopoverRemovalRoot(previous_root);
  }
  Element::RemovedFrom(insertion_point);
  if (IsFormAssociatedCustomElement()) {
    EnsureElementInternals().RemovedFrom(insertion_point);
  }
}

void HTMLElement::DidMoveToNewDocument(Document& old_document) {
  if (IsFormAssociatedCustomElement()) {
    EnsureElementInternals().DidMoveToNewDocument(old_document);
  }
  Element::DidMoveToNewDocument(old_document);
}

Element::FocusableState HTMLElement::SupportsFocus() const {
  // HTMLSummaryElement::SupportsFocus(), which asks this class's for any
  // summary but the main one.
  if (IsMainSummary()) {
    return FocusableState::kFocusable;
  }
  // ElementInternalsBehaviors, by which a custom element may be a submit
  // button, is not in Chrome 157.
  if (IsDisabledFormControl()) {
    return FocusableState::kNotFocusable;
  }
  return Element::SupportsFocus();
}

}  // namespace mitto
