// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/interpolation/css_number_interpolation_type.h"

#include <memory>
#include <optional>

#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_token.h"
#include "mitto/style/css_length_conversion.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/number_property_functions.h"
#include "mitto/style/style_builder.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

namespace {

InterpolationValue MakeNumber(double number) {
  return InterpolationValue(std::make_unique<InterpolableNumber>(number));
}

}  // namespace

InterpolationValue CssNumberInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  return MakeNumber(0);
}

InterpolationValue CssNumberInterpolationType::MaybeConvertStyle(
    const ComputedStyle& style,
    const InterpolationEnvironment& environment) const {
  const std::optional<double> number =
      GetNumberOf(environment.property().id(), style);
  return number ? MakeNumber(*number) : InterpolationValue();
}

InterpolationValue CssNumberInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  const auto* const primitive = DynamicTo<CssPrimitiveValue>(&value);
  // As in Blink, a function that gives a percentage, such as calc(100%), is no
  // number and changes in one step. The parser makes a number of a plain 100%.
  return primitive && primitive->IsNumber()
             ? MakeNumber(ComputeNumber(
                   *primitive, environment.state().LengthConversionData()))
             : InterpolationValue();
}

void CssNumberInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  const CssPropertyId property_id = environment.property().id();
  const double number = ClampNumberOf(
      property_id,
      static_cast<const InterpolableNumber&>(*value.interpolable_value)
          .Value());
  StyleResolverState& state = environment.state();
  if (!SetNumberOf(property_id, number, state.builder())) {
    ApplyProperty(environment.property(),
                  *CssNumericLiteralValue::Create(number, CssUnit::kNumber),
                  state);
  }
}

}  // namespace mitto
