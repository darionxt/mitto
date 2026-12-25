// The advances and places of a font's images, in the forms of the index that
// the fonts of our own do not have. loaded_face_test.cc has theirs, beside
// Chrome's answers.

#include "mitto/fonts/bitmap_advances.h"

#include <stddef.h>
#include <stdint.h>

#include <initializer_list>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/containers/span.h"
#include "mitto/test/unit_test.h"

namespace mitto::fonts {

namespace {

// The bytes of numbers that take two each.
std::vector<uint8_t> BytesOf(std::initializer_list<uint16_t> numbers) {
  std::vector<uint8_t> bytes;
  for (uint16_t number : numbers) {
    bytes.push_back(static_cast<uint8_t>(number >> 8));
    bytes.push_back(static_cast<uint8_t>(number));
  }
  return bytes;
}

// Images of 1 by 1 for 10 px, of glyphs 1 to 14 but for a few, in four parts.
// `closing_glyph` is that of the entry after the last glyph of the third part.
std::vector<uint8_t> MakeIndex(uint16_t closing_glyph = 0xFFFF) {
  return BytesOf({
      // The version and the count of strikes.
      3,
      0,
      0,
      1,
      // Where the strike's list of parts is, how many bytes these take, and how
      // many they are. Then its lines, its first and last glyph and its size.
      0,
      56,
      0,
      132,
      0,
      4,
      0,
      0,  //
      0,
      0,
      0,
      0,
      0,
      0,
      0,
      0,
      0,
      0,
      0,
      0,  //
      1,
      14,
      0x0A0A,
      0x2001,
      // The first and last glyph of each part, and where it is.
      1,
      2,
      0,
      32,  //
      3,
      4,
      0,
      52,  //
      5,
      9,
      0,
      66,  //
      10,
      14,
      0,
      90,
      // Images of one size, whose glyphs share their metrics: 11 px wide.
      2,
      19,
      0,
      4,
      0,
      6,
      0x0101,
      0,
      0x0B00,
      0,
      // Images that start with small metrics, by their offsets.
      3,
      17,
      0,
      16,
      0,
      10,
      20,
      // Images that start with big metrics, of glyphs 5 and 9 alone.
      4,
      18,
      0,
      36,
      0,
      2,
      5,
      0,
      9,
      14,
      closing_glyph,
      28,
      // Images of one size with shared metrics, 13 px wide, of glyphs 10 and 14
      // alone.
      5,
      19,
      0,
      64,
      0,
      6,
      0x0101,
      0,
      0x0D00,
      0,
      0,
      2,
      10,
      14,
  });
}

// Each image has its metrics, unless the index does, then the size of its PNG
// and the PNG itself, which is one byte here.
std::vector<uint8_t> MakeImages() {
  constexpr uint16_t kPng = 0x8900;
  return BytesOf({
      3,      0,                                 //
      0,      1, kPng,   0, 1,      kPng,        //
      0x0101, 0, 0x0700, 0, 0x0189,              //
      0x0101, 0, 0x0800, 0, 0x0189,              //
      0x0101, 0, 0x0900, 0, 0,      1,    kPng,  //
      0x0101, 0, 0x0A00, 0, 0,      1,    kPng,  //
      0,      1, kPng,   0, 1,      kPng,        //
  });
}

}  // namespace

TEST(BitmapAdvancesTest, FormsOfTheIndex) {
  constexpr float kNone = 0;
  constexpr float kAdvances[] = {kNone, 11,    11,    7,    8,  9,
                                 kNone, kNone, kNone, 10,   13, kNone,
                                 kNone, kNone, 13,    kNone};
  const std::vector<uint8_t> index = MakeIndex();
  const std::vector<uint8_t> images = MakeImages();
  Glyph glyph = 0;
  for (float advance : kAdvances) {
    SCOPED_TRACE(std::to_string(glyph));
    EXPECT_EQ(advance,
              MeasureBitmapAdvance(index, images, glyph, 10).value_or(kNone));
    // Twice as wide at twice the size.
    EXPECT_EQ(2 * advance,
              MeasureBitmapAdvance(index, images, glyph, 20).value_or(kNone));
    ++glyph;
  }
}

// An image stands at its bearings, which may be negative.
TEST(BitmapAdvancesTest, PlacesOfImages) {
  const std::vector<uint8_t> index = MakeIndex();
  std::vector<uint8_t> images = MakeImages();
  // Glyph 3's: 4 pixels high and 3 wide, 2 to the left of the origin, and with
  // its top 1 below the baseline.
  constexpr size_t kMetrics = 16;
  images[kMetrics] = 4;
  images[kMetrics + 1] = 3;
  images[kMetrics + 2] = 0xFE;
  images[kMetrics + 3] = 0xFF;
  const std::optional<GlyphBounds> bounds =
      MeasureBitmapBounds(index, images, 3, 20);
  ASSERT_TRUE(bounds);
  EXPECT_EQ(bounds->left, -4.0f);
  EXPECT_EQ(bounds->top, 2.0f);
  EXPECT_EQ(bounds->right, 2.0f);
  EXPECT_EQ(bounds->bottom, 10.0f);
  // Glyph 1's are in the index.
  const std::optional<GlyphBounds> shared =
      MeasureBitmapBounds(index, images, 1, 10);
  ASSERT_TRUE(shared);
  EXPECT_EQ(shared->left, 0.0f);
  EXPECT_EQ(shared->top, 0.0f);
  EXPECT_EQ(shared->right, 1.0f);
  EXPECT_EQ(shared->bottom, 1.0f);
  EXPECT_FALSE(MeasureBitmapBounds(index, images, 0, 10));
}

// The entry after a list's last glyph says where that one's image ends. The
// search meets it too, by whatever glyph it has.
TEST(BitmapAdvancesTest, LastGlyphOfAList) {
  const std::vector<uint8_t> images = MakeImages();
  const auto measure = [&images](uint16_t closing_glyph, Glyph glyph) {
    return MeasureBitmapAdvance(MakeIndex(closing_glyph), images, glyph, 10);
  };
  for (uint16_t closing_glyph : {0, 9, 10}) {
    SCOPED_TRACE(std::to_string(closing_glyph));
    EXPECT_EQ(9, measure(closing_glyph, 5));
  }
  EXPECT_EQ(std::nullopt, measure(0, 9));
  EXPECT_EQ(std::nullopt, measure(9, 9));
  EXPECT_EQ(10, measure(10, 9));
}

// A glyph whose PNG is empty, or not all there, is as wide as the font says.
TEST(BitmapAdvancesTest, WithoutPng) {
  const std::vector<uint8_t> index = MakeIndex();
  // Where the sizes of the PNGs of glyphs 1, 3 and 5 are, by their last bytes.
  constexpr std::pair<Glyph, size_t> kSizes[] = {{1, 7}, {3, 24}, {5, 47}};
  for (const auto& [glyph, place] : kSizes) {
    SCOPED_TRACE(std::to_string(glyph));
    std::vector<uint8_t> images = MakeImages();
    EXPECT_EQ(1, images[place]);
    for (uint8_t size : {0, 3}) {
      images[place] = size;
      EXPECT_FALSE(MeasureBitmapAdvance(index, images, glyph, 10).has_value());
    }
  }
}

// A glyph has images only if the first strike has one, be its PNG empty.
TEST(BitmapAdvancesTest, FirstStrikeDecides) {
  const std::vector<uint8_t> index = BytesOf({
      // The version and the count of strikes, for 10 and for 20 px. Each has
      // one part, of glyphs 1 to 3.
      3,
      0,
      0,
      2,  //
      0,
      104,
      0,
      24,
      0,
      1,
      0,
      0,  //
      0,
      0,
      0,
      0,
      0,
      0,
      0,
      0,
      0,
      0,
      0,
      0,
      1,
      3,
      0x0A0A,
      0x2001,  //
      0,
      128,
      0,
      24,
      0,
      1,
      0,
      0,  //
      0,
      0,
      0,
      0,
      0,
      0,
      0,
      0,
      0,
      0,
      0,
      0,
      1,
      3,
      0x1414,
      0x2001,  //
      // Images that start with small metrics, by their offsets. The first
      // strike has none of glyph 2.
      1,
      3,
      0,
      8,
      3,
      17,
      0,
      4,
      0,
      10,
      10,
      20,  //
      1,
      3,
      0,
      8,
      3,
      17,
      0,
      24,
      0,
      10,
      20,
      30,  //
  });
  const std::vector<uint8_t> images = BytesOf({
      3,      0,                     //
      0x0101, 0, 0x0700, 0, 0x0189,  //
      0x0101, 0, 0x0900, 0, 0x0089,  //
      0x0101, 0, 0x0E00, 0, 0x0189,  //
      0x0101, 0, 0x1000, 0, 0x0189,  //
      0x0101, 0, 0x1200, 0, 0x0189,  //
  });
  const auto measure = [&](Glyph glyph, float size) {
    return MeasureBitmapAdvance(index, images, glyph, size);
  };
  EXPECT_EQ(7, measure(1, 10));
  EXPECT_EQ(14, measure(1, 20));
  EXPECT_EQ(std::nullopt, measure(2, 10));
  EXPECT_EQ(std::nullopt, measure(2, 20));
  EXPECT_EQ(std::nullopt, measure(3, 10));
  EXPECT_EQ(18, measure(3, 20));
}

// The sanitizer lets the tables through as they are.
TEST(BitmapAdvancesTest, BrokenTables) {
  const std::vector<uint8_t> index = MakeIndex();
  const std::vector<uint8_t> images = MakeImages();
  const auto measure = [](base::span<const uint8_t> index,
                          base::span<const uint8_t> images) {
    for (Glyph glyph = 0; glyph < 16; ++glyph) {
      MeasureBitmapAdvance(index, images, glyph, 20);
    }
  };
  // Each part is in memory of its own, so that a tool that watches memory sees
  // a read past the end.
  for (size_t size = 0; size < index.size(); ++size) {
    measure(std::vector<uint8_t>(index.begin(), index.begin() + size), images);
  }
  for (size_t size = 0; size < images.size(); ++size) {
    measure(index, std::vector<uint8_t>(images.begin(), images.begin() + size));
  }
  for (size_t place = 0; place < index.size(); ++place) {
    for (uint8_t value : {0x00, 0x7F, 0x80, 0xFF}) {
      std::vector<uint8_t> broken = index;
      broken[place] = value;
      measure(broken, images);
    }
  }
  EXPECT_FALSE(MeasureBitmapAdvance({}, {}, 1, 10).has_value());
  EXPECT_FALSE(MeasureBitmapAdvance(index, {}, 3, 10).has_value());
}

}  // namespace mitto::fonts
