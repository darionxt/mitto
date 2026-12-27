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
//
// Copyright (C) 2006, 2008, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Upstream: third_party/blink/renderer/core/html/forms/text_field_input_type.cc
// Upstream: third_party/blink/renderer/core/html/forms/spin_button_element.cc

#include "mitto/dom/text_field_input_type.h"

#include <algorithm>
#include <limits>
#include <utility>

#include "base/check_op.h"
#include "base/strings/string_util.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/css/css_selector.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event.h"
#include "mitto/dom/focus_params.h"
#include "mitto/dom/html_div_element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/keyboard_event.h"
#include "mitto/dom/node.h"
#include "mitto/dom/shadow_element_utils.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/text_control_element.h"
#include "mitto/dom/text_control_inner_elements.h"
#include "mitto/dom/text_event.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/scrollable_area.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/style_text_types.h"
#include "mitto/style/writing_mode_utils.h"
#include "third_party/icu/source/common/unicode/utf16.h"

namespace mitto {

namespace {

bool IsASCIILineBreak(char16_t c) {
  return c == '\r' || c == '\n';
}

// The first `max_length` code units of `string`, or one less rather than half a
// surrogate pair.
std::u16string LimitLength(std::u16string string, size_t max_length) {
  if (string.length() <= max_length) {
    return string;
  }
  if (max_length > 0 && U16_IS_LEAD(string[max_length - 1])) {
    --max_length;
  }
  string.resize(max_length);
  return string;
}

// DataListIndicatorElement: the arrow that offers the options of the field's
// <datalist>. The list that a press of it opens is no part of the document.
HTMLDivElement* CreateDataListIndicator(Document& document) {
  HTMLDivElement* const indicator = HTMLDivElement::Create(document);
  // InitializeInShadowTree().
  indicator->SetShadowPseudoId(u"-webkit-calendar-picker-indicator");
  indicator->SetAttributeWithoutValidation(u"id", kIdPickerIndicator);
  indicator->SetInlineStyleProperties(
      u"display: list-item; list-style: disclosure-open inside; "
      u"counter-increment: list-item 0; block-size: 1em");
  // Do not expose list-item role.
  indicator->SetAttributeWithoutValidation(u"aria-hidden", u"true");
  return indicator;
}

}  // namespace

TextFieldInputType::TextFieldInputType(Type type, HTMLInputElement& element)
    : InputType(type, element) {}

TextFieldInputType::~TextFieldInputType() = default;

InputType::ValueMode TextFieldInputType::GetValueMode() const {
  return ValueMode::kValue;
}

std::u16string TextFieldInputType::SanitizeValue(
    std::u16string_view proposed) const {
  // Blink's LimitLength() to the largest int leaves any string that fits
  // in memory as it is.
  std::u16string value;
  value.reserve(proposed.size());
  for (const char16_t c : proposed) {
    if (!IsASCIILineBreak(c)) {
      value.push_back(c);
    }
  }
  return value;
}

void TextFieldInputType::SetValue(const std::u16string& sanitized_value,
                                  bool value_changed,
                                  TextFieldEventBehavior event_behavior,
                                  TextControlSetValueSelection selection) {
  // We don't use InputType::SetValue. TextFieldInputType dispatches events
  // different way from InputType::SetValue.
  const std::u16string old_value = GetElement().Value();
  if (event_behavior == TextFieldEventBehavior::kDispatchNoEvent) {
    GetElement().SetNonAttributeValue(sanitized_value);
  } else {
    GetElement().SetNonAttributeValueByUserEdit(sanitized_value);
  }

  // Visible value needs update if it differs from sanitized value,
  // if it was set with setValue().
  // event_behavior == kDispatchNoEvent usually means this call is
  // not a user edit.
  if (value_changed ||
      (event_behavior == TextFieldEventBehavior::kDispatchNoEvent &&
       sanitized_value != GetElement().InnerEditorValue())) {
    GetElement().UpdateInnerEditor();
  }
  // The following early-return can't be moved to the beginning of this
  // function. We need to update non-attribute value even if the value is not
  // changed.
  if (!value_changed) {
    return;
  }

  // Handles programmatic value changes by updating OpaqueRanges as a
  // full-value replace. If the skip flag is set (e.g. by setRangeText), this
  // automatic update is skipped since the caller issues its own targeted range
  // update.
  if (!GetElement().ShouldSkipNextSetValueAutoDiff()) {
    GetElement().CommitProgrammaticOpaqueRangeEdit(
        old_value, /*old_sel_start=*/0u,
        /*old_sel_end=*/static_cast<uint32_t>(old_value.length()));
  }

  if (selection == TextControlSetValueSelection::kSetSelectionToEnd) {
    const uint32_t max = static_cast<uint32_t>(VisibleValue().length());
    GetElement().SetSelectionRange(max, max);
  }

  switch (event_behavior) {
    case TextFieldEventBehavior::kDispatchChangeEvent:
      // If the user is still editing this field, dispatch an input event rather
      // than a change event.  The change event will be dispatched when editing
      // finishes.
      if (GetElement().IsFocused()) {
        GetElement().DispatchInputEvent();
      } else {
        GetElement().DispatchFormControlChangeEvent();
      }
      break;
    case TextFieldEventBehavior::kDispatchInputAndChangeEvent:
      GetElement().DispatchInputEvent();
      GetElement().DispatchFormControlChangeEvent();
      break;
    case TextFieldEventBehavior::kDispatchNoEvent:
      break;
  }
}

int32_t TextFieldInputType::MaxLength() const {
  return -1;
}

std::u16string TextFieldInputType::FilterBeforeTextInserted(
    const std::u16string& text) {
  // Make sure that the text to be inserted will not violate the maxLength.

  // We use InnerEditorValue() instead of Value() because they can be
  // mismatched by SanitizeValue() in SubtreeHasChanged() in some cases.
  const uint32_t old_length =
      static_cast<uint32_t>(GetElement().InnerEditorValue().length());
  const uint32_t selection_length = GetElement().LengthToReplace();
  DCHECK_GE(old_length, selection_length);

  // Selected characters will be removed by the next text event.
  const uint32_t base_length = old_length - selection_length;
  const uint32_t max_length = static_cast<uint32_t>(
      MaxLength() < 0 ? std::numeric_limits<int>::max() : MaxLength());
  const uint32_t appendable_length =
      max_length > base_length ? max_length - base_length : 0;

  // Truncate the inserted text to avoid violating the maxLength and other
  // constraints.
  size_t text_length = text.length();
  while (text_length > 0 && IsASCIILineBreak(text[text_length - 1])) {
    --text_length;
  }
  std::u16string result_text = text.substr(0, text_length);
  base::ReplaceSubstringsAfterOffset(&result_text, 0, u"\r\n", u" ");
  std::ranges::replace_if(result_text, IsASCIILineBreak, u' ');

  return LimitLength(std::move(result_text), appendable_length);
}

void TextFieldInputType::SubtreeHasChanged() {
  HTMLInputElement& element = GetElement();
  element.SetValueFromRenderer(SanitizeUserInputValue(
      ConvertFromVisibleValue(element.InnerEditorValue())));
  element.UpdatePlaceholderVisibility();
  element.PseudoStateChanged(CssPseudoType::kValid);
  element.PseudoStateChanged(CssPseudoType::kInvalid);
  element.PseudoStateChanged(CssPseudoType::kUserValid);
  element.PseudoStateChanged(CssPseudoType::kUserInvalid);
  element.PseudoStateChanged(CssPseudoType::kInRange);
  element.PseudoStateChanged(CssPseudoType::kOutOfRange);
  element.CommitOpaqueRangeEdit();
  DidSetValueByUserEdit();
}

void TextFieldInputType::DidSetValueByUserEdit() {}

bool TextFieldInputType::ShouldSubmitImplicitly(const Event& event) const {
  // Blink leaves out the text of a drop too, which a Page has none of yet.
  if (event.IsTextEvent()) {
    const auto& text_event = static_cast<const TextEvent&>(event);
    if (!text_event.IsPaste() && text_event.Data() == u"\n") {
      return true;
    }
  }
  return InputType::ShouldSubmitImplicitly(event);
}

void TextFieldInputType::ForwardEvent(Event& event) {
  // Style and layout may be dirty at this point.
  if (event.Type() != u"blur" || !GetElement().GetLayoutObject()) {
    return;
  }
  const Element* const inner_editor = GetElement().InnerEditorElement();
  LayoutBox* const box =
      inner_editor ? DynamicTo<LayoutBox>(inner_editor->GetLayoutObject())
                   : nullptr;
  if (ScrollableArea* const area = box ? box->GetScrollableArea() : nullptr) {
    area->SetProgrammaticScrollOffset(ScrollOffset(), ScrollBehavior::kInstant);
  }
}

void TextFieldInputType::HandleKeydownEventForSpinButton(KeyboardEvent& event) {
  HTMLInputElement& element = GetElement();
  if (element.IsDisabledOrReadOnly()) {
    return;
  }
  const ComputedStyle* const style = element.GetComputedStyle();
  const PhysicalToLogical<std::u16string_view> key_mapper(
      style ? style->GetWritingDirection()
            : WritingDirectionMode(WritingMode::kHorizontalTb,
                                   TextDirection::kLtr),
      u"ArrowUp", u"ArrowRight", u"ArrowDown", u"ArrowLeft");
  const std::u16string key = event.Key();
  if (key == key_mapper.LineOver()) {
    StepUpFromLayoutObject(1);
  } else if (key == key_mapper.LineUnder() && !event.AltKey()) {
    StepUpFromLayoutObject(-1);
  } else {
    return;
  }
  element.DispatchFormControlChangeEvent();
  event.SetDefaultHandled();
}

void TextFieldInputType::CreateShadowSubtree(ShadowRoot& root) {
  const bool should_have_spin_button = IsSteppable();
  const bool should_have_data_list_indicator =
      GetElement().HasValidDataListOptions();
  TextControlInnerEditorElement& inner_editor =
      GetElement().CreateInnerEditorElement();
  if (!should_have_spin_button && !should_have_data_list_indicator &&
      !NeedsContainer()) {
    root.ParserAppendChild(&inner_editor);
    return;
  }

  Document& document = GetElement().GetDocument();
  HTMLDivElement* const container = HTMLDivElement::Create(document);
  container->SetInlineStyleProperties(u"unicode-bidi: normal");
  container->SetAttributeWithoutValidation(u"id", kIdTextFieldContainer);
  container->SetShadowPseudoId(u"-webkit-textfield-decoration-container");
  root.ParserAppendChild(container);

  EditingViewPortElement* const editing_view_port =
      EditingViewPortElement::Create(document);
  editing_view_port->ParserAppendChild(&inner_editor);
  container->ParserAppendChild(editing_view_port);

  if (should_have_data_list_indicator) {
    container->ParserAppendChild(CreateDataListIndicator(document));
  }
  // Because of a special handling for a spin button in
  // LayoutTextControlSingleLine, we need to put it to the last position.
  if (should_have_spin_button) {
    // SpinButtonElement. What presses of it do comes with input (roadmap, M9).
    HTMLDivElement* const spin_button = HTMLDivElement::Create(document);
    spin_button->SetShadowPseudoId(u"-webkit-inner-spin-button");
    spin_button->SetAttributeWithoutValidation(u"id", kIdSpinButton);
    container->ParserAppendChild(spin_button);
  }

  // See ListAttributeTargetChanged() too.
}

void TextFieldInputType::ListAttributeTargetChanged() {
  // HasCreatedShadowSubtree().
  Element* const inner_editor = GetElement().InnerEditorElement();
  if (!inner_editor) {
    return;
  }
  ShadowRoot& root = *GetElement().UserAgentShadowRoot();
  Element* const picker = root.GetElementById(kIdPickerIndicator);
  const bool did_have_picker_indicator = picker != nullptr;
  const bool will_have_picker_indicator =
      GetElement().HasValidDataListOptions();
  if (did_have_picker_indicator == will_have_picker_indicator) {
    return;
  }
  if (!will_have_picker_indicator) {
    picker->ParentNode()->ParserRemoveChild(*picker);
    return;
  }

  Document& document = GetElement().GetDocument();
  if (Element* const container = root.GetElementById(kIdTextFieldContainer)) {
    HTMLDivElement* const data_list = CreateDataListIndicator(document);
    if (Element* const spin_button = root.GetElementById(kIdSpinButton)) {
      container->ParserInsertBefore(data_list, *spin_button);
    } else {
      container->ParserAppendChild(data_list);
    }
    return;
  }

  // The following code is similar to CreateShadowSubtree(), but they are
  // different.
  HTMLDivElement* const rp_container = HTMLDivElement::Create(document);
  rp_container->SetAttributeWithoutValidation(u"id", kIdTextFieldContainer);
  rp_container->SetShadowPseudoId(u"-webkit-textfield-decoration-container");
  Node& parent = *inner_editor->ParentNode();
  parent.ParserInsertBefore(rp_container, *inner_editor);
  parent.ParserRemoveChild(*inner_editor);
  EditingViewPortElement* const editing_view_port =
      EditingViewPortElement::Create(document);
  editing_view_port->ParserAppendChild(inner_editor);
  rp_container->ParserAppendChild(editing_view_port);
  rp_container->ParserAppendChild(CreateDataListIndicator(document));
  if (document.FocusedElement() == &GetElement()) {
    GetElement().UpdateSelectionOnFocus(SelectionBehaviorOnFocus::kRestore,
                                        bindings::FocusOptions());
  }
}

bool TextFieldInputType::NeedsContainer() const {
  return false;
}

bool TextFieldInputType::SupportsReadOnly() const {
  return true;
}

bool TextFieldInputType::ValueMissing(std::u16string_view value) const {
  // For text-mode input elements, the value is missing only if it is mutable.
  // https://html.spec.whatwg.org/multipage/input.html#the-required-attribute
  return GetElement().FindAttribute(u"required") && value.empty() &&
         GetElement().IsMutable();
}

}  // namespace mitto
