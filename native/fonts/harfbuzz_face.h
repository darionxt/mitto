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
// Copyright 2019 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/fonts/shaping/harfbuzz_face.h
// Upstream: third_party/blink/renderer/platform/fonts/shaping/harfbuzz_font_data.h
// Upstream: third_party/blink/renderer/platform/fonts/shaping/variation_selector_mode.h

#ifndef MITTO_FONTS_HARFBUZZ_FACE_H_
#define MITTO_FONTS_HARFBUZZ_FACE_H_

// clang-format off
#include <hb.h>
#include <hb-cplusplus.hh>
// clang-format on

#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "mitto/fonts/open_type_vertical_data.h"
#include "mitto/fonts/unicode_range_set.h"

namespace mitto::fonts {

class CopiedFace;
class FontPlatformData;

// What a character's glyph becomes when a face has the character, but not in
// the presentation that a variation selector asks for.
inline constexpr hb_codepoint_t kUnmatchedVSGlyphId =
    static_cast<hb_codepoint_t>(-1);

enum class VariationSelectorMode {
  // If variation selectors are specified in the text, perform cluster matching
  // and take the specified variation selector into account.
  kUseSpecifiedVariationSelector,
  // Fallback font selection will only respect the order in which fonts are
  // specified, ignoring variation selectors in the text during cluster
  // matching.
  kIgnoreVariationSelector,
};

// A font at its size for HarfBuzz, which asks it for its glyphs and their
// advances.
class HarfBuzzFace {
 public:
  // `platform_data` outlives the face.
  explicit HarfBuzzFace(const FontPlatformData& platform_data);

  HarfBuzzFace(const HarfBuzzFace&) = delete;
  HarfBuzzFace& operator=(const HarfBuzzFace&) = delete;

  ~HarfBuzzFace();

  hb_font_t* GetScaledFont() const { return font_.get(); }

  const FontPlatformData& platform_data() const { return *platform_data_; }

  // The caller's copy of the font, by whose numbers the glyphs then go, or
  // null.
  const CopiedFace* copy() const { return copy_; }

  // The glyph of a space, or the missing one.
  hb_codepoint_t space_glyph() const { return space_glyph_; }

  // How the glyphs are measured from top to bottom, for upright vertical text.
  const OpenTypeVerticalData& VerticalData() const { return vertical_data_; }

  // HarfBuzzFontData::height_fallback_: the advance from top to bottom of a
  // glyph that the numbers say none for.
  int height_fallback() const { return height_fallback_; }

  VariationSelectorMode variation_selector_mode() const {
    return variation_selector_mode_;
  }
  void SetVariationSelectorMode(VariationSelectorMode mode) {
    variation_selector_mode_ = mode;
  }

  // The characters that the font is for, of which null is all. It outlives its
  // use here, which ends with the next call.
  const UnicodeRangeSet* range_set() const { return range_set_; }
  void SetRangeSet(const UnicodeRangeSet* range_set) { range_set_ = range_set; }

 private:
  const raw_ref<const FontPlatformData> platform_data_;
  const raw_ptr<const CopiedFace> copy_;
  const hb::unique_ptr<hb_font_t> font_;
  hb_codepoint_t space_glyph_ = 0;
  OpenTypeVerticalData vertical_data_;
  int height_fallback_ = 0;
  VariationSelectorMode variation_selector_mode_ =
      VariationSelectorMode::kUseSpecifiedVariationSelector;
  raw_ptr<const UnicodeRangeSet> range_set_ = nullptr;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_HARFBUZZ_FACE_H_
