#include "mitto/fonts/font_table.h"

#include <algorithm>

#include "base/check_op.h"
#include "base/compiler_specific.h"
#include "base/no_destructor.h"
#include "base/strings/string_view_util.h"
#include "build/build_config.h"

// The table of Windows 11, which embed_data.py makes these symbols of.
extern "C" {
extern const uint8_t mitto_fonts_windows_11[];
extern const uint64_t mitto_fonts_windows_11_size;
}

namespace mitto::fonts {

namespace {

#if !defined(ARCH_CPU_LITTLE_ENDIAN)
#error "The table's numbers are little-endian."
#endif

// make_font_data.py's `MAGIC`, `VERSION` and `EVEN`.
constexpr uint32_t kMagic = 0x4D464E54;
constexpr uint32_t kVersion = 2;
constexpr uint32_t kEven = 1u << 31;

struct Head {
  uint32_t magic;
  uint32_t version;
  TableList faces;
  TableList files;
  TableList families;
  TableList fonts;
  TableList family_names;
  TableList font_names;
  TableList fallback;
  TableList emoji;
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

struct EmojiSequence {
  TableList characters;
  int32_t advance;
};

struct Segment {
  uint32_t first;
  // The number of characters, with `kEven` if they all have the one value that
  // `values` is. Otherwise that is the offset of their 16-bit values.
  uint32_t length;
  uint32_t values;
};

struct Range {
  uint32_t first;
  uint32_t last;
};

}  // namespace

FontTable::FontTable(base::span<const uint8_t> bytes) : bytes_(bytes) {
  const Head head = Read<Head>(0);
  CHECK_EQ(head.magic, kMagic);
  CHECK_EQ(head.version, kVersion);
  faces_ = head.faces;
  files_ = head.files;
  families_ = head.families;
  fonts_ = head.fonts;
  family_names_ = head.family_names;
  font_names_ = head.font_names;
  fallback_ = head.fallback;
  emoji_ = head.emoji;
  emoji_face_ = head.emoji_face;
}

// static
const FontTable& FontTable::Windows11() {
  // SAFETY: embed_data.py gives the number of the bytes beside them.
  static const base::NoDestructor<FontTable> table(UNSAFE_BUFFERS(
      base::span(&mitto_fonts_windows_11[0],
                 static_cast<size_t>(mitto_fonts_windows_11_size))));
  return *table;
}

FaceNumbers FontTable::Face(uint32_t face) const {
  return At<FaceNumbers>(faces_, face);
}

FamilyNumbers FontTable::Family(uint32_t family) const {
  return At<FamilyNumbers>(families_, family);
}

FontNumbers FontTable::Font(uint32_t font) const {
  return At<FontNumbers>(fonts_, font);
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

std::optional<int32_t> FontTable::FindEmojiAdvance(
    base::span<const uint32_t> characters) const {
  const auto compare = [&](const EmojiSequence& sequence) {
    const uint32_t shared = std::min(sequence.characters.length,
                                     static_cast<uint32_t>(characters.size()));
    for (uint32_t i = 0; i < shared; ++i) {
      const uint32_t character = At<uint32_t>(sequence.characters, i);
      if (character != characters[i]) {
        return character < characters[i] ? -1 : 1;
      }
    }
    return sequence.characters.length == characters.size()
               ? 0
               : (sequence.characters.length < characters.size() ? -1 : 1);
  };
  const std::optional<EmojiSequence> found = FindLastNotAfter<EmojiSequence>(
      *this, emoji_,
      [&](const EmojiSequence& sequence) { return compare(sequence) > 0; });
  if (!found || compare(*found) != 0) {
    return std::nullopt;
  }
  return found->advance;
}

std::string_view FontTable::Text(uint32_t offset) const {
  if (offset == 0) {
    return {};
  }
  return base::as_string_view(
      bytes_.subspan(offset + sizeof(uint32_t), Read<uint32_t>(offset)));
}

std::optional<uint32_t> FontTable::FindInSegments(TableList segments,
                                                  uint32_t character) const {
  const std::optional<Segment> found = FindLastNotAfter<Segment>(
      *this, segments, [character](const Segment& segment) {
        return segment.first > character;
      });
  if (!found) {
    return std::nullopt;
  }
  const uint32_t place = character - found->first;
  if (place >= (found->length & ~kEven)) {
    return std::nullopt;
  }
  if (found->length & kEven) {
    return found->values;
  }
  return Read<uint16_t>(found->values + place * uint32_t{sizeof(uint16_t)});
}

bool FontTable::IsInRanges(TableList ranges, uint32_t character) const {
  const std::optional<Range> found = FindLastNotAfter<Range>(
      *this, ranges,
      [character](const Range& range) { return range.first > character; });
  return found && character <= found->last;
}

}  // namespace mitto::fonts
