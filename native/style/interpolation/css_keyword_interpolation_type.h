// Copyright 2015 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The type of the properties whose keywords give way to each other at another
// time than halfway: content-visibility, display, overlay and visibility.
//
// Upstream: third_party/blink/renderer/core/animation/css_content_visibility_interpolation_type.h
// Upstream: third_party/blink/renderer/core/animation/css_content_visibility_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/css_display_interpolation_type.h
// Upstream: third_party/blink/renderer/core/animation/css_display_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/css_overlay_interpolation_type.h
// Upstream: third_party/blink/renderer/core/animation/css_overlay_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/css_visibility_interpolation_type.h
// Upstream: third_party/blink/renderer/core/animation/css_visibility_interpolation_type.cc

#ifndef MITTO_STYLE_INTERPOLATION_CSS_KEYWORD_INTERPOLATION_TYPE_H_
#define MITTO_STYLE_INTERPOLATION_CSS_KEYWORD_INTERPOLATION_TYPE_H_

#include "mitto/css/css_property_id.h"
#include "mitto/style/interpolation/css_interpolation_type.h"

namespace mitto {

class CssKeywordInterpolationType final : public CssInterpolationType {
 public:
  constexpr explicit CssKeywordInterpolationType(CssPropertyId property_id)
      : property_id_(property_id) {}
  ~CssKeywordInterpolationType() = default;

  // InterpolationType:
  bool IsDiscrete(const PairwiseInterpolationValue& pair) const override;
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

  const CssPropertyId property_id_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_INTERPOLATION_CSS_KEYWORD_INTERPOLATION_TYPE_H_
