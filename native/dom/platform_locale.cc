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
// Upstream: third_party/blink/renderer/platform/text/platform_locale.cc
// Upstream: third_party/blink/public/strings/blink_strings.grd
// Upstream: content/child/blink_platform_impl.cc

#include "mitto/dom/platform_locale.h"

#include <array>
#include <vector>

#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"

namespace mitto {

namespace {

// The English text of each string, as grit writes it from blink_strings.grd,
// whose placeholders are $1 and $2.
constexpr std::array<std::u16string_view, 34> kStrings = {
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

// static
Locale& Locale::DefaultLocale() {
  static Locale locale;
  return locale;
}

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

std::u16string Locale::ConvertToLocalizedNumber(
    std::u16string_view input) const {
  return std::u16string(input);
}

std::u16string Locale::ValidationMessageTooLongText(size_t value_length,
                                                    int max_length) const {
  return QueryString(
      StringId::kTooLong,
      ConvertToLocalizedNumber(base::NumberToString16(value_length)),
      ConvertToLocalizedNumber(base::NumberToString16(max_length)));
}

std::u16string Locale::ValidationMessageTooShortText(size_t value_length,
                                                     int min_length) const {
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

}  // namespace mitto
