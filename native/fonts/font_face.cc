#include "mitto/fonts/font_face.h"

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

// An entry of make_font_data.py's `advances`.
struct AdvanceSegment {
  uint32_t first_character;
  uint32_t length;
  uint32_t values;
  uint32_t first_glyph;
};

struct InkOfCharacter {
  uint32_t character;
  FontFace::Ink ink;
};

hb_blob_t* GetTable(hb_face_t*, hb_tag_t tag, void* user_data) {
  const auto& face = *static_cast<const FontFace*>(user_data);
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

FontFace::FontFace(const FontTable& table,
                   uint32_t face,
                   scoped_refptr<FontCopies> copies)
    : table_(table),
      index_(face),
      numbers_(table.Face(face)),
      copies_(std::move(copies)) {}

FontFace::~FontFace() = default;

scoped_refptr<const FontFace> FontFace::GetInstance(uint32_t index) const {
  const auto variation = table_->Read<VariationNumbers>(numbers_.variation);
  CHECK_LT(index, variation.instances.length);
  return base::MakeRefCounted<FontFace>(
      *table_, variation.first_instance + index, copies_);
}

std::optional<Glyph> FontFace::GlyphForCharacter(uint32_t character) const {
  const auto segment = FindLastNotAfter<AdvanceSegment>(
      *table_, numbers_.advances, [character](const AdvanceSegment& entry) {
        return entry.first_character > character;
      });
  if (segment && character - segment->first_character <
                     (segment->length & ~kEvenSegment)) {
    return static_cast<Glyph>(segment->first_glyph + character -
                              segment->first_character);
  }
  const uint32_t symbol = kSymbolArea + character;
  if (numbers_.symbol && symbol <= kLastOfSymbolArea) {
    return GlyphForCharacter(symbol);
  }
  return std::nullopt;
}

void FontFace::ForEachCharacter(
    base::FunctionRef<void(uint32_t, Glyph)> function) const {
  for (uint32_t i = 0; i < numbers_.advances.length; ++i) {
    const auto segment = table_->At<AdvanceSegment>(numbers_.advances, i);
    // The last one may be of the glyphs that only a substitution draws.
    if (!IsOfCharacter(static_cast<Glyph>(segment.first_glyph))) {
      return;
    }
    for (uint32_t j = 0; j < (segment.length & ~kEvenSegment); ++j) {
      function(segment.first_character + j,
               static_cast<Glyph>(segment.first_glyph + j));
    }
  }
}

int32_t FontFace::GetAdvance(Glyph glyph) const {
  if (glyph == kMissingGlyph) {
    return numbers_.missing;
  }
  const auto segment = FindLastNotAfter<AdvanceSegment>(
      *table_, numbers_.advances, [glyph](const AdvanceSegment& entry) {
        return entry.first_glyph > glyph;
      });
  return segment ? static_cast<int32_t>(
                       table_
                           ->FindInSegment(segment->length, segment->values,
                                           glyph - segment->first_glyph)
                           .value_or(0))
                 : 0;
}

bool FontFace::has_contextual_half_widths(bool is_horizontal) const {
  return has_half_widths(is_horizontal) &&
         table_->Read<TrimNumbers>(trim(is_horizontal)).is_contextual != 0;
}

FontFace::Ink FontFace::GetInk(uint32_t character, bool is_horizontal) const {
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

hb_face_t* FontFace::GetHarfBuzzFace() const {
  if (!harfbuzz_face_) {
    // HarfBuzz only reads the face, and the face of HarfBuzz goes with this.
    harfbuzz_face_ = hb::unique_ptr<hb_face_t>(hb_face_create_for_tables(
        GetTable, const_cast<FontFace*>(this), nullptr));
    hb_face_set_index(harfbuzz_face_.get(), index_);
    hb_face_set_upem(harfbuzz_face_.get(),
                     static_cast<unsigned int>(numbers_.units_per_em));
    hb_face_set_glyph_count(harfbuzz_face_.get(), numbers_.glyphs);
  }
  return harfbuzz_face_.get();
}

const CopiedFace* FontFace::GetCopy() const {
  if (!copy_) {
    const std::optional<FaceFile> file =
        copies_ ? table_->FileOf(index_) : std::nullopt;
    const FontTables* const tables = file ? copies_->GetTables(*file) : nullptr;
    copy_ = tables ? CopiedFace::Create(*this, *tables) : nullptr;
  }
  return copy_->get();
}

}  // namespace mitto::fonts
