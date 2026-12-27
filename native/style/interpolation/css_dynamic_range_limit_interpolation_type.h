// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The type of dynamic-range-limit.
//
// Upstream: third_party/blink/renderer/core/animation/css_dynamic_range_limit_interpolation_type.h

#ifndef MITTO_STYLE_INTERPOLATION_CSS_DYNAMIC_RANGE_LIMIT_INTERPOLATION_TYPE_H_
#define MITTO_STYLE_INTERPOLATION_CSS_DYNAMIC_RANGE_LIMIT_INTERPOLATION_TYPE_H_

#include "mitto/style/interpolation/css_interpolation_type.h"

namespace mitto {

class CssDynamicRangeLimitInterpolationType final
    : public CssInterpolationType {
 public:
  constexpr CssDynamicRangeLimitInterpolationType() = default;
  ~CssDynamicRangeLimitInterpolationType() = default;

  // InterpolationType:
  void Apply(const InterpolationValue& value,
             InterpolationEnvironment& environment) const override;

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
};

}  // namespace mitto

#endif  // MITTO_STYLE_INTERPOLATION_CSS_DYNAMIC_RANGE_LIMIT_INTERPOLATION_TYPE_H_
