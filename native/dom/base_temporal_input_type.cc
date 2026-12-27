// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2012 Google Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/html/forms/base_temporal_input_type.cc
// Upstream: third_party/blink/renderer/core/html/forms/multiple_fields_temporal_input_type_view.cc
// Upstream: third_party/blink/renderer/core/html/forms/picker_indicator_element.cc

#include "mitto/dom/base_temporal_input_type.h"

#include <cmath>

#include "base/check.h"
#include "base/time/time.h"
#include "mitto/dom/date_components.h"
#include "mitto/dom/date_time_edit_element.h"
#include "mitto/dom/document.h"
#include "mitto/dom/html_div_element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/platform_locale.h"
#include "mitto/dom/shadow_element_utils.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/text_control_element.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

namespace {

constexpr int kMsecPerMinute = base::Minutes(1).InMilliseconds();
constexpr int kMsecPerSecond = base::Seconds(1).InMilliseconds();

}  // namespace

BaseTemporalInputType::BaseTemporalInputType(Type type,
                                             HTMLInputElement& element)
    : InputType(type, element) {}

InputType::ValueMode BaseTemporalInputType::GetValueMode() const {
  return ValueMode::kValue;
}

double BaseTemporalInputType::ValueAsDate() const {
  return ValueAsDouble();
}

void BaseTemporalInputType::SetValueAsDate(
    const std::optional<base::Time>& value,
    bindings::ExceptionState&) const {
  GetElement().SetValue(SerializeWithDate(value));
}

double BaseTemporalInputType::ValueAsDouble() const {
  const Decimal value = ParseToNumber(GetElement().Value(), Decimal::Nan());
  return value.IsFinite() ? value.ToDouble()
                          : DateComponents::InvalidMilliseconds();
}

void BaseTemporalInputType::SetValueAsDouble(
    double new_value,
    bindings::ExceptionState& exception_state) const {
  SetValueAsDecimal(Decimal::FromDouble(new_value),
                    TextFieldEventBehavior::kDispatchNoEvent);
}

bool BaseTemporalInputType::TypeMismatchFor(std::u16string_view value) const {
  return !value.empty() && !ParseToDateComponents(value, nullptr);
}

bool BaseTemporalInputType::TypeMismatch() const {
  return TypeMismatchFor(GetElement().Value());
}

bool BaseTemporalInputType::ValueMissing(std::u16string_view value) const {
  // For text-mode input elements (including dates), the value is missing only
  // if it is mutable.
  // https://html.spec.whatwg.org/multipage/input.html#the-required-attribute
  return GetElement().FindAttribute(u"required") && value.empty() &&
         GetElement().IsMutable();
}

std::u16string BaseTemporalInputType::BadInputText() const {
  return Locale::DefaultLocale().QueryString(
      Locale::StringId::kBadInputDatetime);
}

std::u16string BaseTemporalInputType::ValueNotEqualText(
    const Decimal& value) const {
  return Locale::DefaultLocale().QueryString(
      Locale::StringId::kValueNotEqualDatetime,
      LocalizeValue(Serialize(value)));
}

std::u16string BaseTemporalInputType::RangeOverflowText(
    const Decimal& maximum) const {
  return Locale::DefaultLocale().QueryString(
      Locale::StringId::kRangeOverflowDatetime,
      LocalizeValue(Serialize(maximum)));
}

std::u16string BaseTemporalInputType::RangeUnderflowText(
    const Decimal& minimum) const {
  return Locale::DefaultLocale().QueryString(
      Locale::StringId::kRangeUnderflowDatetime,
      LocalizeValue(Serialize(minimum)));
}

std::u16string BaseTemporalInputType::RangeInvalidText(
    const Decimal& minimum,
    const Decimal& maximum) const {
  DCHECK(minimum > maximum)
      << "RangeInvalidText should only be called with minimum>maximum";

  return Locale::DefaultLocale().QueryString(
      Locale::StringId::kRangeInvalidDatetime,
      LocalizeValue(Serialize(minimum)), LocalizeValue(Serialize(maximum)));
}

std::u16string BaseTemporalInputType::LocalizeValue(
    std::u16string_view proposed) const {
  DateComponents date;
  if (!ParseToDateComponents(proposed, &date)) {
    return std::u16string(proposed);
  }

  std::u16string localized = Locale::DefaultLocale().FormatDateTime(date);
  return localized.empty() ? std::u16string(proposed) : localized;
}

Decimal BaseTemporalInputType::ParseToNumber(
    std::u16string_view source,
    const Decimal& default_value) const {
  DateComponents date;
  if (!ParseToDateComponents(source, &date)) {
    return default_value;
  }
  double msec = date.MillisecondsSinceEpoch();
  DCHECK(std::isfinite(msec));
  return Decimal::FromDouble(msec);
}

bool BaseTemporalInputType::ParseToDateComponents(std::u16string_view source,
                                                  DateComponents* out) const {
  if (source.empty()) {
    return false;
  }
  DateComponents ignored_result;
  if (!out) {
    out = &ignored_result;
  }
  return ParseToDateComponentsInternal(source, out);
}

std::u16string BaseTemporalInputType::Serialize(const Decimal& value) const {
  if (!value.IsFinite()) {
    return std::u16string();
  }
  DateComponents date;
  if (!SetMillisecondToDateComponents(value.ToDouble(), &date)) {
    return std::u16string();
  }
  return SerializeWithComponents(date);
}

std::u16string BaseTemporalInputType::SerializeWithComponents(
    const DateComponents& date) const {
  Decimal step;
  if (!GetAllowedValueStep(&step)) {
    return date.ToString();
  }
  if (step.Remainder(kMsecPerMinute).IsZero()) {
    return date.ToString(DateComponents::SecondFormat::kNone);
  }
  if (step.Remainder(kMsecPerSecond).IsZero()) {
    return date.ToString(DateComponents::SecondFormat::kSecond);
  }
  return date.ToString(DateComponents::SecondFormat::kMillisecond);
}

std::u16string BaseTemporalInputType::SerializeWithDate(
    const std::optional<base::Time>& value) const {
  if (!value) {
    return std::u16string();
  }
  return Serialize(
      Decimal::FromDouble(value->InMillisecondsFSinceUnixEpochIgnoringNull()));
}

std::u16string BaseTemporalInputType::SanitizeValue(
    std::u16string_view proposed_value) const {
  return TypeMismatchFor(proposed_value) ? std::u16string()
                                         : std::u16string(proposed_value);
}

void BaseTemporalInputType::CreateShadowSubtree(ShadowRoot& root) {
  Document& document = GetElement().GetDocument();
  HTMLDivElement* const container = HTMLDivElement::Create(document);
  container->SetShadowPseudoId(u"-internal-datetime-container");
  container->SetInlineStyleProperties(u"unicode-bidi: normal");
  root.ParserAppendChild(container);

  container->ParserAppendChild(DateTimeEditElement::Create(document));

  // PickerIndicatorElement, without the picker that a press of it opens.
  HTMLDivElement* const indicator = HTMLDivElement::Create(document);
  indicator->SetShadowPseudoId(kPseudoCalendarPickerIndicator);
  indicator->SetAttributeWithoutValidation(u"id", kIdPickerIndicator);
  container->ParserAppendChild(indicator);
}

void BaseTemporalInputType::UpdateView() {
  DateTimeEditElement::LayoutParameters parameters;
  DateComponents date;
  const bool has_value = ParseToDateComponents(GetElement().Value(), &date);
  const StepRange step_range = CreateStepRange(kAnyIsDefaultStep);
  if (!has_value) {
    SetMillisecondToDateComponents(step_range.Minimum().ToDouble(), &date);
  }

  const std::u16string* const minimum = GetElement().FindAttribute(u"min");
  if (!minimum || !ParseToDateComponents(*minimum, &parameters.minimum)) {
    parameters.minimum = DateComponents();
  }
  const std::u16string* const maximum = GetElement().FindAttribute(u"max");
  if (!maximum || !ParseToDateComponents(*maximum, &parameters.maximum)) {
    parameters.maximum = DateComponents();
  }
  // Only a time's format has seconds.
  parameters.need_millisecond_field =
      date.Millisecond() ||
      !step_range.Minimum().Remainder(kMsecPerSecond).IsZero() ||
      !step_range.Step().Remainder(kMsecPerSecond).IsZero();
  SetupLayoutParameters(parameters, date);

  static_cast<DateTimeEditElement*>(
      GetElement().UserAgentShadowRoot()->GetElementById(kIdDateTimeEdit))
      ->SetValue(parameters, date, has_value);
}

void BaseTemporalInputType::AdjustStyle(ComputedStyleBuilder& builder) const {
  builder.SetShouldIgnoreOverflowPropertyForInlineBlockBaseline();
  // ComputedTextDirection(): the locale's.
  builder.SetDirection(TextDirection::kLtr);
}

void BaseTemporalInputType::MinOrMaxAttributeChanged() {
  GetElement().UpdateView();
}

void BaseTemporalInputType::StepAttributeChanged() {
  GetElement().UpdateView();
}

bool BaseTemporalInputType::SupportsReadOnly() const {
  return true;
}

bool BaseTemporalInputType::ShouldHaveSecondField(
    const DateComponents& date) const {
  StepRange step_range = CreateStepRange(kAnyIsDefaultStep);
  return date.Second() || date.Millisecond() ||
         !step_range.Minimum().Remainder(kMsecPerMinute).IsZero() ||
         !step_range.Step().Remainder(kMsecPerMinute).IsZero();
}

}  // namespace mitto
