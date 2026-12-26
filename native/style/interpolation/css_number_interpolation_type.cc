// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/interpolation/css_number_interpolation_type.h"

#include <memory>
#include <optional>

#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/style/css_length_conversion.h"
#include "mitto/style/css_to_length_conversion_data.h"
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
  const CssToLengthConversionData& resolver =
      environment.state().LengthConversionData();
  const auto* const primitive = DynamicTo<CssPrimitiveValue>(&value);
  if (primitive && primitive->IsNumber()) {
    return MakeNumber(ComputeNumber(*primitive, resolver));
  }
  // As in Blink, a function that gives a percentage, such as calc(100%), is no
  // number and changes in one step. The parser makes a number of a plain 100%.
  // Only a zoom takes it, and has a name for a number too.
  if (environment.property().id() != CssPropertyId::kZoom) {
    return {};
  }
  if (primitive && primitive->IsPercentage()) {
    return MakeNumber(ComputePercentage(*primitive, resolver) / 100);
  }
  const auto* const identifier = DynamicTo<CssIdentifierValue>(&value);
  return identifier && identifier->value_id() == CssValueId::kNormal
             ? MakeNumber(1)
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
