// Copyright 2015 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The type of the properties whose values are several lengths: dashes, radii,
// positions and the origin of a transform.
//
// Upstream: third_party/blink/renderer/core/animation/css_length_list_interpolation_type.h
// Upstream: third_party/blink/renderer/core/animation/css_length_pair_interpolation_type.h
// Upstream: third_party/blink/renderer/core/animation/css_position_axis_list_interpolation_type.h
// Upstream: third_party/blink/renderer/core/animation/css_position_interpolation_type.h
// Upstream: third_party/blink/renderer/core/animation/css_transform_origin_interpolation_type.h

#ifndef MITTO_STYLE_INTERPOLATION_CSS_LENGTH_LIST_INTERPOLATION_TYPE_H_
#define MITTO_STYLE_INTERPOLATION_CSS_LENGTH_LIST_INTERPOLATION_TYPE_H_

#include "mitto/style/interpolation/css_interpolation_type.h"

namespace mitto {

class CssLengthListInterpolationType final : public CssInterpolationType {
 public:
  // The dashes of a stroke replace what is underneath, and the others add to
  // it.
  explicit constexpr CssLengthListInterpolationType(bool is_additive)
      : is_additive_(is_additive) {}
  ~CssLengthListInterpolationType() = default;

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

  const bool is_additive_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_INTERPOLATION_CSS_LENGTH_LIST_INTERPOLATION_TYPE_H_
