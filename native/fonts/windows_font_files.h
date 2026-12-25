// The font files that hold the faces of the Machines' Windows versions, by
// which the library knows a caller's copy of one. make_font_list.py writes the
// list from the lists of files beside the fonts' numbers.

#ifndef MITTO_FONTS_WINDOWS_FONT_FILES_H_
#define MITTO_FONTS_WINDOWS_FONT_FILES_H_

#include <stdint.h>

#include <array>

#include "base/containers/span.h"

namespace mitto::fonts {

struct WindowsFontFile {
  std::array<uint8_t, 32> sha256;
  uint32_t size;
  // How many faces a Page may ask for, from the file's first one on.
  uint32_t faces;
};

// Those of every version, each once, by their SHA-256.
base::span<const WindowsFontFile> GetWindowsFontFiles();

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_WINDOWS_FONT_FILES_H_
