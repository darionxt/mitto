// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
// Copyright (C) 2007 Samuel Weinig (sam@webkit.org)
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2008 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2012 Samsung Electronics. All rights reserved.
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2005, 2011 Apple Inc. All rights reserved.
// Copyright (C) 2007, 2008, 2009 Apple Inc. All rights reserved.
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
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2011 Apple Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/html_input_element.h"

#include <stdint.h>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>

#include "base/functional/bind.h"
#include "base/notreached.h"
#include "base/strings/strcat.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/bindings/v8_html_input_element.h"
#include "mitto/css/css_selector.h"
#include "mitto/dom/document.h"
#include "mitto/dom/email_input_type.h"
#include "mitto/dom/event.h"
#include "mitto/dom/event_dispatcher.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/event_path.h"
#include "mitto/dom/event_queue_scope.h"
#include "mitto/dom/focus_params.h"
#include "mitto/dom/form_control_attributes.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_selection.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/html_collection.h"
#include "mitto/dom/html_data_list_element.h"
#include "mitto/dom/html_form_element.h"
#include "mitto/dom/html_option_element.h"
#include "mitto/dom/html_parser_idioms.h"
#include "mitto/dom/html_plugin_element.h"
#include "mitto/dom/id_target_observer.h"
#include "mitto/dom/image_loader.h"
#include "mitto/dom/input_type.h"
#include "mitto/dom/keyboard_event.h"
#include "mitto/dom/listed_element.h"
#include "mitto/dom/mouse_event.h"
#include "mitto/dom/platform_locale.h"
#include "mitto/dom/shadow_element_utils.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/text_control_inner_elements.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_tasks.h"
#include "mitto/layout/scroll_into_view_util.h"
#include "mitto/string_hasher.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-date.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-value.h"

namespace mitto {

namespace {

// Element::FilterForString(): the two bits that a string sets in an element's
// 32-bit bloom filter of its attributes' names and its class names, from
// non-overlapping parts of its hash.
uint32_t FilterForString(std::u16string_view string) {
  const uint32_t hash = HashWideString24(string);
  return (1u << (hash & 31)) | (1u << ((hash >> 5) & 31));
}

// What a click's legacy-pre-activation behaviour hands to the rest of it, as
// Blink's ClickHandlingState: the checkedness and the indeterminate flag
// before it, and the radio button of the group that was checked.
class ClickHandlingState final : public EventDispatchHandlingState {
 public:
  void Trace(cppgc::Visitor* visitor) const override {
    EventDispatchHandlingState::Trace(visitor);
    visitor->Trace(checked_radio_button);
  }

  bool checked = false;
  bool indeterminate = false;
  cppgc::Member<HTMLInputElement> checked_radio_button;
};

// Whether `element` has a list attribute that names an ID.
bool HasNonEmptyList(const Element& element) {
  const std::u16string* const list = element.FindAttribute(u"list");
  return list && !list->empty();
}

// Blink's GetName(): the name attribute of no namespace, or none.
std::optional<std::u16string_view> NameOf(const Element& element) {
  const std::u16string* const name = element.FindAttribute(u"name");
  return name ? std::optional<std::u16string_view>(*name) : std::nullopt;
}

}  // namespace

// static
HTMLInputElement* HTMLInputElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLInputElement>(document);
}

class ListAttributeTargetObserver final : public IdTargetObserver {
 public:
  ListAttributeTargetObserver(const std::u16string& id,
                              HTMLInputElement& element)
      : IdTargetObserver(EventPath::TreeScopeRootOf(element), id),
        element_(&element) {}

  void Trace(cppgc::Visitor* visitor) const override {
    IdTargetObserver::Trace(visitor);
    visitor->Trace(element_);
  }

  void IdTargetChanged() override { element_->ListAttributeTargetChanged(); }

 private:
  cppgc::Member<HTMLInputElement> element_;
};

HTMLInputElement::HTMLInputElement(Document& document)
    : TextControlElement(document, u"input"),
      input_type_(InputType::Create(*this, u"text")) {}

const bindings::WrapperTypeInfo* HTMLInputElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLInputElement::kWrapperTypeInfo;
}

void HTMLInputElement::AccessKeyAction() {
  if (input_type_->IsHiddenInputType()) {
    return;
  }
  Focus(FocusParams(SelectionBehaviorOnFocus::kReset, FocusType::kNone, {},
                    FocusTrigger::kUserGesture));
  TextControlElement::AccessKeyAction();
}

void HTMLInputElement::Trace(cppgc::Visitor* visitor) const {
  TextControlElement::Trace(visitor);
  visitor->Trace(input_type_);
  visitor->Trace(radio_button_group_form_);
  visitor->Trace(image_loader_);
  visitor->Trace(list_attribute_target_observer_);
}

InputType& HTMLInputElement::GetInputType() const {
  // Only the parser's attributes come before the type, and they ask nothing
  // of it.
  DCHECK(input_type_);
  return *input_type_;
}

void HTMLInputElement::SetCreatedByParser() {
  input_type_ = nullptr;
}

void HTMLInputElement::ParserDidSetAttributes() {
  // InitializeTypeInParsing().
  DCHECK(!input_type_);
  input_type_ = InputType::Create(
      *this, InputType::NormalizeTypeName(FindAttribute(u"type")));
  const std::u16string* const default_value = FindAttribute(u"value");
  if (input_type_->GetValueMode() == InputType::ValueMode::kValue) {
    non_attribute_value_ = ConvertSanitizedValueToStateValue(
        SanitizeValue(default_value ? *default_value : std::u16string()));
  }
  if (default_value) {
    input_type_->WarnIfValueIsInvalid(*default_value);
  }
  // Element::ParserSetAttributes() then tells the element of each attribute,
  // after the type is made, which the parser here did as it set each one;
  // what the type does with them comes now, in their order.
  for (size_t i = 0; i < attributes().size(); ++i) {
    const QualifiedName name = attributes()[i].name;
    ValueAttributeChanged(name);
  }
  UpdatePlaceholderVisibility();
}

std::u16string HTMLInputElement::Value() const {
  switch (GetInputType().GetValueMode()) {
    case InputType::ValueMode::kFilename:
      return GetInputType().ValueInFilenameValueMode();
    case InputType::ValueMode::kDefault: {
      const std::u16string* const value = FindAttribute(u"value");
      return value ? *value : std::u16string();
    }
    case InputType::ValueMode::kDefaultOn:
      return DefaultOnValue();
    case InputType::ValueMode::kValue:
      return non_attribute_value_;
  }
  NOTREACHED();
}

void HTMLInputElement::SetValueForBinding(
    const std::u16string& value,
    bindings::ExceptionState& exception_state) {
  // FIXME: Remove type check.
  if (GetInputType().IsFileInputType() && !value.empty()) {
    exception_state.ThrowDOMException(
        "InvalidStateError",
        "This input element accepts a filename, which may only be "
        "programmatically set to the empty string.");
    return;
  }
  SetValue(value);
}

FileList* HTMLInputElement::Files() const {
  return GetInputType().Files();
}

void HTMLInputElement::SetFiles(FileList* files) {
  if (GetInputType().SetFiles(files)) {
    PseudoStateChanged(CssPseudoType::kValid);
    PseudoStateChanged(CssPseudoType::kInvalid);
  }
}

HTMLDataListElement* HTMLInputElement::DataList() const {
  const std::u16string* const list = FindAttribute(u"list");
  if (!list || list->empty()) {
    return nullptr;
  }

  if (!GetInputType().ShouldRespectListAttribute()) {
    return nullptr;
  }

  // GetElementAttributeResolvingReferenceTarget().
  Element* const element = GetElementAttribute(u"list");
  Element* const target =
      element ? element->GetShadowReferenceTargetOrSelf() : nullptr;
  return target && target->HasHTMLTagName(u"datalist")
             ? static_cast<HTMLDataListElement*>(target)
             : nullptr;
}

bool HTMLInputElement::HasValidDataListOptions() const {
  HTMLDataListElement* const data_list = DataList();
  if (!data_list) {
    return false;
  }
  HTMLCollection& options = *data_list->Options();
  for (uint32_t i = 0; Element* const element = options.Item(i); ++i) {
    const auto& option = static_cast<const HTMLOptionElement&>(*element);
    if (!option.Value().empty() && !option.IsDisabledFormControl()) {
      return true;
    }
  }
  return false;
}

void HTMLInputElement::ListAttributeTargetChanged() {
  GetInputType().ListAttributeTargetChanged();
  PseudoStateChanged(CssPseudoType::kHasDatalist);
}

void HTMLInputElement::SetListAttributeTargetObserver(
    ListAttributeTargetObserver* observer) {
  if (list_attribute_target_observer_) {
    list_attribute_target_observer_->Unregister();
  }
  list_attribute_target_observer_ = observer;
}

void HTMLInputElement::ResetListAttributeTargetObserver() {
  SetListAttributeTargetObserver(
      IsConnected() && HasNonEmptyList(*this)
          ? bindings::MakeGarbageCollected<ListAttributeTargetObserver>(
                *FindAttribute(u"list"), *this)
          : nullptr);
}

HTMLElement* HTMLInputElement::ListForBinding() const {
  if (!DataList()) {
    return nullptr;
  }
  // Return the host to avoid exposing the shadow dom.
  Element* const element = GetElementAttribute(u"list");
  return element && element->IsHTMLElement()
             ? static_cast<HTMLElement*>(element)
             : nullptr;
}

bool HTMLInputElement::IsMutable() const {
  return !IsDisabledFormControl() &&
         !(GetInputType().SupportsReadOnly() && FindAttribute(u"readonly"));
}

void HTMLInputElement::ShowPicker(bindings::ExceptionState& exception_state) {
  const Window* const frame = GetDocument().DefaultView();
  // In cross-origin iframes it should throw a "SecurityError" DOMException
  // except on file and color. In same-origin iframes it should work fine.
  // https://github.com/whatwg/html/issues/6909#issuecomment-917138991
  if (!GetInputType().IsFileInputType() && !GetInputType().IsColorInputType() &&
      frame) {
    if (frame->IsCrossOriginToTop()) {
      exception_state.ThrowDOMException(
          "SecurityError", "showPicker() called from cross-origin iframe.");
      return;
    }
  }

  if (!IsMutable()) {
    exception_state.ThrowDOMException(
        "InvalidStateError",
        "HTMLInputElement::showPicker() cannot be used on immutable controls.");
    return;
  }

  Frame* const activated = GetDocument().GetFrame();
  if (!activated || !activated->HasTransientUserActivation()) {
    exception_state.ThrowDOMException(
        "NotAllowedError",
        "HTMLInputElement::showPicker() requires user activation.");
    return;
  }

  // A Page has no pickers, so this opens none.
  activated->ConsumeTransientUserActivation();
}

v8::Local<v8::Value> HTMLInputElement::ValueAsDate() const {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  double date = GetInputType().ValueAsDate();
  if (!std::isfinite(date)) {
    return v8::Null(isolate);
  }
  // A Date of the receiver's realm, as Blink makes it with the receiver's
  // ScriptState.
  return v8::Date::New(bindings::ReceiverRealmScope::CreationContext(isolate),
                       date)
      .FromMaybe(v8::Local<v8::Value>());
}

void HTMLInputElement::SetValueAsDate(
    v8::Local<v8::Object> value,
    bindings::ExceptionState& exception_state) {
  // ToCoreNullableDate():
  // https://html.spec.whatwg.org/C/#common-input-element-apis:dom-input-valueasdate-2
  //   ... otherwise if the new value is null or a Date object representing the
  //   NaN time value, then set the value of the element to the empty string;
  // We'd like to return same values for |null| and an invalid Date object.
  std::optional<base::Time> date;
  if (!value.IsEmpty()) {
    if (!value->IsDate()) {
      exception_state.ThrowTypeError("The provided value is not a Date.");
      return;
    }
    const double time_value = value.As<v8::Date>()->ValueOf();
    if (std::isfinite(time_value)) {
      date = base::Time::FromMillisecondsSinceUnixEpoch(time_value);
    }
  }
  GetInputType().SetValueAsDate(date, exception_state);
}

double HTMLInputElement::ValueAsNumber() const {
  return GetInputType().ValueAsDouble();
}

void HTMLInputElement::SetValueAsNumber(
    double new_value,
    bindings::ExceptionState& exception_state) {
  // http://www.whatwg.org/specs/web-apps/current-work/multipage/common-input-element-attributes.html#dom-input-valueasnumber
  // On setting, if the new value is infinite, then throw a TypeError exception.
  if (std::isinf(new_value)) {
    // ExceptionMessages::NotAFiniteNumber().
    exception_state.ThrowTypeError("The value provided is infinite.");
    return;
  }
  GetInputType().SetValueAsDouble(new_value, exception_state);
}

void HTMLInputElement::StepUp(int32_t n,
                              bindings::ExceptionState& exception_state) {
  GetInputType().StepUp(n, exception_state);
}

void HTMLInputElement::StepDown(int32_t n,
                                bindings::ExceptionState& exception_state) {
  GetInputType().StepUp(-1.0 * n, exception_state);
}

void HTMLInputElement::SetValue(const std::u16string& value,
                                TextControlSetValueSelection selection) {
  SetValue(value, TextFieldEventBehavior::kDispatchNoEvent, selection);
}

void HTMLInputElement::SetValue(const std::u16string& value,
                                TextFieldEventBehavior event_behavior,
                                TextControlSetValueSelection selection) {
  GetInputType().WarnIfValueIsInvalidAndElementIsVisible(value);
  if (!GetInputType().CanSetValue(value)) {
    return;
  }
  const EventQueueScope scope;
  const std::u16string sanitized_value = SanitizeValue(value);
  const bool value_changed = sanitized_value != Value();

  SetLastChangeWasNotUserEdit();
  needs_to_update_view_value_ = true;

  GetInputType().SetValue(sanitized_value, value_changed, event_behavior,
                          selection);
  // Also with the same value, which can take a text away that is no value, and
  // which no user typed.
  PseudoStateChanged(CssPseudoType::kValid);
  PseudoStateChanged(CssPseudoType::kInvalid);
}

bool HTMLInputElement::IsTextControl() const {
  return GetInputType().IsTextFieldInputType();
}

bool HTMLInputElement::MayTriggerVirtualKeyboard() const {
  const InputType& type = GetInputType();
  return type.IsTextFieldInputType() || type.IsBaseTemporalInputType();
}

void HTMLInputElement::UpdateSelectionOnFocus(
    SelectionBehaviorOnFocus behavior,
    const bindings::FocusOptions& options) {
  if (!IsTextControl()) {
    TextControlElement::UpdateSelectionOnFocus(behavior, options);
    return;
  }
  switch (behavior) {
    case SelectionBehaviorOnFocus::kReset:
      Select();
      break;
    case SelectionBehaviorOnFocus::kRestore:
      RestoreCachedSelection();
      break;
    case SelectionBehaviorOnFocus::kNone:
      return;
  }
  if (!options.prevent_scroll) {
    // RevealSelection() alone does not show the field well where a range is
    // selected: crbug.com/443061.
    ScrollRectToVisible(ScrollIntoViewParams());
    GetDocument().EnsureFrameSelection().RevealSelection();
  }
}

std::u16string HTMLInputElement::InnerEditorValue() const {
  return InnerEditorElement() ? TextControlElement::InnerEditorValue()
                              : GetInputType().VisibleValue();
}

uint32_t HTMLInputElement::InnerEditorValueLength() const {
  if (InnerEditorElement()) {
    return TextControlElement::InnerEditorValueLength();
  }
  // A text field's value is its own, in the value mode, and only a number
  // looks different from it.
  if (GetInputType().IsBaseTextInputType()) {
    return static_cast<uint32_t>(non_attribute_value_.length());
  }
  return static_cast<uint32_t>(GetInputType().VisibleValue().length());
}

bool HTMLInputElement::IsInnerEditorValueEmpty() const {
  return InnerEditorValueLength() == 0;
}

bool HTMLInputElement::SupportsPlaceholder() const {
  // The parser's attributes come before the type.
  return input_type_ && input_type_->SupportsPlaceholder();
}

void HTMLInputElement::UpdateView() {
  if (!InnerEditorElement()) {
    if (GetInputType().HasCreatedShadowSubtree()) {
      GetInputType().UpdateView();
    }
  } else if (needs_to_update_view_value_) {
    // Update the view only if `needs_to_update_view_value_` is true. It
    // protects an unacceptable view value from being overwritten with the DOM
    // value.
    //
    // e.g. <input type=number> has a view value "abc", and input.max is
    // updated.
    SetInnerEditorValue(GetInputType().VisibleValue());
    needs_to_update_view_value_ = false;
    GetInputType().UpdateView();
  }
  UpdatePlaceholderVisibility();
}

ShadowRoot* HTMLInputElement::EnsureShadowSubtree() {
  UnscheduleShadowTreeCreation();
  if (!GetInputType().HasCreatedShadowSubtree()) {
    needs_to_update_view_value_ = true;
  }
  GetInputType().CreateShadowSubtreeIfNeeded();
  return UserAgentShadowRoot();
}

std::u16string HTMLInputElement::ValueOrDefaultLabel() const {
  if (FindAttribute(u"value")) {
    return Value();
  }
  return GetInputType().DefaultLabel().value_or(std::u16string());
}

Decimal HTMLInputElement::RatioValue() const {
  DCHECK_EQ(GetInputType().type(), InputType::Type::kRange);
  const StepRange step_range(GetInputType().CreateStepRange(kRejectAny));
  const Decimal old_value =
      GetInputType().ParseToNumber(Value(), step_range.DefaultValue());
  return step_range.ProportionFromValue(step_range.ClampValue(old_value));
}

void HTMLInputElement::AdjustStyle(ComputedStyleBuilder& builder) const {
  GetInputType().AdjustStyle(builder);
}

void HTMLInputElement::DisabledAttributeChanged() {
  TextControlElement::DisabledAttributeChanged();
  GetInputType().DisabledAttributeChanged();
}

void HTMLInputElement::CreateInnerEditorElementIfNecessary() {
  if (InnerEditorElement() || !IsTextControl()) {
    return;
  }
  EnsureShadowSubtree();
}

Element* HTMLInputElement::UpdatePlaceholderText() {
  if (!InnerEditorElement() || !SupportsPlaceholder()) {
    return nullptr;
  }
  const std::u16string* const text = FindAttribute(u"placeholder");
  if (!text) {
    if (Element* const placeholder = PlaceholderElement()) {
      placeholder->ParentNode()->ParserRemoveChild(*placeholder);
    }
    return nullptr;
  }
  // It is before all of the text, with the buttons beside it.
  Element* const container =
      UserAgentShadowRoot()->GetElementById(kIdTextFieldContainer);
  Element& placeholder =
      EnsurePlaceholderElement(container ? *container : *InnerEditorElement());
  // StrippedPlaceholder(): according to the HTML5 specification, we need to
  // remove CR and LF from the attribute value.
  std::u16string stripped;
  base::RemoveChars(*text, u"\r\n", &stripped);
  placeholder.SetTextContent(stripped);
  return &placeholder;
}

void HTMLInputElement::ScheduleShadowTreeCreation() {
  if (shadow_tree_creation_place_ || !IsConnected() ||
      !GetInputType().NeedsShadowSubtree() ||
      GetInputType().HasCreatedShadowSubtree() ||
      !GetDocument().DefaultView()) {
    return;
  }
  HeapVector<HTMLInputElement>& waiting =
      GetDocument().InputsWaitingForShadowTrees();
  shadow_tree_creation_place_ = waiting.size();
  waiting.push_back(this);
}

void HTMLInputElement::UnscheduleShadowTreeCreation() {
  if (!shadow_tree_creation_place_) {
    return;
  }
  // The last one takes its place, as the order of the trees shows nowhere.
  HeapVector<HTMLInputElement>& waiting =
      GetDocument().InputsWaitingForShadowTrees();
  HTMLInputElement* const last = waiting.back();
  waiting.set(*shadow_tree_creation_place_, last);
  last->shadow_tree_creation_place_ = shadow_tree_creation_place_;
  shadow_tree_creation_place_.reset();
  waiting.pop_back();
}

// static
void HTMLInputElement::CreateScheduledShadowTrees(Document& document) {
  HeapVector<HTMLInputElement>& waiting =
      document.InputsWaitingForShadowTrees();
  while (!waiting.empty()) {
    waiting.back()->EnsureShadowSubtree();
  }
}

std::optional<uint32_t> HTMLInputElement::SelectionStartForBinding(
    bindings::ExceptionState& exception_state) const {
  if (!GetInputType().SupportsSelectionAPI()) {
    return std::nullopt;
  }
  return TextControlElement::SelectionStart();
}

std::optional<uint32_t> HTMLInputElement::SelectionEndForBinding(
    bindings::ExceptionState& exception_state) const {
  if (!GetInputType().SupportsSelectionAPI()) {
    return std::nullopt;
  }
  return TextControlElement::SelectionEnd();
}

std::optional<std::u16string> HTMLInputElement::SelectionDirectionForBinding(
    bindings::ExceptionState& exception_state) const {
  if (!GetInputType().SupportsSelectionAPI()) {
    return std::nullopt;
  }
  return TextControlElement::SelectionDirection();
}

void HTMLInputElement::SetSelectionStartForBinding(
    std::optional<uint32_t> start,
    bindings::ExceptionState& exception_state) {
  if (!GetInputType().SupportsSelectionAPI()) {
    ThrowDoesNotSupportSelection(exception_state);
    return;
  }
  TextControlElement::SetSelectionStart(start.value_or(0));
}

void HTMLInputElement::SetSelectionEndForBinding(
    std::optional<uint32_t> end,
    bindings::ExceptionState& exception_state) {
  if (!GetInputType().SupportsSelectionAPI()) {
    ThrowDoesNotSupportSelection(exception_state);
    return;
  }
  TextControlElement::SetSelectionEnd(end.value_or(0));
}

void HTMLInputElement::SetSelectionDirectionForBinding(
    const std::optional<std::u16string>& direction,
    bindings::ExceptionState& exception_state) {
  if (!GetInputType().SupportsSelectionAPI()) {
    ThrowDoesNotSupportSelection(exception_state);
    return;
  }
  // Blink's null String, which matches neither direction.
  TextControlElement::SetSelectionDirection(direction.value_or(u""));
}

void HTMLInputElement::SetSelectionRangeForBinding(
    uint32_t start,
    uint32_t end,
    const std::optional<std::u16string>& direction,
    bindings::ExceptionState& exception_state) {
  if (!GetInputType().SupportsSelectionAPI()) {
    ThrowDoesNotSupportSelection(exception_state);
    return;
  }
  TextControlElement::SetSelectionRangeForBinding(start, end, direction);
}

void HTMLInputElement::SetRangeText(const std::u16string& replacement,
                                    bindings::ExceptionState& exception_state) {
  if (!GetInputType().SupportsSelectionAPI()) {
    ThrowDoesNotSupportSelection(exception_state);
    return;
  }
  TextControlElement::SetRangeText(replacement, exception_state);
}

void HTMLInputElement::SetRangeText(const std::u16string& replacement,
                                    uint32_t start,
                                    uint32_t end,
                                    const std::u16string& selection_mode,
                                    bindings::ExceptionState& exception_state) {
  if (!GetInputType().SupportsSelectionAPI()) {
    ThrowDoesNotSupportSelection(exception_state);
    return;
  }
  TextControlElement::SetRangeText(replacement, start, end, selection_mode,
                                   exception_state);
}

OpaqueRange* HTMLInputElement::CreateValueRange(
    uint32_t start_offset,
    uint32_t end_offset,
    bindings::ExceptionState& exception_state) {
  if (!GetInputType().SupportsSelectionAPI()) {
    exception_state.ThrowDOMException(
        "NotSupportedError",
        "<input> element must be of a text field type: text, search, url, tel, "
        "or password.");
    return nullptr;
  }
  return TextControlElement::CreateValueRange(start_offset, end_offset,
                                              exception_state);
}

void HTMLInputElement::ThrowDoesNotSupportSelection(
    bindings::ExceptionState& exception_state) const {
  exception_state.ThrowDOMException(
      "InvalidStateError",
      base::StrCat({"The input element's type ('",
                    base::UTF16ToUTF8(GetInputType().FormControlTypeAsString()),
                    "') does not support selection."}));
}

void HTMLInputElement::SetNonAttributeValue(
    const std::u16string& sanitized_value) {
  // This is a common code for ValueMode::kValue.
  DCHECK_EQ(GetInputType().GetValueMode(), InputType::ValueMode::kValue);
  non_attribute_value_ = sanitized_value;
  has_dirty_value_ = true;
}

void HTMLInputElement::SetNonAttributeValueByUserEdit(
    const std::u16string& sanitized_value) {
  SetValueBeforeFirstUserEditIfNotSet();
  SetNonAttributeValue(sanitized_value);
  CheckIfValueWasReverted(sanitized_value);
}

void HTMLInputElement::SetNonDirtyValue(const std::u16string& value) {
  SetValue(value);
  has_dirty_value_ = false;
}

void HTMLInputElement::SetValueFromRenderer(const std::u16string& value) {
  // File upload controls will never use this.
  DCHECK(!GetInputType().IsFileInputType());
  // Renderer and our event handler are responsible for sanitizing values.
  DCHECK(value == GetInputType().SanitizeUserInputValue(value) ||
         GetInputType().SanitizeUserInputValue(value).empty());
  SetValueBeforeFirstUserEditIfNotSet();
  non_attribute_value_ = value;
  has_dirty_value_ = true;
  if (InnerEditorElement()) {
    needs_to_update_view_value_ = false;
  }
  CheckIfValueWasReverted(value);
  PseudoStateChanged(CssPseudoType::kValid);
  PseudoStateChanged(CssPseudoType::kInvalid);
  UpdatePlaceholderVisibility();
  // The command that changes a text field fires its input event.
  if (!IsTextControl()) {
    DispatchInputEvent();
  }
}

std::u16string HTMLInputElement::FilterBeforeTextInserted(
    const std::u16string& text) {
  return GetInputType().FilterBeforeTextInserted(text);
}

void HTMLInputElement::SubtreeHasChanged() {
  GetInputType().SubtreeHasChanged();
}

void HTMLInputElement::OnSearch() {
  GetInputType().DispatchSearchEvent();
}

std::u16string HTMLInputElement::SanitizeValue(
    std::u16string_view proposed) const {
  return GetInputType().SanitizeValue(proposed);
}

std::u16string HTMLInputElement::ConvertSanitizedValueToStateValue(
    const std::u16string& sanitized_value) const {
  v8::Isolate* const isolate = v8::Isolate::TryGetCurrent();
  const bindings::RuntimeFeatureSet* const features =
      isolate ? bindings::PerIsolateData::FeaturesOf(isolate) : nullptr;
  // Stable has the feature, which an isolate without the bindings' data, as
  // the tree builder's tests make, takes.
  const bool sanitize_idn_email =
      !features ||
      features->IsEnabled(bindings::RuntimeFeature::kSanitizeIDNEmailFormInput);
  if (sanitize_idn_email && GetInputType().IsEmailInputType()) {
    // `sanitized_value` is already in canonical state-value form. Running
    // visible-value conversion for non-email types can corrupt it, e.g.
    // locale-aware number parsing may reinterpret "." in "1.5". The IDN
    // domain normalization is email-specific.
    return static_cast<const EmailInputType&>(GetInputType())
        .ConvertFromVisibleValue(sanitized_value);
  }
  return sanitized_value;
}

void HTMLInputElement::ValueAttributeChanged(const QualifiedName& name) {
  if (name.namespace_uri) {
    return;
  }
  if (name.local_name == u"value") {
    const std::u16string* const value = FindAttribute(u"value");
    // We only need to setChanged if the form is looking at the default value
    // right now.
    if (!HasDirtyValue() &&
        GetInputType().GetValueMode() == InputType::ValueMode::kValue) {
      non_attribute_value_ = ConvertSanitizedValueToStateValue(
          SanitizeValue(value ? *value : std::u16string()));
      needs_to_update_view_value_ = true;
      UpdateView();
    }
    GetInputType().WarnIfValueIsInvalidAndElementIsVisible(
        value ? *value : std::u16string());
    GetInputType().ValueAttributeChanged();
  } else if (name.local_name == u"disabled") {
    GetInputType().DisabledAttributeChanged();
  } else if (name.local_name == u"min" || name.local_name == u"max") {
    GetInputType().MinOrMaxAttributeChanged();
    GetInputType().SanitizeValueInResponseToMinOrMaxAttributeChange();
    if (GetInputType().type() == InputType::Type::kNumber) {
      SetNeedsLayoutForAttribute();
    }
  } else if (name.local_name == u"multiple") {
    GetInputType().MultipleAttributeChanged();
  } else if (name.local_name == u"step") {
    GetInputType().StepAttributeChanged();
    // A number field's width goes by its bounds and its step.
    if (GetInputType().type() == InputType::Type::kNumber) {
      SetNeedsLayoutForAttribute();
    }
  } else if (name.local_name == u"size") {
    SetNeedsLayoutForAttribute();
  } else if (name.local_name == u"alt") {
    GetInputType().AltAttributeChanged();
  } else if (name.local_name == u"src") {
    GetInputType().SrcAttributeChanged();
  }
}

void HTMLInputElement::UpdateType() {
  const std::u16string_view new_type_name =
      InputType::NormalizeTypeName(FindAttribute(u"type"));
  if (GetInputType().FormControlTypeAsString() == new_type_name) {
    return;
  }

  InputType* const new_type = InputType::Create(*this, new_type_name);
  const InputType::ValueMode old_value_mode = GetInputType().GetValueMode();
  // 7. Let previouslySelectable be true if setRangeText() previously applied
  // to the element, and false otherwise.
  const bool previously_selectable = GetInputType().SupportsSelectionAPI();
  // DestroyShadowSubtree(). The next update of the layout tree makes the new
  // one, in which the selection is set again.
  UnscheduleShadowTreeCreation();
  if (GetInputType().HasCreatedShadowSubtree()) {
    UserAgentShadowRoot()->RemoveChildren();
    DropInnerEditorElement();
  }
  if (GetDocument().FocusedElement() == this) {
    GetDocument().SetShouldUpdateSelectionAfterLayout(true);
  }
  needs_to_update_view_value_ = true;
  ClearValueBeforeFirstUserEdit();
  input_type_ = new_type;
  ScheduleShadowTreeCreation();
  SetNeedsNewBoxes();
  // A connected one gets a layout object of its new type, which loads an image
  // button's image.
  if (IsConnected() && new_type_name == u"image") {
    RequestAttach();
  }
  const InputType::ValueMode new_value_mode = GetInputType().GetValueMode();

  // https://html.spec.whatwg.org/C/#input-type-change
  //
  // 1. If the previous state of the element's type attribute put the value IDL
  // attribute in the value mode, and the element's value is not the empty
  // string, and the new state of the element's type attribute puts the value
  // IDL attribute in either the default mode or the default/on mode, then set
  // the element's value content attribute to the element's value.
  if (old_value_mode == InputType::ValueMode::kValue &&
      (new_value_mode == InputType::ValueMode::kDefault ||
       new_value_mode == InputType::ValueMode::kDefaultOn)) {
    if (HasDirtyValue() && !non_attribute_value_.empty()) {
      SetAttributeWithoutValidation(u"value", non_attribute_value_);
    }
    non_attribute_value_.clear();
    has_dirty_value_ = false;
  }
  // 2. Otherwise, if the previous state of the element's type attribute put the
  // value IDL attribute in any mode other than the value mode, and the new
  // state of the element's type attribute puts the value IDL attribute in the
  // value mode, then set the value of the element to the value of the value
  // content attribute, if there is one, or the empty string otherwise, and then
  // set the control's dirty value flag to false.
  else if (old_value_mode != InputType::ValueMode::kValue &&
           new_value_mode == InputType::ValueMode::kValue) {
    const std::u16string* const value_string = FindAttribute(u"value");
    // For none too: a color's warns of "".
    GetInputType().WarnIfValueIsInvalid(value_string ? *value_string
                                                     : std::u16string());
    non_attribute_value_ = ConvertSanitizedValueToStateValue(
        SanitizeValue(value_string ? *value_string : std::u16string()));
    has_dirty_value_ = false;
  }
  // 3. Otherwise, if the previous state of the element's type attribute put the
  // value IDL attribute in any mode other than the filename mode, and the new
  // state of the element's type attribute puts the value IDL attribute in the
  // filename mode, then set the value of the element to the empty string.
  else if (old_value_mode != InputType::ValueMode::kFilename &&
           new_value_mode == InputType::ValueMode::kFilename) {
    non_attribute_value_.clear();
    has_dirty_value_ = false;
  } else {
    // ValueMode wasn't changed, or kDefault <-> kDefaultOn.
    if (!HasDirtyValue()) {
      if (const std::u16string* const default_value = FindAttribute(u"value")) {
        GetInputType().WarnIfValueIsInvalid(*default_value);
      }
    }
    if (new_value_mode == InputType::ValueMode::kValue) {
      std::u16string new_value = SanitizeValue(non_attribute_value_);
      if (!HasDirtyValue()) {
        new_value = ConvertSanitizedValueToStateValue(new_value);
      }
      if (new_value != non_attribute_value_) {
        if (HasDirtyValue()) {
          SetValue(new_value);
        } else {
          SetNonDirtyValue(new_value);
        }
      }
    }
  }

  UpdatePlaceholderVisibility();

  // 8. Let nowSelectable be true if setRangeText() now applies to the element,
  // and false otherwise.
  const bool now_selectable = GetInputType().SupportsSelectionAPI();

  // 9. If previouslySelectable is false and nowSelectable is true, set the
  // element's text entry cursor position to the beginning of the text control,
  // and set its selection direction to "none".
  if (!previously_selectable && now_selectable) {
    SetSelectionRange(0, 0, kSelectionHasNoDirection);
  }

  // Disconnect all OpaqueRanges on any type change.
  if (previously_selectable) {
    DisconnectAllOpaqueRanges();
  }
}

namespace {

RadioButtonResetScope* g_radio_button_reset_scope = nullptr;

}  // namespace

RadioButtonResetScope::RadioButtonResetScope(const HTMLFormElement& form)
    : previous_(g_radio_button_reset_scope), form_(form) {
  g_radio_button_reset_scope = this;
}

RadioButtonResetScope::~RadioButtonResetScope() {
  g_radio_button_reset_scope = previous_;
}

// static
RadioButtonResetScope* RadioButtonResetScope::Current() {
  return g_radio_button_reset_scope;
}

cppgc::Persistent<HTMLInputElement>& RadioButtonResetScope::CheckedButton(
    std::u16string_view name) {
  auto found = checked_.find(name);
  if (found == checked_.end()) {
    found = checked_.emplace(std::u16string(name), nullptr).first;
  }
  return found->second;
}

bool HTMLInputElement::Checked() const {
  // The checked attribute of no namespace, as Blink's ParseAttribute() takes
  // it.
  if (!dirty_checkedness_) {
    return FindAttribute(u"checked") != nullptr;
  }
  return is_checked_;
}

void HTMLInputElement::SetIndeterminate(bool indeterminate) {
  if (is_indeterminate_ == indeterminate) {
    return;
  }
  is_indeterminate_ = indeterminate;
  PseudoStateChanged(CssPseudoType::kIndeterminate);
}

void HTMLInputElement::SetChecked(bool checked) {
  // Blink's HTMLInputElement::SetChecked(): dirty, also when it stays.
  const bool was_checked = Checked();
  dirty_checkedness_ = true;
  is_checked_ = checked;
  if (was_checked != checked) {
    PseudoStateChanged(CssPseudoType::kChecked);
  }
  if (radio_button_group_form_ && was_checked != checked) {
    radio_button_group_form_->RadioButtonChanged();
  }
  if (was_checked != checked) {
    UpdateLastFocusedRadioButton();
  }
  if (was_checked == checked || !checked ||
      GetCheckableType() != CheckableType::kRadio) {
    return;
  }
  UncheckOthersOfRadioButtonGroup();
}

void HTMLInputElement::UncheckOthersOfRadioButtonGroup() {
  // In a reset of its form, the button of its name that the reset checked
  // last is the only one checked, once the reset has looked at the group.
  RadioButtonResetScope* const reset = RadioButtonResetScope::Current();
  const std::optional<std::u16string_view> name = NameOf(*this);
  if (reset && name && !name->empty() &&
      static_cast<const Element*>(Form()) == &reset->Form()) {
    cppgc::Persistent<HTMLInputElement>& checked = reset->CheckedButton(*name);
    // A reset can take a button out of the group, as an output's reset
    // takes out the form inside it, so the one it checked last counts only
    // while it is still a peer.
    if (checked && checked->GetCheckableType() == CheckableType::kRadio &&
        checked->Form() == Form() && NameOf(*checked) == name) {
      if (checked.Get() != this && checked->Checked()) {
        checked->SetChecked(false);
      }
      checked = this;
      return;
    }
    checked = this;
  }
  for (HTMLInputElement* other : RadioButtonGroup()) {
    if (other != this && other->Checked()) {
      other->SetChecked(false);
    }
  }
}

void HTMLInputElement::AddToRadioButtonGroup() {
  if (GetCheckableType() != CheckableType::kRadio ||
      !(FormOwner() || IsConnected())) {
    return;
  }
  in_radio_button_group_ = true;
  // RadioButtonGroupScope::AddButton(): the form keeps it among its radio
  // buttons while it is the form owner.
  HTMLFormElement* const form = Form();
  if (form && radio_button_group_form_ != form) {
    ForgetLastFocusedRadioButton();
    if (radio_button_group_form_) {
      radio_button_group_form_->RemoveRadioButton(*this);
    }
    form->AddRadioButton(*this);
    radio_button_group_form_ = form;
  }
  // RadioButtonGroup::Add(): a checked radio button becomes the group's
  // checked one.
  if (Checked()) {
    UncheckOthersOfRadioButtonGroup();
  }
}

Node::InsertionNotificationRequest HTMLInputElement::InsertedInto(
    Node& insertion_point) {
  // Blink's InsertedInto(): one of no form joins the group of the tree it is
  // now connected to, in tree order, so the last checked radio button of an
  // insertion stays checked. One with a form joined the form's group as the
  // form became its owner (DidChangeForm()).
  const InsertionNotificationRequest request =
      TextControlElement::InsertedInto(insertion_point);
  if (insertion_point.IsConnected() && !Form()) {
    AddToRadioButtonGroup();
  }
  if (image_loader_) {
    image_loader_->DidInsertElement();
  }
  // A connected one gets a layout object, which only an image button heeds.
  if (insertion_point.IsConnected() && IsImageButton()) {
    RequestAttach();
  }
  ScheduleShadowTreeCreation();
  if (insertion_point.IsConnected()) {
    ResetListAttributeTargetObserver();
  }
  // DidNotifySubtreeInsertionsToDocument() finds the target of the list
  // attribute again, which cannot have changed without one.
  return HasNonEmptyList(*this)
             ? InsertionNotificationRequest::
                   kInsertionShouldCallDidNotifySubtreeInsertions
             : request;
}

void HTMLInputElement::DidNotifySubtreeInsertionsToDocument() {
  ListAttributeTargetChanged();
}

void HTMLInputElement::RemovedFrom(Node& insertion_point) {
  // Blink's RemovedFrom(): one of no form leaves the group of the tree it
  // was connected to, and the form owner's change takes it out of its form's
  // (WillChangeForm()), unless its form left with it.
  if (insertion_point.IsConnected() && !Form()) {
    RemoveFromRadioButtonGroup();
  }
  UnscheduleShadowTreeCreation();
  TextControlElement::RemovedFrom(insertion_point);
  SetListAttributeTargetObserver(nullptr);
}

void HTMLInputElement::DidMoveToNewDocument(Document& old_document) {
  if (image_loader_) {
    image_loader_->ElementDidMoveToNewDocument();
  }
  // The old document's layout tree update attaches nothing here.
  attach_requested_ = false;
  TextControlElement::DidMoveToNewDocument(old_document);
}

ImageLoader& HTMLInputElement::EnsureImageLoader() {
  if (!image_loader_) {
    image_loader_ = bindings::MakeGarbageCollected<ImageLoader>(*this);
  }
  return *image_loader_;
}

void HTMLInputElement::DispatchLoadEvent() {
  bindings::EventInit init;
  const cppgc::Persistent<Event> event(Event::Create(u"load", init));
  event->SetTrusted(true);
  DispatchEvent(event.Get());
}

void HTMLInputElement::DispatchErrorEvent() {
  bindings::EventInit init;
  const cppgc::Persistent<Event> event(Event::Create(u"error", init));
  event->SetTrusted(true);
  DispatchEvent(event.Get());
}

void HTMLInputElement::EnsureFallbackContent() {
  GetInputType().EnsureFallbackContent();
}

void HTMLInputElement::EnsurePrimaryContent() {
  GetInputType().EnsurePrimaryContent();
}

std::optional<std::u16string> HTMLInputElement::AltText() const {
  for (const std::u16string_view name : {u"alt", u"title", u"value"}) {
    if (const std::u16string* const text = FindAttribute(name)) {
      return *text;
    }
  }
  return Locale::DefaultLocale().QueryString(Locale::StringId::kInputAlt);
}

void HTMLInputElement::RequestAttach() {
  Document& document = GetDocument();
  if (attach_requested_ || !document.DefaultView()) {
    return;
  }
  attach_requested_ = true;
  document.GetPluginUpdates().ScheduleImageInputAttach(*this);
}

void HTMLInputElement::DidAttachBoxes() {
  if (image_loader_) {
    // Until the update below, for a layout before it.
    image_loader_->OnAttachLayoutTree();
  }
  if (IsImageButton()) {
    RequestAttach();
  }
}

void HTMLInputElement::DidDetachBoxes() {
  needs_to_update_view_value_ = true;
  if (IsImageButton() && IsConnected() && GetDocument().DefaultView()) {
    GetDocument().GetPluginUpdates().WaitForBox(*this);
  }
}

void HTMLInputElement::AttachLayoutTree() {
  if (!IsConnected()) {
    return;
  }
  if (HTMLPlugInElement::IsInLaidOutFlatTree(*this)) {
    GetInputType().OnAttach();
  } else if (IsImageButton()) {
    GetDocument().GetPluginUpdates().WaitForBox(*this);
  }
}

bool HTMLInputElement::IsImageButton() const {
  return input_type_ && input_type_->type() == InputType::Type::kImage;
}

HTMLInputElement* HTMLInputElement::LastFocusedRadioButtonOfGroup() const {
  if (radio_button_group_form_) {
    return radio_button_group_form_->LastFocusedRadioButton(
        radio_button_group_name_);
  }
  if (!in_radio_button_group_) {
    return nullptr;
  }
  // One for each group of a tree that remembers one, which is less than a look
  // at the group takes, as that walks the tree.
  const std::optional<std::u16string_view> name = NameOf(*this);
  const auto& buttons = GetDocument().LastFocusedRadioButtons();
  for (size_t i = 0; i < buttons.size(); ++i) {
    HTMLInputElement* const button = buttons[i];
    if (button && NameOf(*button) == name &&
        &button->TreeRoot() == &TreeRoot()) {
      return button;
    }
  }
  return nullptr;
}

void HTMLInputElement::RememberAsLastFocusedRadioButton() {
  if (is_last_focused_radio_button_) {
    return;
  }
  if (HTMLInputElement* const button = LastFocusedRadioButtonOfGroup()) {
    button->ForgetLastFocusedRadioButton();
  }
  is_last_focused_radio_button_ = true;
  if (radio_button_group_form_) {
    radio_button_group_form_->MoveRadioButtonToFront(*this);
  } else {
    GetDocument().LastFocusedRadioButtons().push_back(this);
  }
}

void HTMLInputElement::ForgetLastFocusedRadioButton() {
  if (!is_last_focused_radio_button_) {
    return;
  }
  is_last_focused_radio_button_ = false;
  if (!radio_button_group_form_) {
    GetDocument().LastFocusedRadioButtons().EraseIf(
        [this](const HTMLInputElement* button) {
          return !button || button == this;
        });
  }
}

void HTMLInputElement::UpdateLastFocusedRadioButton() {
  if (!in_radio_button_group_ || GetCheckableType() != CheckableType::kRadio) {
    return;
  }
  if (!Checked()) {
    ForgetLastFocusedRadioButton();
  } else if (HTMLInputElement* const button = LastFocusedRadioButtonOfGroup()) {
    button->ForgetLastFocusedRadioButton();
  }
}

void HTMLInputElement::RemoveFromRadioButtonGroup() {
  ForgetLastFocusedRadioButton();
  in_radio_button_group_ = false;
  if (radio_button_group_form_) {
    radio_button_group_form_->RemoveRadioButton(*this);
    radio_button_group_form_ = nullptr;
  }
}

void HTMLInputElement::WillChangeForm() {
  RemoveFromRadioButtonGroup();
  TextControlElement::WillChangeForm();
}

void HTMLInputElement::DidChangeForm() {
  TextControlElement::DidChangeForm();
  AddToRadioButtonGroup();
}

bool HTMLInputElement::IsEnumeratable() const {
  return Type() != u"image";
}

bool HTMLInputElement::IsLabelable() const {
  return Type() != u"hidden";
}

std::u16string HTMLInputElement::DefaultOnValue() const {
  const std::u16string* const value = FindAttribute(u"value");
  return value ? *value : std::u16string(u"on");
}

void HTMLInputElement::AttributeChanged(const QualifiedName& name,
                                        const std::u16string* old_value,
                                        const std::u16string* new_value) {
  TextControlElement::AttributeChanged(name, old_value, new_value);
  // Its checkedness, which the checked attribute of any namespace gives until
  // it is dirty, and its required attribute play a part in its group's state;
  // its name and type join it to another group.
  if (radio_button_group_form_ &&
      (name.local_name == u"checked" ||
       (!name.namespace_uri && name.local_name == u"required"))) {
    radio_button_group_form_->RadioButtonChanged();
  }
  if (name.namespace_uri) {
    return;
  }
  if (name.local_name == u"checked") {
    // ParseAttribute(): the attribute sets a checkedness that is not dirty,
    // which Checked() reads from it, and a radio button that it checks
    // unchecks the others of its group, those of its tree too when it has
    // no form and is not connected.
    if (!dirty_checkedness_ && !new_value != !old_value) {
      UpdateLastFocusedRadioButton();
    }
    if (!dirty_checkedness_ && new_value && !old_value &&
        GetCheckableType() == CheckableType::kRadio) {
      UncheckOthersOfRadioButtonGroup();
    }
  } else if (name.local_name == u"name" || name.local_name == u"type") {
    if (name.local_name == u"type") {
      UpdateHasBeenPasswordField();
    }
    // ParseAttribute() and UpdateType(): it leaves its group for the one of
    // its new name or type.
    RemoveFromRadioButtonGroup();
    // The parser's type attribute makes no new type: the type waits for all
    // of the parser's attributes.
    if (name.local_name == u"type" && input_type_) {
      UpdateType();
    }
    AddToRadioButtonGroup();
  } else if (name.local_name == u"list") {
    ResetListAttributeTargetObserver();
    // The parser's comes before the type, and so before its tree.
    if (input_type_) {
      ListAttributeTargetChanged();
    }
  } else if (input_type_) {
    ValueAttributeChanged(name);
  }
}

int32_t HTMLInputElement::DefaultTabIndex() const {
  return 0;
}

Node* HTMLInputElement::CloneWithoutChildren(Document& document) const {
  Node* const copy = TextControlElement::CloneWithoutChildren(document);
  // The copy has the same name in the same namespace, so it is an input
  // element too.
  auto* const input = static_cast<HTMLInputElement*>(copy);
  // Element::CloneAttributesFrom() tells the copy of each attribute, so its
  // type follows its type attribute, before CloneNonAttributePropertiesFrom()
  // gives it the value.
  input->input_type_ = InputType::Create(
      *input, InputType::NormalizeTypeName(input->FindAttribute(u"type")));
  // The copy's src changes as it is copied, which loads an image only when
  // the type attribute came before it and made the copy an image button. The
  // type attribute changes the copy's type from text as UpdateType() does,
  // which warns of the value content attribute that FastGetAttribute() finds.
  // That asks the copy's bloom filter first, to which the loop adds the bits
  // of each attribute's name, and then of a class attribute's class names, in
  // turn, so it finds a value attribute that came before the type attribute,
  // and one that came after only when the bits so far cover its name's. The
  // bits count only up to the type attribute of a copy that may warn, which
  // UpdateType()'s last branch gives one with a value attribute, as the copy's
  // value is not dirty yet, and a value mode of value other than text's.
  const std::u16string* const value = input->FindAttribute(u"value");
  const bool may_warn =
      value && input->GetInputType().FormControlTypeAsString() != u"text" &&
      input->GetInputType().GetValueMode() == InputType::ValueMode::kValue;
  uint32_t bloom = 0;
  bool type_seen = false;
  for (const Attribute& attribute : input->attributes()) {
    const bool counts = may_warn && !type_seen;
    if (counts) {
      bloom |= FilterForString(base::ToUpperASCII(attribute.name.local_name));
    }
    if (attribute.name.namespace_uri) {
      continue;
    }
    if (attribute.name.local_name == u"type") {
      type_seen = true;
      const uint32_t value_filter = FilterForString(u"VALUE");
      if (counts && (bloom & value_filter) == value_filter) {
        input->GetInputType().WarnIfValueIsInvalid(*value);
      }
    } else if (attribute.name.local_name == u"class") {
      if (!counts) {
        continue;
      }
      // Element::ClassAttributeChanged(), whose class names a document in
      // quirks mode folds to lower case.
      const std::u16string folded = input->GetDocument().InQuirksMode()
                                        ? base::ToLowerASCII(attribute.value)
                                        : attribute.value;
      for (std::u16string_view class_name :
           base::SplitStringPiece(folded, u"\t\n\f\r ", base::KEEP_WHITESPACE,
                                  base::SPLIT_WANT_NONEMPTY)) {
        bloom |= FilterForString(class_name);
      }
    } else if (attribute.name.local_name == u"src" && type_seen) {
      input->GetInputType().SrcAttributeChanged();
    }
  }
  input->non_attribute_value_ = non_attribute_value_;
  input->has_dirty_value_ = has_dirty_value_;
  input->input_type_->CopyNonAttributeProperties(*this);
  input->is_checked_ = Checked();
  input->dirty_checkedness_ = dirty_checkedness_;
  input->is_indeterminate_ = is_indeterminate_;
  input->CopyUserEditStateFrom(*this);
  // Blink's copy takes its type from the attribute, not the history.
  input->UpdateHasBeenPasswordField();
  input->UpdatePlaceholderVisibility();
  return copy;
}

std::u16string HTMLInputElement::Type() const {
  // Blink's InputType::NormalizeTypeName().
  static constexpr std::u16string_view kTypes[] = {
      u"button", u"checkbox", u"color",  u"date",  u"datetime-local",
      u"email",  u"file",     u"hidden", u"image", u"month",
      u"number", u"password", u"radio",  u"range", u"reset",
      u"search", u"submit",   u"tel",    u"time",  u"url",
      u"week",
  };
  // Blink's FastGetAttribute(): the attribute of no namespace, which one of
  // the same name in a namespace leaves alone.
  const std::u16string* const type = FindAttribute(u"type");
  if (!type) {
    return u"text";
  }
  const std::u16string lower = base::ToLowerASCII(*type);
  for (const std::u16string_view known : kTypes) {
    if (lower == known) {
      return lower;
    }
  }
  return u"text";
}

void HTMLInputElement::SetType(const std::u16string& type) {
  SetAttributeWithoutValidation(u"type", type);
}

void HTMLInputElement::UpdateHasBeenPasswordField() {
  // Blink's TextFieldInputType and its subclasses.
  static constexpr std::u16string_view kTextFieldTypes[] = {
      u"email", u"number", u"password", u"search", u"tel", u"text", u"url",
  };
  const std::u16string type = Type();
  const bool text_field =
      std::ranges::find(kTextFieldTypes, type) != std::end(kTextFieldTypes);
  has_been_password_field_ =
      text_field && (has_been_password_field_ || type == u"password");
}

HTMLInputElement::CheckableType HTMLInputElement::GetCheckableType() const {
  const std::u16string type = Type();
  if (type == u"checkbox") {
    return CheckableType::kCheckbox;
  }
  if (type == u"radio") {
    return CheckableType::kRadio;
  }
  return CheckableType::kOther;
}

HeapValueVector<cppgc::Member<HTMLInputElement>>
HTMLInputElement::RadioButtonGroup() {
  HeapValueVector<cppgc::Member<HTMLInputElement>> group;
  const std::optional<std::u16string_view> name = NameOf(*this);
  if (!name || name->empty()) {
    group.push_back(this);
    return group;
  }
  const auto is_peer = [&name](const HTMLInputElement& input) {
    return input.GetCheckableType() == CheckableType::kRadio &&
           NameOf(input) == name;
  };
  if (HTMLFormElement* const form = Form()) {
    // RadioButtonGroupScope of the form: the radio buttons of the name that
    // have joined its groups, wherever they are, and this one, which the
    // parser may have associated before it joined.
    for (HTMLInputElement* const input : form->RadioButtonsNamed(*name)) {
      if (is_peer(*input)) {
        group.push_back(input);
      }
    }
    if (std::ranges::none_of(group, [this](const HTMLInputElement* input) {
          return input == this;
        })) {
      group.push_back(this);
    }
    return group;
  }
  // Without a form or a connected tree, Blink's
  // RadioInputType::CheckedRadioButtonForGroup() walks the tree for the radio
  // buttons of the name that have no form either.
  const bool scoped = IsConnected();
  Node& root = TreeRoot();
  for (Node* node = &root; node; node = node->NextInTree(&root)) {
    if (!node->IsElementNode() ||
        !static_cast<Element*>(node)->HasHTMLTagName(u"input")) {
      continue;
    }
    auto* const input = static_cast<HTMLInputElement*>(node);
    if (is_peer(*input) && !input->FormOwner() &&
        (!scoped || input == this || input->in_radio_button_group_)) {
      group.push_back(input);
    }
  }
  return group;
}

bool HTMLInputElement::IsKeyboardFocusable() const {
  // InputType's: focusable, with no negative tabindex.
  if (!TextControlElement::IsKeyboardFocusable()) {
    return false;
  }
  if (GetCheckableType() != CheckableType::kRadio || Checked()) {
    return true;
  }
  auto* const self = const_cast<HTMLInputElement*>(this);
  if (const HTMLInputElement* const checked =
          self->CheckedRadioButtonForGroup();
      checked && checked->IsKeyboardFocusable()) {
    return false;
  }
  // Something focusable between the buttons stays a stop, but once a button
  // of the group has had the focus, Tab skips the others.
  const HTMLInputElement* const last_focused = LastFocusedRadioButtonOfGroup();
  return !last_focused || last_focused == this;
}

void HTMLInputElement::SetFocused(bool now_focused, FocusType focus_type) {
  TextControlElement::SetFocused(now_focused, focus_type);
  // Start matching :user-valid/:user-invalid as soon as possible, especially to
  // support the case where the user types something, then deletes it, then
  // blurs the input. Blink leaves out an input of several fields, as of a date,
  // which gets the focus once for each field, and which has none in a Page.
  if (!now_focused && UserHasEditedTheField()) {
    SetUserHasEditedTheFieldAndBlurred();
  }
  // RadioButtonGroup::UpdateLastFocusedState(), of a named group.
  const std::optional<std::u16string_view> name = NameOf(*this);
  if (IsFocused() && in_radio_button_group_ && name && !name->empty() &&
      GetCheckableType() == CheckableType::kRadio) {
    RememberAsLastFocusedRadioButton();
  }
}

HTMLInputElement* HTMLInputElement::CheckedRadioButtonForGroup() {
  if (Checked()) {
    return this;
  }
  for (HTMLInputElement* input : RadioButtonGroup()) {
    if (input->Checked()) {
      return input;
    }
  }
  return nullptr;
}

bool HTMLInputElement::HasActivationBehavior() const {
  // Every input element has activation behaviour in Blink, which for most
  // types comes with forms, but a file input's button leaves it to the input.
  return ShadowPseudoId() != kPseudoFileUploadButton;
}

EventDispatchHandlingState* HTMLInputElement::LegacyPreActivationBehavior(
    Event& event) {
  // A line break that the user types goes to no listener.
  if (event.Type() == u"textInput" &&
      input_type_->ShouldSubmitImplicitly(event)) {
    event.StopPropagation();
    return nullptr;
  }
  // Blink's: only for a click of a MouseEvent with the primary button.
  if (event.Type() != u"click" || !event.IsMouseEvent() ||
      !static_cast<const MouseEvent&>(event).IsLeftButton()) {
    return nullptr;
  }
  switch (GetCheckableType()) {
    case CheckableType::kCheckbox: {
      // CheckboxInputType::LegacyPreActivationBehavior(): the checkedness
      // turns over and the indeterminate flag goes, for the listeners to see,
      // and a canceled click puts both back.
      auto* const state = bindings::MakeGarbageCollected<ClickHandlingState>();
      state->checked = Checked();
      state->indeterminate = is_indeterminate_;
      SetChecked(!state->checked);
      SetIndeterminate(false);
      return state;
    }
    case CheckableType::kRadio: {
      // RadioInputType::LegacyPreActivationBehavior(): checked, with the one
      // of the group that was checked kept for a canceled click.
      auto* const state = bindings::MakeGarbageCollected<ClickHandlingState>();
      state->checked = Checked();
      state->checked_radio_button = CheckedRadioButtonForGroup();
      SetChecked(true);
      return state;
    }
    case CheckableType::kOther:
      return nullptr;
  }
  NOTREACHED();
}

void HTMLInputElement::RunActivationBehavior(
    Event& event,
    EventDispatchHandlingState* state) {
  if (!CleanUpActivationBehaviorEnabled()) {
    return;
  }
  if (event.DefaultPrevented() || event.DefaultHandled()) {
    return;
  }
  input_type_->HandleDOMActivateEvent(event);
  if (event.DefaultHandled()) {
    return;
  }
  TextControlElement::RunActivationBehavior(event, state);
}

void HTMLInputElement::DispatchBlurEvent(
    Element* new_focused_element,
    FocusType type,
    InputDeviceCapabilities* source_capabilities) {
  input_type_->HandleBlurEvent();
  TextControlElement::DispatchBlurEvent(new_focused_element, type,
                                        source_capabilities);
}

void HTMLInputElement::DefaultEventHandler(Event& event) {
  if (IsDisabledFormControl()) {
    return;
  }

  if (!CleanUpActivationBehaviorEnabled() && event.Type() == u"DOMActivate") {
    input_type_->HandleDOMActivateEvent(event);
    if (event.DefaultHandled()) {
      return;
    }
  }

  KeyboardEvent* const keyboard_event =
      event.IsKeyboardEvent() ? static_cast<KeyboardEvent*>(&event) : nullptr;
  const bool is_keydown = keyboard_event && event.Type() == u"keydown";
  const bool is_keypress = keyboard_event && event.Type() == u"keypress";
  if (is_keydown) {
    input_type_->HandleKeydownEvent(*keyboard_event);
    if (event.DefaultHandled()) {
      return;
    }
  }

  // Call the base event handler before any of our own event handling for almost
  // all events in text fields. Makes editing keyboard handling take precedence
  // over the keydown and keypress handling in this function.
  const bool call_base_class_early =
      input_type_->IsTextFieldInputType() && (is_keydown || is_keypress);
  if (call_base_class_early) {
    TextControlElement::DefaultEventHandler(event);
    if (event.DefaultHandled()) {
      return;
    }
  }

  // Use key press event here since sending simulated mouse events
  // on key down blocks the proper sending of the key press event.
  if (is_keypress) {
    input_type_->HandleKeypressEvent(*keyboard_event);
    if (event.DefaultHandled()) {
      return;
    }
  }
  if (keyboard_event && event.Type() == u"keyup") {
    input_type_->HandleKeyupEvent(*keyboard_event);
    if (event.DefaultHandled()) {
      return;
    }
  }

  if (input_type_->ShouldSubmitImplicitly(event)) {
    if (input_type_->FormControlTypeAsString() == u"search") {
      if (WindowTasks* const tasks = GetDocument().GetTasks()) {
        tasks->PostTask(
            TaskType::kUserInteraction,
            base::BindOnce(&HTMLInputElement::OnSearch,
                           cppgc::Persistent<HTMLInputElement>(this)));
      }
    }
    // Form submission finishes editing, just as loss of focus does.
    // If there was a change, send the event now.
    DispatchFormControlChangeEvent();
    // Form may never have been present, or may have been destroyed by code
    // responding to the change event.
    if (HTMLFormElement* const form = Form()) {
      form->SubmitImplicitly(event, CanTriggerImplicitSubmission());
    }
    event.SetDefaultHandled();
    return;
  }

  input_type_->ForwardEvent(event);

  if (!call_base_class_early && !event.DefaultHandled()) {
    TextControlElement::DefaultEventHandler(event);
  }
}

bool HTMLInputElement::CanTriggerImplicitSubmission() const {
  return input_type_->IsTextFieldInputType();
}

bool HTMLInputElement::IsInteractiveContent() const {
  return input_type_->IsInteractiveContent();
}

bool HTMLInputElement::SupportsPopoverTriggering() const {
  return input_type_->SupportsPopoverTriggering();
}

std::optional<std::u16string> HTMLInputElement::ResultForDialogSubmit() const {
  return input_type_->ResultForDialogSubmit();
}

void HTMLInputElement::AppendToFormData(FormData& form_data) {
  if (input_type_->IsFormDataAppendable()) {
    input_type_->AppendToFormData(form_data);
  }
}

bool HTMLInputElement::IsActivatedSubmit() const {
  return is_activated_submit_;
}

void HTMLInputElement::SetActivatedSubmit(bool flag) {
  is_activated_submit_ = flag;
}

bool HTMLInputElement::CanBeSuccessfulSubmitButton() const {
  return input_type_->CanBeSuccessfulSubmitButton();
}

void HTMLInputElement::ResetImpl() {
  if (input_type_->GetValueMode() == InputType::ValueMode::kValue) {
    const std::u16string* const value = FindAttribute(u"value");
    SetNonDirtyValue(value ? *value : std::u16string());
  } else if (input_type_->GetValueMode() == InputType::ValueMode::kFilename) {
    SetNonDirtyValue(std::u16string());
  }
  SetChecked(FindAttribute(u"checked") != nullptr);
  dirty_checkedness_ = false;
  ClearUserHasEditedTheField();
}

void HTMLInputElement::RunActivationBehaviorBeforeDOMActivate(
    Event& event,
    EventDispatchHandlingState* handling_state) {
  if (!handling_state) {
    return;
  }
  const auto& state = static_cast<const ClickHandlingState&>(*handling_state);
  const bool canceled = event.DefaultPrevented() || event.DefaultHandled();
  // The input activation behaviour of the type it has now, which commits or
  // reverts what the click did, and marks it handled, so that no DOMActivate
  // follows.
  switch (GetCheckableType()) {
    case CheckableType::kCheckbox:
      if (canceled) {
        SetIndeterminate(state.indeterminate);
        SetChecked(state.checked);
      } else {
        if (event.IsTrusted()) {
          // This is needed in order to match :user-valid/:user-invalid
          SetUserHasEditedTheField();
        }
        DispatchInputAndChangeEventIfNeeded();
      }
      break;
    case CheckableType::kRadio:
      if (canceled) {
        HTMLInputElement* const checked = state.checked_radio_button.Get();
        if (!checked) {
          SetChecked(false);
        } else if (checked->GetCheckableType() == CheckableType::kRadio &&
                   checked->FormOwner() == FormOwner() &&
                   NameOf(*checked) == NameOf(*this)) {
          checked->SetChecked(true);
        }
      } else if (state.checked != Checked()) {
        // https://crbug.com/488305665
        if (event.IsTrusted()) {
          // This is needed in order to match :user-valid/:user-invalid
          SetUserHasEditedTheField();
        }
        DispatchInputAndChangeEventIfNeeded();
      }
      break;
    case CheckableType::kOther:
      return;
  }
  event.SetDefaultHandled();
}

void HTMLInputElement::DispatchInputAndChangeEventIfNeeded() {
  if (!IsConnected()) {
    return;
  }
  // RadioInputType::ShouldSendChangeEventAfterCheckedChanged(): not for a
  // radio button that was unchecked.
  if (GetCheckableType() == CheckableType::kRadio && !Checked()) {
    return;
  }
  const cppgc::Persistent<HTMLInputElement> self(this);
  DispatchInputEvent();
  DispatchChangeEvent();
}

namespace {

constexpr uint32_t kDefaultSize = 20;
constexpr uint32_t kMaxReflectedUnsigned = 0x7fffffff;

}  // namespace

uint32_t HTMLInputElement::Size() const {
  const std::u16string* const value = FindAttribute(u"size");
  const std::optional<uint32_t> size =
      value ? ParseHTMLNonNegativeInteger(*value) : std::nullopt;
  return size && *size && *size <= kMaxReflectedUnsigned ? *size : kDefaultSize;
}

void HTMLInputElement::SetSize(uint32_t size,
                               bindings::ExceptionState& exception_state) {
  if (!size) {
    exception_state.ThrowDOMException(
        "IndexSizeError", "The value provided is 0, which is an invalid size.");
    return;
  }
  SetReflectedUnsignedIntegerAttribute(
      u"size", size > kMaxReflectedUnsigned ? kDefaultSize : size);
}

std::u16string HTMLInputElement::FormAction() const {
  return FormActionOf(*this, u"formaction");
}

void HTMLInputElement::SetFormAction(const std::u16string& action) {
  SetAttributeWithoutValidation(u"formaction", action);
}

std::u16string HTMLInputElement::FormEnctype() const {
  return FormEnctypeOf(*this);
}

void HTMLInputElement::SetFormEnctype(const std::u16string& enctype) {
  SetAttributeWithoutValidation(u"formenctype", enctype);
}

std::u16string HTMLInputElement::FormMethod() const {
  return FormMethodOf(*this);
}

void HTMLInputElement::SetFormMethod(const std::u16string& method) {
  SetAttributeWithoutValidation(u"formmethod", method);
}

std::u16string HTMLInputElement::IDLExposedAutofillValue() const {
  return ExposedAutofillValue(*this, Type() == u"hidden");
}

void HTMLInputElement::SetIDLExposedAutofillValue(const std::u16string& value) {
  SetAttributeWithoutValidation(u"autocomplete", value);
}

uint32_t HTMLInputElement::Width() const {
  return GetInputType().Width();
}

void HTMLInputElement::SetWidth(uint32_t width) {
  SetReflectedUnsignedIntegerAttribute(u"width", width);
}

uint32_t HTMLInputElement::Height() const {
  return GetInputType().Height();
}

void HTMLInputElement::SetHeight(uint32_t height) {
  SetReflectedUnsignedIntegerAttribute(u"height", height);
}

bool HTMLInputElement::TooLong() const {
  return input_type_->TooLong();
}

bool HTMLInputElement::TooShort() const {
  return input_type_->TooShort();
}

bool HTMLInputElement::HasBadInput() const {
  return input_type_->HasBadInput();
}

bool HTMLInputElement::TypeMismatch() const {
  return input_type_->TypeMismatch();
}

// Value() copies the value, which Blink's String shares, so a constraint that
// cannot apply answers before it is read: only a radio button's group, and
// otherwise the required attribute, makes a value missing; only a pattern
// attribute makes one mismatch; and only a steppable type has a range or a
// step.
bool HTMLInputElement::ValueMissing() const {
  if (input_type_->type() != InputType::Type::kRadio &&
      !FindAttribute(u"required")) {
    return false;
  }
  return input_type_->ValueMissing(Value());
}

bool HTMLInputElement::PatternMismatch() const {
  if (!FindAttribute(u"pattern")) {
    return false;
  }
  return input_type_->PatternMismatch(Value());
}

bool HTMLInputElement::RangeUnderflow() const {
  if (!input_type_->IsSteppable()) {
    return false;
  }
  return input_type_->RangeUnderflow(Value());
}

bool HTMLInputElement::RangeOverflow() const {
  if (!input_type_->IsSteppable()) {
    return false;
  }
  return input_type_->RangeOverflow(Value());
}

bool HTMLInputElement::StepMismatch() const {
  if (!input_type_->IsSteppable()) {
    return false;
  }
  return input_type_->StepMismatch(Value());
}

std::u16string HTMLInputElement::ValidationMessage() const {
  if (!WillValidate()) {
    return std::u16string();
  }
  if (CustomError()) {
    return CustomValidationMessage();
  }

  return input_type_->ValidationMessage();
}

bool HTMLInputElement::IsInRange() const {
  return input_type_->IsSteppable() && WillValidate() &&
         input_type_->IsInRange(Value());
}

bool HTMLInputElement::IsOutOfRange() const {
  return input_type_->IsSteppable() && WillValidate() &&
         input_type_->IsOutOfRange(Value());
}

bool HTMLInputElement::RecalcWillValidate() const {
  return input_type_->SupportsValidation() &&
         TextControlElement::RecalcWillValidate();
}

}  // namespace mitto
