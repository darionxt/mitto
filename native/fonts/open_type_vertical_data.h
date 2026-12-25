// Copyright (C) 2012 Koji Ishii <kojiishi@gmail.com>
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE INC. AND ITS CONTRIBUTORS ``AS IS''
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
// THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL APPLE INC. OR ITS CONTRIBUTORS
// BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
// CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
// SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
// CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
// THE POSSIBILITY OF SUCH DAMAGE.
//
// Upstream: third_party/blink/renderer/platform/fonts/opentype/open_type_vertical_data.h

#ifndef MITTO_FONTS_OPEN_TYPE_VERTICAL_DATA_H_
#define MITTO_FONTS_OPEN_TYPE_VERTICAL_DATA_H_

#include <hb.h>
#include <stddef.h>
#include <stdint.h>

#include <optional>
#include <vector>

#include "base/containers/flat_map.h"
#include "base/containers/span.h"
#include "base/memory/raw_ref.h"
#include "mitto/fonts/font_face.h"
#include "mitto/fonts/font_table.h"
#include "mitto/fonts/font_tables.h"

namespace mitto::fonts {

class LoadedFace;

// The part of OpenTypeVerticalData::LoadMetrics() that reads `vhea` and `vmtx`:
// how high each glyph of a font file is, in the font's units, by the glyph's
// number, where the glyphs after the last entry are as high as it. Empty for a
// font without vertical metrics, which one is too whose `vhea` is cut short or
// whose `vmtx` holds fewer entries than `vhea` says. Of more entries than the
// `glyphs` of the font, those that no glyph has are left out.
std::vector<uint16_t> LoadAdvanceHeights(base::span<const uint8_t> vhea,
                                         base::span<const uint8_t> vmtx,
                                         size_t glyphs);
std::vector<uint16_t> LoadAdvanceHeights(const FontTables& tables,
                                         size_t glyphs);

// Where the glyphs of a font file hang in upright text, in the font's units:
// by its `VORG`, or else by how far below the top of its advance each one's ink
// begins, where the glyphs after the last entry take that one's.
struct VerticalOrigins {
  // The height above the baseline of the glyphs that `VORG` does not name.
  // Nullopt for a font without it.
  std::optional<int16_t> default_vert_origin_y;
  base::flat_map<Glyph, int16_t> vert_origin_y;
  std::vector<int16_t> top_side_bearings;
};

// The part of OpenTypeVerticalData::LoadMetrics() that reads them. A font
// without vertical metrics has none, and one with a damaged `VORG` or `vmtx`
// has those of the other table. `glyphs` is how many the font has: a `vmtx` may
// go on after the last one's bearing.
VerticalOrigins LoadVerticalOrigins(base::span<const uint8_t> vhea,
                                    base::span<const uint8_t> vorg,
                                    base::span<const uint8_t> vmtx,
                                    size_t glyphs);

// What vertical text measures a font's glyphs by: their advances from top to
// bottom, which the numbers of a Machine's face hold for the glyphs of
// characters and a loaded one's file for all, and where the glyphs stand.
class OpenTypeVerticalData {
 public:
  // `face` outlives the data.
  explicit OpenTypeVerticalData(const FontFace& face);

  OpenTypeVerticalData(const OpenTypeVerticalData&) = delete;
  OpenTypeVerticalData& operator=(const OpenTypeVerticalData&) = delete;

  void SetScaleAndFallbackMetrics(float size_per_unit,
                                  float ascent,
                                  int height);
  float AdvanceHeight(Glyph) const;
  // The same of a glyph of a font's file, by LoadAdvanceHeights() of the file
  // and its number of the glyph. A file has all of its glyphs' own, also where
  // the numbers have none.
  float AdvanceHeightInFile(base::span<const uint16_t> heights,
                            uint32_t glyph) const;
  // The point from which each glyph is drawn at `size` in `style`, two numbers
  // each, as offsets of the glyph's horizontal origin. The numbers of a
  // Machine's face hold no `VORG` and no top side bearings, so its glyphs
  // always hang from the ascent, as in a face without them. Only where glyphs
  // are drawn depends on it, and by that HanKerning tells how a loaded face's
  // punctuation looks.
  void GetVerticalTranslationsForGlyphs(float size,
                                        SyntheticStyle style,
                                        base::span<const Glyph> glyphs,
                                        base::span<float> out_xy_array) const;

 private:
  float GetVerticalTranslationInFile(const LoadedFace& face,
                                     float size,
                                     SyntheticStyle style,
                                     Glyph glyph) const;

  const raw_ref<const FontFace> face_;
  // Of a Machine's face.
  TableList advance_heights_;
  float size_per_unit_ = 0;
  float ascent_fallback_ = 0;
  int height_fallback_ = 0;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_OPEN_TYPE_VERTICAL_DATA_H_
