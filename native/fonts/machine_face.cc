#include "mitto/fonts/machine_face.h"

#include <memory>
#include <utility>
#include <vector>

#include "base/check_op.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/fonts/copied_face.h"
#include "mitto/fonts/layout_tables.h"

namespace mitto::fonts {

namespace {

// Where a symbol font has its characters, beside those of ASCII.
constexpr uint32_t kSymbolArea = 0xF000;
constexpr uint32_t kLastOfSymbolArea = 0xF0FF;

struct InkOfCharacter {
  uint32_t character;
  MachineFace::Ink ink;
};

hb_blob_t* GetTable(hb_face_t*, hb_tag_t tag, void* user_data) {
  const auto& face = *static_cast<const MachineFace*>(user_data);
  auto bytes = std::make_unique<std::vector<uint8_t>>(
      MakeLayoutTable(face.table(), face.numbers(), tag));
  if (bytes->empty()) {
    return nullptr;
  }
  std::vector<uint8_t>* const kept = bytes.release();
  return hb_blob_create(reinterpret_cast<const char*>(kept->data()),
                        base::checked_cast<unsigned int>(kept->size()),
                        HB_MEMORY_MODE_READONLY, kept, [](void* data) {
                          delete static_cast<std::vector<uint8_t>*>(data);
                        });
}

}  // namespace

MachineFace::MachineFace(const FontTable& table,
                         uint32_t face,
                         scoped_refptr<FontCopies> copies)
    : FontFace(face, table.Face(face).units_per_em, table.Face(face).glyphs),
      table_(table),
      numbers_(table.Face(face)),
      copies_(std::move(copies)) {}

MachineFace::~MachineFace() = default;

scoped_refptr<const MachineFace> MachineFace::GetInstance(
    uint32_t index) const {
  const auto variation = table_->Read<VariationNumbers>(numbers_.variation);
  CHECK_LT(index, variation.instances.length);
  return base::MakeRefCounted<MachineFace>(
      *table_, variation.first_instance + index, copies_);
}

const MachineFace* MachineFace::AsMachineFace() const {
  return this;
}

bool MachineFace::HasColorGlyphs() const {
  return index() == table_->emoji_face();
}

std::optional<NumberSet> MachineFace::CharactersOfPage(uint32_t page) const {
  const uint32_t block = page / kPageSize;
  if (block >= numbers_.blocks.length) {
    return std::nullopt;
  }
  const std::optional<uint32_t> place =
      table_->At<NumberSet>(numbers_.blocks, block).Find(page % kPageSize);
  if (!place) {
    return std::nullopt;
  }
  return table_->At<NumberSet>(numbers_.pages, *place);
}

std::optional<Glyph> MachineFace::GlyphForCharacter(uint32_t character) const {
  if (const std::optional<NumberSet> characters =
          CharactersOfPage(character / kPageSize)) {
    if (const std::optional<uint32_t> glyph =
            characters->Find(character % kPageSize)) {
      return static_cast<Glyph>(*glyph);
    }
  }
  const uint32_t symbol = kSymbolArea + character;
  if (numbers_.symbol && symbol <= kLastOfSymbolArea) {
    return GlyphForCharacter(symbol);
  }
  return std::nullopt;
}

void MachineFace::ForEachCharacter(
    base::FunctionRef<void(uint32_t, Glyph)> function) const {
  for (uint32_t page = 0; page < numbers_.blocks.length * kPageSize; ++page) {
    const std::optional<NumberSet> characters = CharactersOfPage(page);
    for (uint32_t i = 0; characters && i < kPageSize; ++i) {
      if (const std::optional<uint32_t> glyph = characters->Find(i)) {
        function(page * kPageSize + i, static_cast<Glyph>(*glyph));
      }
    }
  }
}

int32_t MachineFace::GetAdvance(Glyph glyph) const {
  if (glyph == kMissingGlyph) {
    return numbers_.missing;
  }
  if (glyph >= numbers_.glyphs) {
    return 0;
  }
  const auto advances =
      table_->At<uint32_t>(numbers_.advances, glyph / kPageSize);
  return table_->Read<uint16_t>(advances +
                                glyph % kPageSize * uint32_t{sizeof(uint16_t)});
}

TypoHeights MachineFace::GetTypoHeights() const {
  return {numbers_.typo_ascent, numbers_.typo_descent};
}

bool MachineFace::has_contextual_half_widths(bool is_horizontal) const {
  return has_half_widths(is_horizontal) &&
         table_->Read<TrimNumbers>(trim(is_horizontal)).is_contextual != 0;
}

MachineFace::Ink MachineFace::GetInk(uint32_t character,
                                     bool is_horizontal) const {
  if (!has_half_widths(is_horizontal)) {
    return Ink::kOther;
  }
  const auto found = FindLastNotAfter<InkOfCharacter>(
      *table_, table_->Read<TrimNumbers>(trim(is_horizontal)).ink,
      [character](const InkOfCharacter& entry) {
        return entry.character > character;
      });
  return found && found->character == character ? found->ink : Ink::kOther;
}

hb_face_t* MachineFace::GetHarfBuzzFace() const {
  if (!harfbuzz_face_) {
    // HarfBuzz only reads the face, and the face of HarfBuzz goes with this.
    harfbuzz_face_ = hb::unique_ptr<hb_face_t>(hb_face_create_for_tables(
        GetTable, const_cast<MachineFace*>(this), nullptr));
    hb_face_set_index(harfbuzz_face_.get(), index());
    hb_face_set_upem(harfbuzz_face_.get(),
                     static_cast<unsigned int>(units_per_em()));
    hb_face_set_glyph_count(harfbuzz_face_.get(), glyphs());
  }
  return harfbuzz_face_.get();
}

const CopiedFace* MachineFace::GetCopy() const {
  if (!copy_) {
    const std::optional<FaceFile> file =
        copies_ ? table_->FileOf(index()) : std::nullopt;
    const FontTables* const tables = file ? copies_->GetTables(*file) : nullptr;
    copy_ = tables ? CopiedFace::Create(*this, *tables) : nullptr;
  }
  return copy_->get();
}

}  // namespace mitto::fonts
