// Copyright 2017 The Chromium Authors
// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2013 Google Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/platform/fonts/generic_font_family_settings.cc
// Upstream: third_party/blink/renderer/platform/fonts/font_selector.cc
// Upstream: chrome/browser/ui/prefs/prefs_tab_helper.cc
// Upstream: chrome/app/resources/locale_settings_win.grd
// Upstream: ui/gfx/font_list.cc

#include "mitto/fonts/generic_font_family_settings.h"

#include <optional>

#include "base/strings/string_split.h"

namespace mitto::fonts {

namespace {

enum class Setting {
  kStandard,
  kFixed,
  kSerif,
  kSansSerif,
  kCursive,
  kFantasy,
  kMath,
};

struct FontDefault {
  Setting setting;
  UScriptCode script;
  // A family, or a list of them, which starts with a comma, for the first of
  // them that Windows has or else the first of all.
  std::string_view families;
};

// Chrome leaves out the defaults of its own language's script, which for the
// Persona's is Latin, and none of these is for Latin.
constexpr FontDefault kFontDefaults[] = {
    {Setting::kStandard, USCRIPT_COMMON, "Times New Roman"},
    // Consolas looks better than Courier New with ClearType, which Windows has
    // on (IDS_FIXED_FONT_FAMILY_ALT_WIN).
    {Setting::kFixed, USCRIPT_COMMON, "Consolas"},
    {Setting::kSerif, USCRIPT_COMMON, "Times New Roman"},
    {Setting::kSansSerif, USCRIPT_COMMON, "Arial"},
    {Setting::kCursive, USCRIPT_COMMON, "Comic Sans MS"},
    {Setting::kFantasy, USCRIPT_COMMON, "Impact"},
    {Setting::kMath, USCRIPT_COMMON, "Cambria Math"},
    {Setting::kStandard, USCRIPT_KATAKANA_OR_HIRAGANA,
     ",Noto Sans JP,Noto Sans CJK JP,Meiryo,Yu Gothic"},
    {Setting::kFixed, USCRIPT_KATAKANA_OR_HIRAGANA, ",BIZ UDGothic,MS Gothic"},
    {Setting::kSerif, USCRIPT_KATAKANA_OR_HIRAGANA,
     ",Noto Serif JP,Noto Serif CJK JP,Yu Mincho,MS PMincho"},
    {Setting::kSansSerif, USCRIPT_KATAKANA_OR_HIRAGANA,
     ",Noto Sans JP,Noto Sans CJK JP,Meiryo,Yu Gothic"},
    {Setting::kStandard, USCRIPT_HANGUL,
     ",Noto Sans KR,Noto Sans CJK KR,Malgun Gothic"},
    {Setting::kFixed, USCRIPT_HANGUL, "Gulimche"},
    {Setting::kSerif, USCRIPT_HANGUL,
     ",Noto Serif KR,Noto Serif CJK KR,Batang"},
    {Setting::kSansSerif, USCRIPT_HANGUL,
     ",Noto Sans KR,Noto Sans CJK KR,Malgun Gothic"},
    {Setting::kCursive, USCRIPT_HANGUL, "Gungsuh"},
    {Setting::kStandard, USCRIPT_SIMPLIFIED_HAN,
     ",Noto Sans SC,Noto Sans CJK SC,Microsoft YaHei"},
    {Setting::kFixed, USCRIPT_SIMPLIFIED_HAN, "NSimsun"},
    {Setting::kSerif, USCRIPT_SIMPLIFIED_HAN,
     ",Noto Serif SC,Noto Serif CJK SC,Simsun"},
    {Setting::kSansSerif, USCRIPT_SIMPLIFIED_HAN,
     ",Noto Sans SC,Noto Sans CJK SC,Microsoft YaHei"},
    {Setting::kCursive, USCRIPT_SIMPLIFIED_HAN, "KaiTi"},
    {Setting::kStandard, USCRIPT_TRADITIONAL_HAN,
     ",Noto Sans TC,Noto Sans CJK TC,Microsoft JhengHei"},
    {Setting::kFixed, USCRIPT_TRADITIONAL_HAN, "MingLiU"},
    {Setting::kSerif, USCRIPT_TRADITIONAL_HAN,
     ",Noto Serif TC,Noto Serif CJK TC,PMingLiU"},
    {Setting::kSansSerif, USCRIPT_TRADITIONAL_HAN,
     ",Noto Sans TC,Noto Sans CJK TC,Microsoft JhengHei"},
    {Setting::kCursive, USCRIPT_TRADITIONAL_HAN, "DFKai-SB"},
    {Setting::kStandard, USCRIPT_DEVANAGARI, "Nirmala UI"},
    {Setting::kFixed, USCRIPT_DEVANAGARI, "Consolas"},
    {Setting::kSerif, USCRIPT_DEVANAGARI, "Nirmala UI"},
    {Setting::kSansSerif, USCRIPT_DEVANAGARI, "Nirmala UI"},
    {Setting::kFixed, USCRIPT_ARABIC, "Courier New"},
    {Setting::kSansSerif, USCRIPT_ARABIC, "Segoe UI"},
    {Setting::kStandard, USCRIPT_CYRILLIC, "Times New Roman"},
    {Setting::kFixed, USCRIPT_CYRILLIC, "Courier New"},
    {Setting::kSerif, USCRIPT_CYRILLIC, "Times New Roman"},
    {Setting::kSansSerif, USCRIPT_CYRILLIC, "Arial"},
    {Setting::kStandard, USCRIPT_GREEK, "Times New Roman"},
    {Setting::kFixed, USCRIPT_GREEK, "Courier New"},
    {Setting::kSerif, USCRIPT_GREEK, "Times New Roman"},
    {Setting::kSansSerif, USCRIPT_GREEK, "Arial"},
};

// gfx::FontList::FirstAvailableOrFirst().
std::string_view FirstAvailableOrFirst(std::string_view families,
                                       IsFontPresentFunction is_font_present) {
  if (!families.starts_with(',')) {
    return families;
  }
  const std::vector<std::string_view> names = base::SplitStringPiece(
      families, ",", base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY);
  for (const std::string_view name : names) {
    if (is_font_present(name)) {
      return name;
    }
  }
  return names.front();
}

std::string_view GenericFontFamilyForScript(
    Setting setting,
    UScriptCode script,
    IsFontPresentFunction is_font_present) {
  std::string_view common;
  for (const FontDefault& entry : kFontDefaults) {
    if (entry.setting != setting) {
      continue;
    }
    if (entry.script == script) {
      return FirstAvailableOrFirst(entry.families, is_font_present);
    }
    if (entry.script == USCRIPT_COMMON) {
      common = entry.families;
    }
  }
  return common;
}

std::optional<Setting> SettingOf(std::u16string_view generic_family) {
  if (generic_family == u"-webkit-standard") {
    return Setting::kStandard;
  }
  if (generic_family == u"serif") {
    return Setting::kSerif;
  }
  if (generic_family == u"sans-serif") {
    return Setting::kSansSerif;
  }
  if (generic_family == u"cursive") {
    return Setting::kCursive;
  }
  if (generic_family == u"fantasy") {
    return Setting::kFantasy;
  }
  if (generic_family == u"monospace") {
    return Setting::kFixed;
  }
  if (generic_family == u"math") {
    return Setting::kMath;
  }
  return std::nullopt;
}

}  // namespace

std::string_view FamilyNameFromSettings(std::u16string_view generic_family,
                                        FontDescription::GenericFamily generic,
                                        UScriptCode script,
                                        IsFontPresentFunction is_font_present) {
  const std::optional<Setting> setting =
      generic == FontDescription::GenericFamily::kStandard
          ? Setting::kStandard
          : SettingOf(generic_family);
  if (!setting) {
    return {};
  }
  return GenericFontFamilyForScript(*setting, script, is_font_present);
}

std::string_view StandardFontFamilyName() {
  return GenericFontFamilyForScript(Setting::kStandard, USCRIPT_COMMON,
                                    [](std::string_view) { return true; });
}

}  // namespace mitto::fonts
