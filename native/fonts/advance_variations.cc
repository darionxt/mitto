#include "mitto/fonts/advance_variations.h"

#include <stddef.h>

#include <algorithm>

#include "base/numerics/safe_conversions.h"
#include "mitto/fonts/table_bytes.h"

namespace mitto::fonts {

namespace {

// The counts of the axes and of the regions, which stand before the regions.
constexpr size_t kRegionsHeaderSize = 4;

// How many bytes a region's start, peak and end on an axis take.
constexpr size_t kAxisSize = 6;

// The bit of a set's count of long changes that says that these have four bytes
// and the others two, rather than two and one.
constexpr uint32_t kLongWords = 0x8000;

// The part that starts where four bytes at `offset` say, empty if they are 0 or
// lead past the end.
base::span<const uint8_t> Follow(base::span<const uint8_t> bytes,
                                 size_t offset) {
  const uint32_t start = ReadUnsigned(bytes, offset, 4);
  return start == 0 || start > bytes.size() ? base::span<const uint8_t>()
                                            : bytes.subspan(start);
}

// Which set of changes a glyph has its own in, and which of them it is.
struct Row {
  uint32_t set = 0;
  uint32_t index = 0;
};

Row FindRow(base::span<const uint8_t> map, Glyph glyph) {
  const size_t count_size = ReadUnsigned(map, 0, 1) == 0 ? 2 : 4;
  const uint32_t count = ReadUnsigned(map, 2, count_size);
  if (count == 0) {
    return {.index = glyph};
  }
  const uint32_t format = ReadUnsigned(map, 1, 1);
  const size_t entry_size = ((format >> 4) & 3) + 1;
  const uint32_t index_bits = (format & 0xF) + 1;
  // The glyphs past the map's end are as its last one.
  const size_t place = std::min<size_t>(glyph, count - 1);
  const uint32_t entry =
      ReadUnsigned(map, 2 + count_size + place * entry_size, entry_size);
  return {.set = entry >> index_bits,
          .index = entry & ((uint32_t{1} << index_bits) - 1)};
}

// How much of a change counts at `place`, on one axis of the change's region.
double GetShareOnAxis(int start, int peak, int end, int place) {
  const bool is_no_region =
      start > peak || peak > end || (start < 0 && end > 0);
  if (peak == 0 || place == peak || is_no_region) {
    return 1;
  }
  if (place <= start || place >= end) {
    return 0;
  }
  return place < peak ? static_cast<double>(place - start) / (peak - start)
                      : static_cast<double>(end - place) / (end - peak);
}

// The same on all axes of the region.
double GetShare(base::span<const uint8_t> regions,
                size_t axes,
                size_t region,
                base::span<const int> place) {
  double share = 1;
  for (size_t axis = 0; axis < axes && share != 0; ++axis) {
    const size_t at = kRegionsHeaderSize + (region * axes + axis) * kAxisSize;
    share *= GetShareOnAxis(
        ReadSigned(regions, at, 2), ReadSigned(regions, at + 2, 2),
        ReadSigned(regions, at + 4, 2), axis < place.size() ? place[axis] : 0);
  }
  return share;
}

}  // namespace

std::vector<double> GetRegionShares(base::span<const uint8_t> table,
                                    base::span<const int> place) {
  const base::span<const uint8_t> regions = Follow(Follow(table, 4), 2);
  const size_t axes = ReadUnsigned(regions, 0, 2);
  if (axes == 0 || regions.size() < kRegionsHeaderSize) {
    return {};
  }
  // Whatever the table says, it has no more than its bytes hold.
  const size_t count = std::min<size_t>(
      ReadUnsigned(regions, 2, 2),
      (regions.size() - kRegionsHeaderSize) / (axes * kAxisSize));
  std::vector<double> shares;
  shares.reserve(count);
  for (size_t region = 0; region < count; ++region) {
    shares.push_back(GetShare(regions, axes, region, place));
  }
  return shares;
}

int32_t GetAdvanceVariation(base::span<const uint8_t> table,
                            base::span<const double> shares,
                            Glyph glyph) {
  const base::span<const uint8_t> store = Follow(table, 4);
  const Row row = FindRow(Follow(table, 8), glyph);
  if (row.set >= ReadUnsigned(store, 6, 2)) {
    return 0;
  }
  const base::span<const uint8_t> set = Follow(store, 8 + size_t{row.set} * 4);
  if (row.index >= ReadUnsigned(set, 0, 2)) {
    return 0;
  }
  const uint32_t words = ReadUnsigned(set, 2, 2);
  const size_t count = ReadUnsigned(set, 4, 2);
  const size_t long_count = std::min<size_t>(words & ~kLongWords, count);
  const size_t short_size = words & kLongWords ? 2 : 1;
  const size_t row_size = (count + long_count) * short_size;

  // The numbers of the regions stand before the changes.
  size_t at = 6 + count * 2 + row.index * row_size;
  double change = 0;
  for (size_t i = 0; i < count; ++i) {
    const size_t size = i < long_count ? 2 * short_size : short_size;
    const uint32_t region = ReadUnsigned(set, 6 + i * 2, 2);
    if (region < shares.size()) {
      change += ReadSigned(set, at, size) * shares[region];
    }
    at += size;
  }
  return base::ClampFloor<int32_t>(change + 0.5);
}

}  // namespace mitto::fonts
