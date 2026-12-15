// Copyright (c) 2006, 2007, 2008, 2009, 2010, 2012 Google Inc. All rights
// reserved.
// Copyright (C) 2014 Google Inc. All rights reserved.
// Copyright (C) 2006, 2007 Apple Computer, Inc.
// Copyright (c) 2006, 2007, 2008, 2009, 2012 Google Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/platform/fonts/win/font_fallback_win.cc
// Upstream: third_party/blink/renderer/platform/fonts/win/font_cache_skia_win.cc
// Upstream: third_party/blink/renderer/platform/text/character.cc

#include "mitto/fonts/font_fallback_win.h"

#include <algorithm>

#include "base/memory/raw_ptr_exclusion.h"
#include "third_party/icu/source/common/unicode/uchar.h"

namespace mitto::fonts {

namespace {

struct ScriptToFontFamilies {
  UScriptCode script;
  // RAW_PTR_EXCLUSION: the lists are constants.
  RAW_PTR_EXCLUSION base::span<const char* const> families;
};

// For the following scripts, multiple fonts may be listed. They are tried
// in order. The first slot is preferred but the font may not be available,
// if so the remaining slots are tried in order.
// In general the order is the Windows 10 font follow by the 8.1, 8.0 and
// finally the font for Windows 7.
// For scripts where an optional or region specific font may be available
// that should be listed before the generic one.
// Based on the "Script and Font Support in Windows" MSDN documentation [1]
// with overrides and additional fallbacks as needed.
// 1: https://msdn.microsoft.com/en-us/goglobal/bb688099.aspx
constexpr const char* kArabicFonts[] = {"Tahoma", "Segoe UI"};
constexpr const char* kArmenianFonts[] = {"Segoe UI", "Sylfaen"};
constexpr const char* kBengaliFonts[] = {"Nirmala UI", "Vrinda"};
constexpr const char* kBrahmiFonts[] = {"Segoe UI Historic"};
constexpr const char* kBrailleFonts[] = {"Segoe UI Symbol"};
constexpr const char* kBugineseFonts[] = {"Leelawadee UI"};
constexpr const char* kCanadianAaboriginalFonts[] = {"Gadugi", "Euphemia"};
constexpr const char* kCarianFonts[] = {"Segoe UI Historic"};
constexpr const char* kCherokeeFonts[] = {"Gadugi", "Plantagenet"};
constexpr const char* kCopticFonts[] = {"Segoe UI Symbol"};
constexpr const char* kCuneiformFonts[] = {"Segoe UI Historic"};
constexpr const char* kCypriotFonts[] = {"Segoe UI Historic"};
constexpr const char* kCyrillicFonts[] = {"Times New Roman"};
constexpr const char* kDeseretFonts[] = {"Segoe UI Symbol"};
constexpr const char* kDevanagariFonts[] = {"Nirmala UI", "Mangal"};
constexpr const char* kEgyptianHieroglyphsFonts[] = {"Segoe UI Historic"};
constexpr const char* kEthiopicFonts[] = {"Nyala",
                                          "Abyssinica SIL",
                                          "Ethiopia Jiret",
                                          "Visual Geez Unicode",
                                          "GF Zemen Unicode",
                                          "Ebrima"};
constexpr const char* kGeorgianFonts[] = {"Sylfaen", "Segoe UI"};
constexpr const char* kGlagoliticFonts[] = {"Segoe UI Historic",
                                            "Segoe UI Symbol"};
constexpr const char* kGothicFonts[] = {"Segoe UI Historic", "Segoe UI Symbol"};
constexpr const char* kGreekFonts[] = {"Times New Roman"};
constexpr const char* kGujaratiFonts[] = {"Nirmala UI", "Shruti"};
constexpr const char* kGurmukhiFonts[] = {"Nirmala UI", "Raavi"};
constexpr const char* kHangulFonts[] = {"Noto Sans KR", "Noto Sans CJK KR",
                                        "Malgun Gothic", "Gulim"};

constexpr const char* kHebrewFonts[] = {"David", "Segoe UI"};
constexpr const char* kImperialAramaicFonts[] = {"Segoe UI Historic"};
constexpr const char* kInscriptionalPahlaviFonts[] = {"Segoe UI Historic"};
constexpr const char* kInscriptionalParthianFonts[] = {"Segoe UI Historic"};
constexpr const char* kJavaneseFonts[] = {"Javanese Text"};
constexpr const char* kKannadaFonts[] = {"Tunga", "Nirmala UI"};
constexpr const char* kKatakanaOrHiraganaFonts[] = {
    "Noto Sans JP", "Noto Sans CJK JP", "Meiryo",
    "Yu Gothic",    "MS PGothic",       "Microsoft YaHei"};

constexpr const char* kKharoshthiFonts[] = {"Segoe UI Historic"};
// Try Khmer OS before Vista fonts as it goes along better with Latin
// and looks better/larger for the same size.
constexpr const char* kKhmerFonts[] = {"Leelawadee UI", "Khmer UI", "Khmer OS",
                                       "MoolBoran", "DaunPenh"};
constexpr const char* kLaoFonts[] = {"Leelawadee UI", "Lao UI",
                                     "DokChampa",     "Saysettha OT",
                                     "Phetsarath OT", "Code2000"};
constexpr const char* kLatinFonts[] = {"Times New Roman"};
constexpr const char* kLisuFonts[] = {"Segoe UI"};
constexpr const char* kLycianFonts[] = {"Segoe UI Historic"};
constexpr const char* kLydianFonts[] = {"Segoe UI Historic"};
constexpr const char* kMalayalamFonts[] = {"Nirmala UI", "Kartika"};
constexpr const char* kMeroiticCursiveFonts[] = {"Segoe UI Historic",
                                                 "Segoe UI Symbol"};
constexpr const char* kMongolianFonts[] = {"Mongolian Baiti"};
constexpr const char* kMyanmarFonts[] = {"Myanmar Text", "Padauk", "Parabaik",
                                         "Myanmar3", "Code2000"};
constexpr const char* kNewTaiLueFonts[] = {"Microsoft New Tai Lue"};
constexpr const char* kNkoFonts[] = {"Ebrima"};
constexpr const char* kOghamFonts[] = {"Segoe UI Historic", "Segoe UI Symbol"};
constexpr const char* kOlChikiFonts[] = {"Nirmala UI"};
constexpr const char* kOldItalicFonts[] = {"Segoe UI Historic",
                                           "Segoe UI Symbol"};
constexpr const char* kOldPersianFonts[] = {"Segoe UI Historic"};
constexpr const char* kOldSouthArabianFonts[] = {"Segoe UI Historic"};
constexpr const char* kOriyaFonts[] = {"Kalinga", "ori1Uni", "Lohit Oriya",
                                       "Nirmala UI"};
constexpr const char* kOrkhonFonts[] = {"Segoe UI Historic", "Segoe UI Symbol"};
constexpr const char* kOsmanyaFonts[] = {"Ebrima"};
constexpr const char* kPhagsPaFonts[] = {"Microsoft PhagsPa"};
constexpr const char* kRunicFonts[] = {"Segoe UI Historic", "Segoe UI Symbol"};
constexpr const char* kShavianFonts[] = {"Segoe UI Historic"};
constexpr const char* kSimplifiedHanFonts[] = {
    "Noto Sans SC", "Noto Sans CJK SC", "Microsoft YaHei", "simsun"};

constexpr const char* kSinhalaFonts[] = {"Iskoola Pota", "AksharUnicode",
                                         "Nirmala UI"};
constexpr const char* kSoraSompengFonts[] = {"Nirmala UI"};
constexpr const char* kSymbolsFonts[] = {"Segoe UI Symbol"};
constexpr const char* kSyriacFonts[] = {"Estrangelo Edessa",
                                        "Estrangelo Nisibin", "Code2000"};
constexpr const char* kTaiLeFonts[] = {"Microsoft Tai Le"};
constexpr const char* kTamilFonts[] = {"Nirmala UI", "Latha"};
constexpr const char* kTeluguFonts[] = {"Nirmala UI", "Gautami"};
constexpr const char* kThaanaFonts[] = {"MV Boli"};
constexpr const char* kThaiFonts[] = {"Tahoma", "Leelawadee UI", "Leelawadee"};
constexpr const char* kTibetanFonts[] = {"Microsoft Himalaya", "Jomolhari",
                                         "Tibetan Machine Uni"};
constexpr const char* kTifinaghFonts[] = {"Ebrima"};
constexpr const char* kTraditionalHanFonts[] = {
    "Noto Sans TC", "Noto Sans CJK TC", "Microsoft JhengHei", "pmingli"};

constexpr const char* kVaiFonts[] = {"Ebrima"};
constexpr const char* kYiFonts[] = {"Microsoft Yi Baiti", "Nuosu SIL",
                                    "Code2000"};

constexpr ScriptToFontFamilies kScriptToFontFamilies[] = {
    {USCRIPT_ARABIC, kArabicFonts},
    {USCRIPT_ARMENIAN, kArmenianFonts},
    {USCRIPT_BENGALI, kBengaliFonts},
    {USCRIPT_BRAHMI, kBrahmiFonts},
    {USCRIPT_BRAILLE, kBrailleFonts},
    {USCRIPT_BUGINESE, kBugineseFonts},
    {USCRIPT_CANADIAN_ABORIGINAL, kCanadianAaboriginalFonts},
    {USCRIPT_CARIAN, kCarianFonts},
    {USCRIPT_CHEROKEE, kCherokeeFonts},
    {USCRIPT_COPTIC, kCopticFonts},
    {USCRIPT_CUNEIFORM, kCuneiformFonts},
    {USCRIPT_CYPRIOT, kCypriotFonts},
    {USCRIPT_CYRILLIC, kCyrillicFonts},
    {USCRIPT_DESERET, kDeseretFonts},
    {USCRIPT_DEVANAGARI, kDevanagariFonts},
    {USCRIPT_EGYPTIAN_HIEROGLYPHS, kEgyptianHieroglyphsFonts},
    {USCRIPT_ETHIOPIC, kEthiopicFonts},
    {USCRIPT_GEORGIAN, kGeorgianFonts},
    {USCRIPT_GLAGOLITIC, kGlagoliticFonts},
    {USCRIPT_GOTHIC, kGothicFonts},
    {USCRIPT_GREEK, kGreekFonts},
    {USCRIPT_GUJARATI, kGujaratiFonts},
    {USCRIPT_GURMUKHI, kGurmukhiFonts},
    {USCRIPT_HANGUL, kHangulFonts},
    {USCRIPT_HEBREW, kHebrewFonts},
    {USCRIPT_HIRAGANA, kKatakanaOrHiraganaFonts},
    {USCRIPT_IMPERIAL_ARAMAIC, kImperialAramaicFonts},
    {USCRIPT_INSCRIPTIONAL_PAHLAVI, kInscriptionalPahlaviFonts},
    {USCRIPT_INSCRIPTIONAL_PARTHIAN, kInscriptionalParthianFonts},
    {USCRIPT_JAVANESE, kJavaneseFonts},
    {USCRIPT_KANNADA, kKannadaFonts},
    {USCRIPT_KATAKANA, kKatakanaOrHiraganaFonts},
    {USCRIPT_KATAKANA_OR_HIRAGANA, kKatakanaOrHiraganaFonts},
    {USCRIPT_KHAROSHTHI, kKharoshthiFonts},
    {USCRIPT_KHMER, kKhmerFonts},
    {USCRIPT_LAO, kLaoFonts},
    {USCRIPT_LATIN, kLatinFonts},
    {USCRIPT_LISU, kLisuFonts},
    {USCRIPT_LYCIAN, kLycianFonts},
    {USCRIPT_LYDIAN, kLydianFonts},
    {USCRIPT_MALAYALAM, kMalayalamFonts},
    {USCRIPT_MEITEI_MAYEK, kSoraSompengFonts},
    {USCRIPT_MEROITIC_CURSIVE, kMeroiticCursiveFonts},
    {USCRIPT_MONGOLIAN, kMongolianFonts},
    {USCRIPT_MYANMAR, kMyanmarFonts},
    {USCRIPT_NEW_TAI_LUE, kNewTaiLueFonts},
    {USCRIPT_NKO, kNkoFonts},
    {USCRIPT_OGHAM, kOghamFonts},
    {USCRIPT_OL_CHIKI, kOlChikiFonts},
    {USCRIPT_OLD_ITALIC, kOldItalicFonts},
    {USCRIPT_OLD_PERSIAN, kOldPersianFonts},
    {USCRIPT_OLD_SOUTH_ARABIAN, kOldSouthArabianFonts},
    {USCRIPT_ORIYA, kOriyaFonts},
    {USCRIPT_ORKHON, kOrkhonFonts},
    {USCRIPT_OSMANYA, kOsmanyaFonts},
    {USCRIPT_PHAGS_PA, kPhagsPaFonts},
    {USCRIPT_RUNIC, kRunicFonts},
    {USCRIPT_SHAVIAN, kShavianFonts},
    {USCRIPT_SIMPLIFIED_HAN, kSimplifiedHanFonts},
    {USCRIPT_SINHALA, kSinhalaFonts},
    {USCRIPT_SORA_SOMPENG, kSoraSompengFonts},
    {USCRIPT_SYMBOLS, kSymbolsFonts},
    {USCRIPT_SYRIAC, kSyriacFonts},
    {USCRIPT_TAI_LE, kTaiLeFonts},
    {USCRIPT_TAMIL, kTamilFonts},
    {USCRIPT_TELUGU, kTeluguFonts},
    {USCRIPT_THAANA, kThaanaFonts},
    {USCRIPT_THAI, kThaiFonts},
    {USCRIPT_TIBETAN, kTibetanFonts},
    {USCRIPT_TIFINAGH, kTifinaghFonts},
    {USCRIPT_TRADITIONAL_HAN, kTraditionalHanFonts},
    {USCRIPT_BOPOMOFO, kTraditionalHanFonts},
    {USCRIPT_VAI, kVaiFonts},
    {USCRIPT_YI, kYiFonts}};

constexpr const char* kColorEmojiFonts[] = {"Segoe UI Emoji",
                                            "Segoe UI Symbol"};
constexpr const char* kMonoEmojiFonts[] = {"Segoe UI Symbol", "Segoe UI Emoji"};
constexpr const char* kMathFonts[] = {"Cambria Math", "Segoe UI Symbol",
                                      "Code2000"};

// Last resort font list : PanUnicode. CJK fonts have a pretty large repertoire.
constexpr const char* kCjkFonts[] = {
    "arial unicode ms", "ms pgothic", "simsun", "gulim", "pmingliu",
    "wenquanyi zen hei",  // Partial CJK Ext. A coverage but more widely
                          // known to Chinese users.
    "ar pl shanheisun uni", "ar pl zenkai uni",
    "han nom a",  // Complete CJK Ext. A coverage.
    "code2000"    // Complete CJK Ext. A coverage.
                  // CJK Ext. B fonts are not listed here because it's of no use
                  // with our current non-BMP character handling because we use
    // Uniscribe for it and that code path does not go through here.
};

constexpr const char* kCommonFonts[] = {
    "tahoma", "arial unicode ms", "lucida sans unicode", "microsoft sans serif",
    "palatino linotype",
    // Six fonts below (and code2000 at the end) are not from MS, but
    // once installed, cover a very wide range of characters.
    "dejavu serif", "dejavu sasns", "freeserif", "freesans", "gentium",
    "gentiumalt", "ms pgothic", "simsun", "gulim", "pmingliu", "code2000"};

std::string_view FirstAvailableFont(
    base::span<const char* const> candidate_family_names,
    IsFontPresentFunction is_font_present) {
  for (const char* family : candidate_family_names) {
    if (is_font_present(family)) {
      return family;
    }
  }
  return {};
}

// There are a lot of characters in USCRIPT_COMMON that can be covered by fonts
// for scripts closely related to them.
UScriptCode GetScriptBasedOnUnicodeBlock(UChar32 character) {
  switch (ublock_getCode(character)) {
    case UBLOCK_CJK_SYMBOLS_AND_PUNCTUATION:
      return USCRIPT_HAN;
    case UBLOCK_HIRAGANA:
    case UBLOCK_KATAKANA:
      return USCRIPT_KATAKANA_OR_HIRAGANA;
    case UBLOCK_ARABIC:
      return USCRIPT_ARABIC;
    case UBLOCK_THAI:
      return USCRIPT_THAI;
    case UBLOCK_GREEK:
      return USCRIPT_GREEK;
    case UBLOCK_DEVANAGARI:
      // For Danda and Double Danda (U+0964, U+0965), use a Devanagari font for
      // now although they're used by other scripts as well. Without a context,
      // we can't do any better.
      return USCRIPT_DEVANAGARI;
    case UBLOCK_ARMENIAN:
      return USCRIPT_ARMENIAN;
    case UBLOCK_GEORGIAN:
      return USCRIPT_GEORGIAN;
    case UBLOCK_KANNADA:
      return USCRIPT_KANNADA;
    case UBLOCK_GOTHIC:
      return USCRIPT_GOTHIC;
    default:
      return USCRIPT_COMMON;
  }
}

UScriptCode GetScript(UChar32 character) {
  UErrorCode err = U_ZERO_ERROR;
  const UScriptCode script = uscript_getScript(character, &err);
  // If script is invalid, common or inherited or there's an error, infer a
  // script based on the unicode block of a character.
  if (script <= USCRIPT_INHERITED || U_FAILURE(err)) {
    return GetScriptBasedOnUnicodeBlock(character);
  }
  return script;
}

std::string_view GetFontBasedOnUnicodeBlock(
    UChar32 character,
    IsFontPresentFunction is_font_present) {
  switch (ublock_getCode(character)) {
    case UBLOCK_EMOTICONS:
    case UBLOCK_ENCLOSED_ALPHANUMERIC_SUPPLEMENT:
      // We call this function only when FallbackPriority is not kEmojiEmoji or
      // kEmojiEmojiWithVS, so we need a text presentation of emoji.
      return FirstAvailableFont(kMonoEmojiFonts, is_font_present);
    case UBLOCK_PLAYING_CARDS:
    case UBLOCK_MISCELLANEOUS_SYMBOLS:
    case UBLOCK_MISCELLANEOUS_SYMBOLS_AND_ARROWS:
    case UBLOCK_MISCELLANEOUS_SYMBOLS_AND_PICTOGRAPHS:
    case UBLOCK_TRANSPORT_AND_MAP_SYMBOLS:
    case UBLOCK_ALCHEMICAL_SYMBOLS:
    case UBLOCK_DINGBATS:
    case UBLOCK_GOTHIC:
      return "Segoe UI Symbol";
    case UBLOCK_ARROWS:
    case UBLOCK_MATHEMATICAL_OPERATORS:
    case UBLOCK_MISCELLANEOUS_TECHNICAL:
    case UBLOCK_GEOMETRIC_SHAPES:
    case UBLOCK_MISCELLANEOUS_MATHEMATICAL_SYMBOLS_A:
    case UBLOCK_SUPPLEMENTAL_ARROWS_A:
    case UBLOCK_SUPPLEMENTAL_ARROWS_B:
    case UBLOCK_MISCELLANEOUS_MATHEMATICAL_SYMBOLS_B:
    case UBLOCK_SUPPLEMENTAL_MATHEMATICAL_OPERATORS:
    case UBLOCK_MATHEMATICAL_ALPHANUMERIC_SYMBOLS:
    case UBLOCK_ARABIC_MATHEMATICAL_ALPHABETIC_SYMBOLS:
    case UBLOCK_GEOMETRIC_SHAPES_EXTENDED:
      return FirstAvailableFont(kMathFonts, is_font_present);
    default:
      return {};
  }
}

std::string_view GetFontFamilyForScript(UScriptCode script,
                                        FontDescription::GenericFamily generic,
                                        IsFontPresentFunction is_font_present) {
  if (generic == FontDescription::GenericFamily::kMonospace &&
      (script == USCRIPT_ARABIC || script == USCRIPT_HEBREW)) {
    return "courier new";
  }
  const auto found = std::ranges::find(kScriptToFontFamilies, script,
                                       &ScriptToFontFamilies::script);
  if (found == std::ranges::end(kScriptToFontFamilies)) {
    return {};
  }
  return FirstAvailableFont(found->families, is_font_present);
}

}  // namespace

bool HasLikelyScript(UChar32 character) {
  return GetScript(character) != USCRIPT_COMMON;
}

FallbackFamily GetFallbackFamily(UChar32 character,
                                 FontDescription::GenericFamily generic,
                                 std::optional<UScriptCode> han_script,
                                 FontFallbackPriority fallback_priority,
                                 IsFontPresentFunction is_font_present) {
  std::string_view family;
  if (IsEmojiPresentationEmoji(fallback_priority)) {
    family = FirstAvailableFont(kColorEmojiFonts, is_font_present);
  } else if (IsTextPresentationEmoji(fallback_priority)) {
    family = FirstAvailableFont(kMonoEmojiFonts, is_font_present);
  } else {
    family = GetFontBasedOnUnicodeBlock(character, is_font_present);
  }
  if (!family.empty()) {
    return {family, USCRIPT_INVALID_CODE};
  }

  UScriptCode script = GetScript(character);

  // For the full-width ASCII characters (U+FF00 - U+FF5E), use the font for Han
  // (determined in a locale-dependent way above). Full-width ASCII characters
  // are rather widely used in Japanese and Chinese documents and they're fully
  // covered by Chinese, Japanese and Korean fonts.
  if (0xFF00 < character && character < 0xFF5F) {
    script = USCRIPT_HAN;
  }

  if (script == USCRIPT_COMMON) {
    script = GetScriptBasedOnUnicodeBlock(character);
  }

  // For unified-Han scripts, try the lang attribute, system, or
  // accept-languages.
  if (script == USCRIPT_HAN && han_script) {
    script = *han_script;
  }

  // Blink fills USCRIPT_HAN's own entry from the language of Windows, which for
  // the Machine's tells no script for Han, so it is that of Simplified Chinese.
  if (character <= 0xFFFF) {
    family = GetFontFamilyForScript(
        script == USCRIPT_HAN ? USCRIPT_SIMPLIFIED_HAN : script, generic,
        is_font_present);
    if (!family.empty()) {
      return {family, script};
    }
  }

  // Another lame work-around to cover non-BMP characters. If the font family
  // for script is not found or the character is not in BMP (> U+FFFF), we
  // resort to the hard-coded list of fallback fonts for now.
  switch (character >> 16) {
    case 1:
      return {"code2001", script};
    case 2:
      // Extension I (category IX) is part of Plane 2: U+2EBF0-U+2EE5F. As per
      // GB18030-2022, these characters must be rendered using simsun-extg
      // because simsun-extg supports these newer and extended ideographs.
      if (character >= 0x2EBF0 && character <= 0x2EE5F) {
        return {"simsun-extg", script};
      }
      // Blink takes pmingliu-extb where Windows is in Traditional Chinese,
      // which the Machine's is not.
      return {"simsun-extb", script};
    case 3:
      // Plane 3 includes Extension G (category GX): U+30000-U+3134F and
      // Extension H (category HX): U+31350-U+323AF. Both are required by
      // GB18030-2022 and must be rendered using simsun-extg because simsun-extg
      // supports these newer and extended ideographs.
      return {"simsun-extg", script};
  }
  return {"lucida sans unicode", script};
}

base::span<const char* const> GetPanUnicodeFonts(UScriptCode script) {
  if (script == USCRIPT_HAN) {
    return kCjkFonts;
  }
  return kCommonFonts;
}

}  // namespace mitto::fonts
