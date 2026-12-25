#include "mitto/test/sfnt_tables.h"

#include <stddef.h>
#include <stdint.h>

#include <optional>
#include <string>

#include "base/containers/span.h"
#include "base/containers/span_reader.h"
#include "base/strings/string_view_util.h"

namespace mitto {

namespace {

// How an sfnt starts: with this version for TrueType's outlines, or "OTTO" for
// those of CFF.
constexpr uint32_t kTrueType = 0x00010000;
constexpr uint32_t kOpenType = 0x4F54544F;

}  // namespace

std::optional<SfntTables> ReadSfntTables(base::span<const uint8_t> file,
                                         size_t offset) {
  base::SpanReader reader(file);
  uint32_t version = 0;
  uint16_t count = 0;
  // Three numbers for a binary search follow the number of tables.
  if (!reader.Skip(offset) || !reader.ReadU32BigEndian(version) ||
      (version != kTrueType && version != kOpenType) ||
      !reader.ReadU16BigEndian(count) || !reader.Skip(3 * sizeof(uint16_t))) {
    return std::nullopt;
  }

  SfntTables tables;
  for (uint16_t i = 0; i < count; ++i) {
    const auto tag = reader.Read<4>();
    uint32_t checksum = 0;
    uint32_t start = 0;
    uint32_t length = 0;
    if (!tag || !reader.ReadU32BigEndian(checksum) ||
        !reader.ReadU32BigEndian(start) || !reader.ReadU32BigEndian(length) ||
        length == 0 || start > file.size() || length > file.size() - start) {
      return std::nullopt;
    }
    if (!tables.emplace(base::as_string_view(*tag), file.subspan(start, length))
             .second) {
      return std::nullopt;
    }
  }
  return tables;
}

}  // namespace mitto
