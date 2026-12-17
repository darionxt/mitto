#include "mitto/fonts/font_files.h"

#include <algorithm>
#include <utility>

#include "base/containers/span_reader.h"
#include "base/files/file.h"
#include "base/files/file_enumerator.h"
#include "base/files/file_util.h"
#include "crypto/hash.h"

namespace mitto::fonts {

namespace {

constexpr uint32_t Tag(const char (&name)[5]) {
  return uint32_t{static_cast<uint8_t>(name[0])} << 24 |
         uint32_t{static_cast<uint8_t>(name[1])} << 16 |
         uint32_t{static_cast<uint8_t>(name[2])} << 8 |
         uint32_t{static_cast<uint8_t>(name[3])};
}

constexpr uint32_t kCollection = Tag("ttcf");
constexpr uint32_t kTrueType = 0x00010000;
constexpr uint32_t kOpenType = Tag("OTTO");

// What HarfBuzz reads of a font to shape a line of text: its characters, its
// rules, its advances, and how these vary. No outlines, hints or names.
constexpr auto kTables = std::to_array<uint32_t>({
    Tag("GDEF"),
    Tag("GPOS"),
    Tag("GSUB"),
    Tag("HVAR"),
    Tag("OS/2"),
    Tag("avar"),
    Tag("cmap"),
    Tag("fvar"),
    Tag("head"),
    Tag("hhea"),
    Tag("hmtx"),
    Tag("kern"),
    Tag("maxp"),
});

// The part of `bytes` from `offset` on, or nullopt if it ends before.
std::optional<base::span<const uint8_t>> From(base::span<const uint8_t> bytes,
                                              uint32_t offset) {
  if (offset > bytes.size()) {
    return std::nullopt;
  }
  return bytes.subspan(offset);
}

// Where the face at `index` of a file starts.
std::optional<uint32_t> FindFace(base::span<const uint8_t> file,
                                 uint32_t index) {
  base::SpanReader reader(file);
  uint32_t kind = 0;
  if (!reader.ReadU32BigEndian(kind)) {
    return std::nullopt;
  }
  if (kind != kCollection) {
    return index == 0 ? std::optional<uint32_t>(0) : std::nullopt;
  }
  uint32_t version = 0, count = 0, offset = 0;
  if (!reader.ReadU32BigEndian(version) || !reader.ReadU32BigEndian(count) ||
      index >= count || index > reader.remaining() / sizeof(uint32_t) ||
      !reader.Skip(index * sizeof(uint32_t)) ||
      !reader.ReadU32BigEndian(offset)) {
    return std::nullopt;
  }
  return offset;
}

}  // namespace

std::optional<FontTables> ReadFontTables(base::span<const uint8_t> file,
                                         uint32_t index) {
  const std::optional<uint32_t> start = FindFace(file, index);
  if (!start) {
    return std::nullopt;
  }
  const std::optional<base::span<const uint8_t>> face = From(file, *start);
  if (!face) {
    return std::nullopt;
  }
  base::SpanReader reader(*face);
  uint32_t kind = 0;
  uint16_t count = 0;
  // Three numbers for a binary search follow the number of tables.
  if (!reader.ReadU32BigEndian(kind) ||
      (kind != kTrueType && kind != kOpenType) ||
      !reader.ReadU16BigEndian(count) || !reader.Skip(3 * sizeof(uint16_t))) {
    return std::nullopt;
  }
  FontTables tables;
  for (uint16_t i = 0; i < count; ++i) {
    uint32_t tag = 0, checksum = 0, offset = 0, length = 0;
    if (!reader.ReadU32BigEndian(tag) || !reader.ReadU32BigEndian(checksum) ||
        !reader.ReadU32BigEndian(offset) || !reader.ReadU32BigEndian(length)) {
      return std::nullopt;
    }
    if (!std::ranges::contains(kTables, tag)) {
      continue;
    }
    const std::optional<base::span<const uint8_t>> rest = From(file, offset);
    if (!rest || length > rest->size()) {
      return std::nullopt;
    }
    const base::span<const uint8_t> table = rest->first(length);
    tables.try_emplace(tag, table.begin(), table.end());
  }
  return tables;
}

FontFolder::FontFolder(const base::FilePath& folder) {
  // base::File refuses a path with "..".
  base::FileEnumerator files(base::MakeAbsoluteFilePath(folder),
                             /*recursive=*/false, base::FileEnumerator::FILES);
  for (base::FilePath path = files.Next(); !path.empty(); path = files.Next()) {
    by_size_.emplace(files.GetInfo().GetSize(), std::move(path));
  }
}

FontFolder::~FontFolder() = default;

std::optional<FontTables> FontFolder::ReadTables(const FaceFile& file) const {
  const auto [first, last] = by_size_.equal_range(file.size);
  for (auto candidate = first; candidate != last; ++candidate) {
    base::File opened(candidate->second,
                      base::File::FLAG_OPEN | base::File::FLAG_READ);
    // The file may have changed since the folder was listed.
    if (!opened.IsValid() || opened.GetLength() != int64_t{file.size}) {
      continue;
    }
    std::vector<uint8_t> bytes(file.size);
    if (opened.ReadAndCheck(0, bytes) &&
        crypto::hash::Sha256(bytes) == file.sha256) {
      return ReadFontTables(bytes, file.index);
    }
  }
  return std::nullopt;
}

}  // namespace mitto::fonts
