// Copyright 2019 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_percentage_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/number_property_functions.cc

#include "mitto/style/interpolation/css_percentage_interpolation_type.h"

#include <algorithm>
#include <memory>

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
#include "mitto/style/style_text_types.h"

namespace mitto {

namespace {

InterpolationValue ValueOf(double number) {
  return InterpolationValue(std::make_unique<InterpolableNumber>(number));
}

}  // namespace

InterpolationValue CssPercentageInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  return ValueOf(0);
}

InterpolationValue CssPercentageInterpolationType::MaybeConvertStyle(
    const ComputedStyle& style,
    const InterpolationEnvironment& environment) const {
  DCHECK_EQ(environment.property().id(), CssPropertyId::kTextSizeAdjust);
  const TextSizeAdjust& adjust = style.GetTextSizeAdjust();
  return adjust.IsAuto() ? InterpolationValue()
                         : ValueOf(adjust.Multiplier() * 100);
}

InterpolationValue CssPercentageInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  const auto* const primitive = DynamicTo<CssPrimitiveValue>(&value);
  return primitive && primitive->IsPercentage()
             ? ValueOf(ComputePercentage(
                   *primitive, environment.state().LengthConversionData()))
             : InterpolationValue();
}

void CssPercentageInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  const double percentage =
      static_cast<const InterpolableNumber&>(*value.interpolable_value).Value();
  environment.state().builder().SetTextSizeAdjust(TextSizeAdjust(
      static_cast<float>(ClampToFloat(std::max(percentage, 0.0)) / 100.0)));
}

}  // namespace mitto
