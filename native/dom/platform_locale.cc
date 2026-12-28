// Copyright (C) 2011,2012 Google Inc. All rights reserved.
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
// Copyright (C) 2007 Apple Inc.  All rights reserved.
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
// ***** BEGIN LICENSE BLOCK *****
// Version: MPL 1.1/GPL 2.0/LGPL 2.1
//
// The contents of this file are subject to the Mozilla Public License Version
// 1.1 (the "License"); you may not use this file except in compliance with
// the License. You may obtain a copy of the License at
// http://www.mozilla.org/MPL/
//
// Software distributed under the License is distributed on an "AS IS" basis,
// WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License
// for the specific language governing rights and limitations under the
// License.
//
// The Original Code is mozilla.org code.
//
// The Initial Developer of the Original Code is
// Netscape Communications Corporation.
// Portions created by the Initial Developer are Copyright (C) 2001
// the Initial Developer. All Rights Reserved.
//
// Contributor(s):
//   Mitch <mstoltz@netscape.com> (original author)
//   Ehsan Akhgari <ehsan.akhgari@gmail.com>
//
// Alternatively, the contents of this file may be used under the terms of
// either of the GNU General Public License Version 2 or later (the "GPL"),
// or the GNU Lesser General Public License Version 2.1 or later (the "LGPL"),
// in which case the provisions of the GPL or the LGPL are applicable instead
// of those above. If you wish to allow use of your version of this file only
// under the terms of either the GPL or the LGPL, and not to allow others to
// use your version of this file under the terms of the MPL, indicate your
// decision by deleting the provisions above and replace them with the notice
// and other provisions required by the GPL or the LGPL. If you do not delete
// the provisions above, a recipient may use your version of this file under
// the terms of any one of the MPL, the GPL or the LGPL.
//
// ***** END LICENSE BLOCK *****
//
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/text/platform_locale.cc
// Upstream: third_party/blink/public/strings/blink_strings.grd
// Upstream: content/child/blink_platform_impl.cc

#include "mitto/dom/platform_locale.h"

#include <algorithm>
#include <array>
#include <vector>

#include "base/check.h"
#include "base/containers/span.h"
#include "base/memory/raw_ref.h"
#include "base/notreached.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/stringprintf.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/dom/date_components.h"
#include "mitto/dom/date_time_format.h"

namespace mitto {

namespace {

// The English text of each string, as grit writes it from blink_strings.grd,
// whose placeholders are $1 and $2.
constexpr std::array<std::u16string_view, 47> kStrings = {
    // IDS_DETAILS_WITHOUT_SUMMARY_LABEL
    u"Details",
    // IDS_FORM_SUBMIT_LABEL
    u"Submit",
    // IDS_FORM_INPUT_ALT
    u"Submit",
    // IDS_FORM_RESET_LABEL
    u"Reset",
    // IDS_FORM_FILE_BUTTON_LABEL
    u"Choose File",
    // IDS_FORM_MULTIPLE_FILES_BUTTON_LABEL
    u"Choose Files",
    // IDS_FORM_FILE_NO_FILE_LABEL
    u"No file chosen",
    // IDS_FORM_FILE_MULTIPLE_UPLOAD
    u"$1 files",
    // IDS_FORM_PLACEHOLDER_FOR_DAY_OF_MONTH_FIELD
    u"dd",
    // IDS_FORM_PLACEHOLDER_FOR_MONTH_FIELD
    u"mm",
    // IDS_FORM_PLACEHOLDER_FOR_YEAR_FIELD
    u"yyyy",
    // IDS_FORM_SELECT_MENU_LIST_TEXT
    u"$1 selected",
    // IDS_FORM_INPUT_WEEK_TEMPLATE
    u"Week $2, $1",
    // IDS_FORM_VALIDATION_VALUE_MISSING_MULTIPLE_FILE
    u"Please select one or more files.",
    // IDS_FORM_VALIDATION_TYPE_MISMATCH
    u"Invalid value.",
    // IDS_FORM_VALIDATION_TYPE_MISMATCH_EMAIL_EMPTY
    u"Please enter a non-empty email address.",
    // IDS_FORM_VALIDATION_TYPE_MISMATCH_EMAIL_EMPTY_DOMAIN
    u"Please enter a part following '$1'. '$2' is incomplete.",
    // IDS_FORM_VALIDATION_TYPE_MISMATCH_EMAIL_EMPTY_LOCAL
    u"Please enter a part followed by '$1'. '$2' is incomplete.",
    // IDS_FORM_VALIDATION_TYPE_MISMATCH_EMAIL_INVALID_DOMAIN
    u"A part following '$1' should not contain the symbol '$2'.",
    // IDS_FORM_VALIDATION_TYPE_MISMATCH_EMAIL_INVALID_DOTS
    u"'$1' is used at a wrong position in '$2'.",
    // IDS_FORM_VALIDATION_TYPE_MISMATCH_EMAIL_INVALID_LOCAL
    u"A part followed by '$1' should not contain the symbol '$2'.",
    // IDS_FORM_VALIDATION_TYPE_MISMATCH_EMAIL_NO_AT_SIGN
    u"Please include an '$1' in the email address. '$2' is missing an '$1'.",
    // IDS_FORM_VALIDATION_TYPE_MISMATCH_MULTIPLE_EMAIL
    u"Please enter a comma separated list of email addresses.",
    // IDS_FORM_VALIDATION_VALUE_NOT_EQUAL
    u"Value must be $1.",
    // IDS_FORM_VALIDATION_VALUE_NOT_EQUAL_DATETIME
    u"Value must be $1.",
    // IDS_FORM_VALIDATION_RANGE_UNDERFLOW
    u"Value must be greater than or equal to $1.",
    // IDS_FORM_VALIDATION_RANGE_UNDERFLOW_DATETIME
    u"Value must be $1 or later.",
    // IDS_FORM_VALIDATION_RANGE_OVERFLOW
    u"Value must be less than or equal to $1.",
    // IDS_FORM_VALIDATION_RANGE_OVERFLOW_DATETIME
    u"Value must be $1 or earlier.",
    // IDS_FORM_VALIDATION_REVERSED_RANGE_OUT_OF_RANGE_TIME
    u"Value must be between $1 and $2.",
    // IDS_FORM_VALIDATION_RANGE_REVERSED
    u"Minimum value ($1) must be less than the maximum value ($2).",
    // IDS_FORM_VALIDATION_RANGE_INVALID_DATETIME
    u"Minimum date ($1) must come before Maximum date ($2).",
    // IDS_FORM_VALIDATION_BAD_INPUT_DATETIME
    u"Please enter a valid value. The field is incomplete or has an invalid "
    u"date.",
    // IDS_FORM_VALIDATION_BAD_INPUT_NUMBER
    u"Please enter a number.",
    // IDS_FORM_VALIDATION_VALUE_MISSING
    u"Please fill out this field.",
    // IDS_FORM_VALIDATION_VALUE_MISSING_CHECKBOX
    u"Please check this box if you want to proceed.",
    // IDS_FORM_VALIDATION_VALUE_MISSING_FILE
    u"Please select a file.",
    // IDS_FORM_VALIDATION_VALUE_MISSING_RADIO
    u"Please select one of these options.",
    // IDS_FORM_VALIDATION_VALUE_MISSING_SELECT
    u"Please select an item in the list.",
    // IDS_FORM_VALIDATION_TYPE_MISMATCH_EMAIL
    u"Please enter an email address.",
    // IDS_FORM_VALIDATION_TYPE_MISMATCH_URL
    u"Please enter a URL.",
    // IDS_FORM_VALIDATION_PATTERN_MISMATCH
    u"Please match the requested format.",
    // IDS_FORM_VALIDATION_STEP_MISMATCH
    u"Please enter a valid value. The two nearest valid values are $1 and $2.",
    // IDS_FORM_VALIDATION_STEP_MISMATCH_CLOSE_TO_LIMIT
    u"Please enter a valid value. The nearest valid value is $1.",
    // IDS_FORM_VALIDATION_TOO_LONG
    u"Please shorten this text to $2 characters or less (you are currently "
    u"using $1 characters).",
    // IDS_FORM_VALIDATION_TOO_SHORT
    u"Please lengthen this text to $2 characters or more (you are currently "
    u"using 1 character).",
    // IDS_FORM_VALIDATION_TOO_SHORT_PLURAL
    u"Please lengthen this text to $2 characters or more (you are currently "
    u"using $1 characters).",
};
static_assert(kStrings.size() ==
              static_cast<size_t>(Locale::StringId::kTooShortPlural) + 1);

}  // namespace

class DateTimeStringBuilder : private date_time_format::TokenHandler {
 public:
  // The argument objects must be alive until this object dies.
  DateTimeStringBuilder(Locale&, const DateComponents&);
  DateTimeStringBuilder(const DateTimeStringBuilder&) = delete;
  DateTimeStringBuilder& operator=(const DateTimeStringBuilder&) = delete;

  bool Build(std::u16string_view);
  std::u16string ToString();

 private:
  // date_time_format::TokenHandler functions.
  void VisitField(date_time_format::FieldType, int) final;
  void VisitLiteral(const std::u16string&) final;

  std::u16string ZeroPadString(const std::u16string&, size_t width);
  void AppendNumber(int number, size_t width);

  std::u16string builder_;
  const raw_ref<Locale> localizer_;
  const raw_ref<const DateComponents> date_;
};

DateTimeStringBuilder::DateTimeStringBuilder(Locale& localizer,
                                             const DateComponents& date)
    : localizer_(localizer), date_(date) {}

bool DateTimeStringBuilder::Build(std::u16string_view format_string) {
  builder_.reserve(format_string.length());
  return date_time_format::Parse(format_string, *this);
}

std::u16string DateTimeStringBuilder::ZeroPadString(
    const std::u16string& string,
    size_t pad_width) {
  if (string.length() >= pad_width) {
    return string;
  }
  std::u16string zero_padded_string_builder;
  zero_padded_string_builder.reserve(pad_width);
  zero_padded_string_builder.append(pad_width - string.length(), '0');
  zero_padded_string_builder.append(string);
  return zero_padded_string_builder;
}

void DateTimeStringBuilder::AppendNumber(int number, size_t width) {
  std::u16string zero_padded_number_string =
      ZeroPadString(base::NumberToString16(number), width);
  builder_.append(
      localizer_->ConvertToLocalizedNumber(zero_padded_number_string));
}

void DateTimeStringBuilder::VisitField(date_time_format::FieldType field_type,
                                       int number_of_pattern_characters) {
  using date_time_format::FieldType;
  switch (field_type) {
    case FieldType::kFieldTypeYear:
      // Always use padding width of 4 so it matches DateTimeEditElement.
      AppendNumber(date_->FullYear(), 4);
      return;
    case FieldType::kFieldTypeMonth:
      if (number_of_pattern_characters == 3) {
        builder_.append(localizer_->ShortMonthLabels()[date_->Month()]);
      } else if (number_of_pattern_characters == 4) {
        builder_.append(localizer_->MonthLabels()[date_->Month()]);
      } else {
        // Always use padding width of 2 so it matches DateTimeEditElement.
        AppendNumber(date_->Month() + 1, 2);
      }
      return;
    case FieldType::kFieldTypeMonthStandAlone:
      if (number_of_pattern_characters == 3) {
        builder_.append(
            localizer_->ShortStandAloneMonthLabels()[date_->Month()]);
      } else if (number_of_pattern_characters == 4) {
        builder_.append(localizer_->StandAloneMonthLabels()[date_->Month()]);
      } else {
        // Always use padding width of 2 so it matches DateTimeEditElement.
        AppendNumber(date_->Month() + 1, 2);
      }
      return;
    case FieldType::kFieldTypeDayOfMonth:
      // Always use padding width of 2 so it matches DateTimeEditElement.
      AppendNumber(date_->MonthDay(), 2);
      return;
    case FieldType::kFieldTypeWeekOfYear:
      // Always use padding width of 2 so it matches DateTimeEditElement.
      AppendNumber(date_->Week(), 2);
      return;
    case FieldType::kFieldTypePeriod:
      builder_.append(
          localizer_->TimeAmPmLabels()[(date_->Hour() >= 12 ? 1 : 0)]);
      return;
    case FieldType::kFieldTypeHour12: {
      int hour12 = date_->Hour() % 12;
      if (!hour12) {
        hour12 = 12;
      }
      AppendNumber(hour12, number_of_pattern_characters);
      return;
    }
    case FieldType::kFieldTypeHour23:
      AppendNumber(date_->Hour(), number_of_pattern_characters);
      return;
    case FieldType::kFieldTypeHour11:
      AppendNumber(date_->Hour() % 12, number_of_pattern_characters);
      return;
    case FieldType::kFieldTypeHour24: {
      int hour24 = date_->Hour();
      if (!hour24) {
        hour24 = 24;
      }
      AppendNumber(hour24, number_of_pattern_characters);
      return;
    }
    case FieldType::kFieldTypeMinute:
      AppendNumber(date_->Minute(), number_of_pattern_characters);
      return;
    case FieldType::kFieldTypeSecond:
      if (!date_->Millisecond()) {
        AppendNumber(date_->Second(), number_of_pattern_characters);
      } else {
        double second = date_->Second() + date_->Millisecond() / 1000.0;
        std::u16string zero_padded_second_string = ZeroPadString(
            base::ASCIIToUTF16(base::StringPrintf("%.3f", second)),
            number_of_pattern_characters + 4);
        builder_.append(
            localizer_->ConvertToLocalizedNumber(zero_padded_second_string));
      }
      return;
    default:
      return;
  }
}

void DateTimeStringBuilder::VisitLiteral(const std::u16string& text) {
  DCHECK(!text.empty());
  builder_.append(text);
}

std::u16string DateTimeStringBuilder::ToString() {
  return builder_;
}

// static
Locale& Locale::DefaultLocale() {
  // Blink keeps it in a global that it never deletes either.
  static Locale* const default_locale = Create().release();
  return *default_locale;
}

Locale::Locale() = default;

Locale::~Locale() = default;

std::u16string Locale::QueryString(StringId id) const {
  return std::u16string(kStrings[static_cast<size_t>(id)]);
}

// BlinkPlatformImpl::QueryLocalizedString().
std::u16string Locale::QueryString(StringId id,
                                   std::u16string_view parameter) const {
  return base::ReplaceStringPlaceholders(
      kStrings[static_cast<size_t>(id)],
      std::vector<std::u16string>{std::u16string(parameter)}, nullptr);
}

std::u16string Locale::QueryString(StringId id,
                                   std::u16string_view parameter1,
                                   std::u16string_view parameter2) const {
  return base::ReplaceStringPlaceholders(
      kStrings[static_cast<size_t>(id)],
      std::vector<std::u16string>{std::u16string(parameter1),
                                  std::u16string(parameter2)},
      nullptr);
}

std::u16string Locale::ValidationMessageTooLongText(size_t value_length,
                                                    int max_length) {
  return QueryString(
      StringId::kTooLong,
      ConvertToLocalizedNumber(base::NumberToString16(value_length)),
      ConvertToLocalizedNumber(base::NumberToString16(max_length)));
}

std::u16string Locale::ValidationMessageTooShortText(size_t value_length,
                                                     int min_length) {
  if (value_length == 1) {
    return QueryString(
        StringId::kTooShort,
        ConvertToLocalizedNumber(base::NumberToString16(value_length)),
        ConvertToLocalizedNumber(base::NumberToString16(min_length)));
  }

  return QueryString(
      StringId::kTooShortPlural,
      ConvertToLocalizedNumber(base::NumberToString16(value_length)),
      ConvertToLocalizedNumber(base::NumberToString16(min_length)));
}

std::u16string Locale::WeekFormatInLdml() {
  std::u16string templ = QueryString(StringId::kInputWeekTemplate);
  // Converts a string like "Week $2, $1" to an LDML date format pattern like
  // "'Week 'ww', 'yyyy".
  std::u16string builder;
  size_t literal_start = 0;
  size_t length = templ.length();
  for (size_t i = 0; i + 1 < length; ++i) {
    if (templ[i] == '$' && (templ[i + 1] == '1' || templ[i + 1] == '2')) {
      if (literal_start < i) {
        date_time_format::QuoteAndAppend(
            std::u16string_view(templ).substr(literal_start, i - literal_start),
            builder);
      }
      builder.append(templ[++i] == '1' ? u"yyyy" : u"ww");
      literal_start = i + 1;
    }
  }
  if (literal_start < length) {
    date_time_format::QuoteAndAppend(
        std::u16string_view(templ).substr(literal_start), builder);
  }
  return builder;
}

void Locale::SetLocaleData(
    const std::array<std::u16string, kDecimalSymbolsSize>& symbols,
    std::u16string_view positive_prefix,
    std::u16string_view positive_suffix,
    std::u16string_view negative_prefix,
    std::u16string_view negative_suffix) {
  for (size_t i = 0; i < symbols.size(); ++i) {
    DCHECK(!symbols[i].empty());
    decimal_symbols_[i] = symbols[i];
  }
  positive_prefix_ = positive_prefix;
  positive_suffix_ = positive_suffix;
  negative_prefix_ = negative_prefix;
  negative_suffix_ = negative_suffix;
  DCHECK(!positive_prefix_.empty() || !positive_suffix_.empty() ||
         !negative_prefix_.empty() || !negative_suffix_.empty());
  has_locale_data_ = true;

  acceptable_number_characters_.clear();
  for (size_t i = 0; i < kDecimalSymbolsSize; ++i) {
    // We don't accept group separators.
    if (i != kGroupSeparatorIndex) {
      acceptable_number_characters_ += decimal_symbols_[i];
    }
  }
  acceptable_number_characters_ += positive_prefix_;
  acceptable_number_characters_ += positive_suffix_;
  acceptable_number_characters_ += negative_prefix_;
  acceptable_number_characters_ += negative_suffix_;

  // Check if we can use single character filtering. We can if all symbols are
  // 1 character and there's no suffix. Since plus sign is optional, allow
  // zero length positive prefix. Blink's does not for a locale written from
  // right to left either, which en-US is not.
  uses_single_char_number_filtering_ =
      decimal_symbols_[kDecimalSeparatorIndex].length() == 1 &&
      positive_prefix_.length() <= 1 && negative_prefix_.length() == 1 &&
      positive_suffix_.empty() && negative_suffix_.empty() &&
      std::ranges::all_of(
          base::span(decimal_symbols_).first<kDecimalSeparatorIndex>(),
          [](const std::u16string& digit) { return digit.length() == 1; });
}

std::u16string Locale::ConvertToLocalizedNumber(std::u16string_view input) {
  InitializeLocaleData();
  if (!has_locale_data_ || input.empty()) {
    return std::u16string(input);
  }

  std::u16string builder;
  builder.reserve(input.length());

  const bool is_negative = input[0] == '-';
  builder.append(is_negative ? negative_prefix_ : positive_prefix_);

  for (size_t i = is_negative ? 1 : 0; i < input.length(); ++i) {
    const char16_t c = input[i];
    CHECK(c == '.' || base::IsAsciiDigit(c));
    builder.append(
        decimal_symbols_[c == '.' ? kDecimalSeparatorIndex : (c - '0')]);
  }

  builder.append(is_negative ? negative_suffix_ : positive_suffix_);

  return builder;
}

bool Locale::DetectSignAndGetDigitRange(std::u16string_view input,
                                        bool& is_negative,
                                        size_t& start_index,
                                        size_t& end_index) const {
  DCHECK(std::ranges::none_of(input, base::IsAsciiWhitespace<char16_t>));
  start_index = 0;
  end_index = input.length();
  const auto adjust_for_affixes = [&](std::u16string_view prefix,
                                      std::u16string_view suffix) {
    if (!input.starts_with(prefix) || !input.ends_with(suffix)) {
      return false;
    }
    start_index = prefix.length();
    end_index -= suffix.length();
    return true;
  };

  const bool negative_empty =
      negative_prefix_.empty() && negative_suffix_.empty();
  if (!negative_empty &&
      // For some locales the negative prefix and/or suffix are preceded or
      // followed by whitespace. Exclude that for the purposes of this search
      // since the input string has already been stripped of whitespace.
      adjust_for_affixes(
          base::TrimWhitespace(negative_prefix_, base::TRIM_ALL),
          base::TrimWhitespace(negative_suffix_, base::TRIM_ALL))) {
    is_negative = true;
    return true;
  }

  // Note: Positive prefix and suffix may be empty, in which case this will
  // always succeed.
  if (adjust_for_affixes(positive_prefix_, positive_suffix_)) {
    is_negative = false;
    return true;
  }

  is_negative = negative_empty;
  return is_negative;
}

size_t Locale::MatchedDecimalSymbolIndex(std::u16string_view input,
                                         size_t& position) const {
  const std::u16string_view input_view = input.substr(position);
  for (size_t symbol_index = 0; symbol_index < kDecimalSymbolsSize;
       ++symbol_index) {
    const std::u16string& symbol = decimal_symbols_[symbol_index];
    if (input_view.starts_with(symbol)) {
      position += symbol.length();
      return symbol_index;
    }
  }
  return kDecimalSymbolsSize;
}

std::u16string Locale::ConvertFromLocalizedNumber(
    std::u16string_view localized) {
  InitializeLocaleData();
  std::u16string input(localized);
  std::erase_if(input, base::IsAsciiWhitespace<char16_t>);
  if (!has_locale_data_ || input.empty()) {
    return input;
  }

  bool is_negative;
  size_t start_index;
  size_t end_index;
  if (!DetectSignAndGetDigitRange(input, is_negative, start_index, end_index)) {
    return input;
  }

  // Ignore leading '+', but will reject '+'-only string later.
  if (!is_negative && end_index - start_index >= 2 &&
      input[start_index] == '+') {
    ++start_index;
  }

  std::u16string converted;
  converted.reserve(input.length());
  if (is_negative) {
    converted.push_back('-');
  }
  size_t num_decimal_separators = 0;
  for (size_t i = start_index; i < end_index;) {
    const size_t symbol_index = MatchedDecimalSymbolIndex(input, i);
    if (symbol_index >= kDecimalSymbolsSize) {
      return input;
    }
    if (symbol_index == kDecimalSeparatorIndex) {
      ++num_decimal_separators;
      converted.push_back('.');
    } else if (symbol_index == kGroupSeparatorIndex) {
      return input;
    } else {
      converted.push_back(static_cast<char16_t>('0' + symbol_index));
    }
  }
  // Ignore trailing '.', but will reject '.'-only string later.
  // Leave it if there are two decimal separators since that's invalid.
  if (converted.length() >= 2 && converted.ends_with(u'.') &&
      num_decimal_separators < 2) {
    converted.pop_back();
  }
  return converted;
}

std::u16string Locale::StripInvalidNumberCharacters(
    std::u16string_view input,
    std::u16string_view standard_chars) {
  InitializeLocaleData();
  std::u16string result;
  result.reserve(input.length());
  for (const char16_t ch : input) {
    if (standard_chars.contains(ch) ||
        acceptable_number_characters_.contains(ch)) {
      result.push_back(ch);
    }
  }
  return result;
}

const std::u16string& Locale::LocalizedDecimalSeparator() {
  InitializeLocaleData();
  return decimal_symbols_[kDecimalSeparatorIndex];
}

bool Locale::UsesSingleCharNumberFiltering() const {
  return uses_single_char_number_filtering_;
}

bool Locale::IsSignPrefix(char16_t ch) const {
  return ch == '+' || ch == '-' ||
         (negative_prefix_.length() == 1 && ch == negative_prefix_[0]) ||
         (positive_prefix_.length() == 1 && ch == positive_prefix_[0]);
}

bool Locale::HasTwoSignChars(std::u16string_view str) const {
  return std::ranges::count_if(
             str, [this](char16_t ch) { return IsSignPrefix(ch); }) >= 2;
}

bool Locale::HasSignNotAfterE(std::u16string_view str) const {
  const auto sign = std::ranges::find_if(
      str, [this](char16_t ch) { return IsSignPrefix(ch); });
  if (sign == str.end()) {
    return false;
  }
  const size_t position = static_cast<size_t>(sign - str.begin());
  return position == 0 ||
         (str[position - 1] != 'e' && str[position - 1] != 'E');
}

bool Locale::IsDigit(char16_t ch) const {
  // Always allow 0 - 9.
  if (base::IsAsciiDigit(ch)) {
    return true;
  }
  // Check each digit otherwise
  return std::ranges::contains(
      base::span(decimal_symbols_).first<kDecimalSeparatorIndex>(),
      std::u16string(1, ch));
}

bool Locale::IsDecimalSeparator(char16_t ch) {
  return ch == '.' || LocalizedDecimalSeparator() == std::u16string(1, ch);
}

bool Locale::HasDecimalSeparator(std::u16string_view str) {
  return std::ranges::any_of(
      str, [this](char16_t ch) { return IsDecimalSeparator(ch); });
}

std::u16string Locale::FormatDateTime(const DateComponents& date,
                                      FormatType format_type) {
  if (date.GetType() == DateComponents::kInvalid) {
    return std::u16string();
  }

  DateTimeStringBuilder builder(*this, date);
  switch (date.GetType()) {
    case DateComponents::kTime:
      builder.Build(format_type == kFormatTypeShort ? ShortTimeFormat()
                                                    : TimeFormat());
      break;
    case DateComponents::kDate:
      builder.Build(DateFormat());
      break;
    case DateComponents::kMonth:
      builder.Build(format_type == kFormatTypeShort ? ShortMonthFormat()
                                                    : MonthFormat());
      break;
    case DateComponents::kWeek:
      builder.Build(WeekFormatInLdml());
      break;
    case DateComponents::kDateTimeLocal:
      builder.Build(format_type == kFormatTypeShort
                        ? DateTimeFormatWithoutSeconds()
                        : DateTimeFormatWithSeconds());
      break;
    case DateComponents::kInvalid:
      NOTREACHED();
  }
  return builder.ToString();
}

}  // namespace mitto
