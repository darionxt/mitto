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
// Copyright 2024 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What shaping asks of a character beside the fonts, from ICU's data of
// Unicode, which is Chrome's.
//
// Upstream: third_party/blink/renderer/platform/text/character.h
// Upstream: third_party/blink/renderer/platform/text/character.cc
// Upstream: third_party/blink/renderer/platform/text/character_emoji.cc
// Upstream: third_party/blink/renderer/platform/text/character_property_data.h
// Upstream: third_party/blink/renderer/platform/text/character_property_data_generator.cc
// Upstream: third_party/blink/renderer/platform/text/character_variation_sequences.cc
// Upstream: third_party/blink/renderer/platform/text/east_asian_spacing_type.h

#ifndef MITTO_FONTS_CHARACTER_H_
#define MITTO_FONTS_CHARACTER_H_

#include "third_party/icu/source/common/unicode/uchar.h"

namespace mitto::fonts {

inline constexpr UChar32 kSpace = 0x0020;
inline constexpr UChar32 kZeroWidthNonJoiner = 0x200C;
inline constexpr UChar32 kZeroWidthJoiner = 0x200D;
inline constexpr UChar32 kLineSeparator = 0x2028;
inline constexpr UChar32 kParagraphSeparator = 0x2029;
inline constexpr UChar32 kCombiningEnclosingCircleBackslash = 0x20E0;
inline constexpr UChar32 kCombiningEnclosingKeycap = 0x20E3;
inline constexpr UChar32 kIdeographicSpace = 0x3000;
inline constexpr UChar32 kVariationSelector15 = 0xFE0E;
inline constexpr UChar32 kVariationSelector16 = 0xFE0F;
inline constexpr UChar32 kReplacementCharacter = 0xFFFD;
inline constexpr UChar32 kCancelTag = 0xE007F;

inline constexpr bool IsInRange(UChar32 character,
                                UChar32 lower_bound,
                                UChar32 upper_bound) {
  return character >= lower_bound && character <= upper_bound;
}

inline bool IsUnicodeVariationSelector(UChar32 character) {
  // http://www.unicode.org/Public/UCD/latest/ucd/StandardizedVariants.html

  // MONGOLIAN FREE VARIATION SELECTOR ONE to THREE
  return IsInRange(character, 0x180B, 0x180D) ||
         // VARIATION SELECTOR-1 to 16
         IsInRange(character, 0xFE00, 0xFE0F) ||
         // VARIATION SELECTOR-17 to 256
         IsInRange(character, 0xE0100, 0xE01EF);
}

inline bool IsUnicodeEmojiVariationSelector(UChar32 character) {
  // https://www.unicode.org/Public/emoji/5.0/emoji-variation-sequences.txt
  // VARIATION SELECTOR-15 to 16
  return character == kVariationSelector15 || character == kVariationSelector16;
}

bool IsEmoji(UChar32 character);
// Default presentation style according to:
// http://www.unicode.org/reports/tr51/#Presentation_Style
bool IsEmojiTextDefault(UChar32 character);
bool IsEmojiEmojiDefault(UChar32 character);
// With the reserved ranges in blocks largely associated with emoji characters.
// This allows handling future Emoji code points.
bool IsEmojiIncludingReserved(UChar32 character);
bool IsEmojiModifierBase(UChar32 character);
// Unicode's Extended_Pictographic, which joins emoji into one grapheme cluster
// across a ZWJ.
bool IsExtendedPictographic(UChar32 character);
inline constexpr bool IsEmojiKeycapBase(UChar32 character) {
  return IsInRange(character, '0', '9') || character == '#' || character == '*';
}
inline constexpr bool IsEmojiModifier(UChar32 character) {
  return IsInRange(character, 0x1F3FB, 0x1F3FF);
}
inline constexpr bool IsRegionalIndicator(UChar32 character) {
  return IsInRange(character, 0x1F1E6, 0x1F1FF);
}
// http://www.unicode.org/reports/tr51/proposed.html#flag-emoji-tag-sequences
inline constexpr bool IsEmojiTagSequence(UChar32 character) {
  return IsInRange(character, 0xE0030, 0xE0039) ||
         IsInRange(character, 0xE0061, 0xE007A);
}
bool MaybeEmojiPresentation(UChar32 character);

// Whether a selector asks for an emoji in text or in emoji presentation. Blink
// asks the fonts for the other sequences of Unicode too, the standardized and
// the ideographic ones, but the Machine's fonts do not tell which glyphs they
// have for these, so that they count for nothing (docs/runtime.md).
inline bool IsEmojiVariationSequence(UChar32 character, UChar32 selector) {
  return IsUnicodeEmojiVariationSelector(selector) && IsEmoji(character);
}

bool IsCommonOrInheritedScript(UChar32 character);

// https://drafts.csswg.org/css-text-4/#cursive-script
bool IsCursiveScript(UChar32 character);

// https://unicode.org/reports/tr44/#Default_Ignorable_Code_Point
bool IsDefaultIgnorable(UChar32 character);

inline constexpr bool TreatAsSpace(UChar32 character) {
  return character == kSpace || character == '\t' || character == '\n' ||
         character == 0x00A0;
}

bool TreatAsZeroWidthSpace(UChar32 character);

// Whether a line that is justified may have space on either side of the
// character.
bool IsCjkIdeographOrSymbol(UChar32 character);

inline bool IsGraphemeExtended(UChar32 character) {
  // http://unicode.org/reports/tr29/#Extend
  return u_hasBinaryProperty(character, UCHAR_GRAPHEME_EXTEND);
}

// Whether a character stands upright in `text-orientation: mixed`, by its
// Unicode Vertical_Orientation.
bool IsUprightInMixedVertical(UChar32 character);

inline bool IsGcMark(UChar32 character) {
  return U_GET_GC_MASK(character) & U_GC_M_MASK;
}

// What UTR #59, East Asian Spacing, says of a character, by which
// `text-autospace` puts space between ideographs and other letters.
// https://unicode.org/reports/tr59/
enum class EastAsianSpacingType : uint8_t {
  kOther = 0,
  kNarrow,
  kConditional,
  kWide,
};

EastAsianSpacingType GetEastAsianSpacingType(UChar32 character);

inline bool MayNeedEastAsianSpacing(UChar32 character) {
  // `EastAsianSpacingType::kWide` may need the spacing. U+02C7 is the minimum
  // code point of `kWide`.
  return character >= 0x02C7 && character != 0xFFFC &&
         // U+2000-206F General Punctuation has rather popular characters, such
         // as ZWSP and curly quotation marks. Exclude the largest range of
         // non-`kWide` that include them.
         !IsInRange(character, 0x1200, 0x3004);
}

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_CHARACTER_H_
