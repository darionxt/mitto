#include "mitto/fonts/copied_face.h"

#include <utility>

#include "base/containers/span.h"
#include "base/memory/ptr_util.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/fonts/font_table.h"
#include "mitto/fonts/open_type_vertical_data.h"

namespace mitto::fonts {

namespace {

// make_font_data.py's `variation`.
struct VariationNumbers {
  TableList axes;
  TableList instances;
  uint32_t first_instance;
  TableList values;
  uint32_t elided;
};

struct Axis {
  uint32_t tag;
  int32_t min;
  int32_t initial;
  int32_t max;
  uint32_t name;
};

struct Instance {
  // A number for each axis, as the axis' own in 1/65536.
  uint32_t coordinates;
  uint32_t subfamily;
  uint32_t postscript;
};

std::vector<hb_variation_t> GetVariations(const FontFace& face) {
  const FontTable& table = face.table();
  const uint32_t of_face = face.numbers().of_face;
  if (face.index() == of_face) {
    return {};
  }
  const auto numbers =
      table.Read<VariationNumbers>(table.Face(of_face).variation);
  const auto instance = table.At<Instance>(
      numbers.instances, face.index() - numbers.first_instance);
  const TableList coordinates{.offset = instance.coordinates,
                              .length = numbers.axes.length};
  std::vector<hb_variation_t> variations;
  for (uint32_t i = 0; i < numbers.axes.length; ++i) {
    variations.push_back(
        {.tag = table.At<Axis>(numbers.axes, i).tag,
         .value =
             static_cast<float>(table.At<int32_t>(coordinates, i)) / 65536});
  }
  return variations;
}

hb_blob_t* GetTable(hb_face_t*, hb_tag_t tag, void* user_data) {
  const auto& tables = *static_cast<const FontTables*>(user_data);
  const auto found = tables.find(tag);
  if (found == tables.end()) {
    return nullptr;
  }
  const base::span<const char> bytes =
      base::as_chars(base::span(found->second));
  return hb_blob_create(bytes.data(),
                        base::checked_cast<unsigned int>(bytes.size()),
                        HB_MEMORY_MODE_READONLY, nullptr, nullptr);
}

std::optional<Glyph> ToGlyph(hb_bool_t is_found, hb_codepoint_t glyph) {
  return is_found ? std::optional(static_cast<Glyph>(glyph)) : std::nullopt;
}

}  // namespace

// static
std::unique_ptr<const CopiedFace> CopiedFace::Create(const FontFace& face,
                                                     const FontTables& tables) {
  const std::vector<hb_variation_t> variations = GetVariations(face);
  if (!variations.empty() && !tables.contains(HB_TAG('H', 'V', 'A', 'R'))) {
    return nullptr;
  }
  // HarfBuzz only reads the tables.
  const hb::unique_ptr<hb_face_t> own(hb_face_create_for_tables(
      GetTable, const_cast<FontTables*>(&tables), nullptr));
  hb::unique_ptr<hb_font_t> font(hb_font_create(own.get()));
  hb_font_set_variations(font.get(), variations.data(),
                         base::checked_cast<unsigned int>(variations.size()));
  return base::WrapUnique(new CopiedFace(face, tables, std::move(font)));
}

CopiedFace::CopiedFace(const FontFace& face,
                       const FontTables& tables,
                       hb::unique_ptr<hb_font_t> font)
    : font_(std::move(font)),
      in_table_(hb_face_get_glyph_count(hb_font_get_face(font_.get()))),
      advance_heights_(LoadAdvanceHeights(tables, in_table_.size())) {
  // Characters that share a glyph have one width.
  face.ForEachCharacter([this](uint32_t character, Glyph glyph) {
    const std::optional<Glyph> own = GlyphForCharacter(character);
    if (own && *own < in_table_.size()) {
      in_table_[*own] = glyph;
    }
  });
}

CopiedFace::~CopiedFace() = default;

std::optional<Glyph> CopiedFace::GlyphForCharacter(uint32_t character) const {
  hb_codepoint_t glyph = 0;
  const hb_bool_t is_found =
      hb_font_get_nominal_glyph(font_.get(), character, &glyph);
  return ToGlyph(is_found, glyph);
}

std::optional<Glyph> CopiedFace::GlyphForSequence(uint32_t character,
                                                  uint32_t selector) const {
  hb_codepoint_t glyph = 0;
  const hb_bool_t is_found =
      hb_font_get_variation_glyph(font_.get(), character, selector, &glyph);
  return ToGlyph(is_found, glyph);
}

std::optional<Glyph> CopiedFace::GlyphInTable(hb_codepoint_t glyph) const {
  if (glyph == kMissingGlyph) {
    return kMissingGlyph;
  }
  return glyph < in_table_.size() && in_table_[glyph] != kMissingGlyph
             ? std::optional(in_table_[glyph])
             : std::nullopt;
}

int32_t CopiedFace::GetAdvance(hb_codepoint_t glyph) const {
  return glyph < in_table_.size()
             ? hb_font_get_glyph_h_advance(font_.get(), glyph)
             : 0;
}

}  // namespace mitto::fonts
