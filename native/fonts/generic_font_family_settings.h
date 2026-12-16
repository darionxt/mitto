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
// The families that CSS's generic families stand for in Chrome on Windows,
// by the script of the page's language: the browser's defaults, which a user
// can change in its settings and the Machine's has not.
//
// Upstream: third_party/blink/renderer/platform/fonts/generic_font_family_settings.h
// Upstream: third_party/blink/renderer/platform/fonts/font_selector.cc
// Upstream: chrome/browser/ui/prefs/prefs_tab_helper.cc
// Upstream: chrome/app/resources/locale_settings_win.grd

#ifndef MITTO_FONTS_GENERIC_FONT_FAMILY_SETTINGS_H_
#define MITTO_FONTS_GENERIC_FONT_FAMILY_SETTINGS_H_

#include <string_view>

#include "mitto/fonts/font_description.h"
#include "mitto/fonts/font_fallback_win.h"

namespace mitto::fonts {

// The family of the keyword `generic_family`, such as u"sans-serif", for a
// script. Empty if Chrome gives the keyword none, such as u"ui-serif", and for
// u"system-ui", which names the font of Windows' menus instead.
std::string_view FamilyNameFromSettings(std::u16string_view generic_family,
                                        FontDescription::GenericFamily generic,
                                        UScriptCode script,
                                        IsFontPresentFunction is_font_present);

// FontBuilder::StandardFontFamilyName(): the one family of a style that names
// none, whatever the script.
std::string_view StandardFontFamilyName();

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_GENERIC_FONT_FAMILY_SETTINGS_H_
