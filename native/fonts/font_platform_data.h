// Copyright (c) 2006, 2007, 2008, Google Inc. All rights reserved.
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
// Copyright 2014 Google Inc.
// Use of this source code is governed by a BSD-style license that can be
// found in the file third_party/skia/LICENSE of Chromium's source tree.
//
// A face at a size in device pixels, with the numbers that Skia reads from
// DirectWrite, or from Fontations for some of a page's own faces, on Windows.
//
// Upstream: third_party/blink/renderer/platform/fonts/font_platform_data.h
// Upstream: third_party/skia/src/ports/SkScalerContext_win_dw.h

#ifndef MITTO_FONTS_FONT_PLATFORM_DATA_H_
#define MITTO_FONTS_FONT_PLATFORM_DATA_H_

#include <stdint.h>

#include <compare>
#include <memory>
#include <optional>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/fonts/font_description.h"
#include "mitto/fonts/font_face.h"
#include "mitto/fonts/font_orientation.h"

namespace mitto::fonts {

class HarfBuzzFace;

// What makes one font another: the parts of Blink's FontPlatformData that its
// widths and its looks depend on.
struct FontKey {
  auto operator<=>(const FontKey&) const = default;

  uint32_t face = 0;
  float size = 0;
  // Whether DirectWrite makes the face bolder itself, which it still does in
  // Chrome for a face with bitmaps.
  bool made_up_bold = false;
  // Whether Blink draws the glyphs bolder or at a slant, which leaves their
  // advances alone.
  bool synthetic_bold = false;
  bool synthetic_italic = false;
  // Which glyphs stand upright in vertical text, and which advances they
  // take.
  FontOrientation orientation = FontOrientation::kHorizontal;
  // What a page's own face says of features in its rule, less what the style
  // says itself.
  std::vector<FontSetting<int>> feature_settings = {};
};

// The parts of SkFontMetrics that Blink's layout reads, all of them upwards
// from the baseline but the descent.
struct PlatformMetrics {
  float ascent = 0;
  float descent = 0;
  float leading = 0;
  float x_height = 0;
  float cap_height = 0;
  float max_char_width = 0;
  // 0 where Blink takes the advance of "x", as with DirectWrite.
  float avg_char_width = 0;
  float underline_thickness = 0;
};

// SkiaScalarToHarfBuzzPosition(): a length in pixels in 1/65536 px.
int32_t ToHarfBuzzPosition(float value);

class FontPlatformData {
 public:
  // `face` is the one that `key` names.
  FontPlatformData(scoped_refptr<const FontFace> face, const FontKey& key);

  FontPlatformData(const FontPlatformData&) = delete;
  FontPlatformData& operator=(const FontPlatformData&) = delete;

  ~FontPlatformData();

  const FontFace& face() const { return *face_; }
  const FontKey& key() const { return key_; }
  float size() const { return key_.size; }
  SyntheticStyle synthetic_style() const {
    return {.is_bold = key_.synthetic_bold,
            .is_slanted = key_.synthetic_italic};
  }
  FontOrientation Orientation() const { return key_.orientation; }
  bool IsVerticalAnyUpright() const {
    return ::mitto::fonts::IsVerticalAnyUpright(key_.orientation);
  }
  bool IsVerticalNonCJKUpright() const {
    return ::mitto::fonts::IsVerticalNonCJKUpright(key_.orientation);
  }

  // A glyph's advance in 1/65536 px, as HarfBuzz gets it from Skia.
  int32_t GetAdvance(Glyph glyph) const;

  // The same for a glyph of the caller's copy of a Machine's face that the
  // table does not have and that is `units` wide. GDI may give it another width
  // at a size with bitmaps, as it may any glyph that only a substitution draws.
  int32_t GetDrawnAdvance(int32_t units) const;

  PlatformMetrics GetMetrics() const;

  // The font for HarfBuzz, which is made at the first call.
  HarfBuzzFace& GetHarfBuzzFace() const;

 private:
  // By the numbers of a Machine's face.
  int32_t MeasureAdvance(int32_t units, std::optional<Glyph> glyph) const;
  int32_t MeasureWithGdi(int32_t units, std::optional<Glyph> glyph) const;
  // The whole pixels that GDI gives a glyph of `units` at `size`.
  int32_t GetGdiWidth(int32_t units,
                      std::optional<Glyph> glyph,
                      uint32_t size) const;

  const scoped_refptr<const FontFace> face_;
  const FontKey key_;
  // The face, if it is one of the Machine's.
  const raw_ptr<const MachineFace> machine_face_;
  // Whether Skia measures the text in GDI's mode at this size, for which the
  // face then has bitmaps, and the size that it asks DirectWrite for.
  const float gdi_text_size_;
  const bool measures_with_gdi_;
  mutable std::unique_ptr<HarfBuzzFace> harfbuzz_face_;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_FONT_PLATFORM_DATA_H_
