// Copyright 2023 Google LLC
// Use of this source code is governed by a BSD-style license that can be
// found in the file third_party/skia/LICENSE of Chromium's source tree.
//
// How wide a glyph is that a font has as images, and where its image is, by the
// font's `CBLC` and `CBDT` tables, which have it at a few sizes. Skia takes the
// advance that the image says and not the font's own.
//
// Upstream: third_party/rust/chromium_crates_io/vendor/read-fonts-v0_45/src/tables/bitmap.rs
// Upstream: third_party/skia/src/ports/fontations/src/bitmap.rs

#ifndef MITTO_FONTS_BITMAP_ADVANCES_H_
#define MITTO_FONTS_BITMAP_ADVANCES_H_

#include <stdint.h>

#include <optional>

#include "base/containers/span.h"
#include "mitto/fonts/font_face.h"

namespace mitto::fonts {

// The advance in pixels at a size, from the images for the next larger one or
// the largest there are. Nullopt if these have none of the glyph.
//
// `index` is the font's `CBLC` and `images` its `CBDT`. The sanitizer lets both
// through as they are, so they may say anything.
std::optional<float> MeasureBitmapAdvance(base::span<const uint8_t> index,
                                          base::span<const uint8_t> images,
                                          Glyph glyph,
                                          float size);

// Where the same image is, by the size that the metrics give it, which is its
// PNG's own.
std::optional<GlyphBounds> MeasureBitmapBounds(base::span<const uint8_t> index,
                                               base::span<const uint8_t> images,
                                               Glyph glyph,
                                               float size);

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_BITMAP_ADVANCES_H_
