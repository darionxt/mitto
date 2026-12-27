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
// Upstream: third_party/blink/renderer/core/html/forms/month_input_type.cc

#include "mitto/dom/month_input_type.h"

#include <cmath>

#include "base/check.h"
#include "mitto/dom/date_components.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/platform_locale.h"

namespace mitto {

namespace {

constexpr int kMonthDefaultStep = 1;
constexpr int kMonthDefaultStepBase = 0;
constexpr int kMonthStepScaleFactor = 1;

}  // namespace

MonthInputType::MonthInputType(HTMLInputElement& element)
    : BaseTemporalInputType(Type::kMonth, element) {}

double MonthInputType::ValueAsDate() const {
  DateComponents date;
  if (!ParseToDateComponents(GetElement().Value(), &date)) {
    return DateComponents::InvalidMilliseconds();
  }
  double msec = date.MillisecondsSinceEpoch();
  DCHECK(std::isfinite(msec));
  return msec;
}

std::u16string MonthInputType::SerializeWithDate(
    const std::optional<base::Time>& value) const {
  DateComponents date;
  if (!value || !date.SetMillisecondsSinceEpochForMonth(
                    value->InMillisecondsFSinceUnixEpochIgnoringNull())) {
    return std::u16string();
  }
  return SerializeWithComponents(date);
}

Decimal MonthInputType::ParseToNumber(std::u16string_view src,
                                      const Decimal& default_value) const {
  DateComponents date;
  if (!ParseToDateComponents(src, &date)) {
    return default_value;
  }
  double months = date.MonthsSinceEpoch();
  DCHECK(std::isfinite(months));
  return Decimal::FromDouble(months);
}

StepRange MonthInputType::CreateStepRange(
    AnyStepHandling any_step_handling) const {
  static const StepRange::StepDescription step_description(
      kMonthDefaultStep, kMonthDefaultStepBase, kMonthStepScaleFactor,
      StepRange::kParsedStepValueShouldBeInteger);
  return InputType::CreateStepRange(
      any_step_handling, Decimal::FromDouble(kMonthDefaultStepBase),
      Decimal::FromDouble(DateComponents::MinimumMonth()),
      Decimal::FromDouble(DateComponents::MaximumMonth()), step_description);
}

void MonthInputType::WarnIfValueIsInvalid(std::u16string_view value) const {
  if (value != GetElement().SanitizeValue(value)) {
    AddWarningToConsole(
        "The specified value {} does not conform to the required format.  The "
        "format is \"yyyy-MM\" where yyyy is year in four or more digits, and "
        "MM is 01-12.",
        value);
  }
}

bool MonthInputType::ParseToDateComponentsInternal(std::u16string_view string,
                                                   DateComponents* out) const {
  DCHECK(out);
  size_t end;
  return out->ParseMonth(string, 0, end) && end == string.length();
}

bool MonthInputType::SetMillisecondToDateComponents(
    double value,
    DateComponents* date) const {
  DCHECK(date);
  return date->SetMonthsSinceEpoch(value);
}

void MonthInputType::SetupLayoutParameters(
    DateTimeEditElement::LayoutParameters& parameters,
    const DateComponents& date) const {
  parameters.date_time_format = Locale::DefaultLocale().MonthFormat();
}

}  // namespace mitto
