// The tables of font files by which text is measured, and the caller's own
// copies of Windows' font files, which have rules that the Machine's numbers
// lack (docs/runtime.md).

#ifndef MITTO_FONTS_FONT_FILES_H_
#define MITTO_FONTS_FONT_FILES_H_

#include <stdint.h>

#include <array>
#include <compare>
#include <map>
#include <optional>
#include <vector>

#include "base/containers/flat_map.h"
#include "base/containers/span.h"
#include "base/files/file_path.h"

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

// Those that text is measured by, of the face at `index` of a TrueType or
// OpenType file or of a collection of them. Nullopt if the bytes are no such
// file, or if one of these tables lies outside them. What a table holds is left
// to HarfBuzz, which checks it.
std::optional<FontTables> ReadFontTables(base::span<const uint8_t> file,
                                         uint32_t index);

// A folder with the caller's copies. It goes by what the files hold, whatever
// their names, and takes only those that are Windows' own byte for byte.
class FontFolder {
 public:
  // Lists the folder's files, and reads none.
  explicit FontFolder(const base::FilePath& folder);
  ~FontFolder();

  FontFolder(const FontFolder&) = delete;
  FontFolder& operator=(const FontFolder&) = delete;

  // The tables of a face, from the same reading of its file that the SHA-256 is
  // of. Nullopt if the folder has no such file.
  std::optional<FontTables> ReadTables(const FaceFile& file) const;

 private:
  std::multimap<int64_t, base::FilePath> by_size_;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_FONT_FILES_H_
