// Copyright (C) 2010 Google Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/html/forms/date_time_local_input_type.cc

#include "mitto/dom/date_time_local_input_type.h"

#include <string>

#include "base/check.h"
#include "base/strings/stringprintf.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/dom/date_components.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/platform_locale.h"

namespace mitto {

namespace {

constexpr int kDateTimeLocalDefaultStep = 60;
constexpr int kDateTimeLocalDefaultStepBase = 0;
constexpr int kDateTimeLocalStepScaleFactor = 1000;

}  // namespace

DateTimeLocalInputType::DateTimeLocalInputType(HTMLInputElement& element)
    : BaseTemporalInputType(Type::kDateTimeLocal, element) {}

double DateTimeLocalInputType::ValueAsDate() const {
  // valueAsDate doesn't work for the datetime-local type according to the
  // standard.
  return DateComponents::InvalidMilliseconds();
}

void DateTimeLocalInputType::SetValueAsDate(
    const std::optional<base::Time>& value,
    bindings::ExceptionState& exception_state) const {
  // valueAsDate doesn't work for the datetime-local type according to the
  // standard.
  InputType::SetValueAsDate(value, exception_state);
}

std::u16string DateTimeLocalInputType::SanitizeValue(
    std::u16string_view proposed_string) const {
  if (BaseTemporalInputType::SanitizeValue(proposed_string).empty()) {
    return std::u16string();
  }

  DateComponents components;
  if (!ParseToDateComponents(proposed_string, &components)) {
    return std::u16string();
  }

  // FormatDateTimeFieldsState() of the fields that Blink's SanitizeValue()
  // sets from the components, each of which it has.
  if (components.Millisecond()) {
    // According to WPTs and other browsers, we should remove trailing zeros
    // from the milliseconds field.
    std::string milliseconds =
        base::StringPrintf("%03d", components.Millisecond());
    while (milliseconds.ends_with('0')) {
      milliseconds.pop_back();
    }
    return base::ASCIIToUTF16(base::StringPrintf(
        "%04d-%02d-%02dT%02d:%02d:%02d.%s", components.FullYear(),
        components.Month() + 1, components.MonthDay(), components.Hour(),
        components.Minute(), components.Second(), milliseconds.c_str()));
  }

  if (components.Second()) {
    return base::ASCIIToUTF16(base::StringPrintf(
        "%04d-%02d-%02dT%02d:%02d:%02d", components.FullYear(),
        components.Month() + 1, components.MonthDay(), components.Hour(),
        components.Minute(), components.Second()));
  }

  return base::ASCIIToUTF16(base::StringPrintf(
      "%04d-%02d-%02dT%02d:%02d", components.FullYear(), components.Month() + 1,
      components.MonthDay(), components.Hour(), components.Minute()));
}

StepRange DateTimeLocalInputType::CreateStepRange(
    AnyStepHandling any_step_handling) const {
  static const StepRange::StepDescription step_description(
      kDateTimeLocalDefaultStep, kDateTimeLocalDefaultStepBase,
      kDateTimeLocalStepScaleFactor,
      StepRange::kScaledStepValueShouldBeInteger);
  return InputType::CreateStepRange(
      any_step_handling, kDateTimeLocalDefaultStepBase,
      Decimal::FromDouble(DateComponents::MinimumDateTime()),
      Decimal::FromDouble(DateComponents::MaximumDateTime()), step_description);
}

// A value that sanitization normalizes, such as one with a space for its T,
// does not warn.
void DateTimeLocalInputType::WarnIfValueIsInvalid(
    std::u16string_view value) const {
  if (!value.empty() && GetElement().SanitizeValue(value).empty()) {
    AddWarningToConsole(
        "The specified value {} does not conform to the required format.  The "
        "format is \"yyyy-MM-ddThh:mm\" followed by optional \":ss\" or "
        "\":ss.SSS\".",
        value);
  }
}

bool DateTimeLocalInputType::ParseToDateComponentsInternal(
    std::u16string_view string,
    DateComponents* out) const {
  DCHECK(out);
  size_t end;
  return out->ParseDateTimeLocal(string, 0, end) && end == string.length();
}

bool DateTimeLocalInputType::SetMillisecondToDateComponents(
    double value,
    DateComponents* date) const {
  DCHECK(date);
  return date->SetMillisecondsSinceEpochForDateTimeLocal(value);
}

std::u16string DateTimeLocalInputType::LocalizeValue(
    std::u16string_view proposed) const {
  DateComponents date;
  if (!ParseToDateComponents(proposed, &date)) {
    return std::u16string(proposed);
  }

  Locale::FormatType format_type = ShouldHaveSecondField(date)
                                       ? Locale::kFormatTypeMedium
                                       : Locale::kFormatTypeShort;
  std::u16string localized =
      Locale::DefaultLocale().FormatDateTime(date, format_type);
  return localized.empty() ? std::u16string(proposed) : localized;
}

void DateTimeLocalInputType::SetupLayoutParameters(
    DateTimeEditElement::LayoutParameters& parameters,
    const DateComponents& date) const {
  Locale& locale = Locale::DefaultLocale();
  parameters.date_time_format = ShouldHaveSecondField(date)
                                    ? locale.DateTimeFormatWithSeconds()
                                    : locale.DateTimeFormatWithoutSeconds();
  parameters.placeholder_for_year =
      locale.QueryString(Locale::StringId::kPlaceholderForYear);
}

}  // namespace mitto
