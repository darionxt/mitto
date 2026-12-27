// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The type of text-decoration-inset, whose auto goes over into lengths as the
// one that it stands for at that moment.
//
// Upstream: third_party/blink/renderer/core/animation/css_text_decoration_inset_interpolation_type.h

#ifndef MITTO_STYLE_INTERPOLATION_CSS_TEXT_DECORATION_INSET_INTERPOLATION_TYPE_H_
#define MITTO_STYLE_INTERPOLATION_CSS_TEXT_DECORATION_INSET_INTERPOLATION_TYPE_H_

#include "mitto/style/interpolation/css_interpolation_type.h"

namespace mitto {

class CssTextDecorationInsetInterpolationType final
    : public CssInterpolationType {
 public:
  constexpr CssTextDecorationInsetInterpolationType() = default;
  ~CssTextDecorationInsetInterpolationType() = default;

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

#endif  // MITTO_STYLE_INTERPOLATION_CSS_TEXT_DECORATION_INSET_INTERPOLATION_TYPE_H_
