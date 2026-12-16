#include "mitto/fonts/font_copies.h"

#include <utility>

#include "mitto/fonts/font_table.h"

namespace mitto::fonts {

FontCopies::FontCopies(ReadTables read_tables)
    : read_tables_(std::move(read_tables)) {}

FontCopies::~FontCopies() = default;

const FontTables* FontCopies::GetTables(const FontTable& table, uint32_t face) {
  const auto [found, is_new] = tables_.try_emplace(table.Face(face).of_face);
  std::optional<FontTables>& tables = found->second;
  if (is_new) {
    if (const std::optional<FaceFile> file = table.FileOf(face)) {
      tables = read_tables_.Run(*file);
    }
  }
  return tables ? &*tables : nullptr;
}

}  // namespace mitto::fonts
