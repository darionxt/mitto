// Copyright 2019 The Android Open Source Project
// Copyright 2011 Google Inc.
// Copyright 2023 Google LLC
// Use of this source code is governed by a BSD-style license that can be
// found in the file third_party/skia/LICENSE of Chromium's source tree.
//
// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A face as a page's own font file has it, at a place of its axes. HarfBuzz
// reads the file. How high a line of it is and how wide its glyphs are at a
// size goes by the engine that Chrome on Windows gives the font to, whose rules
// these are.
//
// Upstream: third_party/blink/renderer/platform/fonts/opentype/color_table_lookup.cc
// Upstream: third_party/skia/src/core/SkStrikeSpec.cpp
// Upstream: third_party/skia/src/ports/SkScalerContext_win_dw.cpp
// Upstream: third_party/skia/src/ports/SkTypeface_fontations.cpp
// Upstream: third_party/rust/chromium_crates_io/vendor/skrifa-v0_48/src/instance.rs
// Upstream: third_party/rust/chromium_crates_io/vendor/skrifa-v0_48/src/metrics.rs

#ifndef MITTO_FONTS_LOADED_FACE_H_
#define MITTO_FONTS_LOADED_FACE_H_

// clang-format off
#include <hb.h>
#include <hb-cplusplus.hh>
// clang-format on
#include <stdint.h>

#include <optional>
#include <vector>

#include "base/containers/span.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/fonts/font_face.h"
#include "mitto/fonts/font_format_check.h"
#include "mitto/fonts/font_platform_data.h"

namespace mitto::fonts {

class LoadedFace final : public FontFace {
 public:
  // The font of `face`, which the sanitizer has let through, at `place`: a
  // number for each of its axes, in their order, where those that are left out
  // stand where the file has them. Null if the font does not say how many units
  // an em has.
  static scoped_refptr<const LoadedFace> Create(hb_face_t& face,
                                                base::span<const float> place);

  // The face in its own units, with HarfBuzz's functions.
  hb_font_t* font() const { return font_.get(); }

  FontEngine engine() const { return engine_; }

  // FontFace:
  const LoadedFace* AsLoadedFace() const override;
  bool HasColorGlyphs() const override;
  std::optional<Glyph> GlyphForCharacter(uint32_t character) const override;
  int32_t GetAdvance(Glyph glyph) const override;
  TypoHeights GetTypoHeights() const override;

  // The glyph that the font has for a character and a variation selector after
  // it.
  std::optional<Glyph> GlyphForSequence(uint32_t character,
                                        uint32_t selector) const;

  // A glyph's advance in pixels at a size, as Skia gets it from the engine.
  float MeasureAdvance(Glyph glyph, float size) const;

  // The glyphs' advances from top to bottom, as LoadAdvanceHeights() gives
  // them.
  base::span<const uint16_t> advance_heights() const {
    return advance_heights_;
  }

  // The numbers of a line at a size, as Skia gets them from the engine.
  PlatformMetrics GetMetrics(float size) const;

 private:
  // The numbers of a line in the face's units, in which the font's variations
  // are whole numbers too.
  struct Heights {
    int32_t ascent = 0;
    int32_t descent = 0;
    int32_t line_gap = 0;
    int32_t x_height = 0;
    int32_t cap_height = 0;
  };

  // How far a glyph goes up from the baseline, and how high it is from its
  // lowest point.
  struct Box {
    int32_t top = 0;
    int32_t height = 0;
  };

  LoadedFace(hb_face_t& face,
             hb::unique_ptr<hb_font_t> font,
             int32_t units_per_em);
  ~LoadedFace() override;

  Heights ReadHeights() const;
  void SetLineForDirectWrite(Heights& heights) const;
  void SetLineForFontations(Heights& heights) const;

  // Nullopt for a character without a drawn glyph.
  std::optional<Box> GetBox(uint32_t character) const;

  bool HasColoredOutlines(Glyph glyph) const;

  // The height of a letter that OS/2 does not say, in pixels.
  float MeasureLetter(uint32_t character, float size) const;

  const hb::unique_ptr<hb_font_t> font_;
  // The font as its file has it before any variation, and what its `HVAR` adds
  // at `font_`'s place.
  const hb::unique_ptr<hb_font_t> plain_font_;
  const hb::unique_ptr<hb_blob_t> advance_variations_;
  const std::vector<double> region_shares_;
  // The font's glyphs as images, and where each of these is.
  const hb::unique_ptr<hb_blob_t> bitmap_index_;
  const hb::unique_ptr<hb_blob_t> bitmaps_;
  const std::vector<uint16_t> advance_heights_;
  const FontEngine engine_;
  // Whether the outlines are TrueType's, which Fontations hints.
  const bool has_true_type_outlines_;
  // `font_` with nothing but outlines, for their boxes.
  const hb::unique_ptr<hb_font_t> outline_font_;
  const Heights heights_;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_LOADED_FACE_H_
