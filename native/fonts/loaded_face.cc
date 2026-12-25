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
// Upstream: third_party/blink/renderer/platform/fonts/opentype/color_table_lookup.cc
// Upstream: third_party/skia/src/core/SkStrikeSpec.cpp
// Upstream: third_party/skia/src/ports/SkScalerContext_win_dw.cpp
// Upstream: third_party/skia/src/ports/SkTypeface_fontations.cpp
// Upstream: third_party/rust/chromium_crates_io/vendor/skrifa-v0_48/src/instance.rs
// Upstream: third_party/rust/chromium_crates_io/vendor/skrifa-v0_48/src/metrics.rs

#include "mitto/fonts/loaded_face.h"

#include <hb-fontations.h>
#include <hb-ot.h>
#include <stddef.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>
#include <vector>

#include "base/atomic_sequence_num.h"
#include "base/compiler_specific.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/fonts/advance_variations.h"
#include "mitto/fonts/bitmap_advances.h"
#include "mitto/fonts/font_tables.h"
#include "mitto/fonts/open_type_vertical_data.h"
#include "mitto/fonts/table_bytes.h"

namespace mitto::fonts {

namespace {

// The number of the first loaded face, which no Machine has so many faces for.
constexpr uint32_t kFirstIndex = uint32_t{1} << 31;

uint32_t GetNextIndex() {
  static base::AtomicSequenceNumber loaded;
  return kFirstIndex + static_cast<uint32_t>(loaded.GetNext());
}

// The bit of OS/2's fsSelection that says to take the typographic heights.
constexpr int32_t kUseTypoMetrics = 0x80;

// The sizes above which Skia measures text by its outlines, which it takes
// without hints at one size.
constexpr float kLargestGlyphSize = 256;
constexpr float kOutlineSize = 64;

base::span<const uint8_t> GetBytes(hb_blob_t* blob) {
  unsigned int length = 0;
  const char* const data = hb_blob_get_data(blob, &length);
  // SAFETY: HarfBuzz gives the length of the blob with its data.
  return base::as_bytes(UNSAFE_BUFFERS(base::span(data, length)));
}

// Where the font is on each of its axes, by which 16384 is an axis's end.
base::span<const int> GetPlace(hb_font_t& font) {
  unsigned int axes = 0;
  const int* const place = hb_font_get_var_coords_normalized(&font, &axes);
  // SAFETY: HarfBuzz gives the count of the coordinates with them.
  return UNSAFE_BUFFERS(base::span(place, axes));
}

// The numbers of two bytes in one of the font's tables.
class Table {
 public:
  Table(hb_face_t& face, hb_tag_t tag)
      : blob_(hb_face_reference_table(&face, tag)) {}

  base::span<const uint8_t> bytes() const { return GetBytes(blob_.get()); }
  bool exists() const { return !bytes().empty(); }

  int32_t Unsigned(size_t offset) const {
    return static_cast<int32_t>(ReadUnsigned(bytes(), offset, 2));
  }

  int32_t Signed(size_t offset) const { return ReadSigned(bytes(), offset, 2); }

 private:
  const hb::unique_ptr<hb_blob_t> blob_;
};

// What the font's variations add to a number of its tables. Both engines round
// it to a whole unit first, a half up.
int32_t GetVariation(hb_font_t* font, hb_ot_metrics_tag_t tag) {
  return base::ClampFloor<int32_t>(hb_ot_metrics_get_variation(font, tag) +
                                   0.5f);
}

// Skrifa's Size::fixed_linear_scale(): the factor by which a number of units
// becomes 64ths of a pixel, in 65536ths. The size counts in whole 64ths.
int64_t GetFixedScale(float size, int32_t units_per_em) {
  const int64_t size_in_64ths = base::saturated_cast<int32_t>(size * 64);
  return ((size_in_64ths << 16) + units_per_em / 2) / units_per_em;
}

// A number of units in whole 64ths of a pixel, as an outline's points have it.
int64_t ScaleTo64ths(int32_t units, float size, int32_t units_per_em) {
  return (GetFixedScale(size, units_per_em) * units + 0x8000) >> 16;
}

// GlyphMetrics::advance_width().
float ScaleAdvance(int32_t units, float size, int32_t units_per_em) {
  const int64_t advance = (GetFixedScale(size, units_per_em) * units + 32) / 64;
  return static_cast<float>(advance) / 65536;
}

// The whole pixels of a hinted glyph's advance.
float ScaleHintedAdvance(int32_t units, float size, int32_t units_per_em) {
  return static_cast<float>((ScaleTo64ths(units, size, units_per_em) + 32) >>
                            6);
}

// Images of glyphs and colored outlines. HarfBuzz gives the box of one before
// that of the glyph's plain outline.
constexpr auto kOtherForms = std::to_array<hb_tag_t>(
    {FontTag("CBDT"), FontTag("CBLC"), FontTag("COLR"), FontTag("sbix")});

// The face with nothing but plain outlines.
hb::unique_ptr<hb_face_t> CreateOutlineFace(hb_face_t& face) {
  unsigned int count = hb_face_get_table_tags(&face, 0, nullptr, nullptr);
  std::vector<hb_tag_t> tags(count);
  hb_face_get_table_tags(&face, 0, &count, tags.data());
  hb::unique_ptr<hb_face_t> outlines(hb_face_builder_create());
  for (hb_tag_t tag : tags) {
    if (!std::ranges::contains(kOtherForms, tag)) {
      const hb::unique_ptr<hb_blob_t> table(
          hb_face_reference_table(&face, tag));
      hb_face_builder_add_table(outlines.get(), tag, table.get());
    }
  }
  return outlines;
}

// The font to ask for the boxes of its outlines.
hb::unique_ptr<hb_font_t> CreateOutlineFont(hb_font_t& font,
                                            int32_t units_per_em,
                                            bool has_true_type_outlines) {
  hb_face_t& face = *hb_font_get_face(&font);
  const bool has_other_forms = std::ranges::any_of(
      kOtherForms, [&face](hb_tag_t tag) { return Table(face, tag).exists(); });
  hb::unique_ptr<hb_font_t> outlines(
      has_other_forms ? hb_font_create(CreateOutlineFace(face).get())
                      : hb_font_create_sub_font(&font));
  if (has_other_forms) {
    hb_font_set_scale(outlines.get(), units_per_em, units_per_em);
    unsigned int axes = 0;
    const int* const place = hb_font_get_var_coords_normalized(&font, &axes);
    hb_font_set_var_coords_normalized(outlines.get(), place, axes);
  }
  if (!has_true_type_outlines) {
    // Chromium builds HarfBuzz without what draws, and so without what reads
    // the outlines of `CFF` and `CFF2`. The functions that HarfBuzz has from
    // Fontations read them.
    hb_fontations_font_set_funcs(outlines.get());
  }
  return outlines;
}

std::optional<Glyph> ToGlyph(hb_bool_t is_found, hb_codepoint_t glyph) {
  return is_found ? std::optional(static_cast<Glyph>(glyph)) : std::nullopt;
}

}  // namespace

// static
scoped_refptr<const LoadedFace> LoadedFace::Create(
    hb_face_t& face,
    base::span<const float> place) {
  const int32_t units_per_em = Table(face, FontTag("head")).Unsigned(18);
  if (units_per_em == 0) {
    return nullptr;
  }
  hb::unique_ptr<hb_font_t> font(hb_font_create(&face));
  hb_font_set_scale(font.get(), units_per_em, units_per_em);
  hb_font_set_var_coords_design(font.get(), place.data(),
                                base::checked_cast<unsigned int>(place.size()));
  return base::WrapRefCounted(
      new LoadedFace(face, std::move(font), units_per_em));
}

LoadedFace::LoadedFace(hb_face_t& face,
                       hb::unique_ptr<hb_font_t> font,
                       int32_t units_per_em)
    : FontFace(GetNextIndex(), units_per_em, hb_face_get_glyph_count(&face)),
      font_(std::move(font)),
      plain_font_(hb_font_create(&face)),
      advance_variations_(hb_face_reference_table(&face, FontTag("HVAR"))),
      region_shares_(GetRegionShares(GetBytes(advance_variations_.get()),
                                     GetPlace(*font_))),
      bitmap_index_(hb_face_reference_table(&face, FontTag("CBLC"))),
      bitmaps_(hb_face_reference_table(&face, FontTag("CBDT"))),
      advance_heights_(LoadAdvanceHeights(Table(face, FontTag("vhea")).bytes(),
                                          Table(face, FontTag("vmtx")).bytes(),
                                          glyphs())),
      engine_(GetFontEngine(face)),
      has_true_type_outlines_(Table(face, FontTag("glyf")).exists()),
      outline_font_(
          CreateOutlineFont(*font_, units_per_em, has_true_type_outlines_)),
      heights_(ReadHeights()) {
  hb_font_set_scale(plain_font_.get(), units_per_em, units_per_em);
  // Where the file has the outlines, which `avar` may move the defaults from.
  hb_font_set_var_coords_normalized(plain_font_.get(), nullptr, 0);
}

LoadedFace::~LoadedFace() = default;

const LoadedFace* LoadedFace::AsLoadedFace() const {
  return this;
}

// ColorTableLookup::TypefaceHasAnySupportedColorTable().
bool LoadedFace::HasColorGlyphs() const {
  const auto has = [this](hb_tag_t tag) {
    return Table(*hb_font_get_face(font_.get()), tag).exists();
  };
  return has(FontTag("sbix")) ||
         (has(FontTag("COLR")) && has(FontTag("CPAL"))) ||
         (has(FontTag("CBDT")) && has(FontTag("CBLC")));
}

std::optional<Glyph> LoadedFace::GlyphForCharacter(uint32_t character) const {
  hb_codepoint_t glyph = 0;
  const hb_bool_t is_found =
      hb_font_get_nominal_glyph(font_.get(), character, &glyph);
  return ToGlyph(is_found, glyph);
}

std::optional<Glyph> LoadedFace::GlyphForSequence(uint32_t character,
                                                  uint32_t selector) const {
  hb_codepoint_t glyph = 0;
  const hb_bool_t is_found =
      hb_font_get_variation_glyph(font_.get(), character, selector, &glyph);
  return ToGlyph(is_found, glyph);
}

int32_t LoadedFace::GetAdvance(Glyph glyph) const {
  if (glyph >= glyphs()) {
    return 0;
  }
  const base::span<const uint8_t> variations =
      GetBytes(advance_variations_.get());
  if (variations.empty()) {
    // HarfBuzz takes the advance from the varied outline.
    return hb_font_get_glyph_h_advance(font_.get(), glyph);
  }
  return std::max(0,
                  hb_font_get_glyph_h_advance(plain_font_.get(), glyph) +
                      GetAdvanceVariation(variations, region_shares_, glyph));
}

TypoHeights LoadedFace::GetTypoHeights() const {
  const Table os2(*hb_font_get_face(font_.get()), FontTag("OS/2"));
  return {os2.Signed(68), os2.Signed(70)};
}

float LoadedFace::MeasureAdvance(Glyph glyph, float size) const {
  const int32_t units = GetAdvance(glyph);
  if (engine_ == FontEngine::kDirectWrite) {
    return size * static_cast<float>(units) /
           static_cast<float>(units_per_em());
  }
  const bool is_large = size > kLargestGlyphSize;
  const float used_size = is_large ? kOutlineSize : size;
  // Not their quotient, as a size may be 0.
  const float scale = is_large ? size / kOutlineSize : 1;
  // Colored outlines come before images and are not hinted.
  if (!HasColoredOutlines(glyph)) {
    if (const std::optional<float> advance =
            MeasureBitmapAdvance(GetBytes(bitmap_index_.get()),
                                 GetBytes(bitmaps_.get()), glyph, used_size)) {
      return *advance * scale;
    }
    if (has_true_type_outlines_ && !is_large) {
      // Skia takes a hinted advance of 0 for one that Fontations did not make.
      if (const float hinted =
              ScaleHintedAdvance(units, size, units_per_em())) {
        return hinted;
      }
    }
  }
  return ScaleAdvance(units, used_size, units_per_em()) * scale;
}

PlatformMetrics LoadedFace::GetMetrics(float size) const {
  hb_face_t& face = *hb_font_get_face(font_.get());
  const auto scale = [&](int32_t units) {
    return size * static_cast<float>(units) /
           static_cast<float>(units_per_em());
  };
  PlatformMetrics metrics{
      .ascent = scale(heights_.ascent),
      .descent = scale(heights_.descent),
      .leading = scale(heights_.line_gap),
      .x_height = heights_.x_height ? scale(heights_.x_height)
                                    : MeasureLetter('x', size),
      .cap_height = heights_.cap_height ? scale(heights_.cap_height)
                                        : MeasureLetter('H', size),
  };
  if (engine_ == FontEngine::kDirectWrite) {
    const Table head(face, FontTag("head"));
    metrics.max_char_width = scale(head.Signed(40)) - scale(head.Signed(36));
  } else {
    metrics.max_char_width = scale(Table(face, FontTag("hhea")).Unsigned(10));
    metrics.avg_char_width = scale(Table(face, FontTag("OS/2")).Signed(2));
  }
  return metrics;
}

LoadedFace::Heights LoadedFace::ReadHeights() const {
  Heights heights;
  const Table os2(*hb_font_get_face(font_.get()), FontTag("OS/2"));
  // The first version that has the heights of the letters.
  if (os2.Unsigned(0) >= 2) {
    // Skrifa varies a height of 0 too. What DirectWrite does with one was not
    // measured.
    const auto read = [&](size_t offset, hb_ot_metrics_tag_t tag) {
      const int32_t height = os2.Signed(offset);
      return height == 0 && engine_ == FontEngine::kDirectWrite
                 ? 0
                 : height + GetVariation(font_.get(), tag);
    };
    heights.x_height = read(86, HB_OT_METRICS_TAG_X_HEIGHT);
    heights.cap_height = read(88, HB_OT_METRICS_TAG_CAP_HEIGHT);
  }
  if (engine_ == FontEngine::kDirectWrite) {
    SetLineForDirectWrite(heights);
  } else {
    SetLineForFontations(heights);
  }
  return heights;
}

// As DWRITE_FONT_METRICS has them, by what Chrome measured with them.
void LoadedFace::SetLineForDirectWrite(Heights& heights) const {
  hb_face_t& face = *hb_font_get_face(font_.get());
  const Table os2(face, FontTag("OS/2"));
  const Table hhea(face, FontTag("hhea"));
  const auto varied = [this](int32_t number, hb_ot_metrics_tag_t tag) {
    return number + GetVariation(font_.get(), tag);
  };
  const bool is_typo = os2.Unsigned(62) & kUseTypoMetrics;
  const int32_t win_ascent = os2.Unsigned(74);
  const int32_t win_descent = os2.Unsigned(76);
  if (!is_typo && (win_ascent != 0 || win_descent != 0)) {
    heights.ascent =
        varied(win_ascent, HB_OT_METRICS_TAG_HORIZONTAL_CLIPPING_ASCENT);
    heights.descent =
        varied(win_descent, HB_OT_METRICS_TAG_HORIZONTAL_CLIPPING_DESCENT);
    // The gap makes the line as high as `hhea` has it. No variation changes it.
    const int32_t whole = hhea.Signed(4) - hhea.Signed(6) + hhea.Signed(8);
    heights.line_gap = std::max(0, whole - win_ascent - win_descent);
    return;
  }
  const Table& of_line = is_typo ? os2 : hhea;
  const size_t first = is_typo ? 68 : 4;
  heights.ascent =
      varied(of_line.Signed(first), HB_OT_METRICS_TAG_HORIZONTAL_ASCENDER);
  heights.descent = -varied(of_line.Signed(first + 2),
                            HB_OT_METRICS_TAG_HORIZONTAL_DESCENDER);
  heights.line_gap =
      varied(of_line.Signed(first + 4), HB_OT_METRICS_TAG_HORIZONTAL_LINE_GAP);
}

// Skrifa's Metrics::new().
void LoadedFace::SetLineForFontations(Heights& heights) const {
  hb_face_t& face = *hb_font_get_face(font_.get());
  const Table os2(face, FontTag("OS/2"));
  const Table hhea(face, FontTag("hhea"));
  const auto take = [&heights](const Table& table, size_t first) {
    heights.ascent = table.Signed(first);
    heights.descent = -table.Signed(first + 2);
    heights.line_gap = table.Signed(first + 4);
  };
  if (os2.Unsigned(62) & kUseTypoMetrics) {
    take(os2, 68);
  } else {
    take(hhea, 4);
    if (heights.ascent == 0 && heights.descent == 0) {
      if (os2.Signed(68) != 0 || os2.Signed(70) != 0) {
        take(os2, 68);
      } else {
        // The gap stays that of `hhea`.
        heights.ascent = os2.Unsigned(74);
        heights.descent = os2.Unsigned(76);
      }
    }
  }
  heights.ascent +=
      GetVariation(font_.get(), HB_OT_METRICS_TAG_HORIZONTAL_ASCENDER);
  heights.descent -=
      GetVariation(font_.get(), HB_OT_METRICS_TAG_HORIZONTAL_DESCENDER);
  heights.line_gap +=
      GetVariation(font_.get(), HB_OT_METRICS_TAG_HORIZONTAL_LINE_GAP);
}

std::optional<LoadedFace::Box> LoadedFace::GetBox(uint32_t character) const {
  const std::optional<Glyph> glyph = GlyphForCharacter(character);
  hb_glyph_extents_t extents;
  if (!glyph ||
      !hb_font_get_glyph_extents(outline_font_.get(), *glyph, &extents) ||
      extents.height == 0) {
    return std::nullopt;
  }
  return Box{.top = extents.y_bearing, .height = -extents.height};
}

bool LoadedFace::HasColoredOutlines(Glyph glyph) const {
  hb_face_t* const face = hb_font_get_face(font_.get());
  return hb_ot_color_glyph_has_paint(face, glyph) ||
         hb_ot_color_glyph_get_layers(face, glyph, 0, nullptr, nullptr) != 0;
}

float LoadedFace::MeasureLetter(uint32_t character, float size) const {
  const std::optional<Box> box = GetBox(character);
  const auto scale = [&](int32_t units) {
    return size * static_cast<float>(units) /
           static_cast<float>(units_per_em());
  };
  if (engine_ == FontEngine::kDirectWrite) {
    return box ? scale(box->top) : 0;
  }
  // generateFontMetrics() takes the ascent for a letter without an outline.
  if (!box) {
    return scale(heights_.ascent);
  }
  if (size > kLargestGlyphSize) {
    const int64_t height =
        ScaleTo64ths(box->top, kOutlineSize, units_per_em()) -
        ScaleTo64ths(box->top - box->height, kOutlineSize, units_per_em());
    return static_cast<float>(height) / 64 * (size / kOutlineSize);
  }
  const float height = scale(box->height);
  return has_true_type_outlines_ ? std::floor(height + 0.5f) : height;
}

}  // namespace mitto::fonts
