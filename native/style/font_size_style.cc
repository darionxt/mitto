#include "mitto/style/font_size_style.h"

#include <utility>

#include "base/check.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/style/length_functions.h"

namespace mitto {

FontSizeStyle::FontSizeStyle() = default;
FontSizeStyle::FontSizeStyle(scoped_refptr<const StyleFont> font,
                             Length line_height,
                             float effective_zoom)
    : font(std::move(font)),
      line_height(std::move(line_height)),
      effective_zoom(effective_zoom) {}
FontSizeStyle::FontSizeStyle(const FontSizeStyle&) = default;
FontSizeStyle& FontSizeStyle::operator=(const FontSizeStyle&) = default;
FontSizeStyle::~FontSizeStyle() = default;

float FontSizeStyle::ComputedLineHeight() const {
  // The font's own spacing, for normal.
  if (line_height.IsAuto()) {
    return font->GetFont().PrimaryFont().metrics().line_spacing;
  }
  if (line_height.HasPercent()) {
    return TruncateToLayoutUnit(FloatValueForLength(
        line_height,
        TruncateToLayoutUnit(font->GetFontDescription().computed_size)));
  }
  DCHECK(line_height.IsFixed());
  return line_height.Pixels();
}

}  // namespace mitto
