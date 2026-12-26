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
// Upstream: third_party/blink/renderer/core/html/forms/number_input_type.cc

#include "mitto/dom/number_input_type.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <string_view>

#include "base/check.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "mitto/dom/decimal.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/html_parser_idioms.h"
#include "mitto/dom/platform_locale.h"

namespace mitto {

namespace {

constexpr int kNumberDefaultStep = 1;
constexpr int kNumberDefaultStepBase = 0;
constexpr int kNumberStepScaleFactor = 1;

// How many characters a number takes before its point, with its sign, and
// after it.
struct RealNumberRenderSize {
  RealNumberRenderSize Max(const RealNumberRenderSize& other) const {
    return {
        .before_decimal_point =
            std::max(before_decimal_point, other.before_decimal_point),
        .after_decimal_point =
            std::max(after_decimal_point, other.after_decimal_point),
    };
  }

  int before_decimal_point;
  int after_decimal_point;
};

RealNumberRenderSize CalculateRenderSize(const Decimal& value) {
  DCHECK(value.IsFinite());
  const int size_of_digits = base::checked_cast<int>(
      base::NumberToString(value.Value().Coefficient()).size());
  const int size_of_sign = value.IsNegative() ? 1 : 0;
  const int exponent = value.Exponent();
  if (exponent >= 0) {
    return {.before_decimal_point = size_of_sign + size_of_digits,
            .after_decimal_point = 0};
  }

  const int size_before_decimal_point = exponent + size_of_digits;
  if (size_before_decimal_point > 0) {
    // In case of "123.456"
    return {.before_decimal_point = size_of_sign + size_before_decimal_point,
            .after_decimal_point = size_of_digits - size_before_decimal_point};
  }

  // In case of "0.00012345"
  constexpr int kSizeOfZero = 1;
  return {.before_decimal_point = size_of_sign + kSizeOfZero,
          .after_decimal_point = -size_before_decimal_point + size_of_digits};
}

}  // namespace

NumberInputType::NumberInputType(HTMLInputElement& element)
    : TextFieldInputType(Type::kNumber, element) {}

StepRange NumberInputType::CreateStepRange(
    AnyStepHandling any_step_handling) const {
  static const StepRange::StepDescription step_description(
      kNumberDefaultStep, kNumberDefaultStepBase, kNumberStepScaleFactor);
  const Decimal double_max =
      Decimal::FromDouble(std::numeric_limits<double>::max());
  return InputType::CreateStepRange(any_step_handling, kNumberDefaultStepBase,
                                    -double_max, double_max, step_description);
}

Decimal NumberInputType::ParseToNumber(std::u16string_view value,
                                       const Decimal& default_value) const {
  return ParseToDecimalForNumberType(value, default_value);
}

std::u16string NumberInputType::Serialize(const Decimal& value) const {
  if (!value.IsFinite()) {
    return std::u16string();
  }
  return SerializeForNumberType(value);
}

std::u16string NumberInputType::SanitizeValue(
    std::u16string_view proposed) const {
  if (proposed.empty()) {
    return std::u16string(proposed);
  }
  return std::isfinite(ParseToDoubleForNumberType(
             proposed, std::numeric_limits<double>::quiet_NaN()))
             ? std::u16string(proposed)
             : std::u16string();
}

void NumberInputType::WarnIfValueIsInvalid(std::u16string_view value) const {
  if (value.empty() || !GetElement().SanitizeValue(value).empty()) {
    return;
  }
  AddWarningToConsole(
      "The specified value {} cannot be parsed, or is out of range.", value);
}

bool NumberInputType::SupportsPlaceholder() const {
  return true;
}

double NumberInputType::ValueAsDouble() const {
  return ParseToDoubleForNumberType(GetElement().Value());
}

void NumberInputType::SetValueAsDouble(
    double new_value,
    bindings::ExceptionState& exception_state) const {
  GetElement().SetValue(SerializeForNumberType(new_value));
}

void NumberInputType::SetValueAsDecimal(const Decimal& new_value) const {
  GetElement().SetValue(SerializeForNumberType(new_value));
}

std::u16string NumberInputType::BadInputText() const {
  return Locale::DefaultLocale().QueryString(Locale::StringId::kBadInputNumber);
}

std::u16string NumberInputType::ValueNotEqualText(const Decimal& value) const {
  return Locale::DefaultLocale().QueryString(Locale::StringId::kValueNotEqual,
                                             LocalizeValue(Serialize(value)));
}

std::u16string NumberInputType::RangeOverflowText(
    const Decimal& maximum) const {
  return Locale::DefaultLocale().QueryString(Locale::StringId::kRangeOverflow,
                                             LocalizeValue(Serialize(maximum)));
}

std::u16string NumberInputType::RangeUnderflowText(
    const Decimal& minimum) const {
  return Locale::DefaultLocale().QueryString(Locale::StringId::kRangeUnderflow,
                                             LocalizeValue(Serialize(minimum)));
}

std::u16string NumberInputType::RangeInvalidText(const Decimal& minimum,
                                                 const Decimal& maximum) const {
  return Locale::DefaultLocale().QueryString(Locale::StringId::kRangeReversed,
                                             LocalizeValue(Serialize(minimum)),
                                             LocalizeValue(Serialize(maximum)));
}

InputType::SizeWithDecoration NumberInputType::GetSizeWithDecoration() const {
  const SizeWithDecoration default_size = {.size = 20,
                                           .includes_decoration = false};
  const auto attribute = [this](std::u16string_view name) {
    const std::u16string* const value = GetElement().FindAttribute(name);
    return value ? std::u16string_view(*value) : std::u16string_view();
  };

  const std::u16string_view step_string = attribute(u"step");
  if (base::EqualsCaseInsensitiveASCII(step_string, u"any")) {
    return default_size;
  }
  const Decimal minimum = ParseToDecimalForNumberType(attribute(u"min"));
  const Decimal maximum = ParseToDecimalForNumberType(attribute(u"max"));
  if (!minimum.IsFinite() || !maximum.IsFinite()) {
    return default_size;
  }
  const Decimal step = ParseToDecimalForNumberType(step_string, 1);
  DCHECK(step.IsFinite());

  const RealNumberRenderSize size = CalculateRenderSize(minimum).Max(
      CalculateRenderSize(maximum).Max(CalculateRenderSize(step)));
  return {.size = size.before_decimal_point + size.after_decimal_point +
                  (size.after_decimal_point ? 1 : 0),
          .includes_decoration = true};
}

std::u16string NumberInputType::VisibleValue() const {
  return LocalizeValue(GetElement().Value());
}

std::u16string NumberInputType::LocalizeValue(
    std::u16string_view proposed) const {
  if (proposed.empty()) {
    return std::u16string(proposed);
  }
  // We don't localize scientific notations.
  if (proposed.find_first_of(u"eE") != std::u16string_view::npos) {
    return std::u16string(proposed);
  }
  return Locale::DefaultLocale().ConvertToLocalizedNumber(proposed);
}

}  // namespace mitto
