// Copyright (C) 2013 Google Inc. All rights reserved.
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the value of a property is in a computed style. Each function takes the
// values that its properties parse to, and no keyword that every property has.
//
// Upstream: third_party/blink/renderer/core/css/resolver/style_builder_converter.h
// Upstream: third_party/blink/renderer/core/css/resolver/style_builder_converter.cc
// Upstream: third_party/blink/renderer/core/css/properties/computed_style_utils.cc

#ifndef MITTO_STYLE_STYLE_BUILDER_CONVERTER_H_
#define MITTO_STYLE_STYLE_BUILDER_CONVERTER_H_

#include <stdint.h>

#include <optional>
#include <string>
#include <type_traits>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/css/computed_style_keywords.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_string_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_clamping.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/style/color_scheme_flags.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/css_length_conversion.h"
#include "mitto/style/font_builder.h"
#include "mitto/style/length.h"
#include "mitto/style/length_types.h"
#include "mitto/style/quotes_data.h"
#include "mitto/style/shadow_list.h"
#include "mitto/style/style_box_types.h"
#include "mitto/style/style_color.h"
#include "mitto/style/style_color_types.h"
#include "mitto/style/style_font.h"
#include "mitto/style/style_resolver_state.h"
#include "mitto/style/style_text_types.h"

namespace mitto {

class CssShadowValue;

}  // namespace mitto

namespace mitto::style_builder_converter {

// Keywords.

template <typename T>
T ConvertKeyword(const CssValue& value) {
  return FromKeyword<T>(To<CssIdentifierValue>(value).value_id());
}

// One keyword or a list of them, each of which is a flag but `kZeroValue`.
template <typename T, CssValueId kZeroValue = CssValueId::kNone>
T ConvertFlags(StyleResolverState& state, const CssValue& value) {
  const auto* const list = DynamicTo<CssValueList>(&value);
  if (!list) {
    return To<CssIdentifierValue>(value).value_id() == kZeroValue
               ? T{}
               : ConvertKeyword<T>(value);
  }
  T flags{};
  for (const scoped_refptr<const CssValue>& item : *list) {
    flags |= ConvertKeyword<T>(*item);
  }
  return flags;
}

// A string, or the keyword `kNoString`, which has no value.
template <CssValueId kNoString>
std::optional<std::u16string> ConvertString(StyleResolverState& state,
                                            const CssValue& value) {
  if (const auto* const string = DynamicTo<CssStringValue>(&value)) {
    return string->Value();
  }
  DCHECK(To<CssIdentifierValue>(value).value_id() == kNoString);
  return std::nullopt;
}

// Numbers.

float ConvertAlpha(StyleResolverState& state, const CssValue& value);
int ConvertInteger(StyleResolverState& state, const CssValue& value);

template <int kNoneValue>
int ConvertIntegerOrNone(StyleResolverState& state, const CssValue& value) {
  return DynamicTo<CssIdentifierValue>(&value) ? kNoneValue
                                               : ConvertInteger(state, value);
}

// Also of a percentage, whose 100% is 1.
template <typename T>
T ConvertNumber(StyleResolverState& state, const CssValue& value) {
  const double number =
      ComputeNumber(To<CssPrimitiveValue>(value), state.LengthConversionData());
  if constexpr (std::is_integral_v<T>) {
    return base::saturated_cast<T>(number);
  } else {
    return ClampToFloat(number);
  }
}

float ConvertZoom(StyleResolverState& state, const CssValue& value);

// Lengths.

template <typename T>
T ConvertComputedLength(StyleResolverState& state, const CssValue& value) {
  return ComputeLength<T>(To<CssPrimitiveValue>(value),
                          state.LengthConversionData());
}

Length ConvertLength(StyleResolverState& state, const CssValue& value);
Length ConvertLengthOrAuto(StyleResolverState& state, const CssValue& value);
TabSize ConvertLengthOrTabSpaces(StyleResolverState& state,
                                 const CssValue& value);
Length ConvertLengthMaxSizing(StyleResolverState& state, const CssValue& value);
Length ConvertLengthSizing(StyleResolverState& state, const CssValue& value);
Length ConvertLineHeight(StyleResolverState& state, const CssValue& value);
// Of one axis of a position: an offset, a side, or an offset from a side.
Length ConvertPositionLength(StyleResolverState& state, const CssValue& value);
// An auto, or a length that says if quirks mode may leave it out.
Length ConvertQuirkyLength(StyleResolverState& state, const CssValue& value);
Length ConvertSpacing(StyleResolverState& state, const CssValue& value);
Length ConvertTextUnderlineOffset(StyleResolverState& state,
                                  const CssValue& value);

// Boxes.

StyleAspectRatio ConvertAspectRatio(StyleResolverState& state,
                                    const CssValue& value);
// Of a border or an outline, in whole device pixels.
// What layout makes of the width of a border or an outline.
int ClampLineWidth(double width);
int ConvertBorderWidth(StyleResolverState& state, const CssValue& value);
LengthBox ConvertClip(StyleResolverState& state, const CssValue& value);
Superellipse ConvertCornerShape(StyleResolverState& state,
                                const CssValue& value);
StyleIntrinsicLength ConvertIntrinsicDimension(StyleResolverState& state,
                                               const CssValue& value);
int ConvertOutlineOffset(StyleResolverState& state, const CssValue& value);
StyleOverflowClipMargin ConvertOverflowClipMargin(StyleResolverState& state,
                                                  const CssValue& value);
LengthSize ConvertRadius(StyleResolverState& state, const CssValue& value);

// Registered custom properties, and the typed values of @function.

// `value` is one that CssSyntaxDefinition::Parse() gave, whose URLs are
// relative to that of `parser_context`, if it is not null.
scoped_refptr<const CssValue> ConvertRegisteredPropertyValue(
    StyleResolverState& state,
    const CssValue& value,
    const CssParserContext* parser_context);

// Colors.

StyleColor ConvertStyleColor(StyleResolverState& state, const CssValue& value);
StyleAutoColor ConvertStyleAutoColor(StyleResolverState& state,
                                     const CssValue& value);
StyleCaretColor ConvertStyleCaretColor(StyleResolverState& state,
                                       const CssValue& value);
// Null for auto.
scoped_refptr<const StyleScrollbarColor> ConvertScrollbarColor(
    StyleResolverState& state,
    const CssValue& value);
ShadowData ConvertShadow(StyleResolverState& state,
                         const CssShadowValue& shadow);
// Null for none.
scoped_refptr<const ShadowList> ConvertShadowList(StyleResolverState& state,
                                                  const CssValue& value);
// The schemes of a color-scheme that is not `normal`.
ColorSchemeFlags ExtractColorSchemes(const CssValueList& schemes,
                                     std::vector<std::u16string>& names);

// Fonts. Each takes a CssPendingSystemFontValue too, which stands for the value
// that the property has in the font that Windows uses for something.

FontBuilder::Family ConvertFontFamily(const CssValue& value);
std::vector<StyleFontDescription::Setting<int>> ConvertFontFeatureSettings(
    StyleResolverState& state,
    const CssValue& value);
// Of a descriptor of @font-face, which has no style around it.
std::vector<StyleFontDescription::Setting<int>> ConvertFontFeatureSettings(
    const CssLengthResolver& resolver,
    const CssValue& value);
StyleFontDescription::Kerning ConvertFontKerning(StyleResolverState& state,
                                                 const CssValue& value);
std::u16string ConvertFontLanguageOverride(StyleResolverState& state,
                                           const CssValue& value);
bool ConvertFontOpticalSizing(StyleResolverState& state, const CssValue& value);
FontBuilder::Size ConvertFontSize(StyleResolverState& state,
                                  const CssValue& value);
std::optional<StyleFontDescription::SizeAdjust> ConvertFontSizeAdjust(
    StyleResolverState& state,
    const CssValue& value);
FontSelectionValue ConvertFontStretch(StyleResolverState& state,
                                      const CssValue& value);
FontSelectionValue ConvertFontStyle(StyleResolverState& state,
                                    const CssValue& value);
StyleFontDescription::StyleSyntax ConvertFontStyleSyntax(const CssValue& value);
// Of font-synthesis-weight and its like.
bool ConvertFontSynthesis(const CssValue& value);
StyleFontDescription::VariantCaps ConvertFontVariantCaps(
    StyleResolverState& state,
    const CssValue& value);
StyleFontDescription::VariantEastAsian ConvertFontVariantEastAsian(
    StyleResolverState& state,
    const CssValue& value);
StyleFontDescription::VariantEmoji ConvertFontVariantEmoji(
    StyleResolverState& state,
    const CssValue& value);
StyleFontDescription::VariantLigatures ConvertFontVariantLigatures(
    StyleResolverState& state,
    const CssValue& value);
StyleFontDescription::VariantNumeric ConvertFontVariantNumeric(
    StyleResolverState& state,
    const CssValue& value);
StyleFontDescription::VariantPosition ConvertFontVariantPosition(
    StyleResolverState& state,
    const CssValue& value);
StyleFontDescription::ComputedValue ConvertFontVariantAlternates(
    StyleResolverState& state,
    const CssValue& value);
StyleFontDescription::ComputedValue ConvertFontPalette(
    StyleResolverState& state,
    const CssValue& value);
std::vector<StyleFontDescription::Setting<float>> ConvertFontVariationSettings(
    StyleResolverState& state,
    const CssValue& value);
// Of a descriptor of @font-face, which has no style around it.
std::vector<StyleFontDescription::Setting<float>> ConvertFontVariationSettings(
    const CssLengthResolver& resolver,
    const CssValue& value);
FontSelectionValue ConvertFontWeight(StyleResolverState& state,
                                     const CssValue& value);

// Text.

// The value of counter-increment, counter-reset or counter-set with its numbers
// computed, or null for none.
scoped_refptr<const CssValue> ConvertCounters(StyleResolverState& state,
                                              const CssValue& value);
StyleHyphenateLimitChars ConvertHyphenateLimitChars(StyleResolverState& state,
                                                    const CssValue& value);
StyleInitialLetter ConvertInitialLetter(StyleResolverState& state,
                                        const CssValue& value);
bool ConvertInternalEmptyLineHeight(StyleResolverState& state,
                                    const CssValue& value);
// Null for auto.
scoped_refptr<const QuotesData> ConvertQuotes(StyleResolverState& state,
                                              const CssValue& value);
RubyPosition ConvertRubyPosition(StyleResolverState& state,
                                 const CssValue& value);
TextBoxEdge ConvertTextBoxEdge(StyleResolverState& state,
                               const CssValue& value);
TextDecorationInset ConvertTextDecorationInset(StyleResolverState& state,
                                               const CssValue& value);
TextDecorationThickness ConvertTextDecorationThickness(
    StyleResolverState& state,
    const CssValue& value);
TextFit ConvertTextFit(StyleResolverState& state, const CssValue& value);
TextOverflowData ConvertTextOverflow(StyleResolverState& state,
                                     const CssValue& value);
TextSizeAdjust ConvertTextSizeAdjust(StyleResolverState& state,
                                     const CssValue& value);
float ConvertTextStrokeWidth(StyleResolverState& state, const CssValue& value);
TextEmphasisPosition ConvertTextTextEmphasisPosition(StyleResolverState& state,
                                                     const CssValue& value);
TextUnderlinePosition ConvertTextUnderlinePosition(StyleResolverState& state,
                                                   const CssValue& value);

}  // namespace mitto::style_builder_converter

#endif  // MITTO_STYLE_STYLE_BUILDER_CONVERTER_H_
