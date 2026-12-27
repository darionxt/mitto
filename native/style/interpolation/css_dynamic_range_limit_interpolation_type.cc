// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_dynamic_range_limit_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/interpolable_dynamic_range_limit.h
// Upstream: third_party/blink/renderer/core/animation/interpolable_dynamic_range_limit.cc

#include "mitto/style/interpolation/css_dynamic_range_limit_interpolation_type.h"

#include <memory>

#include "mitto/css/css_value.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/style_builder_paint_converter.h"
#include "mitto/style/style_paint_types.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

namespace {

class InterpolableDynamicRangeLimit final : public InterpolableValue {
 public:
  explicit InterpolableDynamicRangeLimit(const DynamicRangeLimit& limit)
      : limit_(limit) {}
  ~InterpolableDynamicRangeLimit() override = default;

  static const DynamicRangeLimit& LimitOf(const InterpolableValue& value) {
    return static_cast<const InterpolableDynamicRangeLimit&>(value).limit_;
  }

  // InterpolableValue:
  std::unique_ptr<InterpolableValue> Clone() const override {
    return std::make_unique<InterpolableDynamicRangeLimit>(limit_);
  }
  std::unique_ptr<InterpolableValue> Interpolate(
      const InterpolableValue& to,
      double progress) const override {
    const DynamicRangeLimit& to_limit = LimitOf(to);
    // A dynamic-range-limit-mix() has no more than all of a limit.
    if (progress <= 0 || limit_ == to_limit) {
      return Clone();
    }
    if (progress >= 1) {
      return to.Clone();
    }
    const auto mix = [progress](float from_mix, float to_mix) {
      return static_cast<float>((1 - progress) * from_mix + progress * to_mix);
    };
    return std::make_unique<InterpolableDynamicRangeLimit>(DynamicRangeLimit{
        .standard_mix = mix(limit_.standard_mix, to_limit.standard_mix),
        .constrained_mix =
            mix(limit_.constrained_mix, to_limit.constrained_mix)});
  }
  // Limits do not add up, so `other` takes the place of this one.
  void ScaleAndAdd(double scale, const InterpolableValue& other) override {
    limit_ = LimitOf(other);
  }

 private:
  DynamicRangeLimit limit_;
};

InterpolationValue ValueOf(const DynamicRangeLimit& limit) {
  return InterpolationValue(
      std::make_unique<InterpolableDynamicRangeLimit>(limit));
}

}  // namespace

InterpolationValue CssDynamicRangeLimitInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  return ValueOf(DynamicRangeLimit());
}

InterpolationValue CssDynamicRangeLimitInterpolationType::MaybeConvertStyle(
    const ComputedStyle& style,
    const InterpolationEnvironment& environment) const {
  return ValueOf(style.GetDynamicRangeLimit());
}

InterpolationValue CssDynamicRangeLimitInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  return ValueOf(style_builder_converter::ConvertDynamicRangeLimit(
      environment.state(), value));
}

void CssDynamicRangeLimitInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  environment.state().builder().SetDynamicRangeLimit(
      InterpolableDynamicRangeLimit::LimitOf(*value.interpolable_value));
}

}  // namespace mitto
