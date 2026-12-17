// Copyright 2017 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The CSS value of each type that a style's fields have, which
// computed_value_table.h's function goes through by the type of the field.
//
// Upstream: third_party/blink/renderer/core/css/properties/computed_style_utils.cc
// Upstream: third_party/blink/renderer/core/css/properties/longhands/longhands_custom.cc
// Upstream: third_party/blink/renderer/core/css/zoom_adjusted_pixel_value.h

#ifndef MITTO_STYLE_COMPUTED_VALUE_CONVERSION_H_
#define MITTO_STYLE_COMPUTED_VALUE_CONVERSION_H_

#include <concepts>
#include <optional>
#include <string>
#include <type_traits>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/computed_style_base_constants.h"
#include "mitto/css/computed_style_keywords.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/fonts/font_description.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/style_box_types.h"
#include "mitto/style/style_font.h"
#include "mitto/style/style_text_types.h"

namespace mitto {

class ComputedStyle;
class Length;
class LengthBox;
class LengthSize;
class ListStyleTypeData;
class QuotesData;
class StyleAutoColor;
class StyleCaretColor;
class StyleColor;
class StyleScrollbarColor;

namespace computed_value_conversion {

scoped_refptr<const CssValue> KeywordValue(CssValueId keyword);
inline scoped_refptr<const CssValue> AutoValue() {
  return KeywordValue(CssValueId::kAuto);
}
// auto or none.
scoped_refptr<const CssValue> AutoOrNone(bool is_auto,
                                         const ComputedStyle& style);

scoped_refptr<const CssValue> IntegerValue(int value);
scoped_refptr<const CssPrimitiveValue> NumberValue(double value);
// `value` is 100 for 100%.
scoped_refptr<const CssValue> PercentageValue(double value);
scoped_refptr<const CssValue> PercentageValue(FontSelectionValue value,
                                              const ComputedStyle& style);
// In CSS pixels, for `pixels` with the style's zoom.
scoped_refptr<const CssPrimitiveValue> PixelValue(float pixels,
                                                  const ComputedStyle& style);

scoped_refptr<const CssValue> SpaceSeparated(CssValueList::Values values);
scoped_refptr<const CssValue> CommaSeparated(CssValueList::Values values);

template <typename T>
  requires std::is_enum_v<T>
scoped_refptr<const CssValue> ValueOf(T value, const ComputedStyle& style) {
  return KeywordValue(ToKeyword(value));
}

template <typename T>
  requires std::is_arithmetic_v<T> && (!std::same_as<T, bool>)
scoped_refptr<const CssValue> ValueOf(T value, const ComputedStyle& style) {
  return NumberValue(value);
}

// Lengths.
scoped_refptr<const CssValue> ValueOf(const Length& length,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const LengthSize& size,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const LengthBox& box,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const StyleIntrinsicLength& length,
                                      const ComputedStyle& style);

// Colors.
scoped_refptr<const CssValue> ValueOf(const StyleColor& color,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const StyleAutoColor& color,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const StyleCaretColor& color,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const StyleScrollbarColor* color,
                                      const ComputedStyle& style);

// Boxes.
scoped_refptr<const CssValue> ValueOf(const StyleAspectRatio& ratio,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(
    const std::optional<StyleOverflowClipMargin>& margin,
    const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const Superellipse& superellipse,
                                      const ComputedStyle& style);

// Text.
scoped_refptr<const CssValue> ValueOf(ETextTransform transform,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const ListStyleTypeData* data,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const QuotesData* quotes,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const StyleHyphenateLimitChars& limits,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const StyleInitialLetter& initial_letter,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const TabSize& tab_size,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const TextBoxEdge& edge,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const TextDecorationInset& inset,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(TextDecorationLine lines,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(TextDecorationSkipSpaces spaces,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const TextDecorationThickness& thickness,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(TextEmphasisPosition position,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const TextFit& fit,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const TextOverflowData& text_overflow,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(const TextSizeAdjust& adjust,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(TextUnderlinePosition position,
                                      const ComputedStyle& style);
// A string, or auto.
scoped_refptr<const CssValue> ValueOf(const std::optional<std::u16string>& text,
                                      const ComputedStyle& style);

// Fonts.
scoped_refptr<const CssValue> ValueOf(
    const std::vector<fonts::FontFamily>& families,
    const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(FontSelectionValue value,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(StyleFontDescription::Kerning kerning,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(
    const std::optional<StyleFontDescription::SizeAdjust>& size_adjust,
    const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(StyleFontDescription::VariantCaps caps,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(
    const StyleFontDescription::VariantEastAsian& east_asian,
    const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(StyleFontDescription::VariantEmoji emoji,
                                      const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(
    const StyleFontDescription::VariantLigatures& ligatures,
    const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(
    const StyleFontDescription::VariantNumeric& numeric,
    const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(
    StyleFontDescription::VariantPosition position,
    const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(
    const std::vector<StyleFontDescription::Setting<int>>& settings,
    const ComputedStyle& style);
scoped_refptr<const CssValue> ValueOf(
    const std::vector<StyleFontDescription::Setting<float>>& settings,
    const ComputedStyle& style);

}  // namespace computed_value_conversion

}  // namespace mitto

#endif  // MITTO_STYLE_COMPUTED_VALUE_CONVERSION_H_
