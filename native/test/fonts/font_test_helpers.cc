#include "mitto/test/fonts/font_test_helpers.h"

#include <algorithm>
#include <string>

#include "base/no_destructor.h"
#include "mitto/fonts/font_table.h"

namespace mitto::fonts {

FontCache& TestFontCache() {
  static base::NoDestructor<FontCache> cache(
      FontTable::Of(WindowsVersion::k11),
      std::vector<std::string>({"en-US", "en"}));
  return *cache;
}

FontDescription TestFontDescription(std::u16string_view family) {
  FontDescription description;
  description.computed_size = 12;
  if (family.empty()) {
    description.generic_family = FontDescription::GenericFamily::kStandard;
  } else {
    description.families.push_back({std::u16string(family), false});
  }
  return description;
}

std::string FaceNameOf(const SimpleFontData& font) {
  const FontFace& face = font.platform_data().face();
  return std::string(face.table().Text(face.numbers().postscript));
}

std::vector<TestGlyph> GlyphsOf(const ShapeResult& result) {
  std::vector<TestGlyph> glyphs;
  for (const ShapedRun& run : result.runs()) {
    for (const ShapedGlyph& glyph : run.glyphs) {
      glyphs.push_back({run.font.get(), glyph.glyph,
                        run.start + glyph.character_index, glyph.advance});
    }
  }
  return glyphs;
}

bool AreSameGlyphs(base::span<const TestGlyph> a,
                   base::span<const TestGlyph> b) {
  return std::ranges::equal(
      a, b, [](const TestGlyph& left, const TestGlyph& right) {
        return left.font == right.font && left.glyph == right.glyph &&
               left.advance == right.advance;
      });
}

}  // namespace mitto::fonts
