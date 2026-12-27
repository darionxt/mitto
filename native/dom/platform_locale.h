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
// Copyright (C) 2012 Google Inc. All rights reserved.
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
// The strings of Chrome's interface that the DOM shows, as Blink's Locale
// asks its platform for them: the validation messages of form controls and
// the template of a week, in Chrome's English, the language of every
// Persona, which content's BlinkPlatformImpl fills in with
// base::ReplaceStringPlaceholders().
//
// Blink formats the numbers, dates and times in them for the locale: a date
// or a time by the locale's patterns of the Locale Data Markup Language and
// its names of months and periods, and a number by its digits and signs,
// which on Windows its LocaleWin takes from Windows' data (locale_win.h). The
// same digits and signs read the number that a user types. What Blink's Locale
// has for its pickers a Page has no use for.
//
// Upstream: third_party/blink/renderer/platform/text/platform_locale.h
// Upstream: third_party/blink/renderer/platform/text/platform_locale.cc
// Upstream: third_party/blink/public/strings/blink_strings.grd
// Upstream: content/child/blink_platform_impl.cc

#ifndef MITTO_DOM_PLATFORM_LOCALE_H_
#define MITTO_DOM_PLATFORM_LOCALE_H_

#include <stddef.h>

#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace mitto {

class DateComponents;

class Locale {
 public:
  // The IDS_DETAILS_WITHOUT_SUMMARY_LABEL, IDS_FORM_SUBMIT_LABEL,
  // IDS_FORM_SELECT_MENU_LIST_TEXT, IDS_FORM_INPUT_WEEK_TEMPLATE and
  // IDS_FORM_VALIDATION_* strings of blink_strings.grd, in its order.
  enum class StringId {
    kDetailsWithoutSummaryLabel,
    kSubmitLabel,
    kInputAlt,
    kResetLabel,
    kFileButtonLabel,
    kMultipleFilesButtonLabel,
    kFileNoFileLabel,
    kFileMultipleUpload,
    kPlaceholderForDayOfMonth,
    kPlaceholderForMonth,
    kPlaceholderForYear,
    kSelectMenuListText,
    kInputWeekTemplate,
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

  // Windows' locale en-US, which Chrome of every Persona's locale formats
  // for (locale_win.h). Blink's Create() makes one for the language of
  // Chrome's interface, and its feature LangAttributeAwareFormControlUI, off
  // in Chrome, would make one for an element's language.
  static std::unique_ptr<Locale> Create();
  static Locale& DefaultLocale();

  std::u16string QueryString(StringId id) const;
  std::u16string QueryString(StringId id, std::u16string_view parameter) const;
  std::u16string QueryString(StringId id,
                             std::u16string_view parameter1,
                             std::u16string_view parameter2) const;
  std::u16string ValidationMessageTooLongText(size_t value_length,
                                              int max_length);
  std::u16string ValidationMessageTooShortText(size_t value_length,
                                               int min_length);

  // Converts the specified number string to another number string localized
  // for this Locale locale. The input string must conform to HTML
  // floating-point numbers, and is not empty.
  std::u16string ConvertToLocalizedNumber(std::u16string_view input);

  // Converts the specified localized number string to a number string in the
  // HTML floating-point number format. The input string is provided by a end
  // user, and might not be a number string. It's ok that the function returns
  // a string which does not conform to the HTML floating-point number format,
  // callers of this function are responsible to check the format of the
  // resultant string.
  std::u16string ConvertFromLocalizedNumber(std::u16string_view localized);

  // Remove characters from `input` if a character is not included in
  // locale-specific number characters and `standard_chars`.
  std::u16string StripInvalidNumberCharacters(
      std::u16string_view input,
      std::u16string_view standard_chars);

  // Returns localized decimal separator, e.g. "." for English, "," for French.
  const std::u16string& LocalizedDecimalSeparator();

  // Does the locale use single character filtering to do additional number
  // input validation?
  bool UsesSingleCharNumberFiltering() const;

  // Is the character a sign prefix? Accepts both of standard -+ and localized
  // signs.
  bool IsSignPrefix(char16_t ch) const;

  // Are there 2 sign characters in a string? Accepts both of standard -+ and
  // localized signs.
  bool HasTwoSignChars(std::u16string_view str) const;

  // Is there a sign character that is not after an "E". Accepts both of
  // standard -+ and localized signs.
  bool HasSignNotAfterE(std::u16string_view str) const;

  // Is the character a digit? Accepts both of standard 0-9 and localized
  // digits.
  bool IsDigit(char16_t ch) const;

  // Is the character a decimal separator? Accepts both of standard dot and
  // localized separator.
  bool IsDecimalSeparator(char16_t ch);

  // Is there a decimal separator in a string? Accepts both of standard dot and
  // localized separator.
  bool HasDecimalSeparator(std::u16string_view str);

  // Returns date format in Unicode TR35 LDML[1] containing day of month,
  // month, and year, e.g. "dd/mm/yyyy"
  // [1] LDML http://unicode.org/reports/tr35/#Date_Format_Patterns
  virtual std::u16string DateFormat() = 0;

  // Returns a year-month format in Unicode TR35 LDML.
  virtual std::u16string MonthFormat() = 0;

  // Returns a year-month format using short month label in Unicode TR35 LDML.
  virtual std::u16string ShortMonthFormat() = 0;

  // Returns time format in Unicode TR35 LDML[1] containing hour, minute, and
  // second with optional period(AM/PM), e.g. "h:mm:ss a"
  // [1] LDML http://unicode.org/reports/tr35/#Date_Format_Patterns
  virtual std::u16string TimeFormat() = 0;

  // Returns time format in Unicode TR35 LDML containing hour, and minute
  // with optional period(AM/PM), e.g. "h:mm a"
  // Note: Some platforms return same value as timeFormat().
  virtual std::u16string ShortTimeFormat() = 0;

  // Returns a date-time format in Unicode TR35 LDML. It should have a seconds
  // field.
  virtual std::u16string DateTimeFormatWithSeconds() = 0;

  // Returns a date-time format in Unicode TR35 LDML. It should have no seconds
  // field.
  virtual std::u16string DateTimeFormatWithoutSeconds() = 0;

  // WeekFormatInLdml() returns week and year format in LDML, Unicode
  // technical standard 35, Locale Data Markup Language, e.g. "'Week' ww, yyyy"
  std::u16string WeekFormatInLdml();

  // Returns a vector of string of which size is 12. The first item is a
  // localized string of Jan and the last item is a localized string of
  // Dec. These strings should be short.
  virtual const std::vector<std::u16string>& ShortMonthLabels() = 0;

  // Returns a vector of string of which size is 12. The first item is a
  // stand-alone localized string of January and the last item is a
  // stand-alone localized string of December. These strings should not be
  // abbreviations.
  virtual const std::vector<std::u16string>& StandAloneMonthLabels() = 0;

  // Stand-alone month version of shortMonthLabels.
  virtual const std::vector<std::u16string>& ShortStandAloneMonthLabels() = 0;

  // Returns localized period field(AM/PM) strings.
  virtual const std::vector<std::u16string>& TimeAmPmLabels() = 0;

  // Returns a vector of string of which size is 12. The first item is a
  // localized string of January, and the last item is a localized string of
  // December. These strings should not be abbreviations.
  virtual const std::vector<std::u16string>& MonthLabels() = 0;

  enum FormatType {
    kFormatTypeUnspecified,
    kFormatTypeShort,
    kFormatTypeMedium
  };

  // Serializes the specified date into a formatted date string to
  // display to the user. If an implementation doesn't support
  // localized dates the function should return an empty string.
  // FormatType can be used to specify if you want the short format.
  std::u16string FormatDateTime(
      const DateComponents& date,
      FormatType format_type = kFormatTypeUnspecified);

  Locale(const Locale&) = delete;
  Locale& operator=(const Locale&) = delete;
  virtual ~Locale();

 protected:
  enum {
    // 0-9 for digits.
    kDecimalSeparatorIndex = 10,
    kGroupSeparatorIndex = 11,
    kDecimalSymbolsSize
  };

  Locale();
  virtual void InitializeLocaleData() = 0;
  void SetLocaleData(
      const std::array<std::u16string, kDecimalSymbolsSize>& symbols,
      std::u16string_view positive_prefix,
      std::u16string_view positive_suffix,
      std::u16string_view negative_prefix,
      std::u16string_view negative_suffix);

 private:
  bool DetectSignAndGetDigitRange(std::u16string_view input,
                                  bool& is_negative,
                                  size_t& start_index,
                                  size_t& end_index) const;
  size_t MatchedDecimalSymbolIndex(std::u16string_view input,
                                   size_t& position) const;

  std::array<std::u16string, kDecimalSymbolsSize> decimal_symbols_;
  std::u16string positive_prefix_;
  std::u16string positive_suffix_;
  std::u16string negative_prefix_;
  std::u16string negative_suffix_;
  std::u16string acceptable_number_characters_;
  bool has_locale_data_ = false;
  bool uses_single_char_number_filtering_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_PLATFORM_LOCALE_H_
