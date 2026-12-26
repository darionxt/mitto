// Copyright 2016 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_basic_shape_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/css_shape_interpolation_type.cc

#include "mitto/style/interpolation/css_shape_interpolation_type.h"

#include <utility>

#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value.h"
#include "mitto/style/css_to_length_conversion_data.h"
#include "mitto/style/interpolation/interpolable_shape.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/interpolation/shape_interpolation_functions.h"
#include "mitto/style/style_builder.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

InterpolationValue CssShapeInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  if (!underlying) {
    return {};
  }
  return InterpolationValue(
      InterpolableShape::From(*underlying.interpolable_value).CreateNeutral(),
      underlying.non_interpolable_value);
}

InterpolationValue CssShapeInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  const ShapeInBox shape = ShapeInBoxOf(environment.property().id(), value);
  return shapes_ == Shapes::kBasic
             ? ConvertBasicShape(shape)
             : ConvertShapeCommands(shape,
                                    environment.state().LengthConversionData());
}

PairwiseInterpolationValue CssShapeInterpolationType::MaybeMergeSingles(
    InterpolationValue start,
    InterpolationValue end) const {
  if (!AreShapesCompatible(*start.non_interpolable_value,
                           *end.non_interpolable_value)) {
    return {};
  }
  return PairwiseInterpolationValue(std::move(start.interpolable_value),
                                    std::move(end.interpolable_value),
                                    std::move(end.non_interpolable_value));
}

void CssShapeInterpolationType::Composite(InterpolationValue& underlying,
                                          double underlying_fraction,
                                          InterpolationValue value,
                                          double interpolation_fraction) const {
  if (!AreShapesCompatible(*underlying.non_interpolable_value,
                           *value.non_interpolable_value)) {
    underlying = std::move(value);
    return;
  }
  underlying.interpolable_value->ScaleAndAdd(underlying_fraction,
                                             *value.interpolable_value);
}

void CssShapeInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  StyleResolverState& state = environment.state();
  const ShapeInBox shape =
      CreateShape(*value.interpolable_value, *value.non_interpolable_value,
                  state.LengthConversionData());
  ApplyProperty(environment.property(),
                *ValueOfShape(environment.property().id(), shape), state);
}

}  // namespace mitto
