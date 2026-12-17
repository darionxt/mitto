// Copyright (c) 2012 Google Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/platform/fonts/shaping/harfbuzz_face.cc

#include "mitto/fonts/harfbuzz_face.h"

#include <stddef.h>

#include <optional>
#include <type_traits>

#include "base/compiler_specific.h"
#include "base/no_destructor.h"
#include "mitto/fonts/character.h"
#include "mitto/fonts/copied_face.h"
#include "mitto/fonts/font_face.h"
#include "mitto/fonts/font_platform_data.h"

namespace mitto::fonts {

namespace {

const HarfBuzzFace& FaceOf(const void* font_data) {
  return *static_cast<const HarfBuzzFace*>(font_data);
}

// What the font itself has for a character, as the parent of Blink's font tells
// it.
bool GetOwnGlyph(const HarfBuzzFace& face,
                 hb_codepoint_t unicode,
                 hb_codepoint_t* glyph) {
  const std::optional<Glyph> own =
      face.copy() ? face.copy()->GlyphForCharacter(unicode)
                  : face.platform_data().face().GlyphForCharacter(unicode);
  if (!own) {
    return false;
  }
  *glyph = *own;
  return true;
}

hb_bool_t GetGlyph(hb_font_t*,
                   void* font_data,
                   hb_codepoint_t unicode,
                   hb_codepoint_t variation_selector,
                   hb_codepoint_t* glyph,
                   void*) {
  const HarfBuzzFace& face = FaceOf(font_data);

  // If the system fonts do not have a glyph coverage for line separator
  // (0x2028) or paragraph separator (0x2029), missing glyph would be displayed
  // in Chrome instead. To prevent that, we are replacing line and paragraph
  // separators with space, as it is said in unicode specification, compare:
  // https://www.unicode.org/faq/unsup_char.html#2.
  if (unicode == kLineSeparator || unicode == kParagraphSeparator) {
    unicode = kSpace;
  }

  // Only the caller's copy of a font tells which glyphs it has for a variation
  // sequence. Blink asks for one in every mode, also when it ignores selectors
  // because no font had all of a cluster's. Where the copy has none for a
  // sequence that is not of emoji, Blink looks for one in the other fonts
  // first, which may be no copies here, so that this font keeps the character.
  if (variation_selector != 0 && face.copy()) {
    if (const std::optional<Glyph> own =
            face.copy()->GlyphForSequence(unicode, variation_selector)) {
      *glyph = *own;
      return true;
    }
  }
  const bool consider_variation_selector =
      face.variation_selector_mode() !=
          VariationSelectorMode::kIgnoreVariationSelector &&
      IsEmojiVariationSequence(static_cast<UChar32>(unicode),
                               static_cast<UChar32>(variation_selector));
  if (variation_selector != 0 && !consider_variation_selector) {
    return false;
  }
  if (!GetOwnGlyph(face, unicode, glyph)) {
    return false;
  }
  if (consider_variation_selector) {
    // Found a glyph for the base character from variation sequence ignoring
    // variation selector. We check whether a typeface has colored table and
    // based on that we make an assumption whether a font has a colored or
    // monochromatic glyph for base character from variation sequence. We set
    // `glyph` to `kUnmatchedVSGlyphId` only when font has a wrong presentation
    // for base character.
    const bool text_presentation_requested =
        variation_selector == kVariationSelector15;
    if (face.platform_data().face().HasColorGlyphs() ==
        text_presentation_requested) {
      *glyph = kUnmatchedVSGlyphId;
    }
  }
  return true;
}

hb_bool_t GetNominalGlyph(hb_font_t* font,
                          void* font_data,
                          hb_codepoint_t unicode,
                          hb_codepoint_t* glyph,
                          void* user_data) {
  return GetGlyph(font, font_data, unicode, 0, glyph, user_data);
}

// The entry at `index` of a list of HarfBuzz's, whose entries are `stride`
// bytes apart.
template <typename T>
T& EntryAt(T* first, unsigned int index, unsigned int stride) {
  using Byte = std::conditional_t<std::is_const_v<T>, const unsigned char,
                                  unsigned char>;
  // SAFETY: HarfBuzz calls with as many entries as it says.
  return *reinterpret_cast<T*>(
      UNSAFE_BUFFERS(reinterpret_cast<Byte*>(first) + size_t{index} * stride));
}

// Stops at the first character that the font lacks, which HarfBuzz then asks
// for by itself. A font's own signs for the separators of lines and paragraphs
// stay here, as in Blink.
unsigned int GetNominalGlyphs(hb_font_t*,
                              void* font_data,
                              unsigned int count,
                              const hb_codepoint_t* first_unicode,
                              unsigned int unicode_stride,
                              hb_codepoint_t* first_glyph,
                              unsigned int glyph_stride,
                              void*) {
  const HarfBuzzFace& face = FaceOf(font_data);
  for (unsigned int i = 0; i < count; ++i) {
    if (!GetOwnGlyph(face, EntryAt(first_unicode, i, unicode_stride),
                     &EntryAt(first_glyph, i, glyph_stride))) {
      return i;
    }
  }
  return count;
}

hb_position_t GetAdvance(const HarfBuzzFace& face, hb_codepoint_t glyph) {
  const FontPlatformData& platform_data = face.platform_data();
  if (const CopiedFace* const copy = face.copy()) {
    const std::optional<Glyph> in_table = copy->GlyphInTable(glyph);
    return in_table ? platform_data.GetAdvance(*in_table)
                    : platform_data.GetDrawnAdvance(copy->GetAdvance(glyph));
  }
  return glyph < platform_data.face().numbers().glyphs
             ? platform_data.GetAdvance(static_cast<Glyph>(glyph))
             : 0;
}

hb_position_t GetHorizontalAdvance(hb_font_t*,
                                   void* font_data,
                                   hb_codepoint_t glyph,
                                   void*) {
  return GetAdvance(FaceOf(font_data), glyph);
}

void GetHorizontalAdvances(hb_font_t*,
                           void* font_data,
                           unsigned int count,
                           const hb_codepoint_t* first_glyph,
                           unsigned int glyph_stride,
                           hb_position_t* first_advance,
                           unsigned int advance_stride,
                           void*) {
  const HarfBuzzFace& face = FaceOf(font_data);
  for (unsigned int i = 0; i < count; ++i) {
    EntryAt(first_advance, i, advance_stride) =
        GetAdvance(face, EntryAt(first_glyph, i, glyph_stride));
  }
}

hb_font_funcs_t* GetFontFunctions() {
  static const base::NoDestructor<hb::unique_ptr<hb_font_funcs_t>> functions(
      [] {
        hb::unique_ptr<hb_font_funcs_t> made(hb_font_funcs_create());
        hb_font_funcs_set_variation_glyph_func(made.get(), GetGlyph, nullptr,
                                               nullptr);
        hb_font_funcs_set_nominal_glyph_func(made.get(), GetNominalGlyph,
                                             nullptr, nullptr);
        hb_font_funcs_set_nominal_glyphs_func(made.get(), GetNominalGlyphs,
                                              nullptr, nullptr);
        hb_font_funcs_set_glyph_h_advance_func(made.get(), GetHorizontalAdvance,
                                               nullptr, nullptr);
        hb_font_funcs_set_glyph_h_advances_func(
            made.get(), GetHorizontalAdvances, nullptr, nullptr);
        hb_font_funcs_make_immutable(made.get());
        return made;
      }());
  return functions->get();
}

}  // namespace

HarfBuzzFace::HarfBuzzFace(const FontPlatformData& platform_data)
    : platform_data_(platform_data),
      copy_(platform_data.face().GetCopy()),
      font_(copy_ ? hb_font_create_sub_font(copy_->font())
                  : hb_font_create(platform_data.face().GetHarfBuzzFace())) {
  hb_font_set_funcs(font_.get(), GetFontFunctions(), this, nullptr);
  const int32_t scale = ToHarfBuzzPosition(platform_data.size());
  hb_font_set_scale(font_.get(), scale, scale);
  if (!GetOwnGlyph(*this, kSpace, &space_glyph_)) {
    space_glyph_ = kMissingGlyph;
  }
}

HarfBuzzFace::~HarfBuzzFace() = default;

}  // namespace mitto::fonts
