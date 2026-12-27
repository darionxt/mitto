// Copyright 2011 Google Inc.
// Use of this source code is governed by a BSD-style license that can be
// found in the file third_party/skia/LICENSE of Chromium's source tree.
//
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/skia/src/ports/SkScalerContext_win_dw.cpp
// Upstream: third_party/blink/renderer/platform/fonts/skia/skia_text_metrics.cc

#include "mitto/fonts/font_platform_data.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "base/check_op.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/fonts/harfbuzz_face.h"
#include "mitto/fonts/loaded_face.h"
#include "mitto/fonts/machine_face.h"

namespace mitto::fonts {

namespace {

// The bit of OS/2's fsSelection that says to take the typographic heights.
constexpr uint32_t kUseTypoMetrics = 0x80;

// make_font_data.py's `strikes`.
struct Strikes {
  TableList sizes;
  TableList widths;
  TableList blank;
};

struct WidthsOfSize {
  uint32_t size;
  TableList segments;
};

// DirectWrite's numbers of a face, as DWRITE_FONT_METRICS has them.
struct DesignMetrics {
  int32_t ascent;
  int32_t descent;
  int32_t line_gap;
  int32_t x_height;
  int32_t cap_height;
  int32_t underline_thickness;
};

DesignMetrics GetDesignMetrics(const FaceNumbers& face) {
  DesignMetrics metrics{
      .x_height = face.x_height,
      .cap_height = face.cap_height,
      .underline_thickness = face.underline_thickness,
  };
  if (face.selection & kUseTypoMetrics) {
    metrics.ascent = face.typo_ascent;
    metrics.descent = -face.typo_descent;
    metrics.line_gap = face.typo_line_gap;
  } else {
    metrics.ascent = face.win_ascent;
    metrics.descent = face.win_descent;
    metrics.line_gap = std::max(0, face.ascent - face.descent + face.line_gap -
                                       face.win_ascent - face.win_descent);
  }
  return metrics;
}

// A number of the face as IDWriteFontFace::GetGdiCompatibleMetrics() gives it:
// rounded to whole pixels at `size`, and then in the face's units again.
int32_t RoundToPixels(int32_t units, double size, int32_t units_per_em) {
  const double pixels = std::floor(units * size / units_per_em + 0.5);
  return static_cast<int32_t>(std::floor(pixels * units_per_em / size + 0.5));
}

bool IsGdiSize(const MachineFace* face, float gdi_text_size) {
  if (!face || face->numbers().strikes == 0) {
    return false;
  }
  const auto strikes = face->table().Read<Strikes>(face->numbers().strikes);
  const uint32_t ppem = static_cast<uint32_t>(gdi_text_size);
  for (uint32_t i = 0; i < strikes.sizes.length; ++i) {
    if (face->table().At<uint32_t>(strikes.sizes, i) == ppem) {
      return true;
    }
  }
  return false;
}

}  // namespace

int32_t ToHarfBuzzPosition(float value) {
  return base::ClampFloor<int32_t>(value >= 0 ? value * 65536
                                              : -std::floor(-value * 65536));
}

FontPlatformData::FontPlatformData(scoped_refptr<const FontFace> face,
                                   const FontKey& key)
    : face_(std::move(face)),
      key_(key),
      machine_face_(face_->AsMachineFace()),
      // Skia rounds the size to what GDI's fixed-point numbers hold.
      gdi_text_size_(std::floor(key.size * 64 + 0.5f) / 64),
      measures_with_gdi_(IsGdiSize(machine_face_, gdi_text_size_)) {
  CHECK_EQ(face_->index(), key.face);
}

FontPlatformData::~FontPlatformData() = default;

int32_t FontPlatformData::GetAdvance(Glyph glyph) const {
  if (const LoadedFace* const loaded = face_->AsLoadedFace()) {
    return ToHarfBuzzPosition(
        loaded->MeasureAdvance(glyph, key_.size, key_.synthetic_italic));
  }
  return MeasureAdvance(face_->GetAdvance(glyph), glyph);
}

int32_t FontPlatformData::GetDrawnAdvance(int32_t units) const {
  return MeasureAdvance(units, std::nullopt);
}

int32_t FontPlatformData::MeasureAdvance(int32_t units,
                                         std::optional<Glyph> glyph) const {
  if (measures_with_gdi_) {
    return MeasureWithGdi(units, glyph);
  }
  const int32_t units_per_em = face_->units_per_em();
  const uint32_t offset = machine_face_->numbers().strikes;
  if (key_.made_up_bold && units != 0 && offset != 0) {
    const FontTable& table = machine_face_->table();
    if (!glyph ||
        !table.IsInRanges(table.Read<Strikes>(offset).blank, *glyph)) {
      units += static_cast<int32_t>(std::lround(units_per_em / 50.0));
    }
  }
  return ToHarfBuzzPosition(key_.size * static_cast<float>(units) /
                            static_cast<float>(units_per_em));
}

int32_t FontPlatformData::MeasureWithGdi(int32_t units,
                                         std::optional<Glyph> glyph) const {
  if (units == 0) {
    return 0;
  }
  const int32_t units_per_em = face_->units_per_em();
  // The whole size whose widths DirectWrite gives is the nearest one, though
  // Skia looks for bitmaps at the size rounded down.
  const uint32_t size = static_cast<uint32_t>(gdi_text_size_ + 0.5f);
  // A bold that DirectWrite makes up is a pixel wider at these sizes, whatever
  // the glyph draws and whether or not a character has it.
  const int32_t width =
      GetGdiWidth(units, glyph, size) + (key_.made_up_bold ? 1 : 0);
  units = static_cast<int32_t>(
      std::floor(static_cast<double>(width) * units_per_em / size + 0.5));
  return ToHarfBuzzPosition(static_cast<float>(std::floor(
      static_cast<double>(gdi_text_size_) * units / units_per_em + 0.5)));
}

int32_t FontPlatformData::GetGdiWidth(int32_t units,
                                      std::optional<Glyph> glyph,
                                      uint32_t size) const {
  const FontTable& table = machine_face_->table();
  const auto strikes = table.Read<Strikes>(machine_face_->numbers().strikes);
  for (uint32_t i = 0; i < strikes.widths.length; ++i) {
    const auto widths = table.At<WidthsOfSize>(strikes.widths, i);
    if (!glyph || widths.size != size) {
      continue;
    }
    if (const std::optional<uint32_t> width =
            table.FindInSegments(widths.segments, *glyph)) {
      return static_cast<int32_t>(*width);
    }
  }
  // The table holds only the widths that are not the rounded advances.
  const int64_t units_per_em = face_->units_per_em();
  return static_cast<int32_t>((2 * int64_t{units} * size + units_per_em) /
                              (2 * units_per_em));
}

HarfBuzzFace& FontPlatformData::GetHarfBuzzFace() const {
  if (!harfbuzz_face_) {
    harfbuzz_face_ = std::make_unique<HarfBuzzFace>(*this);
  }
  return *harfbuzz_face_;
}

PlatformMetrics FontPlatformData::GetMetrics() const {
  if (const LoadedFace* const loaded = face_->AsLoadedFace()) {
    return loaded->GetMetrics(key_.size, key_.synthetic_italic);
  }
  // SkScalerContext_DW::generateFontMetrics().
  const FaceNumbers& face = machine_face_->numbers();
  DesignMetrics metrics = GetDesignMetrics(face);
  if (measures_with_gdi_) {
    for (int32_t* value : {&metrics.ascent, &metrics.descent, &metrics.line_gap,
                           &metrics.x_height, &metrics.cap_height,
                           &metrics.underline_thickness}) {
      *value = RoundToPixels(*value, key_.size, face.units_per_em);
    }
  }
  const auto scale = [&](int32_t units) {
    return key_.size * static_cast<float>(units) /
           static_cast<float>(face.units_per_em);
  };
  return {
      .ascent = scale(metrics.ascent),
      .descent = scale(metrics.descent),
      .leading = scale(metrics.line_gap),
      .x_height = scale(metrics.x_height),
      .cap_height = scale(metrics.cap_height),
      .max_char_width = scale(face.box_right) - scale(face.box_left),
      .underline_thickness = scale(metrics.underline_thickness),
  };
}

}  // namespace mitto::fonts
