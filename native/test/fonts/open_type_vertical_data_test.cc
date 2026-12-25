// Where the glyphs of a font file hang in upright text. Its advances from top
// to bottom are in fonts_test.cc.

#include "mitto/fonts/open_type_vertical_data.h"

// clang-format off
#include <hb.h>
#include <hb-cplusplus.hh>
// clang-format on
#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <array>
#include <optional>
#include <string_view>
#include <vector>

#include "base/check.h"
#include "base/containers/span.h"
#include "base/containers/to_vector.h"
#include "base/memory/raw_span.h"
#include "base/memory/scoped_refptr.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/fonts/font_tables.h"
#include "mitto/fonts/loaded_face.h"
#include "mitto/test/fonts/font_test_helpers.h"
#include "mitto/test/fonts/loaded_fonts.h"
#include "mitto/test/unit_test.h"

namespace mitto::fonts {

namespace {

// A `vhea` that says how many advances `vmtx` has.
std::vector<uint8_t> CreateVhea(uint8_t entries) {
  std::vector<uint8_t> vhea(36);
  vhea.back() = entries;
  return vhea;
}

// Two advances of 1000 with the bearings 5 and -2, and the bearing 7.
constexpr auto kVmtx =
    std::to_array<uint8_t>({0x03, 0xE8, 0, 5, 0x03, 0xE8, 0xFF, 0xFE, 0, 7});
// More glyphs than that says something of.
constexpr size_t kGlyphs = 10;

// 880, but 700 for glyph 3 and -16 for glyph 9.
constexpr auto kVorg = std::to_array<uint8_t>(
    {0, 1, 0, 0, 0x03, 0x70, 0, 2, 0, 3, 0x02, 0xBC, 0, 9, 0xFF, 0xF0});

struct NewTable {
  hb_tag_t tag;
  base::raw_span<const uint8_t> bytes;
};

// One of our fonts without some of its tables and with others.
scoped_refptr<const LoadedFace> CreateFaceWith(
    std::string_view name,
    base::span<const hb_tag_t> without,
    base::span<const NewTable> added) {
  const hb::unique_ptr<hb_face_t> file = CreateLoadedFace(name);
  const hb::unique_ptr<hb_face_t> builder(hb_face_builder_create());
  std::vector<hb_tag_t> tags(
      hb_face_get_table_tags(file.get(), 0, nullptr, nullptr));
  unsigned int count = base::checked_cast<unsigned int>(tags.size());
  hb_face_get_table_tags(file.get(), 0, &count, tags.data());
  for (const hb_tag_t tag : tags) {
    if (std::ranges::contains(without, tag)) {
      continue;
    }
    hb_face_builder_add_table(
        builder.get(), tag,
        hb::unique_ptr<hb_blob_t>(hb_face_reference_table(file.get(), tag))
            .get());
  }
  for (const NewTable& table : added) {
    hb_face_builder_add_table(builder.get(), table.tag,
                              CreateBlob(table.bytes).get());
  }
  const hb::unique_ptr<hb_blob_t> blob(hb_face_reference_blob(builder.get()));
  return LoadedFace::Create(
      *hb::unique_ptr<hb_face_t>(hb_face_create(blob.get(), 0)), {});
}

// How far the origin of an upright glyph is from its horizontal one at 16 px,
// to the right and downwards.
std::array<float, 2> GetTranslation(const LoadedFace& face,
                                    Glyph glyph,
                                    SyntheticStyle style = {}) {
  OpenTypeVerticalData data(face);
  data.SetScaleAndFallbackMetrics(16.0f / 1000, 14, 18);
  std::array<float, 2> translation;
  data.GetVerticalTranslationsForGlyphs(16, style, base::span_from_ref(glyph),
                                        translation);
  return translation;
}

}  // namespace

TEST(OpenTypeVerticalDataTest, OriginsOfVorg) {
  const VerticalOrigins origins =
      LoadVerticalOrigins(CreateVhea(2), kVorg, kVmtx, kGlyphs);
  ASSERT_TRUE(origins.default_vert_origin_y);
  EXPECT_EQ(int{*origins.default_vert_origin_y}, 880);
  ASSERT_EQ(origins.vert_origin_y.size(), 2u);
  EXPECT_EQ(int{origins.vert_origin_y.at(3)}, 700);
  EXPECT_EQ(int{origins.vert_origin_y.at(9)}, -16);
  // The bearings no longer count.
  EXPECT_TRUE(origins.top_side_bearings.empty());

  // One without a glyph of its own, whose table Blink wants as long as with
  // one.
  std::vector<uint8_t> plain = base::ToVector(base::span(kVorg).first(12u));
  plain[7] = 0;
  EXPECT_TRUE(LoadVerticalOrigins(CreateVhea(2), plain, kVmtx, kGlyphs)
                  .default_vert_origin_y.has_value());
  plain.resize(8);
  EXPECT_FALSE(LoadVerticalOrigins(CreateVhea(2), plain, kVmtx, kGlyphs)
                   .default_vert_origin_y.has_value());
}

TEST(OpenTypeVerticalDataTest, TopSideBearings) {
  const std::vector<int16_t> bearings =
      LoadVerticalOrigins(CreateVhea(2), {}, kVmtx, kGlyphs).top_side_bearings;
  ASSERT_EQ(bearings.size(), 3u);
  EXPECT_EQ(int{bearings[0]}, 5);
  EXPECT_EQ(int{bearings[1]}, -2);
  EXPECT_EQ(int{bearings[2]}, 7);

  // A font of fewer glyphs keeps none for the others, be it an entry's.
  for (const size_t glyphs : {2u, 1u}) {
    const std::vector<int16_t> fewer =
        LoadVerticalOrigins(CreateVhea(2), {}, kVmtx, glyphs).top_side_bearings;
    ASSERT_EQ(fewer.size(), glyphs);
    EXPECT_EQ(int{fewer[0]}, 5);
  }
}

// Vectors of their own, so that a sanitizer sees a read beyond them.
TEST(OpenTypeVerticalDataTest, DamagedOrigins) {
  const std::vector<uint8_t> vhea = CreateVhea(2);
  for (size_t length = 0; length < vhea.size(); ++length) {
    const VerticalOrigins origins = LoadVerticalOrigins(
        base::ToVector(base::span(vhea).first(length)), kVorg, kVmtx, kGlyphs);
    EXPECT_FALSE(origins.default_vert_origin_y.has_value());
    EXPECT_TRUE(origins.top_side_bearings.empty());
  }
  for (size_t length = 0; length < kVorg.size(); ++length) {
    const VerticalOrigins origins = LoadVerticalOrigins(
        vhea, base::ToVector(base::span(kVorg).first(length)), kVmtx, kGlyphs);
    EXPECT_FALSE(origins.default_vert_origin_y.has_value());
    EXPECT_EQ(origins.top_side_bearings.size(), 3u);
  }
  for (size_t length = 0; length < kVmtx.size(); ++length) {
    const std::vector<uint8_t> vmtx =
        base::ToVector(base::span(kVmtx).first(length));
    // The two whole entries count without the bearing after them, but not with
    // half of one.
    EXPECT_EQ(
        LoadVerticalOrigins(vhea, {}, vmtx, kGlyphs).top_side_bearings.size(),
        length == 8 ? 2u : 0u);
    EXPECT_TRUE(LoadVerticalOrigins(vhea, kVorg, vmtx, kGlyphs)
                    .default_vert_origin_y.has_value());
  }
}

TEST(OpenTypeVerticalDataTest, PlacesOfGlyphs) {
  const scoped_refptr<const LoadedFace> face = CreateFaceWith("cjk", {}, {});
  const std::optional<Glyph> comma = face->GlyphForCharacter(0x3001);
  CHECK(comma);
  // The ink begins 3 px above the baseline and 0.71 em below the top.
  EXPECT_EQ(GetTranslation(*face, *comma)[0], -8.0f);
  EXPECT_WITHIN(0.0001f, GetTranslation(*face, *comma)[1], -3 - 11.36f);
  // Skia's bold takes it a pixel higher.
  EXPECT_WITHIN(0.0001f, GetTranslation(*face, *comma, {.is_bold = true})[1],
                -4 - 11.36f);

  // Blink never looks for the missing glyph's own entry.
  std::vector<uint8_t> vorg = base::ToVector(kVorg);
  vorg[9] = 0;
  vorg[13] = static_cast<uint8_t>(*comma);
  vorg[14] = 0x02;
  vorg[15] = 0x58;
  const NewTable origins[] = {{FontTag("VORG"), vorg}};
  const scoped_refptr<const LoadedFace> with_vorg =
      CreateFaceWith("cjk", {}, origins);
  EXPECT_WITHIN(0.0001f, GetTranslation(*with_vorg, kMissingGlyph)[1], -14.08f);
  EXPECT_WITHIN(0.0001f, GetTranslation(*with_vorg, *comma)[1], -9.6f);

  // A font without vertical metrics hangs from the ascent.
  EXPECT_EQ(
      GetTranslation(*LoadedFace::Create(*CreateLoadedFace("plain"), {}), 1)[1],
      -14.0f);

  // So do colored outlines alone, whose top is not known. A glyph without ink
  // has its top on the baseline and hangs from its bearing of 7 units above.
  const hb_tag_t outlines[] = {FontTag("glyf"), FontTag("loca")};
  const std::vector<uint8_t> vhea = CreateVhea(2);
  const NewTable metrics[] = {{FontTag("vhea"), vhea},
                              {FontTag("vmtx"), kVmtx}};
  const scoped_refptr<const LoadedFace> colored =
      CreateFaceWith("colr1", outlines, metrics);
  const std::optional<Glyph> painted = colored->GlyphForCharacter('a');
  const std::optional<Glyph> empty = colored->GlyphForCharacter('b');
  CHECK(painted);
  CHECK(empty);
  EXPECT_EQ(GetTranslation(*colored, *painted)[1], -14.0f);
  EXPECT_WITHIN(0.0001f, GetTranslation(*colored, *empty)[1], -0.112f);
}

}  // namespace mitto::fonts
