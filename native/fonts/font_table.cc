#include "mitto/fonts/font_table.h"

#include <array>
#include <bit>

#include "base/check_op.h"
#include "base/compiler_specific.h"
#include "base/no_destructor.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_view_util.h"
#include "build/build_config.h"

// The table of every Windows, which embed_data.py makes these symbols of.
extern "C" {
extern const uint8_t mitto_fonts_windows[];
extern const uint64_t mitto_fonts_windows_size;
}

namespace mitto::fonts {

namespace {

#if !defined(ARCH_CPU_LITTLE_ENDIAN)
#error "The table's numbers are little-endian."
#endif

// make_font_data.py's `MAGIC` and `VERSION`.
constexpr uint32_t kMagic = 0x4D464E54;
constexpr uint32_t kVersion = 6;

// Beside a segment's length: all its glyphs have one value.
// make_font_data.py's `EVEN`.
constexpr uint32_t kEvenSegment = 1u << 31;

struct Head {
  uint32_t magic;
  uint32_t version;
};

// What follows the head for each Windows version.
struct Lists {
  TableList faces;
  TableList files;
  TableList families;
  TableList fonts;
  TableList family_names;
  TableList font_names;
  TableList fallback;
  uint32_t emoji_face;
};

struct NamedPlace {
  uint32_t name;
  uint32_t place;
};

struct FallbackRange {
  uint32_t first;
  uint32_t last;
  uint32_t font;
};

struct File {
  uint32_t sha256;
  uint32_t size;
  // Its faces, in the file's order.
  TableList faces;
};

struct Segment {
  uint32_t first;
  // The number of glyphs, with `kEvenSegment` if they all have the one value
  // that `values` is. Otherwise that is the offset of their 16-bit values.
  uint32_t length;
  uint32_t values;
};

struct Range {
  uint32_t first;
  uint32_t last;
};

}  // namespace

std::optional<uint32_t> NumberSet::Find(uint32_t index) const {
  DCHECK_LT(index, kPageSize);
  const uint64_t bit = uint64_t{1} << index;
  if ((bits() & bit) == 0) {
    return std::nullopt;
  }
  return first + static_cast<uint32_t>(std::popcount(bits() & (bit - 1)));
}

WindowsVersion WindowsVersionOf(std::string_view platform_version) {
  // By Microsoft's documentation, 1 to 10 are Windows 10's, and 13 and later
  // are Windows 11's.
  int major = 0;
  const size_t end = platform_version.find('.');
  CHECK(base::StringToInt(platform_version.substr(0, end), &major));
  return major < 13 ? WindowsVersion::k10 : WindowsVersion::k11;
}

FontTable::FontTable(base::span<const uint8_t> bytes, uint32_t version)
    : bytes_(bytes) {
  const Head head = Read<Head>(0);
  CHECK_EQ(head.magic, kMagic);
  CHECK_EQ(head.version, kVersion);
  const Lists lists =
      Read<Lists>(uint32_t{sizeof(Head)} + version * uint32_t{sizeof(Lists)});
  faces_ = lists.faces;
  files_ = lists.files;
  families_ = lists.families;
  fonts_ = lists.fonts;
  family_names_ = lists.family_names;
  font_names_ = lists.font_names;
  fallback_ = lists.fallback;
  emoji_face_ = lists.emoji_face;
}

// static
const FontTable& FontTable::Of(WindowsVersion version) {
  // SAFETY: embed_data.py gives the number of the bytes beside them.
  const auto bytes = UNSAFE_BUFFERS(base::span(
      &mitto_fonts_windows[0], static_cast<size_t>(mitto_fonts_windows_size)));
  static const base::NoDestructor<FontTable> windows_10(
      bytes, static_cast<uint32_t>(WindowsVersion::k10));
  static const base::NoDestructor<FontTable> windows_11(
      bytes, static_cast<uint32_t>(WindowsVersion::k11));
  return version == WindowsVersion::k10 ? *windows_10 : *windows_11;
}

FaceNumbers FontTable::Face(uint32_t face) const {
  return At<FaceNumbers>(faces_, face);
}

float FontTable::Coordinate(const VariationNumbers& variation,
                            uint32_t instance,
                            uint32_t axis) const {
  const TableList coordinates{
      .offset = At<InstanceNumbers>(variation.instances, instance).coordinates,
      .length = variation.axes.length};
  return static_cast<float>(At<int32_t>(coordinates, axis)) / kFixedOne;
}

FamilyNumbers FontTable::Family(uint32_t family) const {
  return At<FamilyNumbers>(families_, family);
}

FontNumbers FontTable::Font(uint32_t font) const {
  return At<FontNumbers>(fonts_, font);
}

std::optional<FaceFile> FontTable::FileOf(uint32_t face) const {
  const uint32_t of_face = Face(face).of_face;
  for (uint32_t i = 0; i < files_.length; ++i) {
    const File file = At<File>(files_, i);
    for (uint32_t index = 0; index < file.faces.length; ++index) {
      if (At<uint32_t>(file.faces, index) == of_face) {
        return FaceFile{.sha256 = Read<std::array<uint8_t, 32>>(file.sha256),
                        .size = file.size,
                        .index = index};
      }
    }
  }
  return std::nullopt;
}

std::optional<uint32_t> FontTable::FindFamily(std::string_view name) const {
  return FindName(family_names_, name);
}

std::optional<uint32_t> FontTable::FindUniqueFont(std::string_view name) const {
  return FindName(font_names_, name);
}

std::optional<uint32_t> FontTable::FindName(TableList names,
                                            std::string_view name) const {
  // std::string_view compares bytes as unsigned, as the list is sorted.
  const std::optional<NamedPlace> found = FindLastNotAfter<NamedPlace>(
      *this, names,
      [&](const NamedPlace& entry) { return Text(entry.name) > name; });
  if (!found || Text(found->name) != name) {
    return std::nullopt;
  }
  return found->place;
}

std::optional<uint32_t> FontTable::FindFallbackFont(uint32_t character) const {
  const std::optional<FallbackRange> found = FindLastNotAfter<FallbackRange>(
      *this, fallback_, [character](const FallbackRange& range) {
        return range.first > character;
      });
  if (!found || found->last < character) {
    return std::nullopt;
  }
  return found->font;
}

std::string_view FontTable::Text(uint32_t offset) const {
  if (offset == 0) {
    return {};
  }
  return base::as_string_view(
      bytes_.subspan(offset + sizeof(uint32_t), Read<uint32_t>(offset)));
}

std::optional<uint32_t> FontTable::FindInSegments(TableList segments,
                                                  uint32_t glyph) const {
  const std::optional<Segment> found = FindLastNotAfter<Segment>(
      *this, segments,
      [glyph](const Segment& segment) { return segment.first > glyph; });
  if (!found) {
    return std::nullopt;
  }
  const uint32_t place = glyph - found->first;
  if (place >= (found->length & ~kEvenSegment)) {
    return std::nullopt;
  }
  if (found->length & kEvenSegment) {
    return found->values;
  }
  return Read<uint16_t>(found->values + place * uint32_t{sizeof(uint16_t)});
}

bool FontTable::IsInRanges(TableList ranges, uint32_t glyph) const {
  const std::optional<Range> found = FindLastNotAfter<Range>(
      *this, ranges,
      [glyph](const Range& range) { return range.first > glyph; });
  return found && glyph <= found->last;
}

}  // namespace mitto::fonts
