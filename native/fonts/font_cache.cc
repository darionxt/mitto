// Copyright (C) 2006, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2007 Nicholas Shanks <webkit@nickshanks.com>
// Copyright (C) 2007 Nicholas Shanks <contact@nickshanks.com>
// Copyright (C) 2008 Apple Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1.  Redistributions of source code must retain the above copyright
//     notice, this list of conditions and the following disclaimer.
// 2.  Redistributions in binary form must reproduce the above copyright
//     notice, this list of conditions and the following disclaimer in the
//     documentation and/or other materials provided with the distribution.
// 3.  Neither the name of Apple Computer, Inc. ("Apple") nor the names of
//     its contributors may be used to endorse or promote products derived
//     from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL APPLE OR ITS CONTRIBUTORS BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
// ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright (c) 2006, 2007, 2008, 2009 Google Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/platform/fonts/font_cache.cc
// Upstream: third_party/blink/renderer/platform/fonts/font_description.cc
// Upstream: third_party/blink/renderer/platform/fonts/font_platform_data_cache.cc
// Upstream: third_party/blink/renderer/platform/fonts/skia/font_cache_skia.cc
// Upstream: third_party/blink/renderer/platform/fonts/win/font_cache_skia_win.cc

#include "mitto/fonts/font_cache.h"

#include <algorithm>
#include <array>
#include <utility>

#include "base/check.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/fonts/alternate_font_family.h"
#include "mitto/fonts/font_fallback_win.h"
#include "mitto/fonts/font_size_adjust.h"
#include "mitto/fonts/generic_font_family_settings.h"
#include "mitto/fonts/machine_face.h"
#include "third_party/icu/source/common/unicode/uchar.h"

namespace mitto::fonts {

namespace {

// More fonts than a page shows at once. What a style still holds lives on when
// the cache drops it.
constexpr size_t kMaxFonts = 256;
constexpr size_t kMaxFaces = 64;

// The font of Windows' menus, for `system-ui`.
constexpr std::string_view kSystemFontFamily = "segoe ui";

struct FamilyWeightSuffix {
  std::string_view suffix;
  float weight;
};

// Mapping from suffix to weight from the DirectWrite documentation.
// http://msdn.microsoft.com/en-us/library/windows/desktop/dd368082.aspx
//
// The list is intentionally incomplete, because it is for the backward
// compatibility with GDI. See issues for crrev.com/c/542603004.
constexpr FamilyWeightSuffix kWeightSuffixes[] = {
    {" thin", 100},      {" extralight", 200}, {" ultralight", 200},
    {" light", 300},     {" regular", 400},    {" medium", 500},
    {" demibold", 600},  {" semibold", 600},   {" extrabold", 800},
    {" ultrabold", 800}, {" black", 900},      {" heavy", 900},
};

struct FamilyStretchSuffix {
  std::string_view suffix;
  float stretch;
};

// Mapping from suffix to stretch value from the DirectWrite documentation.
// http://msdn.microsoft.com/en-us/library/windows/desktop/dd368078.aspx
// Also includes Narrow as a synonym for Condensed to to support Arial
// Narrow and other fonts following the same naming scheme.
constexpr FamilyStretchSuffix kStretchSuffixes[] = {
    {" ultracondensed", 50},  {" extracondensed", 62.5},
    {" condensed", 75},       {" narrow", 75},
    {" semicondensed", 87.5}, {" semiexpanded", 112.5},
    {" expanded", 125},       {" extraexpanded", 150},
    {" ultraexpanded", 200},
};

// FontDescription::UpdateFromSkiaFontStyle(): the weight, the stretch and the
// slant of a font that DirectWrite's fallback found.
void UpdateFromFontStyle(FontDescription& description, const FontStyle& style) {
  // The widths of SkFontStyle in percent, from 1 on.
  static constexpr auto kStretches =
      std::to_array<float>({50, 62.5, 75, 87.5, 100, 112.5, 125, 150, 200});
  description.weight = static_cast<float>(style.weight);
  if (style.stretch >= 1 && style.stretch <= 9 && style.stretch != 5) {
    description.stretch = kStretches[style.stretch - 1];
  }
  // An italic font counts as upright there, and only an oblique one as slanted.
  description.style = style.style == 1 ? kItalicSlopeValue : kNormalSlopeValue;
}

// A family's name as the table has names. `system-ui` is that of Windows'
// menus' font, and no other case of it is.
std::string FoldFamily(std::u16string_view family) {
  return family == u"system-ui" ? std::string(kSystemFontFamily)
                                : FoldName(family);
}

}  // namespace

FontCache::FontCache(const FontTable& table,
                     const std::vector<std::string>& accept_languages,
                     scoped_refptr<FontCopies> copies)
    : table_(table),
      accept_languages_(accept_languages),
      copies_(std::move(copies)),
      fonts_(kMaxFonts),
      used_alternates_(kMaxFonts),
      faces_(kMaxFaces) {}

FontCache::~FontCache() = default;

scoped_refptr<const SimpleFontData> FontCache::GetFontData(
    const FontDescription& description,
    std::u16string_view family) {
  const std::string folded(
      AdjustFamilyNameToAvoidUnsupportedFonts(FoldFamily(family)));
  std::optional<FontKey> key =
      GetFontKey(description, folded, AlternateFontName::kNoAlternate);
  if (!key) {
    key = GetFontKey(description, folded, AlternateFontName::kAllowAlternate);
    if (!key) {
      return nullptr;
    }
    used_alternates_.Put({folded, description.CacheKey()});
  }
  return GetFontDataForKey(description, *key);
}

scoped_refptr<const SimpleFontData> FontCache::GetFontData(
    const FontDescription& description,
    const FontFamily& family) {
  const std::u16string settings_family =
      base::ASCIIToUTF16(SettingsFamily(description, family));
  if (!settings_family.empty()) {
    if (auto font = GetFontData(description, settings_family)) {
      const std::optional<float> adjusted_size =
          MetricsMultiplierAdjustedFontSize(*font, description);
      if (!adjusted_size) {
        return font;
      }
      FontDescription adjusted = description;
      adjusted.adjusted_size = *adjusted_size;
      return GetFontData(adjusted, settings_family);
    }
  }
  return family.name.empty() ? nullptr : GetFontData(description, family.name);
}

std::string_view FontCache::SettingsFamily(const FontDescription& description,
                                           const FontFamily& family) const {
  // FontSelector::FamilyNameFromSettings(). Quoted <font-family> values
  // corresponding to a <generic-family> keyword should not be converted to a
  // family name via user settings.
  if (!family.is_generic && (description.generic_family !=
                                 FontDescription::GenericFamily::kStandard ||
                             family.name == u"-webkit-standard")) {
    return {};
  }
  return FamilyNameFromSettings(
      family.name, description.generic_family, description.GetScriptForFont(),
      [this](std::string_view name) {
        return table_->FindFamily(FoldName(base::ASCIIToUTF16(name)))
            .has_value();
      });
}

scoped_refptr<const FontCustomPlatformData> FontCache::GetLocalFont(
    std::u16string_view name) const {
  const std::optional<Typeface> typeface =
      MatchUniqueName(*table_, FoldName(name));
  return typeface ? base::MakeRefCounted<FontCustomPlatformData>(
                        GetFace(typeface->face), typeface->IsBold(),
                        typeface->IsItalic())
                  : nullptr;
}

scoped_refptr<const SimpleFontData> FontCache::GetLoadingFallbackFontData(
    const FontDescription& description,
    scoped_refptr<const CustomFontData> custom_font_data) {
  const scoped_refptr<const SimpleFontData> temporary_font =
      GetLastResortFallbackFont(description);
  const FontPlatformData& platform_data = temporary_font->platform_data();
  return base::MakeRefCounted<SimpleFontData>(
      base::WrapRefCounted(&platform_data.face()), platform_data.key(),
      /*subpixel_ascent_descent=*/false, std::move(custom_font_data));
}

bool FontCache::IsPlatformFamilyMatchAvailable(
    const FontDescription& description,
    const FontFamily& family) const {
  const std::string_view settings_family = SettingsFamily(description, family);
  const std::string folded(AdjustFamilyNameToAvoidUnsupportedFonts(FoldFamily(
      settings_family.empty() ? family.name
                              : base::ASCIIToUTF16(settings_family))));
  return GetFontKey(description, folded, AlternateFontName::kNoAlternate)
             .has_value() ||
         used_alternates_.Peek({folded, description.CacheKey()}) !=
             used_alternates_.end();
}

scoped_refptr<const SimpleFontData> FontCache::FallbackFontForCharacter(
    const FontDescription& description,
    uint32_t character,
    FontFallbackPriority fallback_priority) {
  // In addition to PUA, do not perform fallback for non-characters either.
  if (u_charType(static_cast<UChar32>(character)) == U_PRIVATE_USE_CHAR ||
      U_IS_UNICODE_NONCHAR(character)) {
    return nullptr;
  }

  // First try the specified font with standard style & weight.
  if (!IsEmojiPresentationEmoji(fallback_priority) &&
      (description.style == kItalicSlopeValue ||
       description.weight >= kBoldWeightValue)) {
    if (const std::optional<FontKey> key =
            FallbackOnStandardFontStyle(description, character)) {
      return GetFontDataForKey(description, *key);
    }
  }

  if (fallback_priority == FontFallbackPriority::kText &&
      u_hasBinaryProperty(static_cast<UChar32>(character), UCHAR_EMOJI)) {
    fallback_priority = FontFallbackPriority::kEmojiText;
  }
  std::optional<FontKey> key = GetFallbackFamilyFromHardcodedChoices(
      description, character, fallback_priority);
  if (!key) {
    key = GetDWriteFallbackFamily(description, character);
  }
  return key ? GetFontDataForKey(description, *key) : nullptr;
}

scoped_refptr<const SimpleFontData> FontCache::GetLastResortFallbackFont(
    const FontDescription& description) {
  // Blink asks for a family named like the style's generic one, and then for
  // "Sans", and the Machine has neither.
  const std::optional<FontKey> key =
      GetFontKey(description, "arial", AlternateFontName::kAllowAlternate);
  CHECK(key);
  return GetFontDataForKey(description, *key);
}

std::optional<FontKey> FontCache::GetFontKey(
    const FontDescription& description,
    std::string_view family,
    AlternateFontName alternate_name) const {
  if (const std::optional<FontKey> key = CreateFontKey(description, family)) {
    return key;
  }
  // We were unable to find a font. We have a small set of fonts that we alias
  // to other names, e.g., Arial/Helvetica, Courier/Courier New, etc. Try
  // looking up the font under the aliased name.
  if (alternate_name == AlternateFontName::kAllowAlternate) {
    const std::string_view alternate = AlternateFamilyName(family);
    if (!alternate.empty()) {
      return CreateFontKey(description, alternate);
    }
  }
  return std::nullopt;
}

std::optional<FontKey> FontCache::CreateFontKey(
    const FontDescription& description,
    std::string_view family) const {
  // FontCache::CreateFontPlatformData() of Windows.
  FontStyle style = description.GetFontStyle();
  std::optional<Typeface> typeface = MatchFamilyStyle(*table_, family, style);
  if (!typeface) {
    const auto weight = std::ranges::find_if(
        kWeightSuffixes, [family](const FamilyWeightSuffix& entry) {
          return family.ends_with(entry.suffix);
        });
    const auto stretch = std::ranges::find_if(
        kStretchSuffixes, [family](const FamilyStretchSuffix& entry) {
          return family.ends_with(entry.suffix);
        });
    FontDescription adjusted = description;
    size_t suffix_length = 0;
    if (weight != std::ranges::end(kWeightSuffixes)) {
      adjusted.weight = weight->weight;
      suffix_length = weight->suffix.size();
    } else if (stretch != std::ranges::end(kStretchSuffixes)) {
      adjusted.stretch = stretch->stretch;
      suffix_length = stretch->suffix.size();
    } else {
      return std::nullopt;
    }
    family.remove_suffix(suffix_length);
    typeface = MatchFamilyStyle(*table_, family, adjusted.GetFontStyle());
    if (!typeface) {
      return std::nullopt;
    }
  }
  return FontKey{
      .face = typeface->face,
      .size = description.EffectiveFontSize(),
      .made_up_bold = typeface->made_up_bold,
      .synthetic_bold = description.weight >= kBoldThreshold &&
                        !typeface->IsBold() &&
                        description.synthetic_bold_allowed,
      .synthetic_italic = description.style == kItalicSlopeValue &&
                          !typeface->IsItalic() &&
                          description.synthetic_italic_allowed,
  };
}

scoped_refptr<const SimpleFontData> FontCache::GetFontDataForKey(
    const FontDescription& description,
    const FontKey& key) {
  // As FontCache::CreateFontPlatformData() of Windows gives the platform data
  // the description's orientation.
  FontKey oriented = key;
  oriented.orientation = description.orientation;
  const FontDataKey data_key(oriented, description.subpixel_ascent_descent);
  if (const auto found = fonts_.Get(data_key); found != fonts_.end()) {
    return found->second;
  }
  auto font = base::MakeRefCounted<SimpleFontData>(
      GetFace(oriented.face), oriented, description.subpixel_ascent_descent);
  fonts_.Put(data_key, font);
  return font;
}

scoped_refptr<const MachineFace> FontCache::GetFace(uint32_t face) const {
  if (const auto found = faces_.Get(face); found != faces_.end()) {
    return found->second;
  }
  auto made = base::MakeRefCounted<MachineFace>(*table_, face, copies_);
  faces_.Put(face, made);
  return made;
}

bool FontCache::HasCharacter(const FontKey& key, uint32_t character) const {
  return GetFace(key.face)->GlyphForCharacter(character).has_value();
}

std::optional<FontKey> FontCache::FallbackOnStandardFontStyle(
    const FontDescription& description,
    uint32_t character) const {
  FontDescription substitute = description;
  substitute.style = kNormalSlopeValue;
  substitute.weight = kNormalWeightValue;
  const std::string family =
      FoldName(description.families.empty()
                   ? base::ASCIIToUTF16(StandardFontFamilyName())
                   : description.families.front().name);
  std::optional<FontKey> key =
      GetFontKey(substitute, family, AlternateFontName::kAllowAlternate);
  if (!key || !HasCharacter(*key, character)) {
    return std::nullopt;
  }
  key->synthetic_bold = description.weight >= kBoldThreshold &&
                        description.synthetic_bold_allowed;
  key->synthetic_italic = description.style == kItalicSlopeValue &&
                          description.synthetic_italic_allowed;
  return key;
}

std::optional<FontKey> FontCache::GetFallbackFamilyFromHardcodedChoices(
    const FontDescription& description,
    uint32_t character,
    FontFallbackPriority fallback_priority) const {
  const FallbackFamily fallback = GetFallbackFamily(
      static_cast<UChar32>(character), description.generic_family,
      ScriptForHan(description.locale, accept_languages_), fallback_priority,
      [this](std::string_view name) {
        return table_->FindFamily(base::ToLowerASCII(name)).has_value();
      });
  const auto try_family =
      [&](std::string_view family) -> std::optional<FontKey> {
    const std::optional<FontKey> key =
        GetFontKey(description, base::ToLowerASCII(family),
                   AlternateFontName::kAllowAlternate);
    return key && HasCharacter(*key, character) ? key : std::nullopt;
  };
  if (!fallback.family.empty()) {
    if (const std::optional<FontKey> key = try_family(fallback.family)) {
      return key;
    }
  }
  for (const std::string_view family : GetPanUnicodeFonts(fallback.script)) {
    if (const std::optional<FontKey> key = try_family(family)) {
      return key;
    }
  }
  return std::nullopt;
}

std::optional<FontKey> FontCache::GetDWriteFallbackFamily(
    const FontDescription& description,
    uint32_t character) const {
  const std::optional<Typeface> typeface =
      MatchCharacter(*table_, character, description.GetFontStyle());
  if (!typeface) {
    return std::nullopt;
  }
  FontDescription updated = description;
  UpdateFromFontStyle(updated, typeface->style);
  const std::string family = FoldName(
      base::UTF8ToUTF16(table_->Text(table_->Family(typeface->family).name)));
  const std::optional<FontKey> key =
      GetFontKey(updated, family, AlternateFontName::kAllowAlternate);
  return key && HasCharacter(*key, character) ? key : std::nullopt;
}

}  // namespace mitto::fonts
