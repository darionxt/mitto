// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_font_size_adjust_interpolation_type.cc

#include "mitto/style/interpolation/css_font_size_adjust_interpolation_type.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <utility>

#include "base/memory/ref_counted.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_clamping.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/fonts/font_size_adjust.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/css_to_length_conversion_data.h"
#include "mitto/style/font_builder.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/style_builder_converter.h"
#include "mitto/style/style_font.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

namespace {

using SizeAdjust = StyleFontDescription::SizeAdjust;

// Two values go over into each other only if they are of the same metric.
class MetricValue final : public NonInterpolableValue {
 public:
  explicit MetricValue(SizeAdjust::Metric metric) : metric_(metric) {}

  SizeAdjust::Metric metric() const { return metric_; }

 private:
  ~MetricValue() override = default;

  const SizeAdjust::Metric metric_;
};

SizeAdjust::Metric MetricOf(const InterpolationValue& value) {
  return static_cast<const MetricValue&>(*value.non_interpolable_value)
      .metric();
}

// `none` goes over into nothing.
InterpolationValue ValueOf(const std::optional<SizeAdjust>& adjust) {
  if (!adjust) {
    return {};
  }
  // Blink's number for a `from-font` that waits for the font is -1, of which an
  // animation starts.
  constexpr float kFromFont = -1;
  return InterpolationValue(
      std::make_unique<InterpolableNumber>(adjust->value.value_or(kFromFont)),
      base::MakeRefCounted<MetricValue>(adjust->metric));
}

}  // namespace

InterpolationValue CssFontSizeAdjustInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  return underlying
             ? InterpolationValue(std::make_unique<InterpolableNumber>(0),
                                  underlying.non_interpolable_value)
             : InterpolationValue();
}

InterpolationValue CssFontSizeAdjustInterpolationType::MaybeConvertStyle(
    const ComputedStyle& style,
    const InterpolationEnvironment& environment) const {
  return ValueOf(style.GetFontDescription().size_adjust);
}

InterpolationValue CssFontSizeAdjustInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  StyleResolverState& state = environment.state();
  InterpolationValue result =
      ValueOf(style_builder_converter::ConvertFontSizeAdjust(state, value));
  const auto* const pair = DynamicTo<CssValuePair>(&value);
  if (const auto* const math =
          DynamicTo<CssMathFunctionValue>(pair ? &pair->Second() : &value)) {
    result.interpolable_value =
        InterpolableNumber::Convert(*math, state.LengthConversionData());
  }
  return result;
}

PairwiseInterpolationValue
CssFontSizeAdjustInterpolationType::MaybeMergeSingles(
    InterpolationValue start,
    InterpolationValue end) const {
  if (MetricOf(start) != MetricOf(end)) {
    return {};
  }
  return PairwiseInterpolationValue(std::move(start.interpolable_value),
                                    std::move(end.interpolable_value),
                                    std::move(start.non_interpolable_value));
}

void CssFontSizeAdjustInterpolationType::Composite(
    InterpolationValue& underlying,
    double underlying_fraction,
    InterpolationValue value,
    double interpolation_fraction) const {
  if (MetricOf(underlying) != MetricOf(value)) {
    underlying = std::move(value);
    return;
  }
  underlying.interpolable_value->ScaleAndAdd(underlying_fraction,
                                             *value.interpolable_value);
}

void CssFontSizeAdjustInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  const double number =
      static_cast<const InterpolableNumber&>(*value.interpolable_value).Value();
  environment.state().font_builder().Description().size_adjust = SizeAdjust{
      .metric = MetricOf(value), .value = ClampToFloat(std::max(number, 0.0))};
}

}  // namespace mitto
