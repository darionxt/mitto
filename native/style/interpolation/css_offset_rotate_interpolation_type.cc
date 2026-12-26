// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_offset_rotate_interpolation_type.cc

#include "mitto/style/interpolation/css_offset_rotate_interpolation_type.h"

#include <memory>
#include <utility>

#include "base/memory/ref_counted.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_clamping.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/style_builder.h"
#include "mitto/style/style_builder_paint_converter.h"
#include "mitto/style/style_paint_types.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

namespace {

// Whether the angle is one from the direction of the path, which only goes over
// into another such one.
class IsAutoValue final : public NonInterpolableValue {
 public:
  explicit IsAutoValue(bool is_auto) : is_auto_(is_auto) {}

  bool is_auto() const { return is_auto_; }

 private:
  ~IsAutoValue() override = default;

  const bool is_auto_;
};

bool IsAuto(const InterpolationValue& value) {
  return static_cast<const IsAutoValue&>(*value.non_interpolable_value)
      .is_auto();
}

InterpolationValue ValueOf(const StyleOffsetRotation& rotation) {
  return InterpolationValue(
      std::make_unique<InterpolableNumber>(rotation.angle),
      base::MakeRefCounted<IsAutoValue>(rotation.is_auto));
}

}  // namespace

InterpolationValue CssOffsetRotateInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  return ValueOf({.angle = 0, .is_auto = IsAuto(underlying)});
}

InterpolationValue CssOffsetRotateInterpolationType::MaybeConvertStyle(
    const ComputedStyle& style,
    const InterpolationEnvironment& environment) const {
  return ValueOf(style.OffsetRotate());
}

InterpolationValue CssOffsetRotateInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  return ValueOf(
      style_builder_converter::ConvertOffsetRotate(environment.state(), value));
}

PairwiseInterpolationValue CssOffsetRotateInterpolationType::MaybeMergeSingles(
    InterpolationValue start,
    InterpolationValue end) const {
  if (IsAuto(start) != IsAuto(end)) {
    return {};
  }
  return PairwiseInterpolationValue(std::move(start.interpolable_value),
                                    std::move(end.interpolable_value),
                                    std::move(start.non_interpolable_value));
}

void CssOffsetRotateInterpolationType::Composite(
    InterpolationValue& underlying,
    double underlying_fraction,
    InterpolationValue value,
    double interpolation_fraction) const {
  if (IsAuto(underlying) != IsAuto(value)) {
    underlying = std::move(value);
    return;
  }
  underlying.interpolable_value->ScaleAndAdd(underlying_fraction,
                                             *value.interpolable_value);
}

void CssOffsetRotateInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  const double angle = ClampCssAngle(
      static_cast<const InterpolableNumber&>(*value.interpolable_value)
          .Value());
  environment.state().builder().SetOffsetRotate(StyleOffsetRotation{
      .angle = static_cast<float>(angle), .is_auto = IsAuto(value)});
}

}  // namespace mitto
