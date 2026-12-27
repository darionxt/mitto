// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_aspect_ratio_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/interpolable_aspect_ratio.cc

#include "mitto/style/interpolation/css_aspect_ratio_interpolation_type.h"

#include <cmath>
#include <memory>
#include <utility>

#include "base/memory/ref_counted.h"
#include "mitto/css/css_value.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/style_box_types.h"
#include "mitto/style/style_builder_converter.h"
#include "mitto/style/style_resolver_state.h"
#include "ui/gfx/geometry/size_f.h"

namespace mitto {

namespace {

class RatioTypeValue final : public NonInterpolableValue {
 public:
  explicit RatioTypeValue(EAspectRatioType type) : type_(type) {}

  EAspectRatioType type() const { return type_; }

 private:
  ~RatioTypeValue() override = default;

  const EAspectRatioType type_;
};

EAspectRatioType TypeOf(const InterpolationValue& value) {
  return static_cast<const RatioTypeValue&>(*value.non_interpolable_value)
      .type();
}

// The logarithm of the ratio goes over:
// https://drafts.csswg.org/css-values-4/#combine-ratio
InterpolationValue ValueOf(const StyleAspectRatio& ratio) {
  if (ratio.IsAuto()) {
    return {};
  }
  const gfx::SizeF& size = ratio.GetRatio();
  return InterpolationValue(
      std::make_unique<InterpolableNumber>(
          std::log(size.width() / size.height())),
      base::MakeRefCounted<RatioTypeValue>(ratio.GetType()));
}

}  // namespace

InterpolationValue CssAspectRatioInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  return underlying
             ? InterpolationValue(std::make_unique<InterpolableNumber>(0),
                                  underlying.non_interpolable_value)
             : InterpolationValue();
}

InterpolationValue CssAspectRatioInterpolationType::MaybeConvertStyle(
    const ComputedStyle& style,
    const InterpolationEnvironment& environment) const {
  return ValueOf(style.AspectRatio());
}

InterpolationValue CssAspectRatioInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  return ValueOf(
      style_builder_converter::ConvertAspectRatio(environment.state(), value));
}

PairwiseInterpolationValue CssAspectRatioInterpolationType::MaybeMergeSingles(
    InterpolationValue start,
    InterpolationValue end) const {
  if (TypeOf(start) != TypeOf(end)) {
    return {};
  }
  return PairwiseInterpolationValue(std::move(start.interpolable_value),
                                    std::move(end.interpolable_value),
                                    std::move(start.non_interpolable_value));
}

void CssAspectRatioInterpolationType::Composite(
    InterpolationValue& underlying,
    double underlying_fraction,
    InterpolationValue value,
    double interpolation_fraction) const {
  underlying.interpolable_value->ScaleAndAdd(underlying_fraction,
                                             *value.interpolable_value);
}

void CssAspectRatioInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  const double logarithm =
      static_cast<const InterpolableNumber&>(*value.interpolable_value).Value();
  environment.state().builder().SetAspectRatio(StyleAspectRatio(
      TypeOf(value),
      gfx::SizeF(static_cast<float>(std::exp(logarithm)), /*height=*/1)));
}

}  // namespace mitto
