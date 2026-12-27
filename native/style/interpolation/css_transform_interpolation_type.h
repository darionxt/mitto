// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The type of transform.
//
// Upstream: third_party/blink/renderer/core/animation/css_transform_interpolation_type.h

#ifndef MITTO_STYLE_INTERPOLATION_CSS_TRANSFORM_INTERPOLATION_TYPE_H_
#define MITTO_STYLE_INTERPOLATION_CSS_TRANSFORM_INTERPOLATION_TYPE_H_

#include "mitto/style/interpolation/composite_operation.h"
#include "mitto/style/interpolation/css_interpolation_type.h"

namespace mitto {

class CssTransformInterpolationType final : public CssInterpolationType {
 public:
  constexpr CssTransformInterpolationType() = default;
  ~CssTransformInterpolationType() = default;

  // InterpolationType:
  void Composite(InterpolationValue& underlying,
                 double underlying_fraction,
                 InterpolationValue value,
                 double interpolation_fraction) const override;
  void Apply(const InterpolationValue& value,
             InterpolationEnvironment& environment) const override;
  bool IsDiscrete(const PairwiseInterpolationValue& pair) const override;

 private:
  // CssInterpolationType:
  InterpolationValue MaybeConvertNeutral(
      const InterpolationValue& underlying) const override;
  InterpolationValue MaybeConvertStyle(
      const ComputedStyle& style,
      const InterpolationEnvironment& environment) const override;
  InterpolationValue MaybeConvertValue(
      const CssValue& value,
      const InterpolationEnvironment& environment) const override;
  InterpolationValue AddBeforeInterpolation(
      InterpolationValue value,
      const InterpolationValue& underlying,
      CompositeOperation composite) const override;
};

}  // namespace mitto

#endif  // MITTO_STYLE_INTERPOLATION_CSS_TRANSFORM_INTERPOLATION_TYPE_H_
