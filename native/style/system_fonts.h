// The fonts of Windows, which `font: menu` and its like name.
//
// Upstream: third_party/blink/renderer/core/layout/layout_theme_font_provider.cc
// Upstream: third_party/blink/renderer/core/layout/layout_theme_font_provider_win.cc

#ifndef MITTO_STYLE_SYSTEM_FONTS_H_
#define MITTO_STYLE_SYSTEM_FONTS_H_

#include <string_view>

#include "mitto/css/css_value_id.h"

namespace mitto {

struct SystemFont {
  std::u16string_view family;
  // In CSS pixels.
  float size;
};

SystemFont GetSystemFont(CssValueId system_font_id);

}  // namespace mitto

#endif  // MITTO_STYLE_SYSTEM_FONTS_H_
