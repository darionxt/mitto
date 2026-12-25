// Copyright 2023 Google LLC
// Use of this source code is governed by a BSD-style license that can be
// found in the file third_party/skia/LICENSE of Chromium's source tree.
//
// Upstream: third_party/rust/chromium_crates_io/vendor/read-fonts-v0_45/src/tables/bitmap.rs
// Upstream: third_party/skia/src/ports/fontations/src/bitmap.rs

#include "mitto/fonts/bitmap_advances.h"

#include <stddef.h>

#include <algorithm>

#include "mitto/fonts/table_bytes.h"

namespace mitto::fonts {

namespace {

constexpr size_t kIndexHeaderSize = 8;

// The images for one size, as `CBLC` has them.
constexpr size_t kStrikeSize = 48;

// An image in the color formats starts with its glyph's metrics, or these stand
// in the index. Whether they are small or big, their first five bytes are the
// image's height and width, how far it is to the right of the origin and how
// far its top is above the baseline, and the advance.
constexpr uint32_t kSmallMetricsPng = 17;
constexpr uint32_t kBigMetricsPng = 18;
constexpr uint32_t kIndexMetricsPng = 19;
constexpr size_t kSmallMetricsSize = 5;
constexpr size_t kBigMetricsSize = 8;

// Where the index has the metrics that all glyphs of a subtable share.
constexpr size_t kSharedMetrics = 12;

// Where the image of a glyph is.
struct Location {
  // Of the glyph's part of the index.
  size_t subtable = 0;
  uint32_t image_format = 0;
  // In `CBDT`.
  uint64_t start = 0;
  uint64_t end = 0;
};

// Where the strike is whose size is the next larger one or, without one, the
// largest. best_strike_size().
std::optional<size_t> FindStrike(base::span<const uint8_t> index, float size) {
  const auto size_of = [index](size_t strike) {
    return static_cast<float>(ReadUnsigned(index, strike + 45, 1));
  };
  const size_t count =
      std::min<size_t>(ReadUnsigned(index, 4, 4), index.size() / kStrikeSize);
  std::optional<size_t> best;
  for (size_t i = 0; i < count; ++i) {
    const size_t strike = kIndexHeaderSize + i * kStrikeSize;
    if (!best ||
        (size_of(strike) >= size && size_of(strike) < size_of(*best)) ||
        (size_of(*best) < size && size_of(strike) > size_of(*best))) {
      best = strike;
    }
  }
  return best;
}

// The place of a glyph in the list of those that a sparse subtable has. This is
// binary_search_by() of Rust's slices, which goes on after a match, so that it
// may end at an entry behind that is out of order.
std::optional<size_t> FindInList(base::span<const uint8_t> index,
                                 size_t list,
                                 size_t count,
                                 size_t entry_size,
                                 Glyph glyph) {
  if (count == 0 || list > index.size() ||
      count > (index.size() - list) / entry_size) {
    return std::nullopt;
  }
  const auto glyph_at = [&](size_t place) {
    return ReadUnsigned(index, list + place * entry_size, 2);
  };
  size_t place = 0;
  for (size_t size = count; size > 1;) {
    const size_t half = size / 2;
    if (glyph_at(place + half) <= glyph) {
      place += half;
    }
    size -= half;
  }
  return glyph_at(place) == glyph ? std::optional(place) : std::nullopt;
}

// BitmapSize::location(), for the part of the index at `subtable`, whose first
// glyph is `first`.
std::optional<Location> FindInSubtable(base::span<const uint8_t> index,
                                       size_t subtable,
                                       Glyph first,
                                       Glyph glyph) {
  Location location{.subtable = subtable,
                    .image_format = ReadUnsigned(index, subtable + 2, 2)};
  const uint64_t images = ReadUnsigned(index, subtable + 4, 4);
  // From the images' start to that of the one whose offset is at `place`.
  const auto offset = [&](size_t place, size_t size) {
    return images + ReadUnsigned(index, subtable + place, size);
  };
  // The images have one size.
  const auto set_place = [&](size_t place) {
    const uint64_t image_size = ReadUnsigned(index, subtable + 8, 4);
    location.start = images + place * image_size;
    location.end = location.start + image_size;
  };
  const size_t place = static_cast<size_t>(glyph - first);
  switch (ReadUnsigned(index, subtable, 2)) {
    case 1:
      location.start = offset(8 + place * 4, 4);
      location.end = offset(12 + place * 4, 4);
      return location;
    case 2:
      set_place(place);
      return location;
    case 3:
      location.start = offset(8 + place * 2, 2);
      location.end = offset(10 + place * 2, 2);
      return location;
    case 4: {
      // One more entry says where the last image ends. Chrome runs read-fonts'
      // bitmap.rs, which looks at that entry too, so that it does not find the
      // last glyph where the entry has a lower one, such as 0.
      const size_t glyphs = ReadUnsigned(index, subtable + 8, 4);
      const std::optional<size_t> found =
          FindInList(index, subtable + 12, glyphs + 1, /*entry_size=*/4, glyph);
      if (!found || *found == glyphs) {
        return std::nullopt;
      }
      location.start = offset(14 + *found * 4, 2);
      location.end = offset(18 + *found * 4, 2);
      return location;
    }
    case 5: {
      const std::optional<size_t> found = FindInList(
          index, subtable + 24, ReadUnsigned(index, subtable + 20, 4),
          /*entry_size=*/2, glyph);
      if (!found) {
        return std::nullopt;
      }
      set_place(*found);
      return location;
    }
    default:
      return std::nullopt;
  }
}

std::optional<Location> FindImage(base::span<const uint8_t> index,
                                  size_t strike,
                                  Glyph glyph) {
  constexpr size_t kEntrySize = 8;
  const size_t list = ReadUnsigned(index, strike, 4);
  const size_t count = std::min<size_t>(ReadUnsigned(index, strike + 8, 4),
                                        index.size() / kEntrySize);
  if (glyph < ReadUnsigned(index, strike + 40, 2) ||
      glyph > ReadUnsigned(index, strike + 42, 2)) {
    return std::nullopt;
  }
  for (size_t i = 0; i < count; ++i) {
    const size_t entry = list + i * kEntrySize;
    const uint32_t first = ReadUnsigned(index, entry, 2);
    if (glyph >= first && glyph <= ReadUnsigned(index, entry + 2, 2)) {
      return FindInSubtable(index, list + ReadUnsigned(index, entry + 4, 4),
                            static_cast<Glyph>(first), glyph);
    }
  }
  return std::nullopt;
}

// What a glyph's image in a color format says, in the pixels of its strike.
struct ColorImage {
  uint32_t height = 0;
  uint32_t width = 0;
  int32_t left = 0;
  int32_t top = 0;
  uint32_t advance = 0;
  uint32_t png_size = 0;
};

std::optional<ColorImage> FindColorImage(base::span<const uint8_t> index,
                                         base::span<const uint8_t> images,
                                         size_t strike,
                                         Glyph glyph) {
  const std::optional<Location> image = FindImage(index, strike, glyph);
  if (!image) {
    return std::nullopt;
  }
  base::span<const uint8_t> table = images;
  uint64_t metrics = image->start;
  // How much of the image comes before the size of its PNG.
  size_t metrics_size = 0;
  switch (image->image_format) {
    case kSmallMetricsPng:
      metrics_size = kSmallMetricsSize;
      break;
    case kBigMetricsPng:
      metrics_size = kBigMetricsSize;
      break;
    case kIndexMetricsPng:
      table = index;
      metrics = image->subtable + kSharedMetrics;
      break;
    default:
      return std::nullopt;
  }
  const uint64_t size = image->start + metrics_size;
  const uint64_t png = size + sizeof(uint32_t);
  if (image->end > images.size() || image->end < png) {
    return std::nullopt;
  }
  const uint32_t png_size =
      ReadUnsigned(images, static_cast<size_t>(size), sizeof(uint32_t));
  if (png_size > image->end - png) {
    return std::nullopt;
  }
  const size_t place = static_cast<size_t>(metrics);
  return ColorImage{
      .height = ReadUnsigned(table, place, 1),
      .width = ReadUnsigned(table, place + 1, 1),
      .left = ReadSigned(table, place + 2, 1),
      .top = ReadSigned(table, place + 3, 1),
      .advance = ReadUnsigned(table, place + 4, 1),
      .png_size = png_size,
  };
}

// The image to draw a glyph with at a size.
struct ScaledImage {
  ColorImage image;
  // How large a pixel of the image is.
  float scale = 0;
};

std::optional<ScaledImage> FindScaledImage(base::span<const uint8_t> index,
                                           base::span<const uint8_t> images,
                                           Glyph glyph,
                                           float size) {
  const std::optional<size_t> strike = FindStrike(index, size);
  // Skia asks the first strike whether a glyph has images at all, and leaves
  // the advance of one with an empty PNG alone.
  if (!strike || !FindColorImage(index, images, kIndexHeaderSize, glyph)) {
    return std::nullopt;
  }
  const uint32_t strike_size = ReadUnsigned(index, *strike + 45, 1);
  const std::optional<ColorImage> image =
      FindColorImage(index, images, *strike, glyph);
  if (strike_size == 0 || !image || image->png_size == 0) {
    return std::nullopt;
  }
  return ScaledImage{
      .image = *image,
      .scale = size / static_cast<float>(strike_size),
  };
}

}  // namespace

std::optional<float> MeasureBitmapAdvance(base::span<const uint8_t> index,
                                          base::span<const uint8_t> images,
                                          Glyph glyph,
                                          float size) {
  const std::optional<ScaledImage> found =
      FindScaledImage(index, images, glyph, size);
  if (!found) {
    return std::nullopt;
  }
  return static_cast<float>(found->image.advance) * found->scale;
}

std::optional<GlyphBounds> MeasureBitmapBounds(base::span<const uint8_t> index,
                                               base::span<const uint8_t> images,
                                               Glyph glyph,
                                               float size) {
  const std::optional<ScaledImage> found =
      FindScaledImage(index, images, glyph, size);
  if (!found) {
    return std::nullopt;
  }
  const auto& [image, scale] = *found;
  const float left = static_cast<float>(image.left);
  const float top = static_cast<float>(-image.top);
  return GlyphBounds{
      .left = left * scale,
      .top = top * scale,
      .right = (left + static_cast<float>(image.width)) * scale,
      .bottom = (top + static_cast<float>(image.height)) * scale,
  };
}

}  // namespace mitto::fonts
