#include "mitto/fonts/font_copies.h"

#include <utility>

namespace mitto::fonts {

FontCopies::FontCopies(ReadTables read_tables)
    : read_tables_(std::move(read_tables)) {}

FontCopies::~FontCopies() = default;

const FontTables* FontCopies::GetTables(const FaceFile& file) {
  const auto [found, is_new] = tables_.try_emplace(file);
  std::optional<FontTables>& tables = found->second;
  if (is_new) {
    tables = read_tables_.Run(file);
  }
  return tables ? &*tables : nullptr;
}

}  // namespace mitto::fonts
