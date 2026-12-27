// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The type of the properties whose value is a length, as far as it is one, or a
// size by its keyword.
//
// Upstream: third_party/blink/renderer/core/animation/css_length_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/css_length_interpolation_type.h

#ifndef MITTO_STYLE_INTERPOLATION_CSS_LENGTH_INTERPOLATION_TYPE_H_
#define MITTO_STYLE_INTERPOLATION_CSS_LENGTH_INTERPOLATION_TYPE_H_

#include "mitto/style/interpolation/composite_operation.h"
#include "mitto/style/interpolation/css_interpolation_type.h"

namespace mitto {

class CssLengthInterpolationType final : public CssInterpolationType {
 public:
  constexpr CssLengthInterpolationType() = default;
  ~CssLengthInterpolationType() = default;

  // InterpolationType:
  InterpolationValue MaybeConvertUnderlyingValue(
      InterpolationEnvironment& environment) const override;
  void Composite(InterpolationValue& underlying,
                 double underlying_fraction,
                 InterpolationValue value,
                 double interpolation_fraction) const override;
  void Apply(const InterpolationValue& value,
             InterpolationEnvironment& environment) const override;

 private:
  // InterpolationType:
  PairwiseInterpolationValue MaybeMergeSingles(
      InterpolationValue start,
      InterpolationValue end) const override;

  // CssInterpolationType:
  InterpolationValue MaybeConvertNeutral(
      const InterpolationValue& underlying) const override;
  InterpolationValue MaybeConvertStyle(
      const ComputedStyle& style,
      const InterpolationEnvironment& environment) const override;
  InterpolationValue MaybeConvertInitial(
      const InterpolationEnvironment& environment) const override;
  void SetAnimationControls(const ComputedStyle& style,
                            InterpolationValue& value) const override;
  InterpolationValue MaybeConvertValue(
      const CssValue& value,
      const InterpolationEnvironment& environment) const override;
  InterpolationValue AddBeforeInterpolation(
      InterpolationValue value,
      const InterpolationValue& underlying,
      CompositeOperation composite) const override;
};

}  // namespace mitto

#endif  // MITTO_STYLE_INTERPOLATION_CSS_LENGTH_INTERPOLATION_TYPE_H_
