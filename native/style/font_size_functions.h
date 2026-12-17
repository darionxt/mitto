// Font sizes by keyword, and what font-size-adjust makes of a size.
//
// Upstream: third_party/blink/renderer/core/css/font_size_functions.h
// Upstream: third_party/blink/renderer/core/css/font_size_functions.cc

#ifndef MITTO_STYLE_FONT_SIZE_FUNCTIONS_H_
#define MITTO_STYLE_FONT_SIZE_FUNCTIONS_H_

#include <stdint.h>

#include <optional>

#include "mitto/css/css_value_id.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/style/style_font.h"

namespace mitto {

// What Chrome's settings have for `medium`, and for it in `monospace`.
inline constexpr int kDefaultFontSize = 16;
inline constexpr int kDefaultFixedFontSize = 13;
// font-size: medium, which is the initial value.
inline constexpr uint8_t kInitialFontSizeKeyword = 4;

// The number of a size's keyword, from 1 for xx-small to 8 for xxx-large, or
// nullopt for one that is none.
std::optional<uint8_t> FontSizeKeyword(CssValueId id);
// The size of a keyword in CSS pixels.
float FontSizeForKeyword(uint8_t keyword, bool is_monospace, bool quirks_mode);

// The size that a font has at `specified_size`, which a user can read unless
// the size is absolute.
float ComputedFontSize(float specified_size, float zoom, bool is_absolute_size);

// How large `metric` is for each pixel of the font's size, or nullopt if the
// font has none of it.
std::optional<float> FontAspectValue(
    const fonts::SimpleFontData& font,
    StyleFontDescription::SizeAdjust::Metric metric);

}  // namespace mitto

#endif  // MITTO_STYLE_FONT_SIZE_FUNCTIONS_H_
