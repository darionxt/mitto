#include "mitto/test/fonts/font_test_helpers.h"

#include <stdint.h>

#include <algorithm>
#include <string>

#include "base/no_destructor.h"
#include "mitto/fonts/font_table.h"
#include "mitto/fonts/machine_face.h"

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
  const MachineFace* const face = font.platform_data().face().AsMachineFace();
  return face ? std::string(face->table().Text(face->numbers().postscript))
              : "a loaded font";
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

float LengthOf(const ShapeResult& result) {
  int64_t length = 0;
  for (const TestGlyph& glyph : GlyphsOf(result)) {
    length += glyph.advance;
  }
  return static_cast<float>(length) / 65536;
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
