// What the tests of shaped text share.

#ifndef MITTO_TEST_FONTS_FONT_TEST_HELPERS_H_
#define MITTO_TEST_FONTS_FONT_TEST_HELPERS_H_

#include <stdint.h>

#include <string>
#include <string_view>
#include <vector>

#include "base/containers/span.h"
#include "base/memory/raw_ptr.h"
#include "mitto/fonts/font_cache.h"
#include "mitto/fonts/font_description.h"
#include "mitto/fonts/font_face.h"
#include "mitto/fonts/shape_result.h"
#include "mitto/fonts/simple_font_data.h"

namespace mitto::fonts {

// The fonts of Windows 11.
FontCache& TestFontCache();

// A style of 12 pixels, in a family or in the page's default font.
FontDescription TestFontDescription(std::u16string_view family = {});

// The PostScript name of a font's face.
std::string FaceNameOf(const SimpleFontData& font);

struct TestGlyph {
  raw_ptr<const SimpleFontData> font;
  Glyph glyph;
  // Of its character, in the whole text.
  uint32_t index;
  int32_t advance;
};

// The glyphs of a text, from left to right.
std::vector<TestGlyph> GlyphsOf(const ShapeResult& result);

// Whether glyphs are the same, wherever in their texts they are.
bool AreSameGlyphs(base::span<const TestGlyph> a,
                   base::span<const TestGlyph> b);

}  // namespace mitto::fonts

#endif  // MITTO_TEST_FONTS_FONT_TEST_HELPERS_H_
