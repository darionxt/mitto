// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_font_size_interpolation_type.cc

#include "mitto/style/interpolation/css_font_size_interpolation_type.h"

#include <stdint.h>
#include <memory>
#include <optional>
#include <utility>

#include "mitto/css/css_font_values.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/font_builder.h"
#include "mitto/style/font_size_functions.h"
#include "mitto/style/interpolation/interpolable_length.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/length.h"
#include "mitto/style/length_functions.h"
#include "mitto/style/style_builder_converter.h"
#include "mitto/style/style_font.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

namespace {

InterpolationValue ValueOf(double pixels) {
  return InterpolationValue(InterpolableLength::CreatePixels(pixels));
}

InterpolationValue ValueOfKeyword(uint8_t keyword,
                                  const StyleResolverState& state) {
  // By the family that the element has without its animations, as in Blink.
  return ValueOf(FontSizeForKeyword(
      keyword, state.builder().GetFontDescription().IsMonospace(),
      state.quirks_mode()));
}

}  // namespace

InterpolationValue CssFontSizeInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  return InterpolationValue(InterpolableLength::CreateNeutral());
}

InterpolationValue CssFontSizeInterpolationType::MaybeConvertStyle(
    const ComputedStyle& style,
    const InterpolationEnvironment& environment) const {
  return ValueOf(style.GetFontDescription().specified_size);
}

InterpolationValue CssFontSizeInterpolationType::MaybeConvertInitial(
    const InterpolationEnvironment& environment) const {
  return ValueOfKeyword(kInitialFontSizeKeyword, environment.state());
}

InterpolationValue CssFontSizeInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  if (std::unique_ptr<InterpolableLength> length =
          InterpolableLength::MaybeConvertCssValue(value)) {
    return InterpolationValue(std::move(length));
  }
  StyleResolverState& state = environment.state();
  if (const auto* const identifier = DynamicTo<CssIdentifierValue>(&value)) {
    const CssValueId id = identifier->value_id();
    if (const std::optional<uint8_t> keyword = FontSizeKeyword(id)) {
      return ValueOfKeyword(*keyword, state);
    }
    if (id != CssValueId::kSmaller && id != CssValueId::kLarger) {
      return {};
    }
  } else if (!CssPendingSystemFontValue::Is(value)) {
    return {};
  }
  return ValueOf(style_builder_converter::ConvertFontSize(state, value).value);
}

void CssFontSizeInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  StyleResolverState& state = environment.state();
  const StyleFontDescription& parent =
      state.parent_style().GetFontDescription();
  const Length length = InterpolableLength::From(*value.interpolable_value)
                            .CreateLength(state.FontSizeConversionData(),
                                          Length::ValueRange::kNonNegative);
  state.font_builder().SetSize(
      {.value = FloatValueForLength(length, parent.specified_size),
       .is_absolute = parent.is_absolute_size ||
                      !(length.IsPercent() || length.IsCalculated())});
}

}  // namespace mitto
