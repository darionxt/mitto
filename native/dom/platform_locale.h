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
// The strings of Chrome's interface that the DOM shows, as Blink's Locale
// asks its platform for them: the validation messages of form controls, in
// Chrome's English, the language of every Persona, which content's
// BlinkPlatformImpl fills in with base::ReplaceStringPlaceholders().
//
// Blink formats the numbers, dates and times in them for the locale, which
// on Windows its LocaleWin does from Windows' own data. That is a Known Gap
// until #281's part F2: a number, date or time in a message is the value as
// the element would serialize it, as Blink's LocalizeValue() gives it where
// the locale has no format.
//
// Upstream: third_party/blink/renderer/platform/text/platform_locale.h
// Upstream: third_party/blink/renderer/platform/text/platform_locale.cc
// Upstream: third_party/blink/public/strings/blink_strings.grd
// Upstream: content/child/blink_platform_impl.cc

#ifndef MITTO_DOM_PLATFORM_LOCALE_H_
#define MITTO_DOM_PLATFORM_LOCALE_H_

#include <stddef.h>

#include <string>
#include <string_view>

namespace mitto {

class Locale {
 public:
  // The IDS_FORM_VALIDATION_* strings of blink_strings.grd, in its order.
  enum class StringId {
    kValueMissingMultipleFile,
    kTypeMismatch,
    kTypeMismatchEmailEmpty,
    kTypeMismatchEmailEmptyDomain,
    kTypeMismatchEmailEmptyLocal,
    kTypeMismatchEmailInvalidDomain,
    kTypeMismatchEmailInvalidDots,
    kTypeMismatchEmailInvalidLocal,
    kTypeMismatchEmailNoAtSign,
    kTypeMismatchMultipleEmail,
    kValueNotEqual,
    kValueNotEqualDatetime,
    kRangeUnderflow,
    kRangeUnderflowDatetime,
    kRangeOverflow,
    kRangeOverflowDatetime,
    kReversedRangeOutOfRangeTime,
    kRangeReversed,
    kRangeInvalidDatetime,
    kBadInputDatetime,
    kBadInputNumber,
    kValueMissing,
    kValueMissingCheckbox,
    kValueMissingFile,
    kValueMissingRadio,
    kValueMissingSelect,
    kTypeMismatchEmail,
    kTypeMismatchUrl,
    kPatternMismatch,
    kStepMismatch,
    kStepMismatchCloseToLimit,
    kTooLong,
    kTooShort,
    kTooShortPlural,
  };

  // The locale of every element, Chrome's English.
  static Locale& DefaultLocale();

  Locale(const Locale&) = delete;
  Locale& operator=(const Locale&) = delete;

  std::u16string QueryString(StringId id) const;
  std::u16string QueryString(StringId id, std::u16string_view parameter) const;
  std::u16string QueryString(StringId id,
                             std::u16string_view parameter1,
                             std::u16string_view parameter2) const;

  // A number in the locale's digits and signs: the number as it is, until
  // part F2.
  std::u16string ConvertToLocalizedNumber(std::u16string_view input) const;

  std::u16string ValidationMessageTooLongText(size_t value_length,
                                              int max_length) const;
  std::u16string ValidationMessageTooShortText(size_t value_length,
                                               int min_length) const;

 private:
  Locale() = default;
};

}  // namespace mitto

#endif  // MITTO_DOM_PLATFORM_LOCALE_H_
