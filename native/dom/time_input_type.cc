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
// Upstream: third_party/blink/renderer/core/html/forms/time_input_type.cc

#include "mitto/dom/time_input_type.h"

#include "base/check.h"
#include "mitto/dom/date_components.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/platform_locale.h"

namespace mitto {

namespace {

constexpr int kTimeDefaultStep = 60;
constexpr int kTimeDefaultStepBase = 0;
constexpr int kTimeStepScaleFactor = 1000;

}  // namespace

TimeInputType::TimeInputType(HTMLInputElement& element)
    : BaseTemporalInputType(Type::kTime, element) {}

StepRange TimeInputType::CreateStepRange(
    AnyStepHandling any_step_handling) const {
  static const StepRange::StepDescription step_description(
      kTimeDefaultStep, kTimeDefaultStepBase, kTimeStepScaleFactor,
      StepRange::kScaledStepValueShouldBeInteger);
  return InputType::CreateReversibleStepRange(
      any_step_handling, kTimeDefaultStepBase,
      Decimal::FromDouble(DateComponents::MinimumTime()),
      Decimal::FromDouble(DateComponents::MaximumTime()), step_description);
}

void TimeInputType::WarnIfValueIsInvalid(std::u16string_view value) const {
  if (value != GetElement().SanitizeValue(value)) {
    AddWarningToConsole(
        "The specified value {} does not conform to the required format.  The "
        "format is \"HH:mm\", \"HH:mm:ss\" or \"HH:mm:ss.SSS\" where HH is "
        "00-23, mm is 00-59, ss is 00-59, and SSS is 000-999.",
        value);
  }
}

bool TimeInputType::ParseToDateComponentsInternal(std::u16string_view string,
                                                  DateComponents* out) const {
  DCHECK(out);
  size_t end;
  return out->ParseTime(string, 0, end) && end == string.length();
}

bool TimeInputType::SetMillisecondToDateComponents(double value,
                                                   DateComponents* date) const {
  DCHECK(date);
  return date->SetMillisecondsSinceMidnight(value);
}

std::u16string TimeInputType::ReversedRangeOutOfRangeText(
    const Decimal& minimum,
    const Decimal& maximum) const {
  return Locale::DefaultLocale().QueryString(
      Locale::StringId::kReversedRangeOutOfRangeTime,
      LocalizeValue(Serialize(minimum)), LocalizeValue(Serialize(maximum)));
}

std::u16string TimeInputType::LocalizeValue(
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

void TimeInputType::SetupLayoutParameters(
    DateTimeEditElement::LayoutParameters& parameters,
    const DateComponents& date) const {
  Locale& locale = Locale::DefaultLocale();
  parameters.date_time_format = ShouldHaveSecondField(date)
                                    ? locale.TimeFormat()
                                    : locale.ShortTimeFormat();
}

}  // namespace mitto
