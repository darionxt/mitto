// The tables of font files by which text is measured, and the caller's own
// copies of Windows' font files, which have rules that the Machine's numbers
// lack (docs/runtime.md).

#ifndef MITTO_FONTS_FONT_FILES_H_
#define MITTO_FONTS_FONT_FILES_H_

#include <stdint.h>

#include <array>
#include <map>
#include <optional>
#include <vector>

#include "base/containers/span.h"
#include "base/files/file_path.h"
#include "mitto/fonts/font_tables.h"

namespace mitto::fonts {

// Those of kTextTables that the face at `index` of a TrueType or OpenType file
// or of a collection of them has. Nullopt if the bytes are no such file, or if
// one of these tables lies outside them. What a table holds is left to those
// who read it: HarfBuzz checks its own, and LoadAdvanceHeights() the vertical
// ones.
std::optional<FontTables> ReadFontTables(base::span<const uint8_t> file,
                                         uint32_t index);

// A folder with the caller's copies. It goes by what the files hold, whatever
// their names, and takes only those that are Windows' own byte for byte. The
// files may change at any time: what counts is what each holds when it is read.
class FontFolder {
 public:
  // Lists the folder's regular files, and those that its links lead to, and
  // reads none.
  explicit FontFolder(const base::FilePath& folder);
  ~FontFolder();

  FontFolder(const FontFolder&) = delete;
  FontFolder& operator=(const FontFolder&) = delete;

  // Whether a file had this size when the folder was listed.
  bool HasSize(uint32_t size) const { return by_size_.contains(size); }

  // The bytes of a file, which are those that its SHA-256 was taken of. It
  // reads `size` bytes of a file at most. Nullopt if the folder has no such
  // file, or one that has gone, cannot be read, or has changed. Any thread may
  // call it.
  std::optional<std::vector<uint8_t>> Read(
      const std::array<uint8_t, 32>& sha256,
      uint32_t size) const;

 private:
  std::multimap<int64_t, base::FilePath> by_size_;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_FONT_FILES_H_
