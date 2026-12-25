// How high the lines of a page's own fonts are and how wide their glyphs,
// beside what Chrome gave the same fonts on Windows, in CSS pixels at a scale
// of 1.

#include "mitto/fonts/loaded_face.h"

#include <hb.h>
#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/check.h"
#include "base/containers/span.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/fonts/font_tables.h"
#include "mitto/fonts/table_bytes.h"
#include "mitto/test/fonts/font_test_helpers.h"
#include "mitto/test/fonts/loaded_fonts.h"
#include "mitto/test/unit_test.h"

namespace mitto::fonts {

namespace {

// `ex` and `cap` were measured a hundred times over.
constexpr float kLetterSlack = 0.0003f;

// The size at which a pixel is a unit of the fonts.
constexpr float kUnitsSize = 1000;

scoped_refptr<const LoadedFace> LoadFace(hb_face_t& file,
                                         std::optional<float> weight) {
  // The weight is the first axis of all of these fonts.
  std::vector<float> place;
  if (weight) {
    place.push_back(*weight);
  }
  scoped_refptr<const LoadedFace> face = LoadedFace::Create(file, place);
  CHECK(face);
  return face;
}

scoped_refptr<const LoadedFace> LoadFace(std::string_view name,
                                         std::optional<float> weight = {}) {
  return LoadFace(*CreateLoadedFace(name), weight);
}

// The tables of `file`, but for those of `without`.
hb::unique_ptr<hb_face_t> CopyTables(hb_face_t& file,
                                     base::span<const hb_tag_t> without) {
  unsigned int count = hb_face_get_table_tags(&file, 0, nullptr, nullptr);
  std::vector<hb_tag_t> tags(count);
  hb_face_get_table_tags(&file, 0, &count, tags.data());
  hb::unique_ptr<hb_face_t> copy(hb_face_builder_create());
  for (hb_tag_t tag : tags) {
    if (!std::ranges::contains(without, tag)) {
      const hb::unique_ptr<hb_blob_t> table(
          hb_face_reference_table(&file, tag));
      hb_face_builder_add_table(copy.get(), tag, table.get());
    }
  }
  return copy;
}

// `file` with the images of "sbix", whose glyphs are in the same order.
hb::unique_ptr<hb_face_t> AddImages(hb_face_t& file) {
  hb::unique_ptr<hb_face_t> both = CopyTables(file, {});
  const hb::unique_ptr<hb_blob_t> images(
      hb_face_reference_table(CreateLoadedFace("sbix").get(), FontTag("sbix")));
  hb_face_builder_add_table(both.get(), FontTag("sbix"), images.get());
  return both;
}

hb::unique_ptr<hb_face_t> RemoveTrueTypeOutlines(hb_face_t& file) {
  static constexpr hb_tag_t kOutlines[] = {FontTag("glyf"), FontTag("loca")};
  return CopyTables(file, kOutlines);
}

// The font as if its `OS/2` said no heights of the letters.
hb::unique_ptr<hb_face_t> CreateFileWithoutLetterHeights(
    std::string_view name) {
  // Where sxHeight is, and sCapHeight after it.
  constexpr size_t kHeights = 86;
  const base::span<const uint8_t> font = GetLoadedFont(name);
  std::vector<uint8_t> bytes(font.begin(), font.end());
  const size_t tables = ReadUnsigned(bytes, 4, 2);
  for (size_t i = 0; i < tables; ++i) {
    const size_t entry = 12 + i * 16;
    if (ReadUnsigned(bytes, entry, 4) == FontTag("OS/2")) {
      const size_t heights = ReadUnsigned(bytes, entry + 8, 4) + kHeights;
      std::ranges::fill(base::span(bytes).subspan(heights, 4u), uint8_t{0});
    }
  }
  return hb::unique_ptr<hb_face_t>(
      hb_face_create(CreateBlob(bytes).get(), /*index=*/0));
}

Glyph GlyphOf(const LoadedFace& face, uint32_t character) {
  const std::optional<Glyph> glyph = face.GlyphForCharacter(character);
  CHECK(glyph);
  return *glyph;
}

struct Widths {
  float size;
  // Of "H", "x", "0", "a" and the space.
  float widths[5];
};

void CheckWidths(std::string_view name, base::span<const Widths> cases) {
  SCOPED_TRACE(name);
  const scoped_refptr<const LoadedFace> face = LoadFace(name);
  for (const Widths& expected : cases) {
    SCOPED_TRACE(std::to_string(expected.size));
    const base::span widths(expected.widths);
    for (size_t i = 0; i < widths.size(); ++i) {
      const Glyph glyph = GlyphOf(*face, std::string_view("Hx0a ")[i]);
      EXPECT_WITHIN(kWidthSlack, widths[i],
                    face->MeasureAdvance(glyph, expected.size));
    }
  }
}

struct Line {
  float size;
  float height;
  // How far below the line's top its baseline is.
  float baseline;
  // Nullopt where the hints of the outlines move them, which is not known here.
  std::optional<float> x_height;
  std::optional<float> cap_height;
};

void CheckLine(const LoadedFace& face, const Line& expected) {
  SCOPED_TRACE(std::to_string(expected.size));
  const PlatformMetrics metrics = face.GetMetrics(expected.size);
  // As Blink's SimpleFontData has them. A half of the gap is above the letters.
  const float ascent = std::round(metrics.ascent);
  const float gap = std::round(metrics.leading);
  EXPECT_EQ(expected.height, ascent + std::round(metrics.descent) + gap);
  EXPECT_EQ(expected.baseline, ascent + std::floor(gap / 2));
  if (expected.x_height) {
    EXPECT_WITHIN(kLetterSlack, *expected.x_height, metrics.x_height);
  }
  if (expected.cap_height) {
    EXPECT_WITHIN(kLetterSlack, *expected.cap_height, metrics.cap_height);
  }
}

}  // namespace

TEST(LoadedFaceTest, WidthsWithDirectWrite) {
  constexpr Widths kWidths[] = {
      {9, {6.3125f, 4.53125f, 5.5f, 3, 2.265625f}},
      {13.1f, {9.1875f, 6.59375f, 8.015625f, 4.375f, 3.296875f}},
      {20.43f, {14.328125f, 10.28125f, 12.484375f, 6.8125f, 5.140625f}},
      {33.3f, {23.34375f, 16.75f, 20.359375f, 11.09375f, 8.359375f}},
      {100, {70.109375f, 50.3125f, 61.109375f, 33.3125f, 25.109375f}},
      {1000, {701, 503.015625f, 611, 333, 251}},
  };
  // Neither instructions nor the tables that say widths by size change any.
  for (std::string_view name : {"plain", "heights", "zeros", "cff", "hinted",
                                "variable", "variable-plain", "colr0", "cjk"}) {
    CheckWidths(name, kWidths);
  }
  constexpr Widths kTypoWidths[] = {
      {13.1f, {9.71875f, 7.125f, 8.53125f, 4.890625f, 3.8125f}},
      {33.3f, {24.6875f, 18.09375f, 21.6875f, 12.421875f, 9.703125f}},
      {1000, {741, 543, 651, 373, 291}},
  };
  CheckWidths("typo", kTypoWidths);
}

// The engines of Skia draw the same outline over other pixels: DirectWrite
// where it smooths it, up to 256 px, and Fontations where the outline is.
TEST(LoadedFaceTest, BoundsOfGlyphs) {
  constexpr SyntheticStyle kBold{.is_bold = true};
  constexpr SyntheticStyle kSlanted{.is_slanted = true};
  struct Case {
    std::string_view name;
    uint32_t character;
    float size;
    GlyphBounds bounds;
    SyntheticStyle style = {};
  };
  // Chrome's, but for those at 0 px.
  static constexpr Case kCases[] = {
      {"cjk", 0x3001, 6, {0, -1, 4, 1}},
      {"cjk", 0x3001, 16, {0, -3, 9, 2}},
      {"cjk", 0x3001, 33.3f, {1, -6, 17, 4}},
      {"cjk", 'H', 16, {0, -12, 11, 1}},
      {"cjk", ' ', 16, {}},
      {"cjk", 'H', 0, {}},
      {"cff2", 'H', 6, {0, -5, 4, 1}},
      {"cff2", 'H', 16, {1, -12, 11, 1}},
      {"cff2", 'H', 33.3f, {2, -24, 22, 1}},
      {"cff2", 'H', 0, {}},
      // Skia measures large text at 64 px.
      {"cjk", 0x3001, 400, {18.75f, -68.75f, 200, 43.75f}},
      {"cff2", 'H', 400, {25, -287.5f, 262.5f, 12.5f}},
      // From 60 and 497 units to 33 and 539.
      {"cjk", 0x3001, 6, {-1, -1, 4, 1}, kSlanted},
      {"cjk", 0x3001, 16, {0, -3, 9, 2}, kSlanted},
      {"cjk", 0x3001, 33.3f, {0, -6, 19, 4}, kSlanted},
      {"cjk", ' ', 16, {}, kSlanted},
      {"cff2", 'H', 16, {0, -12, 14, 1}, kSlanted},
      // The corners are in whole 64ths of a pixel after the slant too.
      {"plain", 'H', 13.1f, {0, -10, 12, 1}, kSlanted},
      {"plain", 's', 200, {5, -100, 95, 3}, kSlanted},
      // The slant takes 250 px over the size that Skia calls large.
      {"cjk", 0x3001, 248, {7, -43, 135, 28}, kSlanted},
      {"cjk",
       0x3001,
       250,
       {7.8125f, -42.96875f, 136.71875f, 27.34375f},
       kSlanted},
      {"cff2",
       'H',
       250,
       {11.71875f, -179.6875f, 207.03125f, 7.8125f},
       kSlanted},
      // Half of a stroke along the outline, and a pixel to each side of it with
      // DirectWrite, but not for large text.
      {"cjk", 0x3001, 6, {-1, -2, 5, 1}, kBold},
      {"cjk", 0x3001, 16, {-1, -4, 10, 3}, kBold},
      {"cjk", 0x3001, 33.3f, {0, -7, 19, 5}, kBold},
      {"cjk", 0x3001, 64, {1, -12, 34, 9}, kBold},
      {"cjk", 0x3001, 400, {12.5f, -75, 206.25f, 56.25f}, kBold},
      {"cjk", ' ', 16, {}, kBold},
      {"cff", 'H', 16, {-1, -12, 12, 1}, kBold},
      {"hinted", 'H', 16, {-1, -12, 12, 1}, kBold},
      // Images for 20 and 64 px, each of 4 by 4 pixels, which no bold changes.
      {"cbdt", 'H', 16, {0, -4, 4, 0}},
      {"cbdt", 'H', 20, {1, -4, 5, 0}},
      {"cbdt", 'H', 20.43f, {0, -2, 2, 0}},
      {"cbdt", 'H', 400, {6.25f, -25, 31.25f, 0}},
      {"cbdt", 'H', 16, {0, -4, 5, 0}, kSlanted},
      {"cbdt", 'H', 16, {0, -4, 4, 0}, kBold},
      {"cbdt", '0', 400, {}},
      // They come before the outlines, whose lower left corners they start at.
      {"sbix", 'H', 16, {1, -3, 5, 1}},
      {"sbix", 'H', 20, {1, -4, 6, 1}},
      {"sbix", 'H', 33.3f, {2, -2, 5, 1}},
      {"sbix", 'H', 400, {25, -18.75f, 56.25f, 12.5f}},
      {"sbix", 'H', 16, {0, -3, 5, 1}, kSlanted},
      {"sbix", 'H', 16, {1, -3, 5, 1}, kBold},
      // "a" and the ideograph have layers, which no bold changes either.
      {"colr0", 'a', 16, {0, -12, 5, 1}},
      {"colr0", 'a', 16, {0, -12, 8, 1}, kSlanted},
      {"colr0", 'a', 16, {0, -12, 5, 1}, kBold},
      {"colr0", 0x6C34, 33.3f, {1, -29, 32, 3}},
      {"colr0", 0x6C34, 400, {6.25f, -343.75f, 387.5f, 37.5f}},
      {"colr0", 'x', 16, {-1, -9, 10, 1}, kBold},
      // With instructions, up to 20 px has whole pixels from top to bottom, and
      // every size is a whole one.
      {"hinted", 'H', 16, {0, -11, 11, 0}},
      {"hinted", 'b', 18.77f, {0, -14, 7, 0}},
      {"hinted", 'b', 20, {0, -14, 7, 0}},
      {"hinted", 'b', 20.43f, {0, -15, 7, 1}},
      {"hinted", 'x', 33.3f, {0, -16, 17, 1}},
      {"hinted", 'x', 16, {-1, -8, 10, 1}, kSlanted},
  };
  for (const Case& each : kCases) {
    SCOPED_TRACE(std::string(each.name) + " " + std::to_string(each.size));
    const scoped_refptr<const LoadedFace> face = LoadFace(each.name);
    const std::optional<GlyphBounds> bounds = face->MeasureBounds(
        GlyphOf(*face, each.character), each.size, each.style);
    ASSERT_TRUE(bounds);
    EXPECT_EQ(bounds->left, each.bounds.left);
    EXPECT_EQ(bounds->top, each.bounds.top);
    EXPECT_EQ(bounds->right, each.bounds.right);
    EXPECT_EQ(bounds->bottom, each.bounds.bottom);
  }
  // Nothing says how far the drawings of `COLR` 1 go.
  const scoped_refptr<const LoadedFace> colored = LoadedFace::Create(
      *RemoveTrueTypeOutlines(*CreateLoadedFace("colr1")), {});
  EXPECT_FALSE(colored->MeasureBounds(GlyphOf(*colored, 'a'), 16));
  EXPECT_TRUE(colored->MeasureBounds(GlyphOf(*colored, 'b'), 16));
}

// Version 1 of `gasp` says for each size whether a font with instructions has
// whole pixels from top to bottom, and comes before Skia's 20 px. Chrome was
// not asked about these fonts.
TEST(LoadedFaceTest, SmoothingByGasp) {
  const auto top_and_bottom = [](base::span<const uint8_t> gasp, float size) {
    const hb_tag_t without[] = {FontTag("gasp")};
    const hb::unique_ptr<hb_face_t> file =
        CopyTables(*CreateLoadedFace("hinted"), without);
    hb_face_builder_add_table(file.get(), FontTag("gasp"),
                              CreateBlob(gasp).get());
    const hb::unique_ptr<hb_blob_t> blob(hb_face_reference_blob(file.get()));
    const scoped_refptr<const LoadedFace> face = LoadedFace::Create(
        *hb::unique_ptr<hb_face_t>(hb_face_create(blob.get(), 0)), {});
    const std::optional<GlyphBounds> bounds =
        face->MeasureBounds(GlyphOf(*face, 'H'), size);
    CHECK(bounds);
    return std::array{bounds->top, bounds->bottom};
  };
  constexpr std::array<float, 2> kSmoothed16{-12, 1};
  constexpr std::array<float, 2> kWhole16{-11, 0};
  constexpr std::array<float, 2> kSmoothed24{-18, 1};
  constexpr std::array<float, 2> kWhole24{-17, 0};
  // Smooth up to 16 px, and not above.
  constexpr uint8_t kSmall[] = {0, 1, 0, 2, 0, 16, 0, 0x0F, 0xFF, 0xFF, 0, 7};
  EXPECT_EQ(top_and_bottom(kSmall, 16), kSmoothed16);
  EXPECT_EQ(top_and_bottom(kSmall, 24), kWhole24);
  // The other way round.
  constexpr uint8_t kLarge[] = {0, 1, 0, 2, 0, 16, 0, 7, 0xFF, 0xFF, 0, 0x0F};
  EXPECT_EQ(top_and_bottom(kLarge, 16), kWhole16);
  EXPECT_EQ(top_and_bottom(kLarge, 24), kSmoothed24);
  // Version 0, no range for the size, and one range fewer than it says.
  constexpr uint8_t kOld[] = {0, 0, 0, 1, 0xFF, 0xFF, 0, 0x0F};
  EXPECT_EQ(top_and_bottom(kOld, 16), kWhole16);
  constexpr uint8_t kShort[] = {0, 1, 0, 1, 0, 8, 0, 0x0F};
  EXPECT_EQ(top_and_bottom(kShort, 16), kWhole16);
  EXPECT_EQ(top_and_bottom(kShort, 24), kSmoothed24);
  constexpr uint8_t kCut[] = {0, 1, 0, 2, 0xFF, 0xFF, 0, 0x0F};
  EXPECT_EQ(top_and_bottom(kCut, 16), kWhole16);
}

TEST(LoadedFaceTest, WidthsWithFontations) {
  // The hinter of `CFF2` outlines leaves the widths alone.
  constexpr Widths kWidths[] = {
      {9, {6.3125f, 4.53125f, 5.5f, 3, 2.265625f}},
      {13.1f, {9.1875f, 6.59375f, 8.015625f, 4.375f, 3.296875f}},
      {20.43f, {14.328125f, 10.28125f, 12.484375f, 6.8125f, 5.140625f}},
      {33.3f, {23.34375f, 16.75f, 20.359375f, 11.09375f, 8.359375f}},
      {100, {70.109375f, 50.3125f, 61.109375f, 33.3125f, 25.109375f}},
      {1000, {701, 503, 611, 333, 251}},
  };
  CheckWidths("cff2", kWidths);
  // Whole pixels, up to the size at which Skia takes outlines without hints.
  constexpr Widths kHintedWidths[] = {
      {9, {6, 5, 6, 3, 2}},         {13.1f, {9, 7, 8, 4, 3}},
      {20.43f, {14, 10, 12, 7, 5}}, {33.3f, {23, 17, 20, 11, 8}},
      {100, {70, 50, 61, 33, 25}},  {1000, {701, 503, 611, 333, 251}},
  };
  CheckWidths("avar2-hinted", kHintedWidths);
  // The images of "H", "x" and "a" are for 20 and 64 px and say other advances
  // than the font, which has no images of the others.
  constexpr Widths kBitmapWidths[] = {
      {9, {6.75f, 4.953125f, 5.5f, 3.609375f, 2.265625f}},
      {18.77f, {14.078125f, 10.328125f, 11.46875f, 7.515625f, 4.71875f}},
      {20.43f, {13.734375f, 9.578125f, 12.484375f, 7.34375f, 5.140625f}},
      {100, {67.1875f, 46.875f, 61.109375f, 35.9375f, 25.109375f}},
      {1000, {671.875f, 468.75f, 611, 359.375f, 251}},
  };
  CheckWidths("cbdt", kBitmapWidths);
}

// The widths go by whole 64ths of a pixel before they are whole pixels: 0.611
// of 9 px is 5.499 px, and 352 of those 64ths, which is 5.5.
TEST(LoadedFaceTest, HintedWidthsRoundTwice) {
  const scoped_refptr<const LoadedFace> face = LoadFace("avar2-hinted");
  EXPECT_EQ(6.0f, face->MeasureAdvance(GlyphOf(*face, '0'), 9));
  EXPECT_EQ(5.0f, face->MeasureAdvance(GlyphOf(*face, 'a'), 13.5f));
}

TEST(LoadedFaceTest, LinesWithDirectWrite) {
  constexpr Line kLines[] = {
      {13.1f, 15, 12, 6.065156f, 8.79f},
      {33.3f, 38, 30, 15.417813f, 22.344219f},
      {1000, 1153, 923, 463, 671},
  };
  for (std::string_view name :
       {"plain", "cff", "variable", "variable-plain", "colr0", "cjk"}) {
    SCOPED_TRACE(name);
    const scoped_refptr<const LoadedFace> face = LoadFace(name);
    for (const Line& line : kLines) {
      CheckLine(*face, line);
    }
  }
  {
    SCOPED_TRACE("typo");
    const scoped_refptr<const LoadedFace> face = LoadFace("typo");
    CheckLine(*face, {13.1f, 14, 10, 5.646094f, 8.554219f});
    CheckLine(*face, {33.3f, 33, 25, 14.352187f, 21.744844f});
    CheckLine(*face, {1000, 1005, 761, 431, 653});
  }
  {
    // Without heights of the letters in `OS/2`, they are the tops of "x" and
    // "H".
    SCOPED_TRACE("heights");
    const scoped_refptr<const LoadedFace> face = LoadFace("heights");
    CheckLine(*face, {13.1f, 15, 12, 6.379688f, 9.340156f});
    CheckLine(*face, {33.3f, 38, 30, 16.217031f, 23.742812f});
    CheckLine(*face, {1000, 1153, 923, 487, 713});
  }
  {
    // Chrome was not asked about this one. Its outlines are those of "heights",
    // in the other form.
    SCOPED_TRACE("cff");
    const scoped_refptr<const LoadedFace> face =
        LoadedFace::Create(*CreateFileWithoutLetterHeights("cff"), {});
    CheckLine(*face, {13.1f, 15, 12, 6.379688f, 9.340156f});
    CheckLine(*face, {33.3f, 38, 30, 16.217031f, 23.742812f});
    CheckLine(*face, {1000, 1153, 923, 487, 713});
  }
  {
    SCOPED_TRACE("zeros");
    const scoped_refptr<const LoadedFace> face = LoadFace("zeros");
    CheckLine(*face, {13.1f, 15, 12, 6.379688f, 9.340156f});
    CheckLine(*face, {33.3f, 39, 30, 16.217031f, 23.742812f});
    CheckLine(*face, {1000, 1153, 906, 487, 713});
  }
}

TEST(LoadedFaceTest, LinesWithFontations) {
  constexpr Line kLines[] = {
      {13.1f, 15, 12, 6.065156f, 8.79f},
      {33.3f, 39, 30, 15.417813f, 22.344219f},
      {1000, 1153, 906, 463, 671},
  };
  for (std::string_view name :
       {"avar2", "avar2-hinted", "cff2", "cbdt", "sbix"}) {
    SCOPED_TRACE(name);
    const scoped_refptr<const LoadedFace> face = LoadFace(name);
    for (const Line& line : kLines) {
      CheckLine(*face, line);
    }
  }
  // Without heights of the letters in `OS/2`, they are how high "x" and "H" are
  // from their lowest points.
  const auto check_letters = [](const LoadedFace& face) {
    CheckLine(face, {13.1f, 15, 12, std::nullopt, std::nullopt});
    CheckLine(face, {33.3f, 39, 30, std::nullopt, std::nullopt});
    CheckLine(face, {1000, 1153, 906, 518.066406f, 729.980469f});
  };
  {
    SCOPED_TRACE("colr1");
    check_letters(*LoadFace("colr1"));
  }
  // Chrome was not asked about these. Their outlines are the same, and the
  // images that their "x" and "H" have too do not count.
  {
    SCOPED_TRACE("sbix");
    check_letters(
        *LoadedFace::Create(*CreateFileWithoutLetterHeights("sbix"), {}));
  }
  SCOPED_TRACE("cff2");
  const hb::unique_ptr<hb_face_t> file = CreateFileWithoutLetterHeights("cff2");
  check_letters(*LoadedFace::Create(*file, {}));
  check_letters(*LoadedFace::Create(*AddImages(*file), {}));
}

// `font-size: 0`.
TEST(LoadedFaceTest, NothingAtNoSize) {
  for (std::string_view name :
       {"plain", "cff2", "avar2-hinted", "colr1", "cbdt", "sbix"}) {
    SCOPED_TRACE(name);
    const scoped_refptr<const LoadedFace> face = LoadFace(name);
    EXPECT_EQ(0, face->MeasureAdvance(GlyphOf(*face, 'H'), 0));
  }
}

// Skia hints no text that Blink slants itself, so the letters are as high as
// their outlines. Chrome was not asked about these.
TEST(LoadedFaceTest, LettersOfSlantedText) {
  struct Case {
    float size;
    float x_height;
    float cap_height;
  };
  constexpr Case kCases[] = {
      {16, 8.296875f, 11.671875f},
      {33.3f, 17.25f, 24.296875f},
      {1000, 518.066406f, 729.980469f},
  };
  const scoped_refptr<const LoadedFace> face = LoadFace("colr1");
  for (const Case& each : kCases) {
    SCOPED_TRACE(std::to_string(each.size));
    const PlatformMetrics metrics =
        face->GetMetrics(each.size, /*is_slanted=*/true);
    EXPECT_WITHIN(kLetterSlack, each.x_height, metrics.x_height);
    EXPECT_WITHIN(kLetterSlack, each.cap_height, metrics.cap_height);
  }
}

TEST(LoadedFaceTest, AdvancesBetweenMasters) {
  struct Advances {
    float weight;
    // Of "H", "x", "O", "o", "0", the space and "a".
    int32_t advances[7];
  };
  // Halfway, at 550, each but "a" changes by a whole number and a half.
  constexpr Advances kAdvances[] = {
      {400, {701, 503, 733, 557, 611, 251, 333}},
      {437.5f, {707, 510, 727, 550, 611, 251, 458}},
      {475, {714, 516, 720, 544, 611, 251, 583}},
      {550, {727, 530, 708, 531, 612, 251, 833}},
      {625, {739, 543, 695, 517, 612, 250, 1083}},
      {700, {752, 556, 682, 504, 612, 250, 1333}},
  };
  for (std::string_view name :
       {"variable", "variable-plain", "avar2", "cff2"}) {
    SCOPED_TRACE(name);
    for (const Advances& expected : kAdvances) {
      SCOPED_TRACE(std::to_string(expected.weight));
      const scoped_refptr<const LoadedFace> face =
          LoadFace(name, expected.weight);
      const base::span advances(expected.advances);
      for (size_t i = 0; i < advances.size(); ++i) {
        EXPECT_EQ(advances[i], face->GetAdvance(GlyphOf(
                                   *face, std::string_view("HxOo0 a")[i])));
      }
    }
  }
  const scoped_refptr<const LoadedFace> face = LoadFace("variable", 700);
  EXPECT_EQ(0, face->GetAdvance(0xFFFF));
}

TEST(LoadedFaceTest, LinesBetweenMasters) {
  struct VariedLine {
    float weight;
    Line line;
  };
  constexpr VariedLine kDirectWrite[] = {
      {437.5f, {kUnitsSize, 1174, 937, 468, 679}},
      {475, {kUnitsSize, 1196, 951, 473, 686}},
      {550, {kUnitsSize, 1240, 980, 484, 702}},
      {625, {kUnitsSize, 1282, 1008, 494, 717}},
      {700, {kUnitsSize, 1325, 1036, 504, 732}},
  };
  constexpr VariedLine kFontations[] = {
      {437.5f, {kUnitsSize, 1177, 921, 468, 679}},
      {475, {kUnitsSize, 1201, 937, 473, 686}},
      {550, {kUnitsSize, 1249, 968, 484, 702}},
      {625, {kUnitsSize, 1296, 998, 494, 717}},
      {700, {kUnitsSize, 1344, 1029, 504, 732}},
  };
  const auto check = [](std::string_view name,
                        base::span<const VariedLine> lines) {
    SCOPED_TRACE(name);
    for (const VariedLine& expected : lines) {
      SCOPED_TRACE(std::to_string(expected.weight));
      CheckLine(*LoadFace(name, expected.weight), expected.line);
    }
  };
  check("variable", kDirectWrite);
  check("avar2", kFontations);
  check("cff2", kFontations);
  // No table says that its heights change.
  CheckLine(*LoadFace("variable-plain", 700),
            {kUnitsSize, 1153, 923, 463, 671});
  // Chrome was not asked about these, whose letters have no height at 400.
  // Fontations takes what the variations add for one, by its source.
  for (std::string_view name : {"avar2", "cff2"}) {
    SCOPED_TRACE(name);
    const hb::unique_ptr<hb_face_t> file = CreateFileWithoutLetterHeights(name);
    CheckLine(*LoadFace(*file, 550), {kUnitsSize, 1249, 968, 21, 31});
    CheckLine(*LoadFace(*file, 700), {kUnitsSize, 1344, 1029, 41, 61});
  }
}

// How wide a text field is, as Chrome gave it, by the rule of Blink's
// TextFieldIntrinsicInlineSize() for one of ten letters.
TEST(LoadedFaceTest, LettersOfTextFields) {
  struct Field {
    std::string_view name;
    float size;
    float width;
  };
  constexpr Field kFields[] = {
      {"plain", 13.1f, 78}, {"plain", 33.3f, 191}, {"plain", 100, 568},
      {"typo", 13.1f, 80},  {"typo", 33.3f, 201},  {"typo", 100, 604},
      {"cff2", 13.1f, 69},  {"cff2", 33.3f, 177},  {"cff2", 100, 523},
      {"cbdt", 13.1f, 69},  {"cbdt", 33.3f, 177},  {"cbdt", 100, 523},
  };
  for (const Field& field : kFields) {
    SCOPED_TRACE(field.name);
    SCOPED_TRACE(std::to_string(field.size));
    const scoped_refptr<const LoadedFace> face = LoadFace(field.name);
    const PlatformMetrics metrics = face->GetMetrics(field.size);
    const float measured =
        metrics.avg_char_width != 0
            ? metrics.avg_char_width
            : face->MeasureAdvance(GlyphOf(*face, 'x'), field.size);
    const float letter = std::max(measured, std::round(measured));
    const float widest = std::round(metrics.max_char_width);
    EXPECT_EQ(field.width,
              std::ceil(letter * 10 + std::max(widest - letter, 0.0f)));
  }
}

TEST(LoadedFaceTest, GlyphsOfCharacters) {
  const scoped_refptr<const LoadedFace> face = LoadFace("plain");
  EXPECT_TRUE(face->GlyphForCharacter('H').has_value());
  EXPECT_FALSE(face->GlyphForCharacter('Q').has_value());
  EXPECT_FALSE(face->GlyphForSequence('H', 0xFE0F).has_value());
}

}  // namespace mitto::fonts
