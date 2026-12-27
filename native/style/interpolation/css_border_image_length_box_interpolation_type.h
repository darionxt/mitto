// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The type of the widths and the outsets of border images and mask boxes.
//
// Upstream: third_party/blink/renderer/core/animation/css_border_image_length_box_interpolation_type.h

#ifndef MITTO_STYLE_INTERPOLATION_CSS_BORDER_IMAGE_LENGTH_BOX_INTERPOLATION_TYPE_H_
#define MITTO_STYLE_INTERPOLATION_CSS_BORDER_IMAGE_LENGTH_BOX_INTERPOLATION_TYPE_H_

#include "mitto/style/interpolation/css_interpolation_type.h"

namespace mitto {

class CssBorderImageLengthBoxInterpolationType final
    : public CssInterpolationType {
 public:
  constexpr CssBorderImageLengthBoxInterpolationType() = default;
  ~CssBorderImageLengthBoxInterpolationType() = default;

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

#endif  // MITTO_STYLE_INTERPOLATION_CSS_BORDER_IMAGE_LENGTH_BOX_INTERPOLATION_TYPE_H_
