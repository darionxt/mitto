// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_font_stretch_interpolation_type.cc

#include "mitto/style/interpolation/css_font_stretch_interpolation_type.h"

#include <algorithm>
#include <memory>

#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/css_to_length_conversion_data.h"
#include "mitto/style/font_builder.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/style_builder_converter.h"
#include "mitto/style/style_font.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

namespace {

InterpolationValue ValueOf(double number) {
  return InterpolationValue(std::make_unique<InterpolableNumber>(number));
}

}  // namespace

InterpolationValue CssFontStretchInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  return ValueOf(0);
}

InterpolationValue CssFontStretchInterpolationType::MaybeConvertStyle(
    const ComputedStyle& style,
    const InterpolationEnvironment& environment) const {
  return ValueOf(style.GetFontDescription().stretch.value());
}

InterpolationValue CssFontStretchInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  StyleResolverState& state = environment.state();
  if (const auto* const math = DynamicTo<CssMathFunctionValue>(&value)) {
    return InterpolationValue(
        InterpolableNumber::Convert(*math, state.LengthConversionData()));
  }
  return ValueOf(
      style_builder_converter::ConvertFontStretch(state, value).value());
}

void CssFontStretchInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  const double percentage =
      static_cast<const InterpolableNumber&>(*value.interpolable_value).Value();
  environment.state().font_builder().Description().stretch =
      FontSelectionValue(std::max(percentage, 0.0));
}

}  // namespace mitto
