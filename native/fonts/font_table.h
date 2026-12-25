// The fonts' numbers of one Windows version, which make_font_data.py packs with
// those of others into one table, read where they lie. docs/persona.md says
// what they are.

#ifndef MITTO_FONTS_FONT_TABLE_H_
#define MITTO_FONTS_FONT_TABLE_H_

#include <stdint.h>

#include <optional>
#include <string_view>
#include <type_traits>

#include "base/check_op.h"
#include "base/containers/span.h"
#include "base/memory/raw_span.h"
#include "mitto/fonts/font_tables.h"

namespace mitto::fonts {

// A list of the table: where its first entry is, and how many it has.
struct TableList {
  uint32_t offset = 0;
  uint32_t length = 0;
};

// So many characters in a row, or pages of them, or advances of glyphs, are one
// entry of a list. make_font_data.py's `PAGE`.
inline constexpr uint32_t kPageSize = 64;

// Which of `kPageSize` numbers in a row there are, as make_font_data.py's
// `sets` has them.
struct NumberSet {
  uint64_t bits() const { return uint64_t{high} << 32 | low; }

  // The place among all numbers of the one at `index` of these, or nullopt if
  // it is not there.
  std::optional<uint32_t> Find(uint32_t index) const;

  uint32_t low;
  uint32_t high;
  // The place of the first of them that is there.
  uint32_t first;
};

// A face's numbers, in the order of make_font_data.py's `FACE`. A number that
// names text, a list or a structure is its offset, and 0 if there is none.
struct FaceNumbers {
  uint32_t family;
  uint32_t style;
  uint32_t full;
  uint32_t postscript;
  uint32_t typographic_family;
  uint32_t typographic_style;
  int32_t revision;
  // The place of the face that a named instance is of, and its own for a face.
  uint32_t of_face;
  uint32_t symbol;
  uint32_t bitmaps;
  uint32_t fixed_pitch;
  int32_t units_per_em;
  int32_t box_left;
  int32_t box_bottom;
  int32_t box_right;
  int32_t box_top;
  uint32_t mac_style;
  int32_t ascent;
  int32_t descent;
  int32_t line_gap;
  int32_t typo_ascent;
  int32_t typo_descent;
  int32_t typo_line_gap;
  int32_t win_ascent;
  int32_t win_descent;
  int32_t x_height;
  int32_t cap_height;
  int32_t average_width;
  uint32_t weight;
  uint32_t width;
  uint32_t selection;
  int32_t strikeout_size;
  int32_t strikeout_position;
  int32_t underline_position;
  int32_t underline_thickness;
  // The advance of the glyph that stands for a character that the face lacks.
  int32_t missing;
  // The number of its glyphs, with that one, and of the characters that have
  // one. The glyphs after those are drawn only by substitutions.
  uint32_t glyphs;
  uint32_t characters;
  // Which characters it has: a `NumberSet` of pages for each block of pages,
  // and one of characters for each page that has any, whose places are the
  // glyphs.
  TableList blocks;
  TableList pages;
  // The offset of the 16-bit advances of each page of glyphs.
  TableList advances;
  // Whether the font says of what kind its glyphs are, and which of them are
  // marks.
  uint32_t glyph_classes;
  TableList marks;
  uint32_t kerning;
  uint32_t substitutions;
  uint32_t trim;
  uint32_t vertical_trim;
  uint32_t vertical;
  uint32_t strikes;
  uint32_t variation;
};

// What `halt` does in a face, and what HanKerning asks of its punctuation, or
// what `vhal` does in upright vertical text.
struct TrimNumbers {
  uint32_t is_contextual;
  TableList ink;
  // A `TableRange` each, whose value is the change of the glyphs' advances
  // along the line.
  TableList changes;
};

// A face's `vhea` and its glyphs' advances from top to bottom in `vmtx`, those
// of the glyphs of characters and of the ones that `vert` draws, as
// make_font_data.py's `vertical` packs them.
struct VerticalNumbers {
  int32_t ascent;
  int32_t descent;
  int32_t line_gap;
  // Segments, as FindInSegments() reads them.
  TableList advances;
};

// A variable font's axes and its named instances, as make_font_data.py's
// `variation` packs them. The instance at `i` is the face at
// `first_instance + i`.
struct VariationNumbers {
  // An `AxisNumbers` each.
  TableList axes;
  // An `InstanceNumbers` each.
  TableList instances;
  uint32_t first_instance;
  TableList values;
  uint32_t elided;
};

// A 1 of the numbers in 16.16.
inline constexpr float kFixedOne = 65536;

// The values of an axis are in 16.16.
struct AxisNumbers {
  uint32_t tag;
  int32_t min;
  int32_t initial;
  int32_t max;
  uint32_t name;
};

struct InstanceNumbers {
  // A number for each axis, as the axis' own.
  uint32_t coordinates;
  uint32_t subfamily;
  uint32_t postscript;
};

// A range of a list, with what its glyphs or characters have in common.
struct TableRange {
  uint32_t first;
  uint32_t last;
  int32_t value;
};

// A family, and a font of one as DirectWrite has it.
struct FamilyNumbers {
  uint32_t name;
  uint32_t first_font;
  uint32_t font_count;
};

struct FontNumbers {
  uint32_t face;
  int32_t weight;
  // dwrite.h's DWRITE_FONT_STRETCH, DWRITE_FONT_STYLE and
  // DWRITE_FONT_SIMULATIONS.
  int32_t stretch;
  int32_t style;
  uint32_t simulations;
  uint32_t family;
};

// The Windows versions whose fonts the program holds, in the order of BUILD.gn.
enum class WindowsVersion : uint32_t { k10, k11 };

// The Windows whose Chrome sends `platform_version` as
// sec-ch-ua-platform-version, such as "19.0.0".
WindowsVersion WindowsVersionOf(std::string_view platform_version);

class FontTable {
 public:
  // `bytes` outlives the table, whose version stands at `version` among those
  // that the bytes hold.
  explicit FontTable(base::span<const uint8_t> bytes, uint32_t version = 0);

  FontTable(const FontTable&) = delete;
  FontTable& operator=(const FontTable&) = delete;

  // The table of a Windows, which the program holds.
  static const FontTable& Of(WindowsVersion version);

  uint32_t face_count() const { return faces_.length; }
  uint32_t family_count() const { return families_.length; }

  FaceNumbers Face(uint32_t face) const;
  FamilyNumbers Family(uint32_t family) const;
  FontNumbers Font(uint32_t font) const;

  // The file of a face, where a named instance has its face's.
  std::optional<FaceFile> FileOf(uint32_t face) const;

  // The family of a name, and the font that has it as its PostScript name or as
  // its full name, which `name` gives in UTF-8 with its case folded.
  std::optional<uint32_t> FindFamily(std::string_view name) const;
  std::optional<uint32_t> FindUniqueFont(std::string_view name) const;

  // The font that DirectWrite gives for a character that Chrome's own lists
  // have none for.
  std::optional<uint32_t> FindFallbackFont(uint32_t character) const;

  // The face that draws emoji in colour.
  uint32_t emoji_face() const { return emoji_face_; }

  // The text at an offset, empty at 0.
  std::string_view Text(uint32_t offset) const;

  // The place of a named instance of a variable font on one of its axes.
  float Coordinate(const VariationNumbers& variation,
                   uint32_t instance,
                   uint32_t axis) const;

  // The entry of a list whose entries are each a `T`, or the number or the
  // structure at an offset.
  template <typename T>
  T At(TableList list, uint32_t index) const {
    CHECK_LT(index, list.length);
    return Read<T>(list.offset + index * uint32_t{sizeof(T)});
  }

  template <typename T>
  T Read(uint32_t offset) const {
    static_assert(std::is_trivially_copyable_v<T>);
    T value;
    base::byte_span_from_ref(value).copy_from(
        bytes_.subspan(offset).template first<sizeof(T)>());
    return value;
  }

  // The value of a glyph in a list of segments, such as the widths of one size,
  // or nullopt if none holds it.
  std::optional<uint32_t> FindInSegments(TableList segments,
                                         uint32_t glyph) const;

  // Whether a range of a list of them holds a glyph.
  bool IsInRanges(TableList ranges, uint32_t glyph) const;

 private:
  std::optional<uint32_t> FindName(TableList names,
                                   std::string_view name) const;

  const base::raw_span<const uint8_t> bytes_;
  TableList faces_;
  TableList files_;
  TableList families_;
  TableList fonts_;
  TableList family_names_;
  TableList font_names_;
  TableList fallback_;
  uint32_t emoji_face_ = 0;
};

// The last entry of `list` for which `is_after(entry)` is false, where those
// for which it is true are the list's end: where a sorted list would hold what
// is looked up.
template <typename T, typename IsAfter>
std::optional<T> FindLastNotAfter(const FontTable& table,
                                  TableList list,
                                  IsAfter is_after) {
  uint32_t first = 0;
  uint32_t last = list.length;
  while (first < last) {
    const uint32_t middle = first + (last - first) / 2;
    if (is_after(table.At<T>(list, middle))) {
      last = middle;
    } else {
      first = middle + 1;
    }
  }
  if (first == 0) {
    return std::nullopt;
  }
  return table.At<T>(list, first - 1);
}

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_FONT_TABLE_H_
