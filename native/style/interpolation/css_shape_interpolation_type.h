// Copyright 2016 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The types of the shapes of clip-path, object-view-box, offset-path and
// shape-outside.
//
// Upstream: third_party/blink/renderer/core/animation/css_basic_shape_interpolation_type.h
// Upstream: third_party/blink/renderer/core/animation/css_shape_interpolation_type.h

#ifndef MITTO_STYLE_INTERPOLATION_CSS_SHAPE_INTERPOLATION_TYPE_H_
#define MITTO_STYLE_INTERPOLATION_CSS_SHAPE_INTERPOLATION_TYPE_H_

#include "mitto/style/interpolation/css_interpolation_type.h"

namespace mitto {

class CssShapeInterpolationType final : public CssInterpolationType {
 public:
  enum class Shapes {
    // Such as circle().
    kBasic,
    // shape(), and path() where it goes over into one.
    kCommands,
  };

  explicit constexpr CssShapeInterpolationType(Shapes shapes)
      : shapes_(shapes) {}
  ~CssShapeInterpolationType() = default;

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

  const Shapes shapes_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_INTERPOLATION_CSS_SHAPE_INTERPOLATION_TYPE_H_
