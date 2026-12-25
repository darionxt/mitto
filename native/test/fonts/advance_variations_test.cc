// The changes of advances that a table of variations holds, in the forms that
// the fonts of our own do not have. loaded_face_test.cc has theirs.

#include "mitto/fonts/advance_variations.h"

#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <array>
#include <vector>

#include "base/containers/span.h"
#include "mitto/test/unit_test.h"

namespace mitto::fonts {

namespace {

// Half the way to the end of the first axis, and to the start of the second.
constexpr int kPlace[] = {8192, -8192};

constexpr auto kTable = std::to_array<uint8_t>({
    // The version, then where the store of changes and the map of the glyphs
    // are. No side bearings.
    0,
    1,
    0,
    0,
    0,
    0,
    0,
    20,
    0,
    0,
    0,
    95,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    // The store: its format, where its regions are, and where its two sets are.
    0,
    1,
    0,
    0,
    0,
    16,
    0,
    2,
    0,
    0,
    0,
    44,
    0,
    0,
    0,
    66,
    // Two regions on two axes: to the first axis's end wherever the second is,
    // and to that end and the second axis's start.
    0,
    2,
    0,
    2,  //
    0,
    0,
    0x40,
    0,
    0x40,
    0,
    0,
    0,
    0,
    0,
    0,
    0,  //
    0,
    0,
    0x40,
    0,
    0x40,
    0,
    0xC0,
    0,
    0xC0,
    0,
    0,
    0,
    // A set of two rows of long changes, the first in four bytes: 70000 and -3,
    // -70000 and 5.
    0,
    2,
    0x80,
    1,
    0,
    2,
    0,
    0,
    0,
    1,  //
    0,
    1,
    0x11,
    0x70,
    0xFF,
    0xFD,  //
    0xFF,
    0xFE,
    0xEE,
    0x90,
    0,
    5,
    // A set of one row, -3 in the second region.
    0,
    1,
    0,
    0,
    0,
    1,
    0,
    1,
    0xFD,
    // The map of three glyphs, each a bit for the row under those for the set.
    0,
    0,
    0,
    3,
    0,
    1,
    2,
});

int32_t GetChange(base::span<const uint8_t> table,
                  base::span<const int> place,
                  Glyph glyph) {
  return GetAdvanceVariation(table, GetRegionShares(table, place), glyph);
}

}  // namespace

TEST(AdvanceVariationsTest, LongChangesAndMappedGlyphs) {
  EXPECT_EQ(34999, GetChange(kTable, kPlace, 0));
  EXPECT_EQ(-34999, GetChange(kTable, kPlace, 1));
  EXPECT_EQ(-1, GetChange(kTable, kPlace, 2));
  // Those past the map's end are as its last one.
  EXPECT_EQ(-1, GetChange(kTable, kPlace, 3));
  EXPECT_EQ(-1, GetChange(kTable, kPlace, 0xFFFF));
}

TEST(AdvanceVariationsTest, PlacesOutsideTheRegions) {
  constexpr int kDefaults[] = {0, 0};
  constexpr int kBeforeTheStart[] = {-16384, -16384};
  for (Glyph glyph = 0; glyph < 4; ++glyph) {
    EXPECT_EQ(0, GetChange(kTable, kDefaults, glyph));
    EXPECT_EQ(0, GetChange(kTable, kBeforeTheStart, glyph));
    EXPECT_EQ(0, GetChange(kTable, {}, glyph));
  }
  // An axis that the place does not have is at its default.
  EXPECT_EQ(35000, GetChange(kTable, base::span(kPlace).first(1u), 0));
  EXPECT_EQ(0, GetChange(kTable, base::span(kPlace).first(1u), 2));
}

// The sanitizer lets none of these through. Whatever a table says, though, the
// reader stays inside it.
TEST(AdvanceVariationsTest, BrokenTables) {
  const std::vector<uint8_t> table(kTable.begin(), kTable.end());
  for (size_t size = 0; size < table.size(); ++size) {
    // Each of its own memory, so that a tool that watches memory sees a read
    // past the end.
    const std::vector<uint8_t> start(table.begin(), table.begin() + size);
    for (Glyph glyph = 0; glyph < 4; ++glyph) {
      GetChange(start, kPlace, glyph);
    }
  }
  for (size_t place = 0; place < table.size(); ++place) {
    for (uint8_t value : {0x00, 0x7F, 0x80, 0xFF}) {
      std::vector<uint8_t> broken = table;
      broken[place] = value;
      for (Glyph glyph = 0; glyph < 4; ++glyph) {
        GetChange(broken, kPlace, glyph);
      }
    }
  }
  EXPECT_EQ(0, GetChange({}, kPlace, 0));
  // The counts of the axes and of the regions, first far more than the table
  // has bytes for, then many regions without an axis.
  EXPECT_EQ(2u, GetRegionShares(table, kPlace).size());
  std::vector<uint8_t> broken = table;
  const base::span<uint8_t> counts = base::span(broken).subspan(36u, 4u);
  std::ranges::fill(counts, uint8_t{0xFF});
  EXPECT_TRUE(GetRegionShares(broken, kPlace).empty());
  std::ranges::fill(counts.first(2u), uint8_t{0});
  EXPECT_TRUE(GetRegionShares(broken, kPlace).empty());
  EXPECT_EQ(0, GetChange(broken, kPlace, 0));
}

}  // namespace mitto::fonts
