// Copyright (C) 2012 Google Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/platform/fonts/shaping/harfbuzz_shaper.h

#ifndef MITTO_FONTS_HARFBUZZ_SHAPER_H_
#define MITTO_FONTS_HARFBUZZ_SHAPER_H_

#include <stdint.h>

#include <string_view>
#include <vector>

#include "base/containers/span.h"
#include "base/memory/raw_ref.h"
#include "base/memory/raw_span.h"
#include "mitto/fonts/font_face.h"
#include "mitto/fonts/han_kerning.h"
#include "mitto/fonts/run_segmenter.h"
#include "mitto/fonts/shape_result.h"
#include "third_party/icu/source/common/unicode/uscript.h"

namespace mitto::fonts {

class Font;
class FontCache;
class LayoutLocale;
class SimpleFontData;

// Turns text into glyphs of a style's fonts, as Blink does with HarfBuzz: run
// by run of one script, each with the first font that has the characters.
class HarfBuzzShaper {
 public:
  // `cache` and `text` outlive the shaper. The text is the whole of a line or
  // of a paragraph, for the characters around a part choose its glyphs too.
  HarfBuzzShaper(FontCache& cache, std::u16string_view text);
  // The same for a text whose segments its owner keeps, as it shapes parts of
  // it again and again. They cover the text, and outlive the shaper. For a
  // font in mixed vertical text, they are cut by orientation too, as
  // RunSegmenter does for that orientation.
  HarfBuzzShaper(FontCache& cache,
                 std::u16string_view text,
                 base::span<const RunSegmenter::Range> segments);

  // A glyph of one font alone, and its advance and its offset along the line.
  struct GlyphData {
    uint32_t cluster = 0;
    Glyph glyph = kMissingGlyph;
    float advance = 0;
    float offset = 0;
  };

  // The glyphs of a whole text from left to right, or from top to bottom, with
  // none of a style's features and no other font for what this one lacks.
  static std::vector<GlyphData> GetGlyphData(const SimpleFontData& font,
                                             const LayoutLocale& locale,
                                             UScriptCode script,
                                             bool is_horizontal,
                                             std::u16string_view text);

  HarfBuzzShaper(const HarfBuzzShaper&) = delete;
  HarfBuzzShaper& operator=(const HarfBuzzShaper&) = delete;

  ~HarfBuzzShaper();

  // Shapes the part of the text from `start` to `end`, all of which reads in
  // one direction. The options say which of its ends is one of a line. The
  // font's orientation says which runs stand upright, which are shaped from
  // top to bottom.
  ShapeResult Shape(const Font& font,
                    TextDirection direction,
                    uint32_t start,
                    uint32_t end,
                    HanKerning::Options options = {}) const;

 private:
  void ShapeSegment(const Font& font,
                    const RunSegmenter::Range& segment,
                    HanKerning::Options options,
                    ShapeResultBuilder& result) const;

  const raw_ref<FontCache> cache_;
  const std::u16string_view text_;
  const std::vector<RunSegmenter::Range> own_segments_;
  const base::raw_span<const RunSegmenter::Range> segments_;
  // Whether the segments are the shaper's own, which it cuts again for a font
  // in mixed vertical text.
  const bool owns_segments_ = false;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_HARFBUZZ_SHAPER_H_
