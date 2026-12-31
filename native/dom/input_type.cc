// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
// Copyright (C) 2007 Samuel Weinig (sam@webkit.org)
// Copyright (C) 2009, 2010, 2011, 2012 Google Inc. All rights reserved.
// Copyright (C) 2012 Samsung Electronics. All rights reserved.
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
// Copyright (C) 2010, 2012 Google Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/html/forms/input_type.cc
// Upstream: third_party/blink/renderer/core/html/forms/input_type_view.cc
// Upstream: third_party/blink/renderer/core/html/forms/keyboard_clickable_input_type_view.cc

#include "mitto/dom/input_type.h"

#include <array>
#include <cmath>
#include <limits>
#include <utility>

#include "base/check_op.h"
#include "base/notreached.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/string_util.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/base_button_input_type.h"
#include "mitto/dom/base_checkable_input_type.h"
#include "mitto/dom/base_temporal_input_type.h"
#include "mitto/dom/button_input_type.h"
#include "mitto/dom/checkbox_input_type.h"
#include "mitto/dom/color_input_type.h"
#include "mitto/dom/date_input_type.h"
#include "mitto/dom/date_time_local_input_type.h"
#include "mitto/dom/document.h"
#include "mitto/dom/editing_commands_utilities.h"
#include "mitto/dom/email_input_type.h"
#include "mitto/dom/event_queue_scope.h"
#include "mitto/dom/file_input_type.h"
#include "mitto/dom/form_data.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/hidden_input_type.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/image_input_type.h"
#include "mitto/dom/input_event.h"
#include "mitto/dom/json_values.h"
#include "mitto/dom/keyboard_event.h"
#include "mitto/dom/month_input_type.h"
#include "mitto/dom/number_input_type.h"
#include "mitto/dom/password_input_type.h"
#include "mitto/dom/platform_locale.h"
#include "mitto/dom/radio_input_type.h"
#include "mitto/dom/range_input_type.h"
#include "mitto/dom/reset_input_type.h"
#include "mitto/dom/search_input_type.h"
#include "mitto/dom/submit_input_type.h"
#include "mitto/dom/telephone_input_type.h"
#include "mitto/dom/text_control_element.h"
#include "mitto/dom/text_input_type.h"
#include "mitto/dom/time_input_type.h"
#include "mitto/dom/url_input_type.h"
#include "mitto/dom/week_input_type.h"
#include "mitto/dom/window.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// input_type_names.json5's names, but "datetime", which names no type, in
// the order of InputType::Type.
constexpr std::array<std::pair<std::u16string_view, InputType::Type>, 22>
    kTypeNames = {{
        {u"button", InputType::Type::kButton},
        {u"checkbox", InputType::Type::kCheckbox},
        {u"color", InputType::Type::kColor},
        {u"date", InputType::Type::kDate},
        {u"datetime-local", InputType::Type::kDateTimeLocal},
        {u"email", InputType::Type::kEmail},
        {u"file", InputType::Type::kFile},
        {u"hidden", InputType::Type::kHidden},
        {u"image", InputType::Type::kImage},
        {u"month", InputType::Type::kMonth},
        {u"number", InputType::Type::kNumber},
        {u"password", InputType::Type::kPassword},
        {u"radio", InputType::Type::kRadio},
        {u"range", InputType::Type::kRange},
        {u"reset", InputType::Type::kReset},
        {u"search", InputType::Type::kSearch},
        {u"submit", InputType::Type::kSubmit},
        {u"tel", InputType::Type::kTelephone},
        {u"text", InputType::Type::kText},
        {u"time", InputType::Type::kTime},
        {u"url", InputType::Type::kURL},
        {u"week", InputType::Type::kWeek},
    }};

// Whether the Page's features have `feature`, as RuntimeEnabledFeatures says,
// which a stable feature is where an isolate has no PerIsolateData.
bool FeatureEnabled(bindings::RuntimeFeature feature) {
  v8::Isolate* const isolate = v8::Isolate::TryGetCurrent();
  const bindings::RuntimeFeatureSet* const features =
      isolate ? bindings::PerIsolateData::FeaturesOf(isolate) : nullptr;
  return !features || features->IsEnabled(feature);
}

}  // namespace

// static
InputType* InputType::Create(HTMLInputElement& element,
                             std::u16string_view type_name) {
  // Blink's INPUT_TYPES list, by the normalized name.
  Type type = Type::kText;
  for (const auto& [name, named_type] : kTypeNames) {
    if (name == type_name) {
      type = named_type;
      break;
    }
  }
  switch (type) {
    case Type::kButton:
      return bindings::MakeGarbageCollected<ButtonInputType>(element);
    case Type::kCheckbox:
      return bindings::MakeGarbageCollected<CheckboxInputType>(element);
    case Type::kColor:
      return bindings::MakeGarbageCollected<ColorInputType>(element);
    case Type::kDate:
      return bindings::MakeGarbageCollected<DateInputType>(element);
    case Type::kDateTimeLocal:
      return bindings::MakeGarbageCollected<DateTimeLocalInputType>(element);
    case Type::kMonth:
      return bindings::MakeGarbageCollected<MonthInputType>(element);
    case Type::kTime:
      return bindings::MakeGarbageCollected<TimeInputType>(element);
    case Type::kWeek:
      return bindings::MakeGarbageCollected<WeekInputType>(element);
    case Type::kEmail:
      return bindings::MakeGarbageCollected<EmailInputType>(element);
    case Type::kFile:
      return bindings::MakeGarbageCollected<FileInputType>(element);
    case Type::kHidden:
      return bindings::MakeGarbageCollected<HiddenInputType>(element);
    case Type::kImage:
      return bindings::MakeGarbageCollected<ImageInputType>(element);
    case Type::kNumber:
      return bindings::MakeGarbageCollected<NumberInputType>(element);
    case Type::kPassword:
      return bindings::MakeGarbageCollected<PasswordInputType>(element);
    case Type::kRadio:
      return bindings::MakeGarbageCollected<RadioInputType>(element);
    case Type::kRange:
      return bindings::MakeGarbageCollected<RangeInputType>(element);
    case Type::kReset:
      return bindings::MakeGarbageCollected<ResetInputType>(element);
    case Type::kSearch:
      return bindings::MakeGarbageCollected<SearchInputType>(element);
    case Type::kSubmit:
      return bindings::MakeGarbageCollected<SubmitInputType>(element);
    case Type::kTelephone:
      return bindings::MakeGarbageCollected<TelephoneInputType>(element);
    case Type::kText:
      return bindings::MakeGarbageCollected<TextInputType>(element);
    case Type::kURL:
      return bindings::MakeGarbageCollected<URLInputType>(element);
  }
  NOTREACHED();
}

// static
std::u16string_view InputType::NormalizeTypeName(const std::u16string* value) {
  if (!value || value->empty()) {
    return u"text";
  }
  const std::u16string lower = base::ToLowerASCII(*value);
  for (const auto& [name, type] : kTypeNames) {
    if (name == lower) {
      return name;
    }
  }
  return u"text";
}

InputType::InputType(Type type, HTMLInputElement& element)
    : type_(type), element_(&element) {}

InputType::~InputType() = default;

void InputType::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(element_);
}

std::u16string_view InputType::FormControlTypeAsString() const {
  return kTypeNames[static_cast<size_t>(type_)].first;
}

bool InputType::IsFormDataAppendable() const {
  // There is no form data unless there's a name for non-image types.
  const std::u16string* const name = GetElement().FindAttribute(u"name");
  return name && !name->empty();
}

void InputType::AppendToFormData(FormData& form_data) const {
  const HTMLInputElement& element = GetElement();
  const std::u16string* const name = element.FindAttribute(u"name");
  if (type_ != Type::kSubmit) {
    form_data.AppendFromElement(name ? *name : std::u16string(),
                                element.Value());
  }
  if (IsAutoDirectionalityFormAssociated()) {
    if (const std::u16string* const dirname =
            element.FindAttribute(u"dirname")) {
      form_data.AppendFromElement(*dirname, element.DirectionForFormData());
    }
  }
}

bool InputType::CanBeSuccessfulSubmitButton() const {
  return false;
}

void InputType::HandleDOMActivateEvent(Event& event) {}

void InputType::HandleKeydownEvent(KeyboardEvent& event) {
  if (IsKeyboardClickable() && event.Key() == u" ") {
    GetElement().SetActive(true);
    // No SetDefaultHandled(), because IE dispatches a keypress in this case
    // and the caller will only dispatch a keypress if we don't call
    // SetDefaultHandled().
  }
}

void InputType::HandleKeypressEvent(KeyboardEvent& event) {
  if (!IsKeyboardClickable()) {
    return;
  }
  if (event.Key() == u"Enter") {
    GetElement().DispatchSimulatedClick(event);
    event.SetDefaultHandled();
  } else if (event.Key() == u" ") {
    // Prevent scrolling down the page.
    event.SetDefaultHandled();
  }
}

void InputType::HandleKeyupEvent(KeyboardEvent& event) {
  // Simulate mouse click for spacebar for button types.
  if (IsKeyboardClickable() && event.Key() == u" ") {
    DispatchSimulatedClickIfActive(event);
  }
}

void InputType::DispatchSearchEvent() {}

void InputType::DispatchSimulatedClickIfActive(KeyboardEvent& event) {
  if (GetElement().IsActive()) {
    GetElement().DispatchSimulatedClick(event);
  }
  event.SetDefaultHandled();
}

bool InputType::ShouldSubmitImplicitly(const Event& event) const {
  return event.Type() == u"keypress" && event.IsKeyboardEvent() &&
         static_cast<const KeyboardEvent&>(event).CharCode() == '\r';
}

bool InputType::SupportsPopoverTriggering() const {
  return false;
}

bool InputType::IsInteractiveContent() const {
  return true;
}

std::optional<std::u16string> InputType::ResultForDialogSubmit() const {
  const std::u16string* const value = GetElement().FindAttribute(u"value");
  return value ? std::optional<std::u16string>(*value) : std::nullopt;
}

bool InputType::IsAutoDirectionalityFormAssociated() const {
  return false;
}

std::u16string InputType::SanitizeValue(std::u16string_view proposed) const {
  return std::u16string(proposed);
}

void InputType::WarnIfValueIsInvalid(std::u16string_view value) const {}

void InputType::WarnIfValueIsInvalidAndElementIsVisible(
    std::u16string_view value) const {
  // Blink: "Don't warn if the value is set in Modernizr." It warns only once
  // the element has a computed style that is not visibility: hidden, which
  // each of Chrome's frames gives it, and a Page only what asks for a style.
}

void InputType::AddWarningToConsole(std::string_view format,
                                    std::u16string_view value) const {
  // Document::AddConsoleMessage(): nothing for a document without a window,
  // as a template's contents, DOMParser's and createHTMLDocument()'s have,
  // and LocalDOMWindow::AddConsoleMessageImpl(): nothing for a window whose
  // frame was removed.
  Window* const window = GetElement().GetDocument().DefaultView();
  if (!window || window->LostFrame()) {
    return;
  }
  const size_t placeholder = format.find("{}");
  DCHECK_NE(placeholder, std::string_view::npos);
  std::string text(format.substr(0, placeholder));
  text += QuoteString(value);
  text += format.substr(placeholder + 2);
  window->AddConsoleMessage(ConsoleLevel::kWarning, std::move(text));
}

bool InputType::ConsumeActivationForChooser(std::string message) const {
  Document& document = GetElement().GetDocument();
  Frame* const frame = document.GetFrame();
  if (frame && frame->HasTransientUserActivation()) {
    frame->ConsumeTransientUserActivation();
    return true;
  }
  if (Window* const window = document.DefaultView();
      window && !window->LostFrame()) {
    window->AddConsoleMessage(ConsoleLevel::kWarning, std::move(message));
  }
  return false;
}

std::u16string InputType::ValueInFilenameValueMode() const {
  NOTREACHED();
}

bool InputType::CanSetValue(std::u16string_view) {
  return true;
}

void InputType::SetValue(const std::u16string& sanitized_value,
                         bool value_changed,
                         TextFieldEventBehavior event_behavior,
                         TextControlSetValueSelection) {
  // This SetValue() implementation is used only for ValueMode::kValue except
  // TextFieldInputType. That is to say, type=color, type=range, and temporal
  // input types.
  DCHECK_EQ(GetValueMode(), ValueMode::kValue);
  if (event_behavior == TextFieldEventBehavior::kDispatchNoEvent) {
    GetElement().SetNonAttributeValue(sanitized_value);
  } else {
    GetElement().SetNonAttributeValueByUserEdit(sanitized_value);
  }
  if (!value_changed) {
    return;
  }
  // DidSetValue().
  GetElement().UpdateView();
  switch (event_behavior) {
    case TextFieldEventBehavior::kDispatchChangeEvent:
      GetElement().DispatchFormControlChangeEvent();
      break;
    case TextFieldEventBehavior::kDispatchInputAndChangeEvent:
      GetElement().DispatchInputEvent();
      GetElement().DispatchFormControlChangeEvent();
      break;
    case TextFieldEventBehavior::kDispatchNoEvent:
      break;
  }
}

std::u16string InputType::VisibleValue() const {
  return GetElement().Value();
}

bool InputType::NeedsShadowSubtree() const {
  return true;
}

void InputType::CreateShadowSubtreeIfNeeded() {
  if (has_created_shadow_subtree_ || !NeedsShadowSubtree()) {
    return;
  }
  has_created_shadow_subtree_ = true;
  CreateShadowSubtree(GetElement().EnsureUserAgentShadowRoot());
  GetElement().UpdateView();
}

std::optional<std::u16string> InputType::DefaultLabel() const {
  return std::nullopt;
}

std::u16string InputType::ConvertFromVisibleValue(
    std::u16string_view visible) const {
  return std::u16string(visible);
}

std::u16string InputType::SanitizeUserInputValue(
    std::u16string_view proposed) const {
  return SanitizeValue(proposed);
}

std::u16string InputType::FilterBeforeTextInserted(const std::u16string& text) {
  return text;
}

void InputType::SubtreeHasChanged() {
  NOTREACHED();
}

void InputType::CreateShadowSubtree(ShadowRoot& root) {}

void InputType::UpdateView() {}

HTMLInputElement* InputType::UploadButton() const {
  return nullptr;
}

void InputType::AdjustStyle(ComputedStyleBuilder& builder) const {}

void InputType::ValueAttributeChanged() {}

void InputType::DisabledAttributeChanged() {}

InputType::SizeWithDecoration InputType::GetSizeWithDecoration() const {
  return {.size = base::checked_cast<int>(GetElement().Size()),
          .includes_decoration = false};
}

bool InputType::SupportsPlaceholder() const {
  return false;
}

bool InputType::SupportsReadOnly() const {
  return false;
}

bool InputType::SupportsSelectionAPI() const {
  return false;
}

bool InputType::ShouldRespectListAttribute() const {
  // InputType's and its overrides: TextFieldInputType's but
  // PasswordInputType's, BaseTemporalInputType's, RangeInputType's and
  // ColorInputType's.
  if (IsPasswordInputType()) {
    return false;
  }
  return IsTextFieldInputType() || IsBaseTemporalInputType() ||
         IsRangeInputType() || IsColorInputType();
}

bool InputType::IsCheckable() const {
  return false;
}

bool InputType::IsSteppable() const {
  switch (type_) {
    case Type::kDate:
    case Type::kDateTimeLocal:
    case Type::kMonth:
    case Type::kTime:
    case Type::kWeek:
    case Type::kNumber:
    case Type::kRange:
      return true;
    case Type::kButton:
    case Type::kCheckbox:
    case Type::kColor:
    case Type::kEmail:
    case Type::kFile:
    case Type::kHidden:
    case Type::kImage:
    case Type::kPassword:
    case Type::kRadio:
    case Type::kReset:
    case Type::kSearch:
    case Type::kSubmit:
    case Type::kTelephone:
    case Type::kText:
    case Type::kURL:
      return false;
  }
  NOTREACHED();
}

void InputType::SanitizeValueInResponseToMinOrMaxAttributeChange() {}

void InputType::MinOrMaxAttributeChanged() {}

void InputType::StepAttributeChanged() {}

void InputType::MultipleAttributeChanged() {}

void InputType::ListAttributeTargetChanged() {}

void InputType::SrcAttributeChanged() {}

void InputType::AltAttributeChanged() {}

void InputType::OnAttach() {}

void InputType::EnsureFallbackContent() {}

void InputType::EnsurePrimaryContent() {}

uint32_t InputType::Width() const {
  return 0;
}

uint32_t InputType::Height() const {
  return 0;
}

FileList* InputType::Files() {
  return nullptr;
}

bool InputType::SetFiles(FileList*) {
  return false;
}

void InputType::CopyNonAttributeProperties(const HTMLInputElement&) {}

StepRange InputType::CreateStepRange(AnyStepHandling) const {
  NOTREACHED();
}

Decimal InputType::ParseToNumber(std::u16string_view, const Decimal&) const {
  NOTREACHED();
}

std::u16string InputType::Serialize(const Decimal&) const {
  NOTREACHED();
}

double InputType::ValueAsDate() const {
  // DateComponents::InvalidMilliseconds().
  return std::numeric_limits<double>::quiet_NaN();
}

void InputType::SetValueAsDate(
    const std::optional<base::Time>&,
    bindings::ExceptionState& exception_state) const {
  exception_state.ThrowDOMException(
      "InvalidStateError", "This input element does not support Date values.");
}

double InputType::ValueAsDouble() const {
  return std::numeric_limits<double>::quiet_NaN();
}

void InputType::SetValueAsDouble(
    double double_value,
    bindings::ExceptionState& exception_state) const {
  exception_state.ThrowDOMException(
      "InvalidStateError",
      "This input element does not support Number values.");
}

void InputType::SetValueAsDecimal(const Decimal& new_value,
                                  TextFieldEventBehavior event_behavior) const {
  GetElement().SetValue(Serialize(new_value), event_behavior);
}

Decimal InputType::ParseToNumberOrNaN(std::u16string_view value) const {
  return ParseToNumber(value, Decimal::Nan());
}

bool InputType::SupportsValidation() const {
  return true;
}

bool InputType::SupportsRequired() const {
  // Almost all validatable types support @required.
  return SupportsValidation();
}

bool InputType::TypeMismatchFor(std::u16string_view) const {
  return false;
}

bool InputType::TypeMismatch() const {
  return false;
}

bool InputType::ValueMissing(std::u16string_view) const {
  return false;
}

bool InputType::PatternMismatch(std::u16string_view) const {
  return false;
}

bool InputType::RangeUnderflow(std::u16string_view value) const {
  if (!IsSteppable()) {
    return false;
  }

  const Decimal numeric_value = ParseToNumberOrNaN(value);
  if (!numeric_value.IsFinite()) {
    return false;
  }

  const StepRange step_range = CreateStepRange(kRejectAny);
  if (step_range.HasReversedRange()) {
    // With a reversed range, any value outside of the midnight-crossing valid
    // range is considered underflow and overflow.
    return numeric_value > step_range.Maximum() &&
           numeric_value < step_range.Minimum();
  }
  return numeric_value < step_range.Minimum();
}

bool InputType::RangeOverflow(std::u16string_view value) const {
  if (!IsSteppable()) {
    return false;
  }

  const Decimal numeric_value = ParseToNumberOrNaN(value);
  if (!numeric_value.IsFinite()) {
    return false;
  }

  const StepRange step_range = CreateStepRange(kRejectAny);
  if (step_range.HasReversedRange()) {
    // With a reversed range, any value outside of the midnight-crossing valid
    // range is considered underflow and overflow.
    return numeric_value > step_range.Maximum() &&
           numeric_value < step_range.Minimum();
  }
  return numeric_value > step_range.Maximum();
}

bool InputType::IsInRange(std::u16string_view value) const {
  if (!IsSteppable()) {
    return false;
  }

  // This function should return true if both of validity.rangeUnderflow and
  // validity.rangeOverflow are false.
  // If the INPUT has no value, they are false.
  const Decimal numeric_value = ParseToNumberOrNaN(value);
  if (!numeric_value.IsFinite()) {
    return true;
  }

  const StepRange step_range(CreateStepRange(kRejectAny));
  if (FeatureEnabled(
          bindings::RuntimeFeature::kCSSInRangeOutOfRangeReversedRanges) &&
      step_range.HasReversedRange()) {
    // With a reversed range, any value outside of the midnight-crossing valid
    // range is considered underflow and overflow.
    return numeric_value >= step_range.Minimum() ||
           numeric_value <= step_range.Maximum();
  }
  return step_range.HasRangeLimitations() &&
         numeric_value >= step_range.Minimum() &&
         numeric_value <= step_range.Maximum();
}

bool InputType::IsOutOfRange(std::u16string_view value) const {
  if (!IsSteppable()) {
    return false;
  }

  // This function should return true if either validity.rangeUnderflow or
  // validity.rangeOverflow are true.
  // If the INPUT has no value, they are false.
  const Decimal numeric_value = ParseToNumberOrNaN(value);
  if (!numeric_value.IsFinite()) {
    return false;
  }

  const StepRange step_range(CreateStepRange(kRejectAny));
  if (FeatureEnabled(
          bindings::RuntimeFeature::kCSSInRangeOutOfRangeReversedRanges) &&
      step_range.HasReversedRange()) {
    // With a reversed range, any value outside of the midnight-crossing valid
    // range is considered underflow and overflow.
    return numeric_value > step_range.Maximum() &&
           numeric_value < step_range.Minimum();
  }
  return step_range.HasRangeLimitations() &&
         (numeric_value < step_range.Minimum() ||
          numeric_value > step_range.Maximum());
}

bool InputType::StepMismatch(std::u16string_view value) const {
  if (!IsSteppable()) {
    return false;
  }

  const Decimal numeric_value = ParseToNumberOrNaN(value);
  if (!numeric_value.IsFinite()) {
    return false;
  }

  return CreateStepRange(kRejectAny).StepMismatch(numeric_value);
}

bool InputType::TooLong() const {
  return false;
}

bool InputType::TooShort() const {
  return false;
}

bool InputType::HasBadInput() const {
  return false;
}

std::u16string InputType::BadInputText() const {
  NOTREACHED();
}

std::u16string InputType::ValueNotEqualText(const Decimal&) const {
  NOTREACHED();
}

std::u16string InputType::RangeOverflowText(const Decimal&) const {
  NOTREACHED();
}

std::u16string InputType::RangeUnderflowText(const Decimal&) const {
  NOTREACHED();
}

std::u16string InputType::ReversedRangeOutOfRangeText(const Decimal&,
                                                      const Decimal&) const {
  NOTREACHED();
}

std::u16string InputType::RangeInvalidText(const Decimal&,
                                           const Decimal&) const {
  NOTREACHED();
}

std::u16string InputType::TypeMismatchText() const {
  return Locale::DefaultLocale().QueryString(Locale::StringId::kTypeMismatch);
}

std::u16string InputType::ValueMissingText() const {
  return Locale::DefaultLocale().QueryString(Locale::StringId::kValueMissing);
}

std::u16string InputType::LocalizeValue(std::u16string_view proposed) const {
  return std::u16string(proposed);
}

std::u16string InputType::ValidationMessage() const {
  const std::u16string value = GetElement().Value();
  Locale& locale = Locale::DefaultLocale();

  // The order of the following checks is meaningful. e.g. We'd like to show
  // the badInput message even if the control has other validation errors.
  if (HasBadInput()) {
    return BadInputText();
  }

  if (ValueMissing(value)) {
    return ValueMissingText();
  }

  if (TypeMismatch()) {
    return TypeMismatchText();
  }

  if (PatternMismatch(value)) {
    // https://html.spec.whatwg.org/C/#attr-input-pattern
    return locale.QueryString(Locale::StringId::kPatternMismatch);
  }

  if (TooLong()) {
    return locale.ValidationMessageTooLongText(value.length(),
                                               GetElement().MaxLength());
  }

  if (TooShort()) {
    return locale.ValidationMessageTooShortText(value.length(),
                                                GetElement().MinLength());
  }

  if (!IsSteppable()) {
    return std::u16string();
  }

  const Decimal numeric_value = ParseToNumberOrNaN(value);
  if (!numeric_value.IsFinite()) {
    return std::u16string();
  }

  const StepRange step_range(CreateStepRange(kRejectAny));

  if (step_range.Minimum() > step_range.Maximum() &&
      !step_range.HasReversedRange()) {
    return RangeInvalidText(step_range.Minimum(), step_range.Maximum());
  }

  if (step_range.HasReversedRange() && numeric_value < step_range.Minimum() &&
      numeric_value > step_range.Maximum()) {
    return ReversedRangeOutOfRangeText(step_range.Minimum(),
                                       step_range.Maximum());
  }

  if (numeric_value != step_range.Minimum() &&
      step_range.Minimum() == step_range.Maximum()) {
    return ValueNotEqualText(step_range.Minimum());
  }

  if (numeric_value < step_range.Minimum()) {
    return RangeUnderflowText(step_range.Minimum());
  }

  if (numeric_value > step_range.Maximum()) {
    return RangeOverflowText(step_range.Maximum());
  }

  if (step_range.StepMismatch(numeric_value)) {
    DCHECK(step_range.HasStep());
    const Decimal candidate1 = step_range.ClampValue(numeric_value);
    const std::u16string localized_candidate1 =
        LocalizeValue(Serialize(candidate1));
    const Decimal candidate2 = candidate1 < numeric_value
                                   ? candidate1 + step_range.Step()
                                   : candidate1 - step_range.Step();
    if (!candidate2.IsFinite() || candidate2 < step_range.Minimum() ||
        candidate2 > step_range.Maximum()) {
      return locale.QueryString(Locale::StringId::kStepMismatchCloseToLimit,
                                localized_candidate1);
    }
    const std::u16string localized_candidate2 =
        LocalizeValue(Serialize(candidate2));
    if (candidate1 < candidate2) {
      return locale.QueryString(Locale::StringId::kStepMismatch,
                                localized_candidate1, localized_candidate2);
    }
    return locale.QueryString(Locale::StringId::kStepMismatch,
                              localized_candidate2, localized_candidate1);
  }

  return std::u16string();
}

void InputType::ApplyStep(const Decimal& current,
                          bool current_was_invalid,
                          double count,
                          AnyStepHandling any_step_handling,
                          TextFieldEventBehavior event_behavior,
                          bindings::ExceptionState& exception_state) {
  // https://html.spec.whatwg.org/C/#dom-input-stepup

  StepRange step_range(CreateStepRange(any_step_handling));

  // 2. If the element has no allowed value step, then throw an
  // InvalidStateError exception, and abort these steps.
  if (!step_range.HasStep()) {
    exception_state.ThrowDOMException(
        "InvalidStateError",
        "This form element does not have an allowed value step.");
    return;
  }

  // 3. If the element has a minimum and a maximum and the minimum is greater
  // than the maximum, then abort these steps.
  if (step_range.Minimum() > step_range.Maximum()) {
    return;
  }

  // 4. If the element has a minimum and a maximum and there is no value
  // greater than or equal to the element's minimum and less than or equal to
  // the element's maximum that, when subtracted from the step base, is an
  // integral multiple of the allowed value step, then abort these steps.
  Decimal aligned_maximum = step_range.StepSnappedMaximum();
  if (!aligned_maximum.IsFinite()) {
    return;
  }

  Decimal base = step_range.StepBase();
  Decimal step = step_range.Step();
  const EventQueueScope scope;
  Decimal new_value = current;
  const std::u16string* const step_attribute =
      GetElement().FindAttribute(u"step");
  const bool step_is_any = step_attribute && base::EqualsCaseInsensitiveASCII(
                                                 *step_attribute, u"any");
  if (!step_is_any && step_range.StepMismatch(current)) {
    // Snap-to-step / clamping steps
    // If the current value is not matched to step value:
    // - The value should be the larger matched value nearest to 0 if count > 0
    //   e.g. <input type=number value=3 min=-100 step=3> -> 5
    // - The value should be the smaller matched value nearest to 0 if count < 0
    //   e.g. <input type=number value=3 min=-100 step=3> -> 2
    //

    DCHECK(!step.IsZero());
    if (count < 0) {
      new_value = base + ((new_value - base) / step).Floor() * step;
      ++count;
    } else if (count > 0) {
      new_value = base + ((new_value - base) / step).Ceil() * step;
      --count;
    }
  }
  new_value = new_value + step_range.Step() * Decimal::FromDouble(count);

  if (!step_is_any) {
    new_value = step_range.AlignValueForStep(current, new_value);
  }

  // 8. If the element has a minimum, and value is less than that minimum,
  // then set value to the smallest value that, when subtracted from the step
  // base, is an integral multiple of the allowed value step, and that is more
  // than or equal to minimum.
  if (new_value < step_range.Minimum()) {
    const Decimal aligned_minimum =
        base + ((step_range.Minimum() - base) / step).Ceil() * step;
    DCHECK(aligned_minimum >= step_range.Minimum());
    new_value = aligned_minimum;
  }

  // 9. If the element has a maximum, and value is greater than that maximum,
  // then set value to the largest value that, when subtracted from the step
  // base, is an integral multiple of the allowed value step, and that is less
  // than or equal to maximum.
  if (new_value > step_range.Maximum()) {
    new_value = aligned_maximum;
  }

  // 10. If either the method invoked was the stepDown() method and value is
  // greater than valueBeforeStepping, or the method invoked was the stepUp()
  // method and value is less than valueBeforeStepping, then return.
  DCHECK(!current_was_invalid || current == Decimal(0));
  if (!current_was_invalid && ((count < 0 && current < new_value) ||
                               (count > 0 && current > new_value))) {
    return;
  }

  // 11. Let value as string be the result of running the algorithm to convert
  // a number to a string, as defined for the input element's type attribute's
  // current state, on value.
  // 12. Set the value of the element to value as string.
  if (event_behavior == TextFieldEventBehavior::kDispatchChangeEvent) {
    Node* const target = EventTargetNodeForDocument(GetElement().GetDocument());
    if (target && !DispatchBeforeInput(*target, InputEvent::Kind::kInsertText,
                                       new_value.ToString(),
                                       /*target_range=*/nullptr)) {
      return;
    }
  }
  SetValueAsDecimal(new_value, event_behavior);
}

bool InputType::GetAllowedValueStep(Decimal* step) const {
  StepRange step_range(CreateStepRange(kRejectAny));
  *step = step_range.Step();
  return step_range.HasStep();
}

void InputType::StepUp(double n, bindings::ExceptionState& exception_state) {
  // https://html.spec.whatwg.org/C/#dom-input-stepup

  // 1. If the stepDown() and stepUp() methods do not apply, as defined for the
  // input element's type attribute's current state, then throw an
  // "InvalidStateError" DOMException.
  if (!IsSteppable()) {
    exception_state.ThrowDOMException("InvalidStateError",
                                      "This form element is not steppable.");
    return;
  }

  // 5. If applying the algorithm to convert a string to a number to the string
  // given by the element's value does not result in an error, then let value be
  // the result of that algorithm. Otherwise, let value be zero.
  Decimal current = ParseToNumberOrNaN(GetElement().Value());
  bool current_was_invalid = current.IsNaN();
  if (current_was_invalid) {
    current = 0;
  }
  ApplyStep(current, current_was_invalid, n, kRejectAny,
            TextFieldEventBehavior::kDispatchNoEvent, exception_state);
}

void InputType::StepUpFromLayoutObject(int n) {
  // The only difference from stepUp()/stepDown() is the extra treatment
  // of the current value before applying the step:
  //
  // If the current value is not a number, including empty, the current value is
  // assumed as 0.
  //   * If 0 is in-range, and matches to step value
  //     - The value should be the +step if n > 0
  //     - The value should be the -step if n < 0
  //     If -step or +step is out of range, new value should be 0.
  //   * If 0 is smaller than the minimum value
  //     - The value should be the minimum value for any n
  //   * If 0 is larger than the maximum value
  //     - The value should be the maximum value for any n
  //   * If 0 is in-range, but not matched to step value
  //     - The value should be the larger matched value nearest to 0 if n > 0
  //       e.g. <input type=number min=-100 step=3> -> 2
  //     - The value should be the smaller matched value nearest to 0 if n < 0
  //       e.g. <input type=number min=-100 step=3> -> -1
  // If the current value is smaller than the minimum value:
  //  - The value should be the minimum value if n > 0
  //  - Nothing should happen if n < 0
  // If the current value is larger than the maximum value:
  //  - The value should be the maximum value if n < 0
  //  - Nothing should happen if n > 0
  DCHECK(IsSteppable());
  DCHECK(n);
  const StepRange step_range(CreateStepRange(kAnyIsDefaultStep));
  if (!step_range.HasStep()) {
    return;
  }

  const EventQueueScope scope;
  const Decimal step = step_range.Step();
  // A step is more than 0: StepRange::ParseStep() takes no other.
  Decimal current = ParseToNumberOrNaN(GetElement().Value());
  if (!current.IsFinite()) {
    current = 0;
    const Decimal next_diff = step * Decimal(n);
    if (current < step_range.Minimum() - next_diff) {
      current = step_range.Minimum() - next_diff;
    }
    if (current > step_range.Maximum() - next_diff) {
      current = step_range.Maximum() - next_diff;
    }
    SetValueAsDecimal(current, TextFieldEventBehavior::kDispatchNoEvent);
  }
  if ((n > 0 && current < step_range.Minimum()) ||
      (n < 0 && current > step_range.Maximum())) {
    SetValueAsDecimal(n > 0 ? step_range.Minimum() : step_range.Maximum(),
                      TextFieldEventBehavior::kDispatchChangeEvent);
    return;
  }
  if ((n > 0 && current >= step_range.Maximum()) ||
      (n < 0 && current <= step_range.Minimum())) {
    return;
  }

  // Given the extra treatment the current value gets in the above 3 blocks, at
  // this point we can assume it is valid. The range has a step, so nothing
  // throws.
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  ApplyStep(current, /*current_was_invalid=*/false, n, kAnyIsDefaultStep,
            TextFieldEventBehavior::kDispatchChangeEvent, exception_state);
}

StepRange InputType::CreateReversibleStepRange(
    AnyStepHandling any_step_handling,
    const Decimal& step_base_default,
    const Decimal& minimum_default,
    const Decimal& maximum_default,
    const StepRange::StepDescription& step_description) const {
  return CreateStepRange(any_step_handling, step_base_default, minimum_default,
                         maximum_default, step_description,
                         /*supports_reversed_range=*/true);
}

StepRange InputType::CreateStepRange(
    AnyStepHandling any_step_handling,
    const Decimal& step_base_default,
    const Decimal& minimum_default,
    const Decimal& maximum_default,
    const StepRange::StepDescription& step_description,
    bool supports_reversed_range) const {
  const auto attribute = [this](std::u16string_view name) {
    const std::u16string* const value = GetElement().FindAttribute(name);
    return value ? std::u16string_view(*value) : std::u16string_view();
  };
  bool has_min = false;
  bool has_max = false;
  // FindStepBase().
  Decimal step_base = ParseToNumber(attribute(u"min"), Decimal::Nan());
  if (!step_base.IsFinite()) {
    step_base = ParseToNumber(attribute(u"value"), step_base_default);
  }
  Decimal minimum = ParseToNumber(attribute(u"min"), Decimal::Nan());
  if (minimum.IsFinite()) {
    has_min = true;
  } else {
    minimum = minimum_default;
  }
  Decimal maximum = ParseToNumber(attribute(u"max"), Decimal::Nan());
  if (maximum.IsFinite()) {
    has_max = true;
  } else {
    maximum = maximum_default;
  }
  const Decimal step = StepRange::ParseStep(any_step_handling, step_description,
                                            attribute(u"step"));
  const bool has_reversed_range =
      (has_min || has_max) && supports_reversed_range && maximum < minimum;
  return StepRange(step_base, minimum, maximum, has_min, has_max,
                   has_reversed_range, step, step_description);
}

}  // namespace mitto
