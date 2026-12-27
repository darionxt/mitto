// Copyright 2016 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_image_interpolation_type.cc

#include "mitto/style/interpolation/css_image_interpolation_type.h"

#include <utility>

#include "base/notreached.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/interpolation/interpolable_image.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/style_builder.h"
#include "mitto/style/style_image.h"

namespace mitto {

namespace {

constexpr auto kKinds = InterpolableImage::Kinds::kUrlsAndGradients;

const StyleImage* ImageOf(CssPropertyId property_id,
                          const ComputedStyle& style) {
  switch (property_id) {
    case CssPropertyId::kBorderImageSource:
      return style.BorderImageSource();
    case CssPropertyId::kListStyleImage:
      return style.ListStyleImage();
    case CssPropertyId::kWebkitMaskBoxImageSource:
      return style.MaskBoxImageSource();
    default:
      NOTREACHED();
  }
}

}  // namespace

InterpolationValue CssImageInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  return underlying ? InterpolationValue(underlying.interpolable_value->Clone())
                    : InterpolationValue();
}

InterpolationValue CssImageInterpolationType::MaybeConvertStyle(
    const ComputedStyle& style,
    const InterpolationEnvironment& environment) const {
  return InterpolationValue(InterpolableImage::MaybeConvertStyleImage(
      ImageOf(environment.property().id(), style), kKinds));
}

InterpolationValue CssImageInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  return InterpolationValue(
      InterpolableImage::MaybeConvertCssValue(value, kKinds));
}

PairwiseInterpolationValue CssImageInterpolationType::MaybeMergeSingles(
    InterpolationValue start,
    InterpolationValue end) const {
  return InterpolableImage::MaybeMerge(std::move(start.interpolable_value),
                                       std::move(end.interpolable_value));
}

void CssImageInterpolationType::Composite(InterpolationValue& underlying,
                                          double underlying_fraction,
                                          InterpolationValue value,
                                          double interpolation_fraction) const {
  underlying = std::move(value);
}

void CssImageInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  ApplyProperty(
      environment.property(),
      *InterpolableImage::From(*value.interpolable_value).CreateCssValue(),
      environment.state());
}

}  // namespace mitto
