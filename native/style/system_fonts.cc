#include "mitto/style/system_fonts.h"

#include "mitto/style/font_size_functions.h"

namespace mitto {

SystemFont GetSystemFont(CssValueId system_font_id) {
  // A point is 1/72 of an inch, and a pixel 1/96.
  constexpr float kPixelsPerPoint = 96.0f / 72.0f;
  switch (system_font_id) {
    case CssValueId::kSmallCaption:
    case CssValueId::kMenu:
    case CssValueId::kStatusBar:
      // What Windows has for them as it comes, at any scale.
      return {.family = u"Segoe UI", .size = 12};
    case CssValueId::kWebkitMiniControl:
    case CssValueId::kWebkitSmallControl:
    case CssValueId::kWebkitControl:
      return {.family = u"Arial",
              .size = kDefaultFontSize - 2 * kPixelsPerPoint};
    default:
      return {.family = u"Arial", .size = kDefaultFontSize};
  }
}

}  // namespace mitto
