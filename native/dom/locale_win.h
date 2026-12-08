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
// Blink's Locale on Windows, which takes its patterns of dates and times,
// its names of months and periods, and its digits and signs from Windows'
// data for the locale, as GetLocaleInfo() gives it: here Windows' data for
// en-US, which Chrome of every Persona's locale formats with on Windows. A
// user can change that data in Windows' settings, which a Persona does not.
//
// Upstream: third_party/blink/renderer/platform/text/locale_win.h
// Upstream: third_party/blink/renderer/platform/text/locale_win.cc

#ifndef MITTO_DOM_LOCALE_WIN_H_
#define MITTO_DOM_LOCALE_WIN_H_

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "mitto/dom/platform_locale.h"

namespace mitto {

class LocaleWin final : public Locale {
 public:
  ~LocaleWin() override;
  std::u16string DateFormat() override;
  std::u16string MonthFormat() override;
  std::u16string ShortMonthFormat() override;
  std::u16string TimeFormat() override;
  std::u16string ShortTimeFormat() override;
  std::u16string DateTimeFormatWithSeconds() override;
  std::u16string DateTimeFormatWithoutSeconds() override;
  const std::vector<std::u16string>& MonthLabels() override;
  const std::vector<std::u16string>& ShortMonthLabels() override;
  const std::vector<std::u16string>& StandAloneMonthLabels() override;
  const std::vector<std::u16string>& ShortStandAloneMonthLabels() override;
  const std::vector<std::u16string>& TimeAmPmLabels() override;

 private:
  friend class Locale;  // Can call Create() from Locale::Create().
  static std::unique_ptr<LocaleWin> Create();
  LocaleWin();
  // Locale:
  void InitializeLocaleData() override;

  std::vector<std::u16string> short_month_labels_;
  std::vector<std::u16string> month_labels_;
  std::optional<std::u16string> date_format_;
  std::optional<std::u16string> month_format_;
  std::optional<std::u16string> short_month_format_;
  std::optional<std::u16string> time_format_with_seconds_;
  std::optional<std::u16string> time_format_without_seconds_;
  std::optional<std::u16string> date_time_format_with_seconds_;
  std::optional<std::u16string> date_time_format_without_seconds_;
  std::vector<std::u16string> time_ampm_labels_;
  bool did_initialize_number_data_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_LOCALE_WIN_H_
