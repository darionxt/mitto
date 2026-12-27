// Copyright (C) 2010 Apple Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. AND ITS CONTRIBUTORS ``AS IS''
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
// THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL APPLE INC. OR ITS CONTRIBUTORS
// BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
// CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
// SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
// CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
// THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/html_parser_idioms.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <vector>

#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "base/third_party/double_conversion/double-conversion/double-conversion.h"
#include "mitto/dom/decimal.h"

namespace mitto {

namespace {

bool IsAsciiDigit(char16_t c) {
  return c >= '0' && c <= '9';
}

std::u16string_view SkipHTMLSpaces(std::u16string_view value) {
  while (!value.empty() && IsHTMLSpace(value.front())) {
    value.remove_prefix(1);
  }
  return value;
}

}  // namespace

bool IsHTMLSpace(char16_t c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '\f' || c == '\r';
}

std::u16string_view StripHTMLSpaces(std::u16string_view value) {
  value = SkipHTMLSpaces(value);
  while (!value.empty() && IsHTMLSpace(value.back())) {
    value.remove_suffix(1);
  }
  return value;
}

std::u16string CollapseHTMLSpaces(std::u16string_view value) {
  std::u16string collapsed;
  bool space = false;
  for (const char16_t c : StripHTMLSpaces(value)) {
    if (IsHTMLSpace(c)) {
      space = true;
      continue;
    }
    if (space) {
      collapsed += u' ';
      space = false;
    }
    collapsed += c;
  }
  return collapsed;
}

std::optional<int32_t> ParseHTMLInteger(std::u16string_view value) {
  value = SkipHTMLSpaces(value);
  bool negative = false;
  if (!value.empty() && (value.front() == '-' || value.front() == '+')) {
    negative = value.front() == '-';
    value.remove_prefix(1);
  }
  if (value.empty() || !IsAsciiDigit(value.front())) {
    return std::nullopt;
  }
  constexpr int64_t kLimit = int64_t{std::numeric_limits<int32_t>::max()} + 1;
  int64_t result = 0;
  for (const char16_t c : value) {
    if (!IsAsciiDigit(c)) {
      break;
    }
    result = result * 10 + (c - '0');
    if (result > kLimit) {
      return std::nullopt;
    }
  }
  if (negative) {
    result = -result;
  }
  if (result > std::numeric_limits<int32_t>::max()) {
    return std::nullopt;
  }
  return static_cast<int32_t>(result);
}

namespace {

enum class NumberParsingResult { kError, kOverflowMax, kSuccess };

// Blink's ParseHTMLNonNegativeIntegerInternal().
NumberParsingResult ParseNonNegative(std::u16string_view value,
                                     uint32_t& result_value) {
  value = SkipHTMLSpaces(value);
  bool negative = false;
  if (!value.empty() && (value.front() == '-' || value.front() == '+')) {
    negative = value.front() == '-';
    value.remove_prefix(1);
  }
  if (value.empty() || !IsAsciiDigit(value.front())) {
    return NumberParsingResult::kError;
  }
  uint64_t result = 0;
  for (const char16_t c : value) {
    if (!IsAsciiDigit(c)) {
      break;
    }
    // A minus sign takes only zeros, as WTF's AcceptMinusZeroForUnsigned.
    if (negative && c != '0') {
      return NumberParsingResult::kError;
    }
    result = result * 10 + (c - '0');
    if (result > std::numeric_limits<uint32_t>::max()) {
      return NumberParsingResult::kOverflowMax;
    }
  }
  result_value = static_cast<uint32_t>(result);
  return NumberParsingResult::kSuccess;
}

// The longest number that begins `value`, as WTF's ParseDouble() reads it, or
// nothing for none or an infinite one. -0 is 0.
std::optional<double> ParseLeadingDouble(std::u16string_view value) {
  // It reads ASCII alone: the number ends where that does.
  std::string ascii;
  for (const char16_t c : value) {
    if (c > 0x7f) {
      break;
    }
    ascii.push_back(static_cast<char>(c));
  }
  const double_conversion::StringToDoubleConverter converter(
      double_conversion::StringToDoubleConverter::ALLOW_TRAILING_JUNK, 0.0,
      std::numeric_limits<double>::quiet_NaN(), nullptr, nullptr);
  int processed = 0;
  const double number = converter.StringToDouble(
      ascii.data(), static_cast<int>(ascii.size()), &processed);
  if (!processed || !std::isfinite(number)) {
    return std::nullopt;
  }
  return number == 0 ? 0 : number;
}

bool IsSpaceOrDelimiter(char16_t c) {
  return IsHTMLSpace(c) || c == ',' || c == ';';
}

bool IsNotSpaceDelimiterOrNumberStart(char16_t c) {
  return !(IsSpaceOrDelimiter(c) || IsAsciiDigit(c) || c == '.' || c == '-');
}

}  // namespace

std::optional<uint32_t> ParseHTMLNonNegativeInteger(std::u16string_view value) {
  uint32_t result = 0;
  if (ParseNonNegative(value, result) != NumberParsingResult::kSuccess) {
    return std::nullopt;
  }
  return result;
}

std::optional<uint32_t> ParseHTMLClampedNonNegativeInteger(
    std::u16string_view value,
    uint32_t min,
    uint32_t max) {
  uint32_t result = 0;
  switch (ParseNonNegative(value, result)) {
    case NumberParsingResult::kError:
      return std::nullopt;
    case NumberParsingResult::kOverflowMax:
      return max;
    case NumberParsingResult::kSuccess:
      return std::clamp(result, min, max);
  }
}

std::optional<double> ParseHTMLFloatingPointNumber(std::u16string_view value) {
  value = SkipHTMLSpaces(value);
  if (value.empty() || !(IsAsciiDigit(value.front()) || value.front() == '+' ||
                         value.front() == '-' || value.front() == '.')) {
    return std::nullopt;
  }
  return ParseLeadingDouble(value);
}

std::vector<double> ParseHTMLListOfFloatingPointNumbers(
    std::u16string_view input) {
  std::vector<double> numbers;
  const auto skip = [&input](bool (*matches)(char16_t)) {
    const auto end = std::ranges::find_if_not(input, matches);
    input.remove_prefix(static_cast<size_t>(end - input.begin()));
  };
  skip(&IsSpaceOrDelimiter);
  while (!input.empty()) {
    skip(&IsNotSpaceDelimiterOrNumberStart);
    const auto end = std::ranges::find_if(input, &IsSpaceOrDelimiter);
    const auto length = static_cast<size_t>(end - input.begin());
    numbers.push_back(ParseLeadingDouble(input.substr(0, length)).value_or(0));
    input.remove_prefix(length);
    skip(&IsSpaceOrDelimiter);
  }
  return numbers;
}

std::u16string SerializeForNumberType(const Decimal& number) {
  if (number.IsZero()) {
    // Decimal::toString appends exponent, e.g. "0e-18"
    return number.IsNegative() ? u"-0" : u"0";
  }
  return number.ToString();
}

std::u16string SerializeForNumberType(double value) {
  char buffer[128];
  double_conversion::StringBuilder builder(buffer, sizeof(buffer));
  double_conversion::DoubleToStringConverter::EcmaScriptConverter().ToShortest(
      value == 0 ? 0 : value, &builder);
  const std::string text(builder.Finalize());
  return std::u16string(text.begin(), text.end());
}

Decimal ParseToDecimalForNumberType(std::u16string_view string,
                                    const Decimal& fallback_value) {
  // http://www.whatwg.org/specs/web-apps/current-work/#floating-point-numbers
  // and parseToDoubleForNumberType String::toDouble() accepts leading + and
  // whitespace characters, which are not valid here.
  // WTF's String gives 0 for a character past its end.
  const char16_t first_character = string.empty() ? 0 : string[0];
  if (first_character != '-' && first_character != '.' &&
      !IsAsciiDigit(first_character)) {
    return fallback_value;
  }

  const Decimal value = Decimal::FromString(string);
  if (!value.IsFinite()) {
    return fallback_value;
  }

  // Numbers are considered finite IEEE 754 Double-precision floating point
  // values.
  const Decimal double_max =
      Decimal::FromDouble(std::numeric_limits<double>::max());
  if (value < -double_max || value > double_max) {
    return fallback_value;
  }

  // We return +0 for -0 case.
  return value.IsZero() ? Decimal(0) : value;
}

static double CheckDoubleValue(double value,
                               bool valid,
                               double fallback_value) {
  if (!valid) {
    return fallback_value;
  }

  // NaN and infinity are considered valid by String::toDouble, but not valid
  // here.
  if (!std::isfinite(value)) {
    return fallback_value;
  }

  // Numbers are considered finite IEEE 754 Double-precision floating point
  // values.
  if (-std::numeric_limits<double>::max() > value ||
      value > std::numeric_limits<double>::max()) {
    return fallback_value;
  }

  // The following expression converts -0 to +0.
  return value ? value : 0;
}

double ParseToDoubleForNumberType(std::u16string_view string,
                                  double fallback_value) {
  // http://www.whatwg.org/specs/web-apps/current-work/#floating-point-numbers
  // String::toDouble() accepts leading + and whitespace characters, which are
  // not valid here.
  // WTF's String gives 0 for a character past its end.
  const char16_t first_character = string.empty() ? 0 : string[0];
  if (first_character != '-' && first_character != '.' &&
      !IsAsciiDigit(first_character)) {
    return fallback_value;
  }
  if (string.ends_with(u'.')) {
    return fallback_value;
  }

  // base::StringToDouble() takes what WTF's StringToDouble() takes, the
  // leading spaces that the first character rules out aside, but fails for a
  // number beyond a double, which WTF's gives as an infinity and
  // CheckDoubleValue() turns into the fallback all the same.
  double value = 0;
  const bool valid = base::StringToDouble(base::UTF16ToUTF8(string), &value);
  return CheckDoubleValue(value, valid, fallback_value);
}

}  // namespace mitto
