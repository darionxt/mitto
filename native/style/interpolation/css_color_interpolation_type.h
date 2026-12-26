// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The type of the properties whose value is a color, as far as it is one.
//
// Upstream: third_party/blink/renderer/core/animation/css_color_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/css_color_interpolation_type.h

#ifndef MITTO_STYLE_INTERPOLATION_CSS_COLOR_INTERPOLATION_TYPE_H_
#define MITTO_STYLE_INTERPOLATION_CSS_COLOR_INTERPOLATION_TYPE_H_

#include <optional>

#include "mitto/style/interpolation/css_interpolation_type.h"
#include "mitto/style/style_color.h"

namespace mitto {

class CssColorInterpolationType final : public CssInterpolationType {
 public:
  constexpr CssColorInterpolationType() = default;
  ~CssColorInterpolationType() = default;

  // The color that a keyframe gives with `value`, or nullopt for one that goes
  // over in no color space.
  static std::optional<StyleColor> MaybeConvertColor(
      const CssValue& value,
      const InterpolationEnvironment& environment);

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
  InterpolationValue MaybeConvertStyle(
      const ComputedStyle& style,
      const InterpolationEnvironment& environment) const override;
  InterpolationValue MaybeConvertValue(
      const CssValue& value,
      const InterpolationEnvironment& environment) const override;
};

}  // namespace mitto

#endif  // MITTO_STYLE_INTERPOLATION_CSS_COLOR_INTERPOLATION_TYPE_H_
