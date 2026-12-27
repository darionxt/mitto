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
// Upstream: third_party/blink/renderer/core/html/forms/date_input_type.cc

#include "mitto/dom/date_input_type.h"

#include "base/check.h"
#include "mitto/dom/date_components.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/platform_locale.h"

namespace mitto {

namespace {

constexpr int kDateDefaultStep = 1;
constexpr int kDateDefaultStepBase = 0;
constexpr int kDateStepScaleFactor = 86400000;

}  // namespace

DateInputType::DateInputType(HTMLInputElement& element)
    : BaseTemporalInputType(Type::kDate, element) {}

StepRange DateInputType::CreateStepRange(
    AnyStepHandling any_step_handling) const {
  static const StepRange::StepDescription step_description(
      kDateDefaultStep, kDateDefaultStepBase, kDateStepScaleFactor,
      StepRange::kParsedStepValueShouldBeInteger);
  return InputType::CreateStepRange(
      any_step_handling, kDateDefaultStepBase,
      Decimal::FromDouble(DateComponents::MinimumDate()),
      Decimal::FromDouble(DateComponents::MaximumDate()), step_description);
}

void DateInputType::WarnIfValueIsInvalid(std::u16string_view value) const {
  if (value != GetElement().SanitizeValue(value)) {
    AddWarningToConsole(
        "The specified value {} does not conform to the required format, "
        "\"yyyy-MM-dd\".",
        value);
  }
}

bool DateInputType::ParseToDateComponentsInternal(std::u16string_view string,
                                                  DateComponents* out) const {
  DCHECK(out);
  size_t end;
  return out->ParseDate(string, 0, end) && end == string.length();
}

bool DateInputType::SetMillisecondToDateComponents(double value,
                                                   DateComponents* date) const {
  DCHECK(date);
  return date->SetMillisecondsSinceEpochForDate(value);
}

void DateInputType::SetupLayoutParameters(
    DateTimeEditElement::LayoutParameters& parameters,
    const DateComponents& date) const {
  parameters.date_time_format = Locale::DefaultLocale().DateFormat();
  parameters.placeholder_for_year = Locale::DefaultLocale().QueryString(
      Locale::StringId::kPlaceholderForYear);
}

}  // namespace mitto
