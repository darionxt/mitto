// Copyright (C) 2006, 2008 Apple Computer, Inc.  All rights reserved.
// Copyright (C) 2007-2008 Torch Mobile, Inc.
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
// Finds the fonts for a style and a character as Chrome on Windows does, and
// keeps those that it found.
//
// Upstream: third_party/blink/renderer/platform/fonts/font_cache.h

#ifndef MITTO_FONTS_FONT_CACHE_H_
#define MITTO_FONTS_FONT_CACHE_H_

#include <stdint.h>

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/containers/lru_cache.h"
#include "base/memory/raw_ref.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/fonts/custom_font_data.h"
#include "mitto/fonts/font_copies.h"
#include "mitto/fonts/font_custom_platform_data.h"
#include "mitto/fonts/font_description.h"
#include "mitto/fonts/font_face.h"
#include "mitto/fonts/font_fallback_priority.h"
#include "mitto/fonts/font_table.h"
#include "mitto/fonts/machine_fonts.h"
#include "mitto/fonts/simple_font_data.h"

namespace mitto::fonts {

class FontCache {
 public:
  // `table` outlives the cache. The languages are those of Accept-Language, in
  // its order, which tell the script of ideographs where the page does not. The
  // caller's copies of the font files, if it has any, shape the text.
  FontCache(const FontTable& table,
            const std::vector<std::string>& accept_languages,
            scoped_refptr<FontCopies> copies = nullptr);
  ~FontCache();

  FontCache(const FontCache&) = delete;
  FontCache& operator=(const FontCache&) = delete;

  // The font of a family that fits a style best, or null if the Machine has
  // neither the family nor one that Chrome takes instead.
  scoped_refptr<const SimpleFontData> GetFontData(
      const FontDescription& description,
      std::u16string_view family);

  // The same for an entry of `font-family`, where a generic family stands for
  // the one of Chrome's settings. `font-size-adjust` sizes that one by its own
  // metrics.
  scoped_refptr<const SimpleFontData> GetFontData(
      const FontDescription& description,
      const FontFamily& family);

  // The font that `local()` finds by its full name or its PostScript name, or
  // null.
  scoped_refptr<const FontCustomPlatformData> GetLocalFont(
      std::u16string_view name) const;

  // What stands in for a face of the page's that still loads.
  scoped_refptr<const SimpleFontData> GetLoadingFallbackFontData(
      const FontDescription& description,
      scoped_refptr<const CustomFontData> custom_font_data);

  // Whether the Machine has a family, which `document.fonts.check()` asks. A
  // generic family stands for the one of Chrome's settings. A name that stands
  // for another family, such as `Helvetica`, counts once GetFontData() gave a
  // font for it and the same description, as Blink keeps that font by the name.
  bool IsPlatformFamilyMatchAvailable(const FontDescription& description,
                                      const FontFamily& family) const;

  // The font for a character that no family of the style has, or null if the
  // Machine has none.
  scoped_refptr<const SimpleFontData> FallbackFontForCharacter(
      const FontDescription& description,
      uint32_t character,
      FontFallbackPriority fallback_priority);

  scoped_refptr<const SimpleFontData> GetLastResortFallbackFont(
      const FontDescription& description);

 private:
  enum class AlternateFontName { kAllowAlternate, kNoAlternate };

  // A key and whether the font keeps the fractions of its ascent.
  using FontDataKey = std::pair<FontKey, bool>;
  // A folded family, and what a style asked of it.
  using AlternateKey = std::pair<std::string, FontCacheKey>;

  // The family that Chrome's settings have for an entry of `font-family`, or
  // empty if the entry is no generic family.
  std::string_view SettingsFamily(const FontDescription& description,
                                  const FontFamily& family) const;
  // FontCache::GetFontPlatformData(), whose `family` is folded.
  std::optional<FontKey> GetFontKey(const FontDescription& description,
                                    std::string_view family,
                                    AlternateFontName alternate_name) const;
  std::optional<FontKey> CreateFontKey(const FontDescription& description,
                                       std::string_view family) const;
  scoped_refptr<const SimpleFontData> GetFontDataForKey(
      const FontDescription& description,
      const FontKey& key);
  scoped_refptr<const FontFace> GetFace(uint32_t face) const;
  bool HasCharacter(const FontKey& key, uint32_t character) const;

  std::optional<FontKey> FallbackOnStandardFontStyle(
      const FontDescription& description,
      uint32_t character) const;
  std::optional<FontKey> GetFallbackFamilyFromHardcodedChoices(
      const FontDescription& description,
      uint32_t character,
      FontFallbackPriority fallback_priority) const;
  std::optional<FontKey> GetDWriteFallbackFamily(
      const FontDescription& description,
      uint32_t character) const;

  const raw_ref<const FontTable> table_;
  const std::vector<std::string> accept_languages_;
  const scoped_refptr<FontCopies> copies_;
  base::LRUCache<FontDataKey, scoped_refptr<const SimpleFontData>> fonts_;
  // The names that gave the font of another family.
  base::LRUCacheSet<AlternateKey> used_alternates_;
  // The faces, which the fonts of several sizes share.
  mutable base::LRUCache<uint32_t, scoped_refptr<const FontFace>> faces_;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_FONT_CACHE_H_
