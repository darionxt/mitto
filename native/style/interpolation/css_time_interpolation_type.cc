// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_time_interpolation_type.cc

#include "mitto/style/interpolation/css_time_interpolation_type.h"

#include <algorithm>
#include <memory>
#include <optional>

#include "base/check_op.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_clamping.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/css_length_conversion.h"
#include "mitto/style/css_to_length_conversion_data.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

namespace {

InterpolationValue ValueOf(double number) {
  return InterpolationValue(std::make_unique<InterpolableNumber>(number));
}

}  // namespace

InterpolationValue CssTimeInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  return ValueOf(0);
}

InterpolationValue CssTimeInterpolationType::MaybeConvertStyle(
    const ComputedStyle& style,
    const InterpolationEnvironment& environment) const {
  // What `normal` stands for, in seconds as in the style.
  constexpr double kDefaultInterestDelayStart = 0.25;
  constexpr double kDefaultInterestDelayEnd = 0.15;
  return environment.property().id() == CssPropertyId::kInterestDelayStart
             ? ValueOf(style.InterestDelayStart().value_or(
                   kDefaultInterestDelayStart))
             : ValueOf(
                   style.InterestDelayEnd().value_or(kDefaultInterestDelayEnd));
}

InterpolationValue CssTimeInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  const auto* const primitive = DynamicTo<CssPrimitiveValue>(&value);
  return primitive && primitive->IsTime()
             ? ValueOf(ComputeSeconds(
                   *primitive, environment.state().LengthConversionData()))
             : InterpolationValue();
}

void CssTimeInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  const double seconds = ClampToFloat(std::max(
      static_cast<const InterpolableNumber&>(*value.interpolable_value).Value(),
      0.0));
  ComputedStyleBuilder& builder = environment.state().builder();
  if (environment.property().id() == CssPropertyId::kInterestDelayStart) {
    builder.SetInterestDelayStart(seconds);
  } else {
    DCHECK_EQ(environment.property().id(), CssPropertyId::kInterestDelayEnd);
    builder.SetInterestDelayEnd(seconds);
  }
}

}  // namespace mitto
