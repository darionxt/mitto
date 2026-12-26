// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The type of the properties whose values do not go over into each other, and
// of the values of any other that do not: each keyframe's holds halfway to the
// next one's.
//
// Upstream: third_party/blink/renderer/core/animation/css_default_interpolation_type.h
// Upstream: third_party/blink/renderer/core/animation/css_default_interpolation_type.cc

#ifndef MITTO_STYLE_INTERPOLATION_CSS_DEFAULT_INTERPOLATION_TYPE_H_
#define MITTO_STYLE_INTERPOLATION_CSS_DEFAULT_INTERPOLATION_TYPE_H_

#include "mitto/style/interpolation/interpolation_type.h"

namespace mitto {

class CssDefaultInterpolationType final : public InterpolationType {
 public:
  constexpr CssDefaultInterpolationType() = default;
  ~CssDefaultInterpolationType() = default;

  // InterpolationType:
  InterpolationValue MaybeConvertSingle(
      const KeyframeValue& keyframe,
      const InterpolationValue& underlying,
      InterpolationEnvironment& environment) const override;
  PairwiseInterpolationValue MaybeConvertPairwise(
      const KeyframeValue& start,
      const KeyframeValue& end,
      const InterpolationValue& underlying,
      InterpolationEnvironment& environment) const override;
  InterpolationValue MaybeConvertUnderlyingValue(
      InterpolationEnvironment& environment) const override;
  void Composite(InterpolationValue& underlying,
                 double underlying_fraction,
                 InterpolationValue value,
                 double interpolation_fraction) const override;
  void Apply(const InterpolationValue& value,
             InterpolationEnvironment& environment) const override;
};

}  // namespace mitto

#endif  // MITTO_STYLE_INTERPOLATION_CSS_DEFAULT_INTERPOLATION_TYPE_H_
