// Which face of which font file is meant, and the tables of it by which text is
// measured, as a Page and its Session name and send them.

#ifndef MITTO_FONTS_FONT_TABLES_H_
#define MITTO_FONTS_FONT_TABLES_H_

#include <stdint.h>

#include <array>
#include <compare>
#include <vector>

#include "base/containers/flat_map.h"

namespace mitto::fonts {

// The file that holds a face on Windows.
struct FaceFile {
  std::array<uint8_t, 32> sha256 = {};
  uint32_t size = 0;
  // The face's place in the file, of which a collection has several.
  uint32_t index = 0;

  friend auto operator<=>(const FaceFile&, const FaceFile&) = default;
};

// Tables of a font's, by their tags as HarfBuzz has these.
using FontTables = base::flat_map<uint32_t, std::vector<uint8_t>>;

// A table's tag, as HarfBuzz has it.
constexpr uint32_t FontTag(const char (&name)[5]) {
  return uint32_t{static_cast<uint8_t>(name[0])} << 24 |
         uint32_t{static_cast<uint8_t>(name[1])} << 16 |
         uint32_t{static_cast<uint8_t>(name[2])} << 8 |
         uint32_t{static_cast<uint8_t>(name[3])};
}

// What is read of a font to shape a line of text, in the order of the tags: its
// characters, its rules, its advances in lines and in columns, and how these
// vary. No outlines, hints or names, so that no more of a file leaves the
// library than text is measured by.
inline constexpr auto kTextTables = std::to_array<uint32_t>({
    FontTag("GDEF"),
    FontTag("GPOS"),
    FontTag("GSUB"),
    FontTag("HVAR"),
    FontTag("OS/2"),
    FontTag("avar"),
    FontTag("cmap"),
    FontTag("fvar"),
    FontTag("head"),
    FontTag("hhea"),
    FontTag("hmtx"),
    FontTag("kern"),
    FontTag("maxp"),
    FontTag("vhea"),
    FontTag("vmtx"),
});

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_FONT_TABLES_H_
