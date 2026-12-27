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

#include "mitto/style/style_builder_converter.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <ranges>
#include <string_view>
#include <utility>

#include "base/check_op.h"
#include "base/notreached.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/css/css_box_values.h"
#include "mitto/css/css_color_values.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_font_family_value.h"
#include "mitto/css/css_font_values.h"
#include "mitto/css/css_quad_value.h"
#include "mitto/css/css_text_values.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/generic_font_family_settings.h"
#include "mitto/fonts/open_type_math.h"
#include "mitto/style/calculation_value.h"
#include "mitto/style/color_resolution.h"
#include "mitto/style/font_size_functions.h"
#include "mitto/style/length_functions.h"
#include "mitto/style/registered_value.h"
#include "mitto/style/system_fonts.h"

namespace mitto::style_builder_converter {

namespace {

// The widest line that layout has: LayoutUnit::Max().
constexpr int kMaxLineWidth = std::numeric_limits<int>::max() / 64;

// kInvalid for a value that is no keyword.
CssValueId KeywordOf(const CssValue& value) {
  const auto* const keyword = DynamicTo<CssIdentifierValue>(&value);
  return keyword ? keyword->value_id() : CssValueId::kInvalid;
}

bool IsSystemFont(const CssValue& value) {
  return DynamicTo<CssPendingSystemFontValue>(&value);
}

scoped_refptr<const CssNumericLiteralValue> PercentageOf(double percentage) {
  return CssNumericLiteralValue::Create(percentage, CssUnit::kPercentage);
}

// ConvertFontPalette() and then ConvertFontPaletteToCSSValue() of
// ComputedStyleUtils.
scoped_refptr<const CssValue> ComputedPalette(
    const CssToLengthConversionData& resolver,
    const CssValue& value) {
  const auto* const mix = DynamicTo<CssPaletteMixValue>(&value);
  if (!mix) {
    return base::WrapRefCounted(&value);
  }
  scoped_refptr<const CssValue> start =
      ComputedPalette(resolver, *mix->First().palette);
  scoped_refptr<const CssValue> end =
      ComputedPalette(resolver, *mix->Second().palette);
  double start_percentage = 50;
  double end_percentage = 50;
  bool is_whole = true;
  const CssPrimitiveValue* const first = mix->First().percentage.get();
  const CssPrimitiveValue* const second = mix->Second().percentage.get();
  if (first && second) {
    start_percentage = ComputePercentage(*first, resolver);
    end_percentage = ComputePercentage(*second, resolver);
    is_whole = start_percentage + end_percentage >= 100;
  } else if (first) {
    start_percentage = ComputePercentage(*first, resolver);
    end_percentage = 100 - start_percentage;
  } else if (second) {
    end_percentage = ComputePercentage(*second, resolver);
    start_percentage = 100 - end_percentage;
  }
  if (is_whole && *start == *end) {
    return start;
  }
  return base::MakeRefCounted<CssPaletteMixValue>(
      CssPaletteMixValue::Part{std::move(start),
                               PercentageOf(start_percentage)},
      CssPaletteMixValue::Part{std::move(end), PercentageOf(end_percentage)},
      mix->ColorInterpolationSpace(), mix->HueInterpolationMethod());
}

// The width of `thin`, `medium` or `thick` in CSS pixels.
int LineWidthOf(CssValueId keyword) {
  switch (keyword) {
    case CssValueId::kThin:
      return 1;
    case CssValueId::kMedium:
      return 3;
    case CssValueId::kThick:
      return 5;
    default:
      NOTREACHED();
  }
}

std::optional<Length> ConvertLengthOrNone(StyleResolverState& state,
                                          const CssValue& value) {
  if (KeywordOf(value) == CssValueId::kNone) {
    return std::nullopt;
  }
  return ConvertLength(state, value);
}

// https://w3c.github.io/mathml-core/#the-math-script-level-property
float MathScriptScaleFactor(const StyleResolverState& state) {
  int from = state.parent_style().MathDepth();
  int to = state.builder().MathDepth();
  if (from == to) {
    return 1;
  }
  const bool is_larger = to < from;
  if (is_larger) {
    std::swap(from, to);
  }

  constexpr float kDefaultScaleDown = 0.71f;
  int exponent = to - from;
  float scale_factor = 1;
  if (const std::optional<fonts::MathScriptScale> scale =
          fonts::GetMathScriptScale(state.parent_style()
                                        .GetFont()
                                        ->GetFont()
                                        .PrimaryFont()
                                        .platform_data()
                                        .face())) {
    // A font may leave either out.
    const float script = scale->script ? scale->script : kDefaultScaleDown;
    const float script_script = scale->script_script
                                    ? scale->script_script
                                    : kDefaultScaleDown * kDefaultScaleDown;
    if (from <= 0 && to >= 2) {
      scale_factor *= script_script;
      exponent -= 2;
    } else if (from == 1) {
      scale_factor *= script_script / script;
      --exponent;
    } else if (to == 1) {
      scale_factor *= script;
      --exponent;
    }
  }
  // Blink multiplies in double and keeps a float.
  scale_factor = static_cast<float>(
      scale_factor *
      std::pow(static_cast<double>(kDefaultScaleDown), exponent));
  return is_larger ? 1 / scale_factor : scale_factor;
}

// Whether a font's size in the unit is a multiple of the parent's.
bool IsRelativeToParentFont(const CssPrimitiveValue& value) {
  const auto* const literal = DynamicTo<CssNumericLiteralValue>(&value);
  if (!literal) {
    return false;
  }
  switch (literal->unit()) {
    case CssUnit::kQuirkyEms:
    case CssUnit::kEms:
    case CssUnit::kExs:
    case CssUnit::kChs:
    case CssUnit::kIcs:
    case CssUnit::kLhs:
    case CssUnit::kCaps:
    case CssUnit::kRcaps:
    case CssUnit::kRexs:
    case CssUnit::kRchs:
    case CssUnit::kRics:
    case CssUnit::kRlhs:
      return true;
    default:
      return false;
  }
}

// font-family's keywords, whose family the fonts look for. Nothing for one that
// names no family.
struct GenericFamilyName {
  std::u16string name;
  StyleFontDescription::GenericFamily generic_family =
      StyleFontDescription::GenericFamily::kNone;
};

std::optional<GenericFamilyName> GenericFamilyOf(CssValueId keyword) {
  using GenericFamily = StyleFontDescription::GenericFamily;
  switch (keyword) {
    case CssValueId::kWebkitBody:
      return GenericFamilyName{
          .name = base::UTF8ToUTF16(fonts::StandardFontFamilyName()),
          .generic_family = GenericFamily::kStandard};
    case CssValueId::kSerif:
      return GenericFamilyName{u"serif", GenericFamily::kSerif};
    case CssValueId::kSansSerif:
      return GenericFamilyName{u"sans-serif", GenericFamily::kSansSerif};
    case CssValueId::kCursive:
      return GenericFamilyName{u"cursive", GenericFamily::kCursive};
    case CssValueId::kFantasy:
      return GenericFamilyName{u"fantasy", GenericFamily::kFantasy};
    case CssValueId::kMonospace:
      return GenericFamilyName{u"monospace", GenericFamily::kMonospace};
    case CssValueId::kSystemUi:
      return GenericFamilyName{.name = u"system-ui"};
    case CssValueId::kMath:
      return GenericFamilyName{.name = u"math"};
    default:
      return std::nullopt;
  }
}

// By tag, where the last of a list counts.
template <typename T>
std::vector<StyleFontDescription::Setting<T>> SettingsOf(
    const std::map<std::string, T>& values) {
  std::vector<StyleFontDescription::Setting<T>> settings;
  settings.reserve(values.size());
  for (const auto& [tag, value] : values) {
    settings.push_back({.tag = tag, .value = value});
  }
  return settings;
}

ColorContext ColorContextOf(StyleResolverState& state) {
  return {.length_resolver = state.LengthConversionData(),
          .text_link_colors = state.text_link_colors(),
          .is_dark = state.builder().DarkColorScheme(),
          .system_theme = state.system_theme()};
}

}  // namespace

// Numbers.

float ConvertAlpha(StyleResolverState& state, const CssValue& value) {
  return std::clamp(ConvertNumber<float>(state, value), 0.0f, 1.0f);
}

int ConvertInteger(StyleResolverState& state, const CssValue& value) {
  return ComputeInteger(To<CssPrimitiveValue>(value),
                        state.LengthConversionData());
}

float ConvertZoom(StyleResolverState& state, const CssValue& value) {
  const auto* const number = DynamicTo<CssPrimitiveValue>(&value);
  if (!number) {
    DCHECK(KeywordOf(value) == CssValueId::kNormal);
    return 1;
  }
  const float zoom = number->IsPercentage()
                         ? static_cast<float>(ComputePercentage(
                               *number, state.LengthConversionData())) /
                               100.0f
                         : static_cast<float>(ComputeNumber(
                               *number, state.LengthConversionData()));
  return zoom ? zoom : 1;
}

// Lengths.

Length ConvertLength(StyleResolverState& state, const CssValue& value) {
  return ConvertToLength(To<CssPrimitiveValue>(value),
                         state.LengthConversionData());
}

Length ConvertLengthOrAuto(StyleResolverState& state, const CssValue& value) {
  return KeywordOf(value) == CssValueId::kAuto ? Length::Auto()
                                               : ConvertLength(state, value);
}

TabSize ConvertLengthOrTabSpaces(StyleResolverState& state,
                                 const CssValue& value) {
  const auto& size = To<CssPrimitiveValue>(value);
  if (size.IsNumber()) {
    return TabSize(ConvertNumber<float>(state, value),
                   TabSizeValueType::kSpace);
  }
  return TabSize(ConvertComputedLength<float>(state, value),
                 TabSizeValueType::kLength);
}

Length ConvertLengthMaxSizing(StyleResolverState& state,
                              const CssValue& value) {
  return KeywordOf(value) == CssValueId::kNone
             ? Length::None()
             : ConvertLengthSizing(state, value);
}

Length ConvertLengthSizing(StyleResolverState& state, const CssValue& value) {
  switch (KeywordOf(value)) {
    case CssValueId::kInvalid:
      return ConvertLength(state, value);
    case CssValueId::kMinContent:
    case CssValueId::kWebkitMinContent:
      return Length::MinContent();
    case CssValueId::kMaxContent:
    case CssValueId::kWebkitMaxContent:
      return Length::MaxContent();
    case CssValueId::kStretch:
    case CssValueId::kWebkitFillAvailable:
      return Length::Stretch();
    case CssValueId::kFitContent:
    case CssValueId::kWebkitFitContent:
      return Length::FitContent();
    case CssValueId::kContent:
      return Length::Content();
    case CssValueId::kAuto:
      return Length::Auto();
    default:
      NOTREACHED();
  }
}

Length ConvertLineHeight(StyleResolverState& state, const CssValue& value) {
  const auto* const height = DynamicTo<CssPrimitiveValue>(&value);
  if (!height) {
    DCHECK(KeywordOf(value) == CssValueId::kNormal || IsSystemFont(value));
    return ComputedStyle::Initial().LineHeight();
  }
  // text-size-adjust, which would be in the zoom, is for phones.
  const CssToLengthConversionData conversion =
      state.LengthConversionData().CopyWithAdjustedZoom(
          state.builder().EffectiveZoom());
  if (height->IsLength()) {
    return ComputeLength<Length>(*height, conversion);
  }
  if (height->IsNumber()) {
    return Length::Percent(
        ClampToFloat(ComputeNumber(*height, conversion) * 100));
  }
  const float font_size = state.builder().GetFontDescription().computed_size;
  if (height->IsPercentage()) {
    // Blink cuts off what the percentage has after the point.
    return Length::Fixed(
        font_size *
        base::saturated_cast<int>(ComputePercentage(*height, conversion)) /
        100.0);
  }
  const Length calculated(
      ConvertToCalculationValue(To<CssMathFunctionValue>(value), conversion));
  return Length::Fixed(TruncateToLayoutUnit(
      FloatValueForLength(calculated, TruncateToLayoutUnit(font_size))));
}

Length ConvertPositionLength(StyleResolverState& state, const CssValue& value) {
  if (const auto* const pair = DynamicTo<CssValuePair>(&value)) {
    const Length offset = ConvertLength(state, pair->Second());
    const CssValueId side = KeywordOf(pair->First());
    return side == CssValueId::kLeft || side == CssValueId::kTop
               ? offset
               : offset.SubtractFromOneHundredPercent();
  }
  switch (KeywordOf(value)) {
    case CssValueId::kInvalid:
      return ConvertLength(state, value);
    case CssValueId::kLeft:
    case CssValueId::kTop:
      return Length::Percent(0);
    case CssValueId::kCenter:
      return Length::Percent(50);
    case CssValueId::kRight:
    case CssValueId::kBottom:
      return Length::Percent(100);
    default:
      NOTREACHED();
  }
}

Length ConvertQuirkyLength(StyleResolverState& state, const CssValue& value) {
  Length length = ConvertLengthOrAuto(state, value);
  const auto* const literal = DynamicTo<CssNumericLiteralValue>(&value);
  length.SetQuirk(literal && literal->unit() == CssUnit::kQuirkyEms);
  return length;
}

Length ConvertSpacing(StyleResolverState& state, const CssValue& value) {
  return KeywordOf(value) == CssValueId::kNormal ? Length::Fixed()
                                                 : ConvertLength(state, value);
}

Length ConvertTextUnderlineOffset(StyleResolverState& state,
                                  const CssValue& value) {
  return ConvertLengthOrAuto(state, value);
}

// Boxes.

StyleAspectRatio ConvertAspectRatio(StyleResolverState& state,
                                    const CssValue& value) {
  if (KeywordOf(value) == CssValueId::kAuto) {
    return StyleAspectRatio(EAspectRatioType::kAuto, gfx::SizeF());
  }
  const auto& list = To<CssValueList>(value);
  const CssRatioValue* ratio = nullptr;
  bool has_auto = false;
  for (const scoped_refptr<const CssValue>& item : list) {
    if (const auto* const item_ratio = DynamicTo<CssRatioValue>(item.get())) {
      ratio = item_ratio;
    } else {
      DCHECK(KeywordOf(*item) == CssValueId::kAuto);
      has_auto = true;
    }
  }
  CHECK(ratio);
  const CssToLengthConversionData& conversion = state.LengthConversionData();
  return StyleAspectRatio(
      has_auto ? EAspectRatioType::kAutoAndRatio : EAspectRatioType::kRatio,
      gfx::SizeF(
          static_cast<float>(ComputeNumber(ratio->First(), conversion)),
          static_cast<float>(ComputeNumber(ratio->Second(), conversion))));
}

int ClampLineWidth(double width) {
  // A line that is there has at least a pixel of the device.
  if (width > 0 && width < 1) {
    return 1;
  }
  return std::clamp(base::saturated_cast<int>(std::floor(width)), 0,
                    kMaxLineWidth);
}

int ConvertBorderWidth(StyleResolverState& state, const CssValue& value) {
  const CssValueId keyword = KeywordOf(value);
  const double width = keyword == CssValueId::kInvalid
                           ? ConvertComputedLength<float>(state, value)
                           : state.LengthConversionData().ComputedPixels(
                                 LineWidthOf(keyword), CssUnit::kPixels);
  return ClampLineWidth(width);
}

LengthBox ConvertClip(StyleResolverState& state, const CssValue& value) {
  const auto& rect = To<CssQuadValue>(value);
  return LengthBox(ConvertLengthOrAuto(state, rect.Top()),
                   ConvertLengthOrAuto(state, rect.Right()),
                   ConvertLengthOrAuto(state, rect.Bottom()),
                   ConvertLengthOrAuto(state, rect.Left()));
}

Superellipse ConvertCornerShape(StyleResolverState& state,
                                const CssValue& value) {
  switch (KeywordOf(value)) {
    case CssValueId::kInvalid:
      break;
    case CssValueId::kBevel:
      return Superellipse::Bevel();
    case CssValueId::kNotch:
      return Superellipse::Notch();
    case CssValueId::kRound:
      return Superellipse::Round();
    case CssValueId::kSquircle:
      return Superellipse::Squircle();
    case CssValueId::kScoop:
      return Superellipse::Scoop();
    case CssValueId::kSquare:
      return Superellipse::Square();
    default:
      NOTREACHED();
  }
  const CssPrimitiveValue& parameter = To<CssSuperellipseValue>(value).Param();
  // An infinite one is not clamped, as a notch and a square have one.
  return Superellipse(parameter.GetValueIfKnown().value_or(
      ComputeNumber(parameter, state.LengthConversionData())));
}

StyleIntrinsicLength ConvertIntrinsicDimension(StyleResolverState& state,
                                               const CssValue& value) {
  if (const auto* const list = DynamicTo<CssValueList>(&value)) {
    DCHECK_EQ(list->size(), 2u);
    DCHECK(KeywordOf(list->First()) == CssValueId::kAuto);
    return StyleIntrinsicLength(/*has_auto=*/true,
                                ConvertLengthOrNone(state, list->Last()));
  }
  return StyleIntrinsicLength(/*has_auto=*/false,
                              ConvertLengthOrNone(state, value));
}

int ConvertOutlineOffset(StyleResolverState& state, const CssValue& value) {
  const double offset = ConvertComputedLength<double>(state, value);
  const double distance = std::abs(offset);
  const int rounded =
      distance > 0 && distance < 1
          ? 1
          : std::min(base::saturated_cast<int>(std::floor(distance)),
                     kMaxLineWidth);
  return offset < 0 ? -rounded : rounded;
}

StyleOverflowClipMargin ConvertOverflowClipMargin(StyleResolverState& state,
                                                  const CssValue& value) {
  using ReferenceBox = StyleOverflowClipMargin::ReferenceBox;
  ReferenceBox reference_box = ReferenceBox::kPaddingBox;
  float margin = 0;
  for (const scoped_refptr<const CssValue>& item : To<CssValueList>(value)) {
    switch (KeywordOf(*item)) {
      case CssValueId::kInvalid:
        margin =
            TruncateToLayoutUnit(ConvertComputedLength<float>(state, *item));
        break;
      case CssValueId::kBorderBox:
        reference_box = ReferenceBox::kBorderBox;
        break;
      case CssValueId::kContentBox:
        reference_box = ReferenceBox::kContentBox;
        break;
      case CssValueId::kPaddingBox:
        reference_box = ReferenceBox::kPaddingBox;
        break;
      default:
        NOTREACHED();
    }
  }
  return StyleOverflowClipMargin(reference_box, margin);
}

LengthSize ConvertRadius(StyleResolverState& state, const CssValue& value) {
  const auto& pair = To<CssValuePair>(value);
  return LengthSize(ConvertLength(state, pair.First()),
                    ConvertLength(state, pair.Second()));
}

// Registered custom properties, and the typed values of @function.

scoped_refptr<const CssValue> ConvertRegisteredPropertyValue(
    StyleResolverState& state,
    const CssValue& value,
    const CssParserContext* parser_context) {
  // It is parsed from the tokens of a declaration, and so of no sheet's tree.
  state.SetValueTree(nullptr);
  return ComputeRegisteredValue(value, ColorContextOf(state), parser_context);
}

// Colors.

StyleColor ConvertStyleColor(StyleResolverState& state, const CssValue& value) {
  return ResolveColorValue(value, ColorContextOf(state));
}

StyleAutoColor ConvertStyleAutoColor(StyleResolverState& state,
                                     const CssValue& value) {
  return KeywordOf(value) == CssValueId::kAuto
             ? StyleAutoColor::AutoColor()
             : StyleAutoColor(ConvertStyleColor(state, value));
}

StyleCaretColor ConvertStyleCaretColor(StyleResolverState& state,
                                       const CssValue& value) {
  if (const auto* const list = DynamicTo<CssValueList>(&value)) {
    DCHECK_EQ(list->size(), 2u);
    return StyleCaretColor(ConvertStyleAutoColor(state, list->First()),
                           ConvertStyleAutoColor(state, list->Last()));
  }
  return StyleCaretColor(ConvertStyleAutoColor(state, value),
                         StyleAutoColor::AutoColor());
}

scoped_refptr<const StyleScrollbarColor> ConvertScrollbarColor(
    StyleResolverState& state,
    const CssValue& value) {
  if (KeywordOf(value) == CssValueId::kAuto) {
    return nullptr;
  }
  const auto& list = To<CssValueList>(value);
  return base::MakeRefCounted<StyleScrollbarColor>(
      ConvertStyleColor(state, list.First()),
      ConvertStyleColor(state, list.Last()));
}

ShadowData ConvertShadow(StyleResolverState& state,
                         const CssShadowValue& shadow) {
  const CssToLengthConversionData& conversion = state.LengthConversionData();
  ShadowData result;
  result.offset = {ComputeLength<float>(shadow.X(), conversion),
                   ComputeLength<float>(shadow.Y(), conversion)};
  if (shadow.Blur()) {
    result.blur = ComputeLength<float>(*shadow.Blur(), conversion);
  }
  if (shadow.Spread()) {
    result.spread = ComputeLength<float>(*shadow.Spread(), conversion);
  }
  if (shadow.Style() && shadow.Style()->value_id() == CssValueId::kInset) {
    result.style = ShadowStyle::kInset;
  }
  if (shadow.ShadowColor()) {
    result.color = ConvertStyleColor(state, *shadow.ShadowColor());
  }
  return result;
}

scoped_refptr<const ShadowList> ConvertShadowList(StyleResolverState& state,
                                                  const CssValue& value) {
  if (KeywordOf(value) == CssValueId::kNone) {
    return nullptr;
  }
  const auto& list = To<CssValueList>(value);
  std::vector<ShadowData> shadows;
  shadows.reserve(list.size());
  for (const scoped_refptr<const CssValue>& item : list) {
    shadows.push_back(ConvertShadow(state, To<CssShadowValue>(*item)));
  }
  return base::MakeRefCounted<ShadowList>(std::move(shadows));
}

ColorSchemeFlags ExtractColorSchemes(const CssValueList& schemes,
                                     std::vector<std::u16string>& names) {
  ColorSchemeFlags flags = ColorSchemeFlags::kNormal;
  for (const scoped_refptr<const CssValue>& item : schemes) {
    if (const auto* const name = DynamicTo<CssCustomIdentValue>(item.get())) {
      names.push_back(name->Value());
      continue;
    }
    names.push_back(item->CssText());
    switch (KeywordOf(*item)) {
      case CssValueId::kDark:
        flags |= ColorSchemeFlags::kDark;
        break;
      case CssValueId::kLight:
        flags |= ColorSchemeFlags::kLight;
        break;
      case CssValueId::kOnly:
        flags |= ColorSchemeFlags::kOnly;
        break;
      default:
        break;
    }
  }
  return flags;
}

// Fonts.

FontBuilder::Family ConvertFontFamily(const CssValue& value) {
  FontBuilder::Family result;
  if (const auto* const system_font =
          DynamicTo<CssPendingSystemFontValue>(&value)) {
    result.families.push_back(
        {.name = std::u16string(
             GetSystemFont(system_font->SystemFontId()).family)});
    return result;
  }
  for (const scoped_refptr<const CssValue>& item : To<CssValueList>(value)) {
    if (const auto* const name = DynamicTo<CssFontFamilyValue>(item.get())) {
      result.families.push_back({.name = name->Value()});
      continue;
    }
    std::optional<GenericFamilyName> generic =
        GenericFamilyOf(To<CssIdentifierValue>(*item).value_id());
    if (!generic) {
      continue;
    }
    // Of more than one, the last counts.
    if (generic->generic_family != StyleFontDescription::GenericFamily::kNone) {
      result.generic_family = generic->generic_family;
    }
    result.families.push_back(
        {.name = std::move(generic->name), .is_generic = true});
  }
  return result;
}

std::vector<StyleFontDescription::Setting<int>> ConvertFontFeatureSettings(
    const CssLengthResolver& resolver,
    const CssValue& value) {
  std::map<std::string, int> features;
  if (const auto* const list = DynamicTo<CssValueList>(&value)) {
    for (const scoped_refptr<const CssValue>& item : *list) {
      const auto& feature = To<CssFontFeatureValue>(*item);
      features[base::UTF16ToUTF8(feature.Tag())] =
          ComputeInteger(feature.Value(), resolver);
    }
  }
  return SettingsOf(features);
}

std::vector<StyleFontDescription::Setting<int>> ConvertFontFeatureSettings(
    StyleResolverState& state,
    const CssValue& value) {
  return ConvertFontFeatureSettings(state.LengthConversionData(), value);
}

StyleFontDescription::Kerning ConvertFontKerning(StyleResolverState& state,
                                                 const CssValue& value) {
  using Kerning = StyleFontDescription::Kerning;
  switch (KeywordOf(value)) {
    // A system font.
    case CssValueId::kInvalid:
    case CssValueId::kAuto:
      return Kerning::kAuto;
    case CssValueId::kNormal:
      return Kerning::kNormal;
    case CssValueId::kNone:
      return Kerning::kNone;
    default:
      NOTREACHED();
  }
}

std::u16string ConvertFontLanguageOverride(StyleResolverState& state,
                                           const CssValue& value) {
  const auto* const language = DynamicTo<CssStringValue>(&value);
  return language ? language->Value() : std::u16string();
}

bool ConvertFontOpticalSizing(StyleResolverState& state,
                              const CssValue& value) {
  return KeywordOf(value) != CssValueId::kNone;
}

FontBuilder::Size ConvertFontSize(StyleResolverState& state,
                                  const CssValue& value) {
  const StyleFontDescription& parent =
      state.parent_style().GetFontDescription();
  const float parent_size = parent.specified_size;
  if (const CssValueId id = KeywordOf(value); id != CssValueId::kInvalid) {
    if (const std::optional<uint8_t> keyword = FontSizeKeyword(id)) {
      return {.keyword = *keyword};
    }
    // The ratio of neighboring keywords.
    constexpr float kRatio = 1.2f;
    float size = parent_size;
    switch (id) {
      case CssValueId::kSmaller:
        size /= kRatio;
        break;
      case CssValueId::kLarger:
        size *= kRatio;
        break;
      case CssValueId::kMath:
        size *= MathScriptScaleFactor(state);
        state.builder().SetHasGlyphRelativeUnits();
        break;
      default:
        NOTREACHED();
    }
    return {.value = size, .is_absolute = parent.is_absolute_size};
  }
  if (const auto* const system_font =
          DynamicTo<CssPendingSystemFontValue>(&value)) {
    return {.value = GetSystemFont(system_font->SystemFontId()).size,
            .is_absolute = true};
  }
  const auto& size = To<CssPrimitiveValue>(value);
  const CssToLengthConversionData conversion = state.FontSizeConversionData();
  if (size.IsPercentage()) {
    return {.value = static_cast<float>(ComputePercentage(size, conversion) *
                                        parent_size / 100.0),
            .is_absolute = parent.is_absolute_size};
  }
  return {
      .value = size.IsLength()
                   ? ComputeLength<float>(size, conversion)
                   : ConvertToCalculationValue(To<CssMathFunctionValue>(value),
                                               conversion)
                         ->Evaluate(parent_size),
      .is_absolute = parent.is_absolute_size || !IsRelativeToParentFont(size)};
}

std::optional<StyleFontDescription::SizeAdjust> ConvertFontSizeAdjust(
    StyleResolverState& state,
    const CssValue& value) {
  using SizeAdjust = StyleFontDescription::SizeAdjust;
  if (KeywordOf(value) == CssValueId::kNone || IsSystemFont(value)) {
    return std::nullopt;
  }
  SizeAdjust adjust;
  const CssValue* number = &value;
  if (const auto* const pair = DynamicTo<CssValuePair>(&value)) {
    switch (KeywordOf(pair->First())) {
      case CssValueId::kExHeight:
        adjust.metric = SizeAdjust::Metric::kExHeight;
        break;
      case CssValueId::kCapHeight:
        adjust.metric = SizeAdjust::Metric::kCapHeight;
        break;
      case CssValueId::kChWidth:
        adjust.metric = SizeAdjust::Metric::kChWidth;
        break;
      case CssValueId::kIcWidth:
        adjust.metric = SizeAdjust::Metric::kIcWidth;
        break;
      case CssValueId::kIcHeight:
        adjust.metric = SizeAdjust::Metric::kIcHeight;
        break;
      default:
        NOTREACHED();
    }
    number = &pair->Second();
  }
  if (KeywordOf(*number) != CssValueId::kFromFont) {
    adjust.value = ConvertNumber<float>(state, *number);
  }
  return adjust;
}

FontSelectionValue ConvertFontStretch(StyleResolverState& state,
                                      const CssValue& value) {
  if (const auto* const percentage = DynamicTo<CssPrimitiveValue>(&value)) {
    return FontSelectionValue(
        ComputePercentage(*percentage, state.LengthConversionData()));
  }
  switch (KeywordOf(value)) {
    case CssValueId::kUltraCondensed:
      return FontSelectionValue(50);
    case CssValueId::kExtraCondensed:
      return FontSelectionValue(62.5);
    case CssValueId::kCondensed:
      return FontSelectionValue(75);
    case CssValueId::kSemiCondensed:
      return FontSelectionValue(87.5);
    // A system font.
    case CssValueId::kInvalid:
    case CssValueId::kNormal:
      return FontSelectionValue(fonts::kNormalWidthValue);
    case CssValueId::kSemiExpanded:
      return FontSelectionValue(112.5);
    case CssValueId::kExpanded:
      return FontSelectionValue(125);
    case CssValueId::kExtraExpanded:
      return FontSelectionValue(150);
    case CssValueId::kUltraExpanded:
      return FontSelectionValue(200);
    default:
      NOTREACHED();
  }
}

FontSelectionValue ConvertFontStyle(StyleResolverState& state,
                                    const CssValue& value) {
  if (const auto* const range = DynamicTo<CssFontStyleRangeValue>(&value)) {
    if (range->ObliqueValues().empty()) {
      return ConvertFontStyle(state, range->FontStyleValue());
    }
    // An angle of 0 is the normal slope's.
    return FontSelectionValue(
        ComputeDegrees(To<CssPrimitiveValue>(range->ObliqueValues().First()),
                       state.LengthConversionData()));
  }
  const CssValueId keyword = KeywordOf(value);
  return FontSelectionValue(keyword == CssValueId::kItalic ||
                                    keyword == CssValueId::kOblique
                                ? fonts::kItalicSlopeValue
                                : fonts::kNormalSlopeValue);
}

StyleFontDescription::StyleSyntax ConvertFontStyleSyntax(
    const CssValue& value) {
  using StyleSyntax = StyleFontDescription::StyleSyntax;
  if (KeywordOf(value) == CssValueId::kItalic) {
    return StyleSyntax::kItalicKeyword;
  }
  const auto* const range = DynamicTo<CssFontStyleRangeValue>(&value);
  return range && !range->ObliqueValues().empty() ? StyleSyntax::kExplicitAngle
                                                  : StyleSyntax::kImplicitAngle;
}

bool ConvertFontSynthesis(const CssValue& value) {
  return KeywordOf(value) != CssValueId::kNone;
}

StyleFontDescription::VariantCaps ConvertFontVariantCaps(
    StyleResolverState& state,
    const CssValue& value) {
  using VariantCaps = StyleFontDescription::VariantCaps;
  switch (KeywordOf(value)) {
    case CssValueId::kSmallCaps:
      return VariantCaps::kSmallCaps;
    case CssValueId::kAllSmallCaps:
      return VariantCaps::kAllSmallCaps;
    case CssValueId::kPetiteCaps:
      return VariantCaps::kPetiteCaps;
    case CssValueId::kAllPetiteCaps:
      return VariantCaps::kAllPetiteCaps;
    case CssValueId::kUnicase:
      return VariantCaps::kUnicase;
    case CssValueId::kTitlingCaps:
      return VariantCaps::kTitlingCaps;
    default:
      return VariantCaps::kNormal;
  }
}

StyleFontDescription::VariantEastAsian ConvertFontVariantEastAsian(
    StyleResolverState& state,
    const CssValue& value) {
  using VariantEastAsian = StyleFontDescription::VariantEastAsian;
  VariantEastAsian variant;
  const auto* const list = DynamicTo<CssValueList>(&value);
  if (!list) {
    return variant;
  }
  for (const scoped_refptr<const CssValue>& item : *list) {
    switch (KeywordOf(*item)) {
      case CssValueId::kJis78:
        variant.form = VariantEastAsian::Form::kJis78;
        break;
      case CssValueId::kJis83:
        variant.form = VariantEastAsian::Form::kJis83;
        break;
      case CssValueId::kJis90:
        variant.form = VariantEastAsian::Form::kJis90;
        break;
      case CssValueId::kJis04:
        variant.form = VariantEastAsian::Form::kJis04;
        break;
      case CssValueId::kSimplified:
        variant.form = VariantEastAsian::Form::kSimplified;
        break;
      case CssValueId::kTraditional:
        variant.form = VariantEastAsian::Form::kTraditional;
        break;
      case CssValueId::kFullWidth:
        variant.width = VariantEastAsian::Width::kFull;
        break;
      case CssValueId::kProportionalWidth:
        variant.width = VariantEastAsian::Width::kProportional;
        break;
      case CssValueId::kRuby:
        variant.ruby = true;
        break;
      default:
        NOTREACHED();
    }
  }
  return variant;
}

StyleFontDescription::VariantEmoji ConvertFontVariantEmoji(
    StyleResolverState& state,
    const CssValue& value) {
  using VariantEmoji = StyleFontDescription::VariantEmoji;
  switch (KeywordOf(value)) {
    // A system font.
    case CssValueId::kInvalid:
    case CssValueId::kNormal:
      return VariantEmoji::kNormal;
    case CssValueId::kText:
      return VariantEmoji::kText;
    case CssValueId::kEmoji:
      return VariantEmoji::kEmoji;
    case CssValueId::kUnicode:
      return VariantEmoji::kUnicode;
    default:
      NOTREACHED();
  }
}

StyleFontDescription::VariantLigatures ConvertFontVariantLigatures(
    StyleResolverState& state,
    const CssValue& value) {
  using State = StyleFontDescription::LigaturesState;
  if (KeywordOf(value) == CssValueId::kNone) {
    return {.common = State::kDisabled,
            .discretionary = State::kDisabled,
            .historical = State::kDisabled,
            .contextual = State::kDisabled};
  }
  StyleFontDescription::VariantLigatures ligatures;
  const auto* const list = DynamicTo<CssValueList>(&value);
  if (!list) {
    return ligatures;
  }
  for (const scoped_refptr<const CssValue>& item : *list) {
    switch (KeywordOf(*item)) {
      case CssValueId::kNoCommonLigatures:
        ligatures.common = State::kDisabled;
        break;
      case CssValueId::kCommonLigatures:
        ligatures.common = State::kEnabled;
        break;
      case CssValueId::kNoDiscretionaryLigatures:
        ligatures.discretionary = State::kDisabled;
        break;
      case CssValueId::kDiscretionaryLigatures:
        ligatures.discretionary = State::kEnabled;
        break;
      case CssValueId::kNoHistoricalLigatures:
        ligatures.historical = State::kDisabled;
        break;
      case CssValueId::kHistoricalLigatures:
        ligatures.historical = State::kEnabled;
        break;
      case CssValueId::kNoContextual:
        ligatures.contextual = State::kDisabled;
        break;
      case CssValueId::kContextual:
        ligatures.contextual = State::kEnabled;
        break;
      default:
        NOTREACHED();
    }
  }
  return ligatures;
}

StyleFontDescription::VariantNumeric ConvertFontVariantNumeric(
    StyleResolverState& state,
    const CssValue& value) {
  using VariantNumeric = StyleFontDescription::VariantNumeric;
  VariantNumeric variant;
  const auto* const list = DynamicTo<CssValueList>(&value);
  if (!list) {
    return variant;
  }
  for (const scoped_refptr<const CssValue>& item : *list) {
    switch (KeywordOf(*item)) {
      case CssValueId::kLiningNums:
        variant.figure = VariantNumeric::Figure::kLining;
        break;
      case CssValueId::kOldstyleNums:
        variant.figure = VariantNumeric::Figure::kOldstyle;
        break;
      case CssValueId::kProportionalNums:
        variant.spacing = VariantNumeric::Spacing::kProportional;
        break;
      case CssValueId::kTabularNums:
        variant.spacing = VariantNumeric::Spacing::kTabular;
        break;
      case CssValueId::kDiagonalFractions:
        variant.fraction = VariantNumeric::Fraction::kDiagonal;
        break;
      case CssValueId::kStackedFractions:
        variant.fraction = VariantNumeric::Fraction::kStacked;
        break;
      case CssValueId::kOrdinal:
        variant.ordinal = true;
        break;
      case CssValueId::kSlashedZero:
        variant.slashed_zero = true;
        break;
      default:
        NOTREACHED();
    }
  }
  return variant;
}

StyleFontDescription::VariantPosition ConvertFontVariantPosition(
    StyleResolverState& state,
    const CssValue& value) {
  using VariantPosition = StyleFontDescription::VariantPosition;
  switch (KeywordOf(value)) {
    // A system font.
    case CssValueId::kInvalid:
    case CssValueId::kNormal:
      return VariantPosition::kNormal;
    case CssValueId::kSub:
      return VariantPosition::kSub;
    case CssValueId::kSuper:
      return VariantPosition::kSuper;
    default:
      NOTREACHED();
  }
}

StyleFontDescription::ComputedValue ConvertFontVariantAlternates(
    StyleResolverState& state,
    const CssValue& value) {
  const auto* const list = DynamicTo<CssValueList>(&value);
  // `normal` or a system font.
  if (!list) {
    return StyleFontDescription::ComputedValue();
  }
  // In the order that ComputedStyleUtils writes them, the last of each.
  static constexpr auto kOrder = std::to_array<CssValueId>(
      {CssValueId::kStylistic, CssValueId::kHistoricalForms, CssValueId::kSwash,
       CssValueId::kOrnaments, CssValueId::kAnnotation, CssValueId::kStyleset,
       CssValueId::kCharacterVariant});
  std::array<scoped_refptr<const CssValue>, kOrder.size()> alternates;
  for (const scoped_refptr<const CssValue>& item : *list) {
    const auto* const alternate = DynamicTo<CssAlternateValue>(item.get());
    const CssValueId name =
        alternate ? alternate->Function() : KeywordOf(*item);
    const auto place = std::ranges::find(kOrder, name);
    CHECK(place != kOrder.end());
    alternates[place - kOrder.begin()] = item;
  }
  CssValueList::Values ordered;
  for (scoped_refptr<const CssValue>& alternate : alternates) {
    if (alternate) {
      ordered.push_back(std::move(alternate));
    }
  }
  return StyleFontDescription::ComputedValue(base::MakeRefCounted<CssValueList>(
      CssValueList::Separator::kSpace, std::move(ordered)));
}

StyleFontDescription::ComputedValue ConvertFontPalette(
    StyleResolverState& state,
    const CssValue& value) {
  if (IsSystemFont(value) || KeywordOf(value) == CssValueId::kNormal) {
    return StyleFontDescription::ComputedValue();
  }
  scoped_refptr<const CssValue> palette =
      ComputedPalette(state.LengthConversionData(), value);
  // Two that are normal mix to it.
  if (KeywordOf(*palette) == CssValueId::kNormal) {
    return StyleFontDescription::ComputedValue();
  }
  return StyleFontDescription::ComputedValue(std::move(palette));
}

std::vector<StyleFontDescription::Setting<float>> ConvertFontVariationSettings(
    const CssLengthResolver& resolver,
    const CssValue& value) {
  std::map<std::string, float> axes;
  if (const auto* const list = DynamicTo<CssValueList>(&value)) {
    for (const scoped_refptr<const CssValue>& item : *list) {
      const auto& axis = To<CssFontVariationValue>(*item);
      axes[base::UTF16ToUTF8(axis.Tag())] =
          ClampToFloat(ComputeNumber(axis.Value(), resolver));
    }
  }
  return SettingsOf(axes);
}

std::vector<StyleFontDescription::Setting<float>> ConvertFontVariationSettings(
    StyleResolverState& state,
    const CssValue& value) {
  return ConvertFontVariationSettings(state.LengthConversionData(), value);
}

FontSelectionValue ConvertFontWeight(StyleResolverState& state,
                                     const CssValue& value) {
  if (const auto* const number = DynamicTo<CssPrimitiveValue>(&value)) {
    return FontSelectionValue(std::clamp(
        ComputeNumber(*number, state.LengthConversionData()), 1.0, 1000.0));
  }
  const FontSelectionValue parent_weight =
      state.parent_style().GetFontDescription().weight;
  const float parent = parent_weight.value();
  // https://drafts.csswg.org/css-fonts-4/#relative-weights
  switch (KeywordOf(value)) {
    // A system font.
    case CssValueId::kInvalid:
    case CssValueId::kNormal:
      return FontSelectionValue(fonts::kNormalWeightValue);
    case CssValueId::kBold:
      return FontSelectionValue(fonts::kBoldWeightValue);
    case CssValueId::kBolder:
      if (parent >= 900) {
        return parent_weight;
      }
      return FontSelectionValue(parent < 350 ? 400 : parent < 550 ? 700 : 900);
    case CssValueId::kLighter:
      if (parent < 100) {
        return parent_weight;
      }
      return FontSelectionValue(parent < 550 ? 100 : parent < 750 ? 400 : 700);
    default:
      NOTREACHED();
  }
}

// Text.

namespace {

// Whether `value` is the integer that it computes to.
bool IsComputedInteger(const CssPrimitiveValue& value,
                       const CssToLengthConversionData& conversion_data) {
  const auto* const literal = DynamicTo<CssNumericLiteralValue>(&value);
  return literal && literal->unit() == CssUnit::kInteger &&
         literal->DoubleValue() == ComputeInteger(value, conversion_data);
}

}  // namespace

scoped_refptr<const CssValue> ConvertCounters(StyleResolverState& state,
                                              const CssValue& value) {
  const auto* const list = DynamicTo<CssValueList>(&value);
  if (!list) {
    return nullptr;
  }
  CssValueList::Values counters;
  for (const scoped_refptr<const CssValue>& item : *list) {
    const auto& counter = To<CssCounterValue>(*item);
    // A counter equals another only with the same objects in it, as Blink's
    // specified one does, so one that the sheet holds computed already is
    // kept: a style found again from the same rules is then equal to the last.
    // Blink's computed counters are a map, which compares the values.
    if (IsComputedInteger(counter.Value(), state.LengthConversionData())) {
      counters.push_back(item);
      continue;
    }
    counters.push_back(base::MakeRefCounted<CssCounterValue>(
        base::WrapRefCounted(&counter.Identifier()),
        CssNumericLiteralValue::Create(
            ComputeInteger(counter.Value(), state.LengthConversionData()),
            CssUnit::kInteger)));
  }
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kSpace,
                                            std::move(counters));
}

StyleHyphenateLimitChars ConvertHyphenateLimitChars(StyleResolverState& state,
                                                    const CssValue& value) {
  if (KeywordOf(value) == CssValueId::kAuto) {
    return StyleHyphenateLimitChars();
  }
  const auto& list = To<CssValueList>(value);
  // 0 for auto and for what is not there.
  const auto chars = [&](size_t index) -> unsigned {
    return index < list.size() &&
                   KeywordOf(list.Item(index)) != CssValueId::kAuto
               ? ConvertInteger(state, list.Item(index))
               : 0;
  };
  return StyleHyphenateLimitChars(chars(0), chars(1), chars(2));
}

StyleInitialLetter ConvertInitialLetter(StyleResolverState& state,
                                        const CssValue& value) {
  if (KeywordOf(value) == CssValueId::kNormal) {
    return StyleInitialLetter::Normal();
  }
  const auto& list = To<CssValueList>(value);
  const float size = static_cast<float>(ComputeNumber(
      To<CssPrimitiveValue>(list.First()), state.LengthConversionData()));
  if (list.size() == 1) {
    return StyleInitialLetter(size);
  }
  switch (KeywordOf(list.Last())) {
    case CssValueId::kInvalid:
      return StyleInitialLetter(size, ConvertNumber<int>(state, list.Last()));
    case CssValueId::kDrop:
      return StyleInitialLetter::Drop(size);
    case CssValueId::kRaise:
      return StyleInitialLetter::Raise(size);
    default:
      NOTREACHED();
  }
}

bool ConvertInternalEmptyLineHeight(StyleResolverState& state,
                                    const CssValue& value) {
  return KeywordOf(value) == CssValueId::kFabricated;
}

scoped_refptr<const QuotesData> ConvertQuotes(StyleResolverState& state,
                                              const CssValue& value) {
  if (KeywordOf(value) == CssValueId::kAuto) {
    return nullptr;
  }
  std::vector<QuotesData::Pair> pairs;
  if (const auto* const list = DynamicTo<CssValueList>(&value)) {
    for (size_t i = 0; i + 1 < list->size(); i += 2) {
      pairs.emplace_back(To<CssStringValue>(list->Item(i)).Value(),
                         To<CssStringValue>(list->Item(i + 1)).Value());
    }
  }
  return base::MakeRefCounted<QuotesData>(std::move(pairs));
}

RubyPosition ConvertRubyPosition(StyleResolverState& state,
                                 const CssValue& value) {
  // `before` and `after` are -webkit-ruby-position's.
  switch (KeywordOf(value)) {
    case CssValueId::kBefore:
      return RubyPosition::kOver;
    case CssValueId::kAfter:
      return RubyPosition::kUnder;
    default:
      return ConvertKeyword<RubyPosition>(value);
  }
}

TextBoxEdge ConvertTextBoxEdge(StyleResolverState& state,
                               const CssValue& value) {
  using Type = TextBoxEdge::Type;
  if (const auto* const list = DynamicTo<CssValueList>(&value)) {
    DCHECK_EQ(list->size(), 2u);
    return TextBoxEdge(ConvertKeyword<Type>(list->First()),
                       ConvertKeyword<Type>(list->Last()));
  }
  // The edge that both sides have: auto or text.
  const Type edge = ConvertKeyword<Type>(value);
  return TextBoxEdge(edge, edge);
}

TextDecorationInset ConvertTextDecorationInset(StyleResolverState& state,
                                               const CssValue& value) {
  if (KeywordOf(value) == CssValueId::kAuto) {
    return TextDecorationInset(Length::Auto(), Length::Auto());
  }
  const auto& pair = To<CssValuePair>(value);
  return TextDecorationInset(ConvertLength(state, pair.First()),
                             ConvertLength(state, pair.Second()));
}

TextDecorationThickness ConvertTextDecorationThickness(
    StyleResolverState& state,
    const CssValue& value) {
  return KeywordOf(value) == CssValueId::kFromFont
             ? TextDecorationThickness(CssValueId::kFromFont)
             : TextDecorationThickness(ConvertLengthOrAuto(state, value));
}

TextFit ConvertTextFit(StyleResolverState& state, const CssValue& value) {
  TextFit fit;
  for (const scoped_refptr<const CssValue>& item : To<CssValueList>(value)) {
    switch (KeywordOf(*item)) {
      case CssValueId::kInvalid:
        fit.scale_factor_limit =
            ClampToFloat(ComputePercentage(To<CssPrimitiveValue>(*item),
                                           state.LengthConversionData())) /
            100;
        break;
      case CssValueId::kNone:
      case CssValueId::kConsistent:
        break;
      case CssValueId::kGrow:
        fit.type = TextFitType::kGrow;
        break;
      case CssValueId::kShrink:
        fit.type = TextFitType::kShrink;
        break;
      case CssValueId::kPerLine:
        fit.target = TextFitTarget::kPerLine;
        break;
      case CssValueId::kPerLineAll:
        fit.target = TextFitTarget::kPerLineAll;
        break;
      default:
        NOTREACHED();
    }
  }
  return fit;
}

TextOverflowData ConvertTextOverflow(StyleResolverState& state,
                                     const CssValue& value) {
  if (const auto* const string = DynamicTo<CssStringValue>(&value)) {
    return TextOverflowData(string->Value());
  }
  return TextOverflowData(KeywordOf(value) == CssValueId::kEllipsis
                              ? TextOverflowData::Type::kEllipsis
                              : TextOverflowData::Type::kClip);
}

TextSizeAdjust ConvertTextSizeAdjust(StyleResolverState& state,
                                     const CssValue& value) {
  switch (KeywordOf(value)) {
    case CssValueId::kInvalid:
      return TextSizeAdjust(
          ClampToFloat(ComputePercentage(To<CssPrimitiveValue>(value),
                                         state.LengthConversionData())) /
          100);
    case CssValueId::kNone:
      return TextSizeAdjust::AdjustNone();
    case CssValueId::kAuto:
      return TextSizeAdjust::AdjustAuto();
    default:
      NOTREACHED();
  }
}

float ConvertTextStrokeWidth(StyleResolverState& state, const CssValue& value) {
  const CssValueId keyword = KeywordOf(value);
  if (keyword == CssValueId::kInvalid) {
    return ConvertComputedLength<float>(state, value);
  }
  const CssToLengthConversionData& conversion = state.LengthConversionData();
  const double width =
      conversion.ComputedPixels(LineWidthOf(keyword), CssUnit::kPixels);
  // Blink looks at the zoom once more here.
  const double zoomed = width * state.builder().EffectiveZoom();
  const float multiplier = zoomed > 0 && zoomed < 1 ? 1 : ClampToFloat(width);
  return ComputeLength<float>(
      *CssNumericLiteralValue::Create(multiplier / 48, CssUnit::kEms),
      conversion);
}

TextEmphasisPosition ConvertTextTextEmphasisPosition(StyleResolverState& state,
                                                     const CssValue& value) {
  bool is_under = false;
  bool is_left = false;
  for (const scoped_refptr<const CssValue>& item : To<CssValueList>(value)) {
    const CssValueId keyword = KeywordOf(*item);
    is_under |= keyword == CssValueId::kUnder;
    is_left |= keyword == CssValueId::kLeft;
  }
  if (is_under) {
    return is_left ? TextEmphasisPosition::kUnderLeft
                   : TextEmphasisPosition::kUnderRight;
  }
  return is_left ? TextEmphasisPosition::kOverLeft
                 : TextEmphasisPosition::kOverRight;
}

TextUnderlinePosition ConvertTextUnderlinePosition(StyleResolverState& state,
                                                   const CssValue& value) {
  return ConvertFlags<TextUnderlinePosition>(state, value);
}

}  // namespace mitto::style_builder_converter
