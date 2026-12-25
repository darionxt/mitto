// The numbers of a font's tables, which have their highest byte first. A number
// that a table does not have in full is 0, so that no table, however broken, is
// read past its end.

#ifndef MITTO_FONTS_TABLE_BYTES_H_
#define MITTO_FONTS_TABLE_BYTES_H_

#include <stddef.h>
#include <stdint.h>

#include "base/containers/span.h"

namespace mitto::fonts {

// The number in the `size` bytes at `offset`, four of them at most.
inline uint32_t ReadUnsigned(base::span<const uint8_t> table,
                             size_t offset,
                             size_t size) {
  if (offset > table.size() || size > table.size() - offset) {
    return 0;
  }
  uint32_t number = 0;
  for (uint8_t byte : table.subspan(offset, size)) {
    number = number << 8 | byte;
  }
  return number;
}

inline int32_t ReadSigned(base::span<const uint8_t> table,
                          size_t offset,
                          size_t size) {
  const size_t unused_bits = 32 - 8 * size;
  return static_cast<int32_t>(ReadUnsigned(table, offset, size)
                              << unused_bits) >>
         unused_bits;
}

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_TABLE_BYTES_H_
