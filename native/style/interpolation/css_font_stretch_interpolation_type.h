// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The type of font-stretch.
//
// Upstream: third_party/blink/renderer/core/animation/css_font_stretch_interpolation_type.h

#ifndef MITTO_STYLE_INTERPOLATION_CSS_FONT_STRETCH_INTERPOLATION_TYPE_H_
#define MITTO_STYLE_INTERPOLATION_CSS_FONT_STRETCH_INTERPOLATION_TYPE_H_

#include "mitto/style/interpolation/css_interpolation_type.h"

namespace mitto {

class CssFontStretchInterpolationType final : public CssInterpolationType {
 public:
  constexpr CssFontStretchInterpolationType() = default;
  ~CssFontStretchInterpolationType() = default;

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

#endif  // MITTO_STYLE_INTERPOLATION_CSS_FONT_STRETCH_INTERPOLATION_TYPE_H_
