// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2011 Google Inc. All rights reserved.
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
// What a page's language says about its fonts: the script whose font settings
// it takes, which of the four kinds of Han fonts its ideographs take, and whose
// rules of a font shape its text.
//
// Upstream: third_party/blink/renderer/platform/text/layout_locale.h
// Upstream: third_party/blink/renderer/platform/text/locale_to_script_mapping.h

#ifndef MITTO_FONTS_LAYOUT_LOCALE_H_
#define MITTO_FONTS_LAYOUT_LOCALE_H_

// clang-format off
#include <hb.h>
// clang-format on

#include <optional>
#include <string>
#include <string_view>

#include "base/containers/span.h"
#include "base/memory/raw_ptr.h"
#include "third_party/icu/source/common/unicode/uscript.h"

namespace mitto::fonts {

class LayoutLocale {
 public:
  // `locale` is a language tag, as `lang` and Accept-Language give it.
  explicit LayoutLocale(std::string_view locale);

  // That of text without a language: the one of Chrome itself, which is English
  // for every Persona.
  static const LayoutLocale& GetDefault();

  // The language tag itself.
  const std::string& LocaleString() const { return string_; }

  // The language whose rules HarfBuzz takes from a font, or null for none.
  // HarfBuzz keeps it for good.
  hb_language_t HarfBuzzLanguage() const { return harfbuzz_language_; }

  // The script for the font settings, USCRIPT_COMMON for a language that Blink
  // does not know.
  UScriptCode GetScriptForFont() const { return script_for_font_; }

  // The script for Han ideographs, and whether the locale tells it. For one
  // that does not, it is USCRIPT_SIMPLIFIED_HAN.
  UScriptCode GetScriptForHan() const;
  bool HasScriptForHan() const { return script_for_han_.has_value(); }

  // Whether the language is one of those that the macrolanguage Chinese has.
  // Blink keeps it once it has been asked for.
  bool IsMacrolanguageChinese() const;

 private:
  std::string string_;
  raw_ptr<const hb_language_impl_t> harfbuzz_language_;
  UScriptCode script_for_font_;
  std::optional<UScriptCode> script_for_han_;
};

// The script for the ideographs of a page in `content_locale`, if it has one:
// the page's, or that of the first of `accept_languages` that tells one, as
// LayoutLocale::LocaleForHan() picks it. The Persona's browser and its Windows
// are in English, which tells none, so it is then nullopt.
std::optional<UScriptCode> ScriptForHan(
    const std::optional<LayoutLocale>& content_locale,
    base::span<const std::string> accept_languages);

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_LAYOUT_LOCALE_H_
