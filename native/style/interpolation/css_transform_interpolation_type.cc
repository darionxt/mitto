// Copyright 2016 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_transform_interpolation_type.cc

#include "mitto/style/interpolation/css_transform_interpolation_type.h"

#include <memory>
#include <utility>

#include "mitto/css/css_value.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/interpolation/composite_operation.h"
#include "mitto/style/interpolation/interpolable_transform.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/style_builder.h"
#include "mitto/style/style_resolver_state.h"
#include "mitto/style/transform_operations.h"

namespace mitto {

namespace {

InterpolationValue ValueOf(TransformOperations operations) {
  return InterpolationValue(
      std::make_unique<InterpolableTransform>(std::move(operations)));
}

}  // namespace

InterpolationValue CssTransformInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  return ValueOf(TransformOperations());
}

InterpolationValue CssTransformInterpolationType::MaybeConvertStyle(
    const ComputedStyle& style,
    const InterpolationEnvironment& environment) const {
  return ValueOf(style.Transform());
}

InterpolationValue CssTransformInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  return ValueOf(CreateTransformOperations(
      value, environment.state().LengthConversionData()));
}

InterpolationValue CssTransformInterpolationType::AddBeforeInterpolation(
    InterpolationValue value,
    const InterpolationValue& underlying,
    CompositeOperation composite) const {
  return underlying ? InterpolableTransform::AddTo(underlying, std::move(value),
                                                   composite)
                    : std::move(value);
}

bool CssTransformInterpolationType::IsDiscrete(
    const PairwiseInterpolationValue& pair) const {
  return InterpolableTransform::IsDiscrete(pair);
}

void CssTransformInterpolationType::Composite(
    InterpolationValue& underlying,
    double underlying_fraction,
    InterpolationValue value,
    double interpolation_fraction) const {
  // AddBeforeInterpolation() has added what is underneath.
  underlying = std::move(value);
}

void CssTransformInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  environment.state().builder().SetTransform(
      InterpolableTransform::From(*value.interpolable_value).operations());
}

}  // namespace mitto
