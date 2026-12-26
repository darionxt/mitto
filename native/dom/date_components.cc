// Copyright (C) 2009 Google Inc. All rights reserved.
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
// Copyright (C) 1999-2000 Harri Porten (porten@kde.org)
// Copyright (C) 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) 2009 Google Inc. All rights reserved.
// Copyright (C) 2007-2009 Torch Mobile, Inc.
// Copyright (C) 2010 &yet, LLC. (nate@andyet.net)
//
// The Original Code is Mozilla Communicator client code, released
// March 31, 1998.
//
// The Initial Developer of the Original Code is
// Netscape Communications Corporation.
// Portions created by the Initial Developer are Copyright (C) 1998
// the Initial Developer. All Rights Reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Lesser General Public
// License as published by the Free Software Foundation; either
// version 2.1 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Lesser General Public License for more details.
//
// You should have received a copy of the GNU Lesser General Public
// License along with this library; if not, write to the Free Software
// Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301 USA
//
// Alternatively, the contents of this file may be used under the terms
// of either the Mozilla Public License Version 1.1, found at
// http://www.mozilla.org/MPL/ (the "MPL") or the GNU General Public
// License Version 2.0, found at http://www.fsf.org/copyleft/gpl.html
// (the "GPL"), in which case the provisions of the MPL or the GPL are
// applicable instead of those above.  If you wish to allow use of your
// version of this file only under the terms of one of those two
// licenses (the MPL or the GPL) and not to allow others to use your
// version of this file under the LGPL, indicate your decision by
// deletingthe provisions above and replace them with the notice and
// other provisions required by the MPL or the GPL, as the case may be.
// If you do not delete the provisions above, a recipient may use your
// version of this file under any of the LGPL, the MPL or the GPL.
//
// Copyright 2006-2008 the V8 project authors. All rights reserved.
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
//       notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
//       copyright notice, this list of conditions and the following
//       disclaimer in the documentation and/or other materials provided
//       with the distribution.
//     * Neither the name of Google Inc. nor the names of its
//       contributors may be used to endorse or promote products derived
//       from this software without specific prior written permission.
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
// Upstream: third_party/blink/renderer/platform/text/date_components.cc
// Upstream: third_party/blink/renderer/platform/wtf/date_math.cc

#include "mitto/dom/date_components.h"

#include <limits.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <string>
#include <string_view>

#include "base/check.h"
#include "base/check_op.h"
#include "base/notreached.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/stringprintf.h"
#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"

namespace mitto {

// The parts of wtf/date_math that DateComponents calls.
namespace {

/* Constants */

constexpr double kMinimumEcmaDateInMs = -8640000000000000.0;
constexpr double kMaximumEcmaDateInMs = 8640000000000000.0;

// Day of year for the first day of each month, where index 0 is January, and
// day 0 is January 1.  First for non-leap years, then for leap years.
static const std::array<std::array<int, 12>, 2> kFirstDayOfMonth = {
    {{0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334},
     {0, 31, 60, 91, 121, 152, 182, 213, 244, 274, 305, 335}}};

bool IsLeapYear(int year) {
  if (year % 4 != 0) {
    return false;
  }
  if (year % 400 == 0) {
    return true;
  }
  if (year % 100 == 0) {
    return false;
  }
  return true;
}

static inline int DaysInYear(int year) {
  return 365 + IsLeapYear(year);
}

static inline double DaysFrom1970ToYear(int year) {
  // The Gregorian Calendar rules for leap years:
  // Every fourth year is a leap year.  2004, 2008, and 2012 are leap years.
  // However, every hundredth year is not a leap year.  1900 and 2100 are not
  // leap years.
  // Every four hundred years, there's a leap year after all.  2000 and 2400 are
  // leap years.

  static const int kLeapDaysBefore1971By4Rule = 1970 / 4;
  static const int kExcludedLeapDaysBefore1971By100Rule = 1970 / 100;
  static const int kLeapDaysBefore1971By400Rule = 1970 / 400;

  const double year_minus_one = year - 1;
  const double years_to_add_by4_rule =
      floor(year_minus_one / 4.0) - kLeapDaysBefore1971By4Rule;
  const double years_to_exclude_by100_rule =
      floor(year_minus_one / 100.0) - kExcludedLeapDaysBefore1971By100Rule;
  const double years_to_add_by400_rule =
      floor(year_minus_one / 400.0) - kLeapDaysBefore1971By400Rule;

  return 365.0 * (year - 1970) + years_to_add_by4_rule -
         years_to_exclude_by100_rule + years_to_add_by400_rule;
}

static double MsToDays(double ms) {
  return base::Milliseconds(ms).InDaysFloored();
}

int MsToYear(double ms) {
  DCHECK(std::isfinite(ms));
  DCHECK_GE(ms, kMinimumEcmaDateInMs);
  DCHECK_LE(ms, kMaximumEcmaDateInMs);
  static constexpr double kMsPerDay = base::Time::kMillisecondsPerDay;
  int approx_year = static_cast<int>(floor(ms / (kMsPerDay * 365.2425)) + 1970);
  double ms_from_approx_year_to1970 =
      kMsPerDay * DaysFrom1970ToYear(approx_year);
  if (ms_from_approx_year_to1970 > ms) {
    return approx_year - 1;
  }
  if (ms_from_approx_year_to1970 + kMsPerDay * DaysInYear(approx_year) <= ms) {
    return approx_year + 1;
  }
  return approx_year;
}

int DayInYear(double ms, int year) {
  return static_cast<int>(MsToDays(ms) - DaysFrom1970ToYear(year));
}

int MonthFromDayInYear(int day_in_year, bool leap_year) {
  const int d = day_in_year;
  int step;

  if (d < (step = 31)) {
    return 0;
  }
  step += (leap_year ? 29 : 28);
  if (d < step) {
    return 1;
  }
  if (d < (step += 31)) {
    return 2;
  }
  if (d < (step += 30)) {
    return 3;
  }
  if (d < (step += 31)) {
    return 4;
  }
  if (d < (step += 30)) {
    return 5;
  }
  if (d < (step += 31)) {
    return 6;
  }
  if (d < (step += 31)) {
    return 7;
  }
  if (d < (step += 30)) {
    return 8;
  }
  if (d < (step += 31)) {
    return 9;
  }
  if (d < (step += 30)) {
    return 10;
  }
  return 11;
}

static inline bool CheckMonth(int day_in_year,
                              int& start_day_of_this_month,
                              int& start_day_of_next_month,
                              int days_in_this_month) {
  start_day_of_this_month = start_day_of_next_month;
  start_day_of_next_month += days_in_this_month;
  return (day_in_year <= start_day_of_next_month);
}

int DayInMonthFromDayInYear(int day_in_year, bool leap_year) {
  const int d = day_in_year;
  int step;
  int next = 30;

  if (d <= next) {
    return d + 1;
  }
  const int days_in_feb = (leap_year ? 29 : 28);
  if (CheckMonth(d, step, next, days_in_feb)) {
    return d - step;
  }
  if (CheckMonth(d, step, next, 31)) {
    return d - step;
  }
  if (CheckMonth(d, step, next, 30)) {
    return d - step;
  }
  if (CheckMonth(d, step, next, 31)) {
    return d - step;
  }
  if (CheckMonth(d, step, next, 30)) {
    return d - step;
  }
  if (CheckMonth(d, step, next, 31)) {
    return d - step;
  }
  if (CheckMonth(d, step, next, 31)) {
    return d - step;
  }
  if (CheckMonth(d, step, next, 30)) {
    return d - step;
  }
  if (CheckMonth(d, step, next, 31)) {
    return d - step;
  }
  if (CheckMonth(d, step, next, 30)) {
    return d - step;
  }
  step = next;
  return d - step;
}

int DayInYear(int year, int month, int day) {
  return kFirstDayOfMonth[IsLeapYear(year)][month] + day - 1;
}

double DateToDaysFrom1970(int year, int month, int day) {
  year += month / 12;

  month %= 12;
  if (month < 0) {
    month += 12;
    --year;
  }

  double yearday = floor(DaysFrom1970ToYear(year));
  DCHECK((year >= 1970 && yearday >= 0) || (year < 1970 && yearday < 0));
  return yearday + DayInYear(year, month, day);
}

}  // namespace

// HTML5 specification defines minimum week of year is one.
const int DateComponents::kMinimumWeekNumber = 1;

// HTML5 specification defines maximum week of year is 53.
const int DateComponents::kMaximumWeekNumber = 53;

// This is September, since months are 0 based.
static const int kMaximumMonthInMaximumYear = 8;
static const int kMaximumDayInMaximumMonth = 13;
static const int kMaximumWeekInMaximumYear = 37;  // The week of 275760-09-13

static const std::array<int, 12> kDaysInMonth = {31, 28, 31, 30, 31, 30,
                                                 31, 31, 30, 31, 30, 31};

// 'month' is 0-based.
static int MaxDayOfMonth(int year, int month) {
  if (month != 1) {  // February?
    return kDaysInMonth[month];
  }
  return IsLeapYear(year) ? 29 : 28;
}

// 'month' is 0-based.
static int DayOfWeek(int year, int month, int day) {
  int shifted_month = month + 2;
  // 2:January, 3:Feburuary, 4:March, ...

  // Zeller's congruence
  if (shifted_month <= 3) {
    shifted_month += 12;
    year--;
  }
  // 4:March, ..., 14:January, 15:February

  int high_year = year / 100;
  int low_year = year % 100;
  // We add 6 to make the result Sunday-origin.
  int result = (day + 13 * shifted_month / 5 + low_year + low_year / 4 +
                high_year / 4 + 5 * high_year + 6) %
               7;
  return result;
}

int DateComponents::WeekDay() const {
  return DayOfWeek(year_, month_, month_day_);
}

int DateComponents::MaxWeekNumberInYear() const {
  int day = DayOfWeek(year_, 0, 1);  // January 1.
  return day == kThursday || (day == kWednesday && IsLeapYear(year_))
             ? kMaximumWeekNumber
             : kMaximumWeekNumber - 1;
}

static size_t CountDigits(std::u16string_view src, size_t start) {
  size_t index = start;
  for (; index < src.length(); ++index) {
    if (!base::IsAsciiDigit(src[index])) {
      break;
    }
  }
  return index - start;
}

// Very strict integer parser. Do not allow leading or trailing whitespace
// unlike charactersToIntStrict().
static bool ToInt(std::u16string_view src,
                  size_t parse_start,
                  size_t parse_length,
                  int& out) {
  if (parse_start + parse_length > src.length() || !parse_length) {
    return false;
  }
  int value = 0;
  size_t current = parse_start;
  size_t end = current + parse_length;

  // We don't need to handle negative numbers for ISO 8601.
  for (; current < end; ++current) {
    if (!base::IsAsciiDigit(src[current])) {
      return false;
    }
    int digit = src[current] - '0';
    if (value > (INT_MAX - digit) / 10) {  // Check for overflow.
      return false;
    }
    value = value * 10 + digit;
  }
  out = value;
  return true;
}

bool DateComponents::ParseYear(std::u16string_view src,
                               size_t start,
                               size_t& end) {
  size_t digits_length = CountDigits(src, start);
  // Needs at least 4 digits according to the standard.
  if (digits_length < 4) {
    return false;
  }
  int year;
  if (!ToInt(src, start, digits_length, year)) {
    return false;
  }
  if (year < MinimumYear() || year > MaximumYear()) {
    return false;
  }
  year_ = year;
  end = start + digits_length;
  return true;
}

static bool WithinHtmlDateLimits(int year, int month) {
  if (year < DateComponents::MinimumYear()) {
    return false;
  }
  if (year < DateComponents::MaximumYear()) {
    return true;
  }
  return month <= kMaximumMonthInMaximumYear;
}

static bool WithinHtmlDateLimits(int year, int month, int month_day) {
  if (year < DateComponents::MinimumYear()) {
    return false;
  }
  if (year < DateComponents::MaximumYear()) {
    return true;
  }
  if (month < kMaximumMonthInMaximumYear) {
    return true;
  }
  return month_day <= kMaximumDayInMaximumMonth;
}

static bool WithinHtmlDateLimits(int year,
                                 int month,
                                 int month_day,
                                 int hour,
                                 int minute,
                                 int second,
                                 int millisecond) {
  if (year < DateComponents::MinimumYear()) {
    return false;
  }
  if (year < DateComponents::MaximumYear()) {
    return true;
  }
  if (month < kMaximumMonthInMaximumYear) {
    return true;
  }
  if (month_day < kMaximumDayInMaximumMonth) {
    return true;
  }
  if (month_day > kMaximumDayInMaximumMonth) {
    return false;
  }
  // (year, month, monthDay) =
  // (MaximumYear, kMaximumMonthInMaximumYear, kMaximumDayInMaximumMonth)
  return !hour && !minute && !second && !millisecond;
}

bool DateComponents::ParseMonth(std::u16string_view src,
                                size_t start,
                                size_t& end) {
  size_t index;
  if (!ParseYear(src, start, index)) {
    return false;
  }
  if (index >= src.length() || src[index] != '-') {
    return false;
  }
  ++index;

  int month;
  if (!ToInt(src, index, 2, month) || month < 1 || month > 12) {
    return false;
  }
  --month;
  if (!WithinHtmlDateLimits(year_, month)) {
    return false;
  }
  month_ = month;
  end = index + 2;
  type_ = kMonth;
  return true;
}

bool DateComponents::ParseDate(std::u16string_view src,
                               size_t start,
                               size_t& end) {
  size_t index;
  if (!ParseMonth(src, start, index)) {
    return false;
  }
  // '-' and 2-digits are needed.
  if (index + 2 >= src.length()) {
    return false;
  }
  if (src[index] != '-') {
    return false;
  }
  ++index;

  int day;
  if (!ToInt(src, index, 2, day) || day < 1 ||
      day > MaxDayOfMonth(year_, month_)) {
    return false;
  }
  if (!WithinHtmlDateLimits(year_, month_, day)) {
    return false;
  }
  month_day_ = day;
  end = index + 2;
  type_ = kDate;
  return true;
}

bool DateComponents::ParseWeek(std::u16string_view src,
                               size_t start,
                               size_t& end) {
  size_t index;
  if (!ParseYear(src, start, index)) {
    return false;
  }

  // 4 characters ('-' 'W' digit digit) are needed.
  if (index + 3 >= src.length()) {
    return false;
  }
  if (src[index] != '-') {
    return false;
  }
  ++index;
  if (src[index] != 'W') {
    return false;
  }
  ++index;

  int week;
  if (!ToInt(src, index, 2, week) || week < kMinimumWeekNumber ||
      week > MaxWeekNumberInYear()) {
    return false;
  }
  if (year_ == MaximumYear() && week > kMaximumWeekInMaximumYear) {
    return false;
  }
  week_ = week;
  end = index + 2;
  type_ = kWeek;
  return true;
}

bool DateComponents::ParseTime(std::u16string_view src,
                               size_t start,
                               size_t& end) {
  int hour;
  if (!ToInt(src, start, 2, hour) || hour < 0 || hour > 23) {
    return false;
  }
  size_t index = start + 2;
  if (index >= src.length()) {
    return false;
  }
  if (src[index] != ':') {
    return false;
  }
  ++index;

  int minute;
  if (!ToInt(src, index, 2, minute) || minute < 0 || minute > 59) {
    return false;
  }
  index += 2;

  int second = 0;
  int millisecond = 0;
  // Optional second part.
  // Do not return with false because the part is optional.
  if (index + 2 < src.length() && src[index] == ':') {
    if (ToInt(src, index + 1, 2, second) && second >= 0 && second <= 59) {
      index += 3;

      // Optional fractional second part.
      if (index < src.length() && src[index] == '.') {
        size_t digits_length = CountDigits(src, index + 1);
        if (digits_length > 0) {
          ++index;
          bool ok;
          if (digits_length == 1) {
            ok = ToInt(src, index, 1, millisecond);
            millisecond *= 100;
          } else if (digits_length == 2) {
            ok = ToInt(src, index, 2, millisecond);
            millisecond *= 10;
          } else if (digits_length == 3) {
            ok = ToInt(src, index, 3, millisecond);
          } else {  // digits_length >= 4
            return false;
          }
          DCHECK(ok);
          index += digits_length;
        }
      }
    }
  }
  hour_ = hour;
  minute_ = minute;
  second_ = second;
  millisecond_ = millisecond;
  end = index;
  type_ = kTime;
  return true;
}

bool DateComponents::ParseDateTimeLocal(std::u16string_view src,
                                        size_t start,
                                        size_t& end) {
  size_t index;
  if (!ParseDate(src, start, index)) {
    return false;
  }
  if (index >= src.length()) {
    return false;
  }
  if (src[index] != 'T' && src[index] != ' ') {
    return false;
  }
  ++index;
  if (!ParseTime(src, index, end)) {
    return false;
  }
  if (!WithinHtmlDateLimits(year_, month_, month_day_, hour_, minute_, second_,
                            millisecond_)) {
    return false;
  }
  type_ = kDateTimeLocal;
  return true;
}

namespace {

inline double PositiveFmod(double value, double divider) {
  double remainder = fmod(value, divider);
  return remainder < 0 ? remainder + divider : remainder;
}

int ToMillisecondsSinceMidnight(double ms) {
  const double ms_in_day = PositiveFmod(ms, base::Time::kMillisecondsPerDay);
  return base::ClampFloor<int>(ms_in_day);
}

}  // namespace

void DateComponents::SetMillisecondsSinceMidnightInternal(int ms_in_day) {
  DCHECK_GE(ms_in_day, 0);
  // Blink wants less than a day, but a time just below zero, such as -1e-10,
  // rounds up to a whole one. It gives 24:00 in both, which is no valid time.
  DCHECK_LE(ms_in_day, base::Time::kMillisecondsPerDay);
  const std::div_t seconds =
      std::div(ms_in_day, static_cast<int>(base::Time::kMillisecondsPerSecond));
  millisecond_ = seconds.rem;
  const std::div_t minutes =
      std::div(seconds.quot, static_cast<int>(base::Time::kSecondsPerMinute));
  second_ = minutes.rem;
  const std::div_t hours =
      std::div(minutes.quot, static_cast<int>(base::Time::kMinutesPerHour));
  minute_ = hours.rem;
  hour_ = hours.quot;
}

bool DateComponents::SetMillisecondsSinceEpochForDateInternal(double ms) {
  if (ms < kMinimumEcmaDateInMs || ms > kMaximumEcmaDateInMs) {
    return false;
  }
  year_ = MsToYear(ms);
  int year_day = DayInYear(ms, year_);
  month_ = MonthFromDayInYear(year_day, IsLeapYear(year_));
  month_day_ = DayInMonthFromDayInYear(year_day, IsLeapYear(year_));
  return true;
}

bool DateComponents::SetMillisecondsSinceEpochForDate(double ms) {
  type_ = kInvalid;
  if (!std::isfinite(ms)) {
    return false;
  }
  if (!SetMillisecondsSinceEpochForDateInternal(round(ms))) {
    return false;
  }
  if (!WithinHtmlDateLimits(year_, month_, month_day_)) {
    return false;
  }
  type_ = kDate;
  return true;
}

bool DateComponents::SetMillisecondsSinceEpochForDateTimeLocal(double ms) {
  type_ = kInvalid;
  if (!std::isfinite(ms)) {
    return false;
  }
  ms = round(ms);
  SetMillisecondsSinceMidnightInternal(ToMillisecondsSinceMidnight(ms));
  if (!SetMillisecondsSinceEpochForDateInternal(ms)) {
    return false;
  }
  if (!WithinHtmlDateLimits(year_, month_, month_day_, hour_, minute_, second_,
                            millisecond_)) {
    return false;
  }
  type_ = kDateTimeLocal;
  return true;
}

bool DateComponents::SetMillisecondsSinceEpochForMonth(double ms) {
  type_ = kInvalid;
  if (!std::isfinite(ms)) {
    return false;
  }
  if (!SetMillisecondsSinceEpochForDateInternal(round(ms))) {
    return false;
  }
  if (!WithinHtmlDateLimits(year_, month_)) {
    return false;
  }
  type_ = kMonth;
  return true;
}

bool DateComponents::SetMillisecondsSinceMidnight(double ms) {
  type_ = kInvalid;
  if (!std::isfinite(ms)) {
    return false;
  }
  SetMillisecondsSinceMidnightInternal(ToMillisecondsSinceMidnight(ms));
  type_ = kTime;
  return true;
}

bool DateComponents::SetMonthsSinceEpoch(double months) {
  if (!std::isfinite(months)) {
    return false;
  }
  months = round(months);
  double double_month = PositiveFmod(months, 12);
  double double_year = 1970 + (months - double_month) / 12;
  if (double_year < MinimumYear() || MaximumYear() < double_year) {
    return false;
  }
  int year = static_cast<int>(double_year);
  int month = static_cast<int>(double_month);
  if (!WithinHtmlDateLimits(year, month)) {
    return false;
  }
  year_ = year;
  month_ = month;
  type_ = kMonth;
  return true;
}

// Offset from January 1st to Monday of the ISO 8601's first week.
//   ex. If January 1st is Friday, such Monday is 3 days later. Returns 3.
static int OffsetTo1stWeekStart(int year) {
  int offset_to1st_week_start = 1 - DayOfWeek(year, 0, 1);
  if (offset_to1st_week_start <= -4) {
    offset_to1st_week_start += 7;
  }
  return offset_to1st_week_start;
}

bool DateComponents::SetMillisecondsSinceEpochForWeek(double ms) {
  type_ = kInvalid;
  if (!std::isfinite(ms)) {
    return false;
  }
  ms = round(ms);

  // Not in Blink, which gives MsToYear() what a Date can't have too: a DCHECK
  // there ends a debug build, and an int overflows far beyond. All of it is
  // past the years and weeks that are valid, but for the two days that the
  // last valid week has after the last Date.
  constexpr double kEndOfMaximumWeekInMs =
      kMaximumEcmaDateInMs + 2.0 * base::Time::kMillisecondsPerDay;
  if (ms < kMinimumEcmaDateInMs || ms >= kEndOfMaximumWeekInMs) {
    return false;
  }

  year_ = MsToYear(std::min(ms, kMaximumEcmaDateInMs));
  if (year_ < MinimumYear() || year_ > MaximumYear()) {
    return false;
  }

  int year_day = DayInYear(ms, year_);
  int offset = OffsetTo1stWeekStart(year_);
  if (year_day < offset) {
    // The day belongs to the last week of the previous year.
    year_--;
    if (year_ <= MinimumYear()) {
      return false;
    }
    week_ = MaxWeekNumberInYear();
  } else {
    week_ = ((year_day - offset) / 7) + 1;
    if (week_ > MaxWeekNumberInYear()) {
      year_++;
      week_ = 1;
    }
    if (year_ > MaximumYear() ||
        (year_ == MaximumYear() && week_ > kMaximumWeekInMaximumYear)) {
      return false;
    }
  }
  type_ = kWeek;
  return true;
}

bool DateComponents::SetWeek(int year, int week_number) {
  type_ = kInvalid;
  if (year < MinimumYear() || year > MaximumYear()) {
    return false;
  }
  year_ = year;
  if (week_number < 1 || week_number > MaxWeekNumberInYear()) {
    return false;
  }
  week_ = week_number;
  type_ = kWeek;
  return true;
}

base::TimeDelta DateComponents::MillisecondsSinceEpochForTime() const {
  DCHECK(type_ == kTime || type_ == kDateTimeLocal);
  base::TimeDelta time = base::Hours(hour_);
  time += base::Minutes(minute_);
  time += base::Seconds(second_);
  time += base::Milliseconds(millisecond_);
  return time;
}

double DateComponents::MillisecondsSinceEpoch() const {
  base::TimeDelta time;
  switch (type_) {
    case kDate:
      time = base::Days(DateToDaysFrom1970(year_, month_, month_day_));
      break;
    case kDateTimeLocal:
      time = base::Days(DateToDaysFrom1970(year_, month_, month_day_));
      time += MillisecondsSinceEpochForTime();
      break;
    case kMonth:
      time = base::Days(DateToDaysFrom1970(year_, month_, 1));
      break;
    case kTime:
      time = MillisecondsSinceEpochForTime();
      break;
    case kWeek:
      time = base::Days(DateToDaysFrom1970(year_, 0, 1) +
                        OffsetTo1stWeekStart(year_) + (week_ - 1) * 7);
      break;
    case kInvalid:
      NOTREACHED();
  }
  return time.InMillisecondsF();
}

double DateComponents::MonthsSinceEpoch() const {
  DCHECK_EQ(type_, kMonth);
  return (year_ - 1970) * 12 + month_;
}

std::u16string DateComponents::ToStringForTime(SecondFormat format) const {
  DCHECK(type_ == kDateTimeLocal || type_ == kTime);
  SecondFormat effective_format = format;
  if (millisecond_) {
    effective_format = SecondFormat::kMillisecond;
  } else if (format == SecondFormat::kNone && second_) {
    effective_format = SecondFormat::kSecond;
  }

  switch (effective_format) {
    case SecondFormat::kNone:
      return base::ASCIIToUTF16(
          base::StringPrintf("%02d:%02d", hour_, minute_));
    case SecondFormat::kSecond:
      return base::ASCIIToUTF16(
          base::StringPrintf("%02d:%02d:%02d", hour_, minute_, second_));
    case SecondFormat::kMillisecond:
      return base::ASCIIToUTF16(base::StringPrintf(
          "%02d:%02d:%02d.%03d", hour_, minute_, second_, millisecond_));
    default:
      NOTREACHED();
  }
}

std::u16string DateComponents::ToString(SecondFormat format) const {
  switch (type_) {
    case kDate:
      return base::ASCIIToUTF16(
          base::StringPrintf("%04d-%02d-%02d", year_, month_ + 1, month_day_));
    case kDateTimeLocal:
      return base::StrCat(
          {base::ASCIIToUTF16(base::StringPrintf("%04d-%02d-%02dT", year_,
                                                 month_ + 1, month_day_)),
           ToStringForTime(format)});
    case kMonth:
      return base::ASCIIToUTF16(
          base::StringPrintf("%04d-%02d", year_, month_ + 1));
    case kTime:
      return ToStringForTime(format);
    case kWeek:
      return base::ASCIIToUTF16(base::StringPrintf("%04d-W%02d", year_, week_));
    case kInvalid:
      break;
  }
  NOTREACHED();
}

}  // namespace mitto
