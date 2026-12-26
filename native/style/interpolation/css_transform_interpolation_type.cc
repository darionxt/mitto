// Copyright 2016 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_transform_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/interpolable_transform_list.cc

#include "mitto/style/interpolation/css_transform_interpolation_type.h"

#include <memory>
#include <utility>

#include "base/check_op.h"
#include "base/notreached.h"
#include "mitto/css/css_value.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/interpolation/composite_operation.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/style_builder.h"
#include "mitto/style/style_resolver_state.h"
#include "mitto/style/transform_blending.h"
#include "mitto/style/transform_operations.h"

namespace mitto {

namespace {

// InterpolableTransformList
class InterpolableTransform final : public InterpolableValue {
 public:
  explicit InterpolableTransform(TransformOperations operations)
      : operations_(std::move(operations)) {}
  ~InterpolableTransform() override = default;

  static const TransformOperations& OperationsOf(
      const InterpolableValue& value) {
    return static_cast<const InterpolableTransform&>(value).operations_;
  }

  // InterpolableValue:
  std::unique_ptr<InterpolableValue> Clone() const override {
    return std::make_unique<InterpolableTransform>(operations_);
  }
  std::unique_ptr<InterpolableValue> Interpolate(
      const InterpolableValue& to,
      double progress) const override {
    return std::make_unique<InterpolableTransform>(
        BlendTransforms(operations_, OperationsOf(to), progress));
  }
  void ScaleAndAdd(double scale, const InterpolableValue& other) override {
    NOTREACHED();
  }

 private:
  const TransformOperations operations_;
};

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
  if (!underlying) {
    return value;
  }
  const TransformOperations& operations =
      InterpolableTransform::OperationsOf(*value.interpolable_value);
  TransformOperations sum =
      InterpolableTransform::OperationsOf(*underlying.interpolable_value);
  if (composite == CompositeOperation::kAccumulate) {
    return ValueOf(AccumulateTransforms(sum, operations));
  }
  DCHECK_EQ(composite, CompositeOperation::kAdd);
  sum.insert(sum.end(), operations.begin(), operations.end());
  return ValueOf(std::move(sum));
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
      InterpolableTransform::OperationsOf(*value.interpolable_value));
}

}  // namespace mitto
