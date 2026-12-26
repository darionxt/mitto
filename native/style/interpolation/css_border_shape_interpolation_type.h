// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The type of border-shape: an outer shape and an inner one, or none.
//
// Upstream: third_party/blink/renderer/core/animation/css_border_shape_interpolation_type.h

#ifndef MITTO_STYLE_INTERPOLATION_CSS_BORDER_SHAPE_INTERPOLATION_TYPE_H_
#define MITTO_STYLE_INTERPOLATION_CSS_BORDER_SHAPE_INTERPOLATION_TYPE_H_

#include "mitto/style/interpolation/css_interpolation_type.h"

namespace mitto {

class CssBorderShapeInterpolationType final : public CssInterpolationType {
 public:
  constexpr CssBorderShapeInterpolationType() = default;
  ~CssBorderShapeInterpolationType() = default;

  // InterpolationType:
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
  InterpolationValue MaybeConvertValue(
      const CssValue& value,
      const InterpolationEnvironment& environment) const override;
};

}  // namespace mitto

#endif  // MITTO_STYLE_INTERPOLATION_CSS_BORDER_SHAPE_INTERPOLATION_TYPE_H_
