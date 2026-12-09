// Copyright (C) 2012 Google Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/platform/text/locale_win.cc

#include "mitto/dom/locale_win.h"

#include <array>

#include "base/check_op.h"
#include "base/memory/ptr_util.h"
#include "base/strings/string_util.h"
#include "mitto/dom/date_time_format.h"

namespace mitto {

namespace {

// What GetLocaleInfo() gives for en-US on Windows 11, for each of the LCTYPEs
// that Blink asks it for, where Blink calls it or has the browser's
// WebSandboxSupport call it. Chrome asks for the user's default locale when
// that has the language of Chrome's interface, which takes the user's own
// changes, and for en-US's data as Windows has it otherwise.

// LOCALE_SMONTHNAME1 to LOCALE_SMONTHNAME12.
std::vector<std::u16string> GetMonthLabels() {
  return {u"January",   u"February", u"March",    u"April",
          u"May",       u"June",     u"July",     u"August",
          u"September", u"October",  u"November", u"December"};
}

// LOCALE_SABBREVMONTHNAME1 to LOCALE_SABBREVMONTHNAME12.
std::vector<std::u16string> GetShortMonthLabels() {
  return {u"Jan", u"Feb", u"Mar", u"Apr", u"May", u"Jun",
          u"Jul", u"Aug", u"Sep", u"Oct", u"Nov", u"Dec"};
}

// LOCALE_S1159 and LOCALE_S2359.
std::vector<std::u16string> GetTimeAmPmLabels() {
  return {u"AM", u"PM"};
}

// LOCALE_SSHORTDATE.
std::u16string GetShortDate() {
  return u"M/d/yyyy";
}

// LOCALE_SYEARMONTH.
std::u16string GetYearMonth() {
  return u"MMMM yyyy";
}

// LOCALE_STIMEFORMAT.
std::u16string GetTimeFormat() {
  return u"h:mm:ss tt";
}

// LOCALE_SSHORTTIME.
std::u16string GetShortTime() {
  return u"h:mm tt";
}

// The number data, which Blink reads in InitializeLocaleData() below.
struct DigitsAndSigns {
  // LOCALE_IDIGITSUBSTITUTION.
  unsigned digit_substitution;
  // LOCALE_SNATIVEDIGITS, which Blink reads only for a digit substitution
  // other than 0 to 9.
  std::u16string_view digits;
  // LOCALE_SDECIMAL.
  std::u16string_view decimal;
  // LOCALE_STHOUSAND.
  std::u16string_view thousand;
  // LOCALE_SNEGATIVESIGN.
  std::u16string_view negative_sign;
  // LOCALE_INEGNUMBER.
  unsigned negnumber;
};

DigitsAndSigns GetDigitsAndSigns() {
  return {.digit_substitution = 1,
          .digits = u"0123456789",
          .decimal = u".",
          .thousand = u",",
          .negative_sign = u"-",
          .negnumber = 1};
}

// Helpers
size_t CountContinuousLetters(std::u16string_view format, size_t index) {
  size_t count = 1;
  char16_t reference = format[index];
  while (index + 1 < format.length()) {
    if (format[++index] != reference) {
      break;
    }
    ++count;
  }
  return count;
}

void CommitLiteralToken(std::u16string& literal_buffer,
                        std::u16string& converted) {
  if (literal_buffer.empty()) {
    return;
  }
  date_time_format::QuoteAndAppend(literal_buffer, converted);
  literal_buffer.clear();
}

// This function converts Windows date/time pattern format [1][2] into LDML date
// format pattern [3].
//
// i.e.
//   We set h, H, m, s, d, dd, M, or y as is. They have same meaning in both of
//   Windows and LDML.
//   We need to convert the following patterns:
//     t -> a
//     tt -> a
//     ddd -> EEE
//     dddd -> EEEE
//     g -> G
//     gg -> ignore
//
// [1] http://msdn.microsoft.com/en-us/library/dd317787(v=vs.85).aspx
// [2] http://msdn.microsoft.com/en-us/library/dd318148(v=vs.85).aspx
// [3] LDML http://unicode.org/reports/tr35/tr35-6.html#Date_Format_Patterns
std::u16string ConvertWindowsDateTimeFormat(std::u16string_view format) {
  std::u16string converted;
  std::u16string literal_buffer;
  bool in_quote = false;
  bool last_quote_can_be_literal = false;
  for (size_t i = 0; i < format.length(); ++i) {
    char16_t ch = format[i];
    if (in_quote) {
      if (ch == '\'') {
        in_quote = false;
        DCHECK(i);
        if (last_quote_can_be_literal && format[i - 1] == '\'') {
          literal_buffer.push_back('\'');
          last_quote_can_be_literal = false;
        } else {
          last_quote_can_be_literal = true;
        }
      } else {
        literal_buffer.push_back(ch);
      }
      continue;
    }

    if (ch == '\'') {
      in_quote = true;
      if (last_quote_can_be_literal && i > 0 && format[i - 1] == '\'') {
        literal_buffer.push_back(ch);
        last_quote_can_be_literal = false;
      } else {
        last_quote_can_be_literal = true;
      }
    } else if (base::IsAsciiAlpha(ch)) {
      CommitLiteralToken(literal_buffer, converted);
      size_t symbol_start = i;
      size_t count = CountContinuousLetters(format, i);
      i += count - 1;
      if (ch == 'h' || ch == 'H' || ch == 'm' || ch == 's' || ch == 'M' ||
          ch == 'y') {
        converted.append(format.substr(symbol_start, count));
      } else if (ch == 'd') {
        if (count <= 2) {
          converted.append(format.substr(symbol_start, count));
        } else if (count == 3) {
          converted.append(u"EEE");
        } else {
          converted.append(u"EEEE");
        }
      } else if (ch == 'g') {
        if (count == 1) {
          converted.push_back('G');
        } else {
          // gg means imperial era in Windows.
          // Just ignore it.
        }
      } else if (ch == 't') {
        converted.push_back('a');
      } else {
        literal_buffer.append(format.substr(symbol_start, count));
      }
    } else {
      literal_buffer.push_back(ch);
    }
  }
  CommitLiteralToken(literal_buffer, converted);
  return converted;
}

}  // namespace

std::unique_ptr<Locale> Locale::Create() {
  return LocaleWin::Create();
}

inline LocaleWin::LocaleWin() = default;

std::unique_ptr<LocaleWin> LocaleWin::Create() {
  return base::WrapUnique(new LocaleWin());
}

LocaleWin::~LocaleWin() = default;

const std::vector<std::u16string>& LocaleWin::MonthLabels() {
  if (month_labels_.empty()) {
    month_labels_ = GetMonthLabels();
  }
  return month_labels_;
}

std::u16string LocaleWin::DateFormat() {
  if (!date_format_) {
    date_format_ = ConvertWindowsDateTimeFormat(GetShortDate());
  }
  return *date_format_;
}

std::u16string LocaleWin::MonthFormat() {
  if (!month_format_) {
    month_format_ = ConvertWindowsDateTimeFormat(GetYearMonth());
  }
  return *month_format_;
}

std::u16string LocaleWin::ShortMonthFormat() {
  if (!short_month_format_) {
    std::u16string format = ConvertWindowsDateTimeFormat(GetYearMonth());
    base::ReplaceSubstringsAfterOffset(&format, 0, u"MMMM", u"MMM");
    short_month_format_ = std::move(format);
  }
  return *short_month_format_;
}

std::u16string LocaleWin::TimeFormat() {
  if (!time_format_with_seconds_) {
    time_format_with_seconds_ = ConvertWindowsDateTimeFormat(GetTimeFormat());
  }
  return *time_format_with_seconds_;
}

std::u16string LocaleWin::ShortTimeFormat() {
  if (!time_format_without_seconds_) {
    time_format_without_seconds_ = ConvertWindowsDateTimeFormat(GetShortTime());
  }
  return *time_format_without_seconds_;
}

std::u16string LocaleWin::DateTimeFormatWithSeconds() {
  if (date_time_format_with_seconds_) {
    return *date_time_format_with_seconds_;
  }
  std::u16string builder;
  builder.append(DateFormat());
  builder.push_back(' ');
  builder.append(TimeFormat());
  date_time_format_with_seconds_ = builder;
  return *date_time_format_with_seconds_;
}

std::u16string LocaleWin::DateTimeFormatWithoutSeconds() {
  if (date_time_format_without_seconds_) {
    return *date_time_format_without_seconds_;
  }
  std::u16string builder;
  builder.append(DateFormat());
  builder.push_back(' ');
  builder.append(ShortTimeFormat());
  date_time_format_without_seconds_ = builder;
  return *date_time_format_without_seconds_;
}

const std::vector<std::u16string>& LocaleWin::ShortMonthLabels() {
  if (short_month_labels_.empty()) {
    short_month_labels_ = GetShortMonthLabels();
  }
  return short_month_labels_;
}

const std::vector<std::u16string>& LocaleWin::StandAloneMonthLabels() {
  // Windows doesn't provide a way to get stand-alone month labels.
  return MonthLabels();
}

const std::vector<std::u16string>& LocaleWin::ShortStandAloneMonthLabels() {
  // Windows doesn't provide a way to get stand-alone month labels.
  return ShortMonthLabels();
}

const std::vector<std::u16string>& LocaleWin::TimeAmPmLabels() {
  if (time_ampm_labels_.empty()) {
    time_ampm_labels_ = GetTimeAmPmLabels();
  }
  return time_ampm_labels_;
}

void LocaleWin::InitializeLocaleData() {
  if (did_initialize_number_data_) {
    return;
  }
  // LOCALE_IDIGITSUBSTITUTION values from:
  // https://learn.microsoft.com/en-us/windows/win32/intl/locale-idigitsubstitution
  enum DigitSubstitution {
    kDigitSubstitutionContext = 0,
    kDigitSubstitution0to9 = 1,
    kDigitSubstitutionNative = 2,
  };
  // LOCALE_INEGNUMBER constants from:
  // https://learn.microsoft.com/en-us/windows/win32/intl/locale-ineg-constants
  enum NegativeFormat {
    kNegativeFormatParenthesis = 0,
    kNegativeFormatSignPrefix = 1,
    kNegativeFormatSignSpacePrefix = 2,
    kNegativeFormatSignSuffix = 3,
    kNegativeFormatSpaceSignSuffix = 4,
  };

  const DigitsAndSigns init_data = GetDigitsAndSigns();
  const unsigned digit_substitution = init_data.digit_substitution;
  const std::u16string_view digits = init_data.digits;
  const std::u16string_view decimal = init_data.decimal;
  const std::u16string_view thousand = init_data.thousand;
  const std::u16string_view negative_sign = init_data.negative_sign;
  const unsigned negnumber = init_data.negnumber;

  std::array<std::u16string, kDecimalSymbolsSize> symbols;
  if (digit_substitution == kDigitSubstitution0to9) {
    for (size_t i = 0; i < 10; ++i) {
      symbols[i] = std::u16string(1, static_cast<char16_t>('0' + i));
    }
  } else {
    DCHECK_GE(digits.length(), 10u);
    for (size_t i = 0; i < 10; ++i) {
      symbols[i] = std::u16string(digits.substr(i, 1));
    }
  }
  symbols[kDecimalSeparatorIndex] = std::u16string(decimal);
  symbols[kGroupSeparatorIndex] = std::u16string(thousand);

  std::u16string negative_prefix;
  std::u16string negative_suffix;
  switch (negnumber) {
    case kNegativeFormatParenthesis:
      negative_prefix = u"(";
      negative_suffix = u")";
      break;
    case kNegativeFormatSignSpacePrefix:
      negative_prefix = std::u16string(negative_sign) + u" ";
      break;
    case kNegativeFormatSignSuffix:
      negative_suffix = negative_sign;
      break;
    case kNegativeFormatSpaceSignSuffix:
      negative_suffix = u" " + std::u16string(negative_sign);
      break;
    case kNegativeFormatSignPrefix:  // Fall through.
    default:
      negative_prefix = negative_sign;
      break;
  }
  did_initialize_number_data_ = true;
  SetLocaleData(symbols, std::u16string_view(), std::u16string_view(),
                negative_prefix, negative_suffix);
}

}  // namespace mitto
