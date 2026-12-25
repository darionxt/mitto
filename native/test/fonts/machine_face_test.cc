#include "mitto/fonts/machine_face.h"

#include <stdint.h>

#include <algorithm>
#include <optional>
#include <vector>

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/fonts/font_table.h"
#include "mitto/test/unit_test.h"

namespace mitto::fonts {

namespace {

constexpr uint32_t kLastCharacter = 0x10FFFF;

scoped_refptr<const MachineFace> FaceAt(const FontTable& table, uint32_t face) {
  return base::MakeRefCounted<MachineFace>(table, face, nullptr);
}

std::vector<uint32_t> CharactersOf(const MachineFace& face) {
  std::vector<uint32_t> characters;
  face.ForEachCharacter([&characters](uint32_t character, Glyph) {
    characters.push_back(character);
  });
  return characters;
}

// The table numbers a face's glyphs in the order of its characters.
TEST(MachineFaceTest, EachCharacterHasItsGlyph) {
  for (const WindowsVersion version :
       {WindowsVersion::k10, WindowsVersion::k11}) {
    const FontTable& table = FontTable::Of(version);
    for (uint32_t i = 0; i < table.face_count(); ++i) {
      const auto face = FaceAt(table, i);
      uint32_t glyphs = 0;
      uint32_t unlike = 0;
      face->ForEachCharacter([&](uint32_t character, Glyph glyph) {
        ++glyphs;
        unlike +=
            glyph != glyphs || face->GlyphForCharacter(character) != glyph;
      });
      EXPECT_EQ(unlike, 0u) << i;
      EXPECT_EQ(glyphs, face->numbers().characters) << i;
      EXPECT_TRUE(std::ranges::is_sorted(CharactersOf(*face))) << i;
    }
  }
}

TEST(MachineFaceTest, NoOtherCharacterHasAGlyph) {
  const FontTable& table = FontTable::Of(WindowsVersion::k11);
  // One of the faces with the most characters, some of them beyond the first
  // plane, and one of those with the fewest.
  const auto by_characters = [&table](uint32_t face) {
    return table.Face(face).characters;
  };
  std::vector<uint32_t> faces;
  for (uint32_t i = 0; i < table.face_count(); ++i) {
    // A symbol font has more characters than those that the table names.
    if (!table.Face(i).symbol) {
      faces.push_back(i);
    }
  }
  const auto [fewest, most] =
      std::ranges::minmax_element(faces, {}, by_characters);
  for (const uint32_t i : {*fewest, *most}) {
    const auto face = FaceAt(table, i);
    const std::vector<uint32_t> characters = CharactersOf(*face);
    std::vector<uint32_t> found;
    for (uint32_t character = 0; character <= kLastCharacter; ++character) {
      if (face->GlyphForCharacter(character)) {
        found.push_back(character);
      }
    }
    EXPECT_TRUE(found == characters) << i;
  }
}

// The numbers are those that native/fonts/data has of Arial.
TEST(MachineFaceTest, AtTheEdgesOfThePages) {
  const FontTable& table = FontTable::Of(WindowsVersion::k11);
  const std::optional<uint32_t> font = table.FindUniqueFont("arialmt");
  ASSERT_TRUE(font.has_value());
  const auto face = FaceAt(table, table.Font(*font).face);
  const auto advance_of = [&face](uint32_t character) {
    return face->GetAdvance(
        face->GlyphForCharacter(character).value_or(kMissingGlyph));
  };

  // The first and the last character beyond the first plane.
  EXPECT_EQ(advance_of(0x10780), 1622);
  EXPECT_EQ(advance_of(0x1DF2A), 821);
  // A character that the face lacks, between two of the same page.
  EXPECT_TRUE(face->GlyphForCharacter(0x38A).has_value());
  EXPECT_FALSE(face->GlyphForCharacter(0x38B).has_value());
  EXPECT_TRUE(face->GlyphForCharacter(0x38C).has_value());
  // The last glyph, which only a substitution draws, in a page that it does not
  // fill, and those after it.
  const uint32_t glyphs = face->numbers().glyphs;
  ASSERT_NE(glyphs % kPageSize, 0u);
  EXPECT_FALSE(face->IsOfCharacter(static_cast<Glyph>(glyphs - 1)));
  EXPECT_EQ(face->GetAdvance(static_cast<Glyph>(glyphs - 1)), 2164);
  EXPECT_EQ(face->GetAdvance(static_cast<Glyph>(glyphs)), 0);
  EXPECT_EQ(face->GetAdvance(0xFFFF), 0);
  EXPECT_EQ(face->GetAdvance(kMissingGlyph), face->numbers().missing);
}

}  // namespace

}  // namespace mitto::fonts
