// The part of a style that the units of a font and of a line go by.
//
// Upstream: third_party/blink/renderer/core/style/font_size_style.h
// Upstream: third_party/blink/renderer/core/style/computed_style.cc

#ifndef MITTO_STYLE_FONT_SIZE_STYLE_H_
#define MITTO_STYLE_FONT_SIZE_STYLE_H_

#include "base/memory/scoped_refptr.h"
#include "mitto/style/length.h"
#include "mitto/style/style_font.h"

namespace mitto {

struct FontSizeStyle {
  // Of no font, which lh and rlh are 0 of.
  FontSizeStyle();
  FontSizeStyle(scoped_refptr<const StyleFont> font,
                Length line_height,
                float effective_zoom);
  FontSizeStyle(const FontSizeStyle&);
  FontSizeStyle& operator=(const FontSizeStyle&);
  ~FontSizeStyle();

  // In CSS pixels.
  float SpecifiedFontSize() const {
    return font->GetFontDescription().specified_size;
  }
  // What line-height is in pixels, with the zoom that the font has, as Blink's
  // ComputedLineHeight().
  float ComputedLineHeight() const;

  scoped_refptr<const StyleFont> font;
  Length line_height;
  // How much larger than its specified size the font is.
  float effective_zoom = 1;
};

}  // namespace mitto

#endif  // MITTO_STYLE_FONT_SIZE_STYLE_H_
