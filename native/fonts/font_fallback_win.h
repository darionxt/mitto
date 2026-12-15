// Copyright (c) 2006, 2007, 2008, Google Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/platform/fonts/win/font_fallback_win.h

#ifndef MITTO_FONTS_FONT_FALLBACK_WIN_H_
#define MITTO_FONTS_FONT_FALLBACK_WIN_H_

#include <optional>
#include <string_view>

#include "base/containers/span.h"
#include "base/functional/function_ref.h"
#include "mitto/fonts/font_description.h"
#include "mitto/fonts/font_fallback_priority.h"
#include "third_party/icu/source/common/unicode/uscript.h"
#include "third_party/icu/source/common/unicode/utypes.h"

namespace mitto::fonts {

// Whether the Machine has a family.
using IsFontPresentFunction = base::FunctionRef<bool(std::string_view)>;

struct FallbackFamily {
  std::string_view family;
  // The script that the choice went by, or USCRIPT_INVALID_CODE if it went by
  // the character's emoji style or its block.
  UScriptCode script = USCRIPT_INVALID_CODE;
};

// The family that Chrome on Windows tries first for a character that no family
// of the page has. `han_script` is the script for ideographs, from the page's
// language or Accept-Language, if one tells it.
FallbackFamily GetFallbackFamily(UChar32 character,
                                 FontDescription::GenericFamily generic,
                                 std::optional<UScriptCode> han_script,
                                 FontFallbackPriority fallback_priority,
                                 IsFontPresentFunction is_font_present);

// Whether a character has a script of its own, or stands in a Unicode block of
// one, as some punctuation and marks do.
bool HasLikelyScript(UChar32 character);

// The families that cover much, which Chrome tries after it, for a character of
// the script that GetFallbackFamily() gives.
base::span<const char* const> GetPanUnicodeFonts(UScriptCode script);

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_FONT_FALLBACK_WIN_H_
