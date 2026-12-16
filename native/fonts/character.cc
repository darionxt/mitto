// Copyright (C) 2014 Google Inc. All rights reserved.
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
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/text/character.h
// Upstream: third_party/blink/renderer/platform/text/character.cc
// Upstream: third_party/blink/renderer/platform/text/character_emoji.cc

#include "mitto/fonts/character.h"

#include "third_party/icu/source/common/unicode/uscript.h"

namespace mitto::fonts {

bool IsEmoji(UChar32 character) {
  return u_hasBinaryProperty(character, UCHAR_EMOJI);
}

bool IsEmojiTextDefault(UChar32 character) {
  return u_hasBinaryProperty(character, UCHAR_EMOJI) &&
         !u_hasBinaryProperty(character, UCHAR_EMOJI_PRESENTATION);
}

bool IsEmojiEmojiDefault(UChar32 character) {
  return u_hasBinaryProperty(character, UCHAR_EMOJI_PRESENTATION);
}

bool IsEmojiIncludingReserved(UChar32 character) {
  // `Extended_Pictographic` is for pictographic symbols, as well as reserved
  // ranges in blocks largely associated with emoji characters. Intersect with
  // `GC=Cn` (Unassigned) to get the reserved ranges.
  // https://unicode.org/reports/tr44/#Extended_Pictographic
  return IsEmoji(character) ||
         (u_charType(character) == U_UNASSIGNED &&
          u_hasBinaryProperty(character, UCHAR_EXTENDED_PICTOGRAPHIC));
}

bool IsEmojiModifierBase(UChar32 character) {
  return u_hasBinaryProperty(character, UCHAR_EMOJI_MODIFIER_BASE);
}

bool MaybeEmojiPresentation(UChar32 character) {
  if (character < 0x80) {
    return IsEmojiKeycapBase(character);
  }
  return character == kZeroWidthJoiner ||
         IsInRange(character, 0x203C, 0x2B55) ||
         IsUnicodeEmojiVariationSelector(character) || character == 0x3030 ||
         character == 0x303D || character == 0x3297 || character == 0x3299 ||
         character >= 0x10000;
}

bool IsCommonOrInheritedScript(UChar32 character) {
  UErrorCode status = U_ZERO_ERROR;
  const UScriptCode script = uscript_getScript(character, &status);
  return U_SUCCESS(status) &&
         (script == USCRIPT_COMMON || script == USCRIPT_INHERITED);
}

bool IsCursiveScript(UChar32 character) {
  UErrorCode status = U_ZERO_ERROR;
  const UScriptCode script = uscript_getScript(character, &status);
  if (U_FAILURE(status)) {
    return false;
  }
  return script == USCRIPT_ARABIC || script == USCRIPT_HANIFI_ROHINGYA ||
         script == USCRIPT_MANDAIC || script == USCRIPT_MONGOLIAN ||
         script == USCRIPT_NKO || script == USCRIPT_PHAGS_PA ||
         script == USCRIPT_SYRIAC;
}

bool IsDefaultIgnorable(UChar32 character) {
  return u_hasBinaryProperty(character, UCHAR_DEFAULT_IGNORABLE_CODE_POINT);
}

bool TreatAsZeroWidthSpace(UChar32 character) {
  constexpr UChar32 kObjectReplacementCharacter = 0xFFFC;
  return character == '\f' || character == '\r' ||
         character == kObjectReplacementCharacter ||
         IsDefaultIgnorable(character) || character == kZeroWidthNonJoiner ||
         character == kZeroWidthJoiner;
}

}  // namespace mitto::fonts
