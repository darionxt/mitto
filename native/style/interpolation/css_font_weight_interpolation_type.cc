// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_font_weight_interpolation_type.cc

#include "mitto/style/interpolation/css_font_weight_interpolation_type.h"

#include <algorithm>
#include <memory>

#include "mitto/css/css_value.h"
#include "mitto/style/computed_style.h"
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

InterpolationValue CssFontWeightInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  return ValueOf(0);
}

InterpolationValue CssFontWeightInterpolationType::MaybeConvertStyle(
    const ComputedStyle& style,
    const InterpolationEnvironment& environment) const {
  return ValueOf(style.GetFontDescription().weight.value());
}

InterpolationValue CssFontWeightInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  return ValueOf(
      style_builder_converter::ConvertFontWeight(environment.state(), value)
          .value());
}

void CssFontWeightInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  const double weight =
      static_cast<const InterpolableNumber&>(*value.interpolable_value).Value();
  environment.state().font_builder().Description().weight =
      FontSelectionValue(std::clamp(weight, 1.0, 1000.0));
}

}  // namespace mitto
