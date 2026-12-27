// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_intrinsic_length_interpolation_type.cc

#include "mitto/style/interpolation/css_intrinsic_length_interpolation_type.h"

#include <optional>
#include <utility>

#include "base/check_op.h"
#include "base/memory/ref_counted.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/interpolation/interpolable_length.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/length.h"
#include "mitto/style/style_box_types.h"
#include "mitto/style/style_builder_converter.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

namespace {

class HasAutoValue final : public NonInterpolableValue {
 public:
  explicit HasAutoValue(bool has_auto) : has_auto_(has_auto) {}

  bool has_auto() const { return has_auto_; }

 private:
  ~HasAutoValue() override = default;

  const bool has_auto_;
};

bool HasAuto(const InterpolationValue& value) {
  return static_cast<const HasAutoValue&>(*value.non_interpolable_value)
      .has_auto();
}

// `none` goes over into nothing.
InterpolationValue ValueOf(const StyleIntrinsicLength& length, float zoom) {
  const std::optional<Length>& fixed = length.GetLength();
  if (!fixed) {
    return {};
  }
  return InterpolationValue(
      InterpolableLength::CreatePixels(fixed->Pixels() / zoom),
      base::MakeRefCounted<HasAutoValue>(length.HasAuto()));
}

}  // namespace

InterpolationValue CssIntrinsicLengthInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  return underlying ? InterpolationValue(InterpolableLength::CreateNeutral(),
                                         underlying.non_interpolable_value)
                    : InterpolationValue();
}

InterpolationValue CssIntrinsicLengthInterpolationType::MaybeConvertStyle(
    const ComputedStyle& style,
    const InterpolationEnvironment& environment) const {
  return ValueOf(
      environment.property().id() == CssPropertyId::kContainIntrinsicWidth
          ? style.ContainIntrinsicWidth()
          : style.ContainIntrinsicHeight(),
      style.EffectiveZoom());
}

InterpolationValue CssIntrinsicLengthInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  StyleResolverState& state = environment.state();
  return ValueOf(
      style_builder_converter::ConvertIntrinsicDimension(state, value),
      state.builder().EffectiveZoom());
}

PairwiseInterpolationValue
CssIntrinsicLengthInterpolationType::MaybeMergeSingles(
    InterpolationValue start,
    InterpolationValue end) const {
  if (HasAuto(start) != HasAuto(end)) {
    return {};
  }
  return PairwiseInterpolationValue(std::move(start.interpolable_value),
                                    std::move(end.interpolable_value),
                                    std::move(start.non_interpolable_value));
}

void CssIntrinsicLengthInterpolationType::Composite(
    InterpolationValue& underlying,
    double underlying_fraction,
    InterpolationValue value,
    double interpolation_fraction) const {
  underlying.interpolable_value->ScaleAndAdd(underlying_fraction,
                                             *value.interpolable_value);
}

void CssIntrinsicLengthInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  StyleResolverState& state = environment.state();
  StyleIntrinsicLength length(
      HasAuto(value), InterpolableLength::From(*value.interpolable_value)
                          .CreateLength(state.LengthConversionData(),
                                        Length::ValueRange::kNonNegative));
  if (environment.property().id() == CssPropertyId::kContainIntrinsicWidth) {
    state.builder().SetContainIntrinsicWidth(std::move(length));
  } else {
    DCHECK_EQ(environment.property().id(),
              CssPropertyId::kContainIntrinsicHeight);
    state.builder().SetContainIntrinsicHeight(std::move(length));
  }
}

}  // namespace mitto
