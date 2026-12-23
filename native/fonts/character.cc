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
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/text/character.h
// Upstream: third_party/blink/renderer/platform/text/character.cc
// Upstream: third_party/blink/renderer/platform/text/character_emoji.cc
// Upstream: third_party/blink/renderer/platform/text/character_property_data.h
// Upstream: third_party/blink/renderer/platform/text/character_property_data_generator.cc

#include "mitto/fonts/character.h"

#include <stddef.h>
#include <stdint.h>

#include <array>
#include <string_view>

#include "base/check.h"
#include "base/no_destructor.h"
#include "third_party/icu/source/common/unicode/uniset.h"
#include "third_party/icu/source/common/unicode/uscript.h"
#include "third_party/icu/source/common/unicode/utf16.h"

namespace mitto::fonts {

namespace {

constexpr auto kCjkIdeographsAndSymbols = std::to_array<UChar32>(
    {// 0x2C7 Caron, Mandarin Chinese 3rd Tone
     0x2C7,
     // 0x2CA Modifier Letter Acute Accent, Mandarin Chinese 2nd Tone
     0x2CA,
     // 0x2CB Modifier Letter Grave Access, Mandarin Chinese 4th Tone
     0x2CB,
     // 0x2D9 Dot Above, Mandarin Chinese 5th Tone
     0x2D9, 0x2020, 0x2021, 0x2030, 0x203B, 0x203C, 0x2042, 0x2047, 0x2048,
     0x2049, 0x2051, 0x20DD, 0x20DE, 0x2100, 0x2103, 0x2105, 0x2109, 0x210A,
     0x2113, 0x2116, 0x2121, 0x212B, 0x213B, 0x2150, 0x2151, 0x2152, 0x217F,
     0x2189, 0x2307, 0x2312, 0x23CE, 0x2423, 0x25A0, 0x25A1, 0x25A2, 0x25AA,
     0x25AB, 0x25B1, 0x25B2, 0x25B3, 0x25B6, 0x25B7, 0x25BC, 0x25BD, 0x25C0,
     0x25C1, 0x25C6, 0x25C7, 0x25C9, 0x25CB, 0x25CC, 0x25EF, 0x2605, 0x2606,
     0x260E, 0x2616, 0x2617, 0x26A0, 0x2713, 0x271A, 0x273F, 0x2740, 0x2756,
     0x2763, 0x2B1A, 0xFE10, 0xFE11, 0xFE12, 0xFE19, 0xFF1D,
     // Emoji.
     0x1F100, 0x1F200, 0x1F237, 0x1F32C, 0x1F336, 0x1F37D, 0x1F43F, 0x1F54F,
     0x1F93B, 0x1F946});

struct Range {
  UChar32 first;
  UChar32 last;
};

// Do not add those that the emoji sequences below already cover.
constexpr auto kCjkIdeographAndSymbolRanges = std::to_array<Range>(
    {// CJK Radicals Supplement and Kangxi Radicals.
     {0x2E80, 0x2FDF},
     // CJK Strokes.
     {0x31C0, 0x31EF},
     // CJK Unified Ideographs Extension A.
     {0x3400, 0x4DBF},
     // The basic CJK Unified Ideographs block.
     {0x4E00, 0x9FFF},
     // CJK Compatibility Ideographs.
     {0xF900, 0xFAFF},
     // Unicode Plane 2: Supplementary Ideographic Plane. This plane includes:
     // CJK Unified Ideographs Extension B to F.
     // CJK Compatibility Ideographs Supplement.
     {0x20000, 0x2FFFF},
     {0x2156, 0x215A},
     {0x2160, 0x216B},
     {0x2170, 0x217B},
     {0x23BE, 0x23CC},
     {0x2460, 0x2492},
     {0x249C, 0x24FF},
     {0x25CE, 0x25D3},
     {0x25E2, 0x25E6},
     {0x2600, 0x2603},
     {0x2660, 0x266F},
     // Emoji HEAVY HEART EXCLAMATION MARK ORNAMENT..HEAVY BLACK HEART
     // Needed in order not to break Emoji heart-kiss sequences.
     // cmp. http://www.unicode.org/emoji/charts/emoji-zwj-sequences.html
     {0x2672, 0x267D},
     {0x2776, 0x277F},
     // Ideographic Description Characters, with CJK Symbols and Punctuation,
     // excluding 0x3030.
     // Exclude Hangul Tone Marks (0x302E .. 0x302F) because Hangul is not Han
     // and no other Hangul are included.
     // Then Hiragana 0x3040 .. 0x309F, Katakana 0x30A0 .. 0x30FF, Bopomofo
     // 0x3100 .. 0x312F
     {0x2FF0, 0x302D},
     {0x3031, 0x312F},
     // More Bopomofo and Bopomofo Extended 0x31A0 .. 0x31BF
     {0x3190, 0x31BF},
     // Enclosed CJK Letters and Months (0x3200 .. 0x32FF).
     // CJK Compatibility (0x3300 .. 0x33FF).
     {0x3200, 0x33FF},
     // Yijing Hexagram Symbols
     {0x4DC0, 0x4DFF},
     // http://www.unicode.org/Public/MAPPINGS/VENDORS/APPLE/JAPANESE.TXT
     {0xF860, 0xF862},
     // CJK Compatibility Forms.
     // Small Form Variants (for CNS 11643).
     {0xFE30, 0xFE6F},
     // Halfwidth and Fullwidth Forms
     // Usually only used in CJK
     {0xFF00, 0xFF0C},
     {0xFF0E, 0xFF1A},
     {0xFF1F, 0xFFEF},
     // Ideographic Symbols and Punctuation
     {0x16FE0, 0x16FFF},
     // Tangut
     {0x17000, 0x187FF},
     // Tangut Components
     {0x18800, 0x18AFF},
     // Kana Supplement
     {0x1B000, 0x1B0FF},
     // Kana Extended-A
     {0x1B100, 0x1B12F},
     // Nushu
     {0x1B170, 0x1B2FF},
     // Emoji.
     {0x1F110, 0x1F129},
     {0x1F130, 0x1F149},
     {0x1F150, 0x1F169},
     {0x1F170, 0x1F189},
     {0x1F202, 0x1F219},
     {0x1F21B, 0x1F22E},
     {0x1F230, 0x1F231},
     {0x1F23B, 0x1F24F},
     {0x1F252, 0x1F2FF},
     {0x1F321, 0x1F32A},
     {0x1F394, 0x1F39F},
     {0x1F3CD, 0x1F3CE},
     {0x1F3D4, 0x1F3DF},
     {0x1F3F1, 0x1F3F2},
     {0x1F3F5, 0x1F3F7},
     {0x1F4FD, 0x1F4FE},
     {0x1F53E, 0x1F54A},
     {0x1F568, 0x1F573},
     {0x1F576, 0x1F579},
     {0x1F57B, 0x1F58F},
     {0x1F591, 0x1F594},
     {0x1F597, 0x1F5A3},
     {0x1F5A5, 0x1F5E7},
     {0x1F5E9, 0x1F5FA},
     {0x1F650, 0x1F67F},
     {0x1F6C6, 0x1F6CB},
     {0x1F6CD, 0x1F6CF},
     {0x1F6D3, 0x1F6D4},
     {0x1F6D9, 0x1F6DB},
     {0x1F6E0, 0x1F6EA},
     {0x1F6ED, 0x1F6F3},
     {0x1F6FD, 0x1F6FF},
     {0x1F900, 0x1F90B},
     {0x1FAC9, 0x1FACC}});

icu::UnicodeSet MakeCjkIdeographsAndSymbols() {
  UErrorCode status = U_ZERO_ERROR;
  icu::UnicodeSet set(u"[:Emoji_Presentation:]", status);
  for (const UChar32 character : kCjkIdeographsAndSymbols) {
    set.add(character);
  }
  for (const Range& range : kCjkIdeographAndSymbolRanges) {
    set.add(range.first, range.last);
  }
  // All Extended_Pictographic codepoints found in emoji sequences. The filter
  // excludes ZWJ, variation selectors, skin tone modifiers, digits, and other
  // non-pictographic characters.
  const icu::UnicodeSet sequences(
      u"[[:RGI_Emoji_ZWJ_Sequence:][:RGI_Emoji_Modifier_Sequence:]]", status);
  CHECK(U_SUCCESS(status));
  for (const std::u16string_view sequence : sequences.strings()) {
    for (size_t i = 0; i < sequence.size();) {
      UChar32 character = 0;
      U16_NEXT(sequence, i, sequence.size(), character);
      if (u_hasBinaryProperty(character, UCHAR_EXTENDED_PICTOGRAPHIC)) {
        set.add(character);
      }
    }
  }
  set.freeze();
  return set;
}

// The characters of each type but `kOther`, as Blink's
// character_property_data_generator.cc finds them from the data of UTR #59.
// https://www.unicode.org/reports/tr59/#data
struct EastAsianSpacingSets {
  EastAsianSpacingSets();

  icu::UnicodeSet wide;
  icu::UnicodeSet conditional;
  icu::UnicodeSet narrow;
};

EastAsianSpacingSets::EastAsianSpacingSets() {
  UErrorCode error = U_ZERO_ERROR;
  const icu::UnicodeSet unassigned(u"[:General_Category=Cn:]", error);
  CHECK(U_SUCCESS(error));

  // 1. Set for the "Wide" property
  //
  // 1.1 Include if the Script property is one of the following values:
  // Bopomofo (Bopo) Han (Hani) Hangul (Hang) Hiragana (Hira) Katakana (Kana)
  // Khitan_Small_Script (Kits) Nushu (Nshu) Tangut (Tang) Yi (Yiii)
  wide.applyPattern(
      u"[[:sc=Bopomofo:][:sc=Han:][:sc=Hangul:][:sc=Hiragana:][:sc="
      u"Katakana:][:sc=Khitan_Small_Script:][:sc=Nushu:][:sc=Tangut:][:sc="
      u"Yi:]]",
      error);
  CHECK(U_SUCCESS(error));
  {
    // 1.2. Include if the Script_Extensions property is one of the values
    // above, except when the East_Asian_Width property is "Neutral (N)" or
    // "Narrow (Na)".
    const icu::UnicodeSet temp_set(
        u"[[[:scx=Bopo:][:scx=Hani:][:scx=Hang:][:scx=Hira:]["
        u":scx=Kana:][:scx=Kits:][:scx=Nshu:][:scx=Tang:][:"
        u"scx=Yiii:]]-[:East_Asian_Width=Narrow:]-[:East_"
        u"Asian_Width=Neutral:]]",
        error);
    CHECK(U_SUCCESS(error));
    wide.addAll(temp_set);
  }
  {
    // 1.3 Exclude if the East_Asian_Width property is "East Asian Halfwidth
    // (H)".
    // 1.4 Exclude if the General_Category property is "Punctuation (P)" or
    // "Other_Number (No)".
    // 1.5 Exclude if the General_Category property is "Symbol (S)" except
    // "Modifier_Symbol (Sk)".
    const icu::UnicodeSet temp_set(
        u"[[:East_Asian_Width=H:][:General_Category=P:][:"
        u"General_Category=No:]"
        u"[[:General_Category=S:]-[:General_Category=Sk:]]]",
        error);
    CHECK(U_SUCCESS(error));
    wide.removeAll(temp_set);
  }
  // 1.6 Include the following code point: U+3013 GETA MARK
  wide.add(0x3013);
  wide.removeAll(unassigned);

  // 2. Set for the Conditional property
  //
  // 2.1 Include if the General_Category property is "Other_Punctuation (Po)".
  // 2.2 Exclude if the East_Asian_Width property is "East Asian Fullwidth
  // (F)", "East Asian Halfwidth (H)", or "East Asian Wide (W)".
  conditional.applyPattern(
      u"[[:General_Category=Po:]-[:East_Asian_Width=F:]-[:"
      u"East_Asian_Width=H:]-[:East_Asian_Width=W:]]",
      error);
  CHECK(U_SUCCESS(error));
  // 2.3 Exclude the following code points: U+0022 QUOTATION MARK U+0027
  // APOSTROPHE U+002A ASTERISK U+002F SOLIDUS U+00B7 MIDDLE DOT U+2020 DAGGER
  // U+2021 DOUBLE DAGGER U+2026 HORIZONTAL ELLIPSIS
  conditional.remove(0x0022);  // QUOTATION MARK
  conditional.remove(0x0027);  // APOSTROPHE
  conditional.remove(0x002A);  // ASTERISK
  conditional.remove(0x002F);  // SOLIDUS
  conditional.remove(0x00B7);  // MIDDLE DOT
  conditional.remove(0x2020);  // DAGGER
  conditional.remove(0x2021);  // DOUBLE DAGGER
  conditional.remove(0x2026);  // HORIZONTAL ELLIPSIS
  conditional.removeAll(unassigned);

  // 3. Set for the Narrow property
  // 3.1 Include if the General_Category property is "Letter (L)", "Mark (M)",
  // or "Decimal_Number (Nd)".
  // 3.2 Exclude if the East_Asian_Width property is "East Asian Fullwidth
  // (F)", "East Asian Halfwidth (H)", or "East Asian Wide (W)".
  narrow.applyPattern(
      u"[[:General_Category=Letter:][:General_Category=M:][:"
      u"General_Category=Nd:]-[:East_Asian_Width=F:]-[:"
      u"East_Asian_Width=H:]-[:East_Asian_Width=W:]]",
      error);
  CHECK(U_SUCCESS(error));
  // The intersection set of kWide and kConditional is not empty, so remove
  // the chars which have been assigned the kWide property from narrow.
  narrow.removeAll(wide);

  wide.freeze();
  conditional.freeze();
  narrow.freeze();
}

}  // namespace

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

bool IsExtendedPictographic(UChar32 character) {
  return u_hasBinaryProperty(character, UCHAR_EXTENDED_PICTOGRAPHIC);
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

bool IsUprightInMixedVertical(UChar32 character) {
  // https://drafts.csswg.org/css-writing-modes-3/#vertical-orientations
  // We should assume U, Tu, and Tr as "upright".
  return u_getIntPropertyValue(character, UCHAR_VERTICAL_ORIENTATION) !=
         U_VO_ROTATED;
}

bool IsCjkIdeographOrSymbol(UChar32 character) {
  // Below U+02C7 is likely a common case.
  if (character < 0x2C7) {
    return false;
  }
  static const base::NoDestructor<icu::UnicodeSet> set(
      MakeCjkIdeographsAndSymbols());
  return set->contains(character);
}

EastAsianSpacingType GetEastAsianSpacingType(UChar32 character) {
  static const base::NoDestructor<EastAsianSpacingSets> sets;
  // Blink's generator sets the types in the order of the sets above, so a
  // character that is both wide and conditional is conditional.
  if (sets->narrow.contains(character)) {
    return EastAsianSpacingType::kNarrow;
  }
  if (sets->conditional.contains(character)) {
    return EastAsianSpacingType::kConditional;
  }
  if (sets->wide.contains(character)) {
    return EastAsianSpacingType::kWide;
  }
  return EastAsianSpacingType::kOther;
}

}  // namespace mitto::fonts
