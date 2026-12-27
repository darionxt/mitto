// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_gap_color_list_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/interpolable_gap_data_auto_repeater.cc

#include "mitto/style/interpolation/css_gap_color_list_interpolation_type.h"

#include <memory>
#include <optional>
#include <utility>

#include "base/check_op.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/css_to_length_conversion_data.h"
#include "mitto/style/gap_data_list.h"
#include "mitto/style/interpolation/color_property_functions.h"
#include "mitto/style/interpolation/css_color_interpolation_type.h"
#include "mitto/style/interpolation/interpolable_color.h"
#include "mitto/style/interpolation/interpolable_gap_data.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/style_builder_converter.h"
#include "mitto/style/style_color.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

namespace {

InterpolableColor& ToColor(InterpolableValue& value) {
  return static_cast<InterpolableColor&>(value);
}

const InterpolableColor& ToColor(const InterpolableValue& value) {
  return static_cast<const InterpolableColor&>(value);
}

std::unique_ptr<InterpolableValue> ValueOf(
    const StyleColor& color,
    const InterpolationEnvironment& environment) {
  return std::make_unique<InterpolableColor>(
      color, GetCurrentColorFor(environment.property().id(),
                                environment.state().builder()));
}

}  // namespace

InterpolationValue CssGapColorListInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  return InterpolableGapData::CreateNeutral(
      underlying,
      [](const InterpolableValue& color) -> std::unique_ptr<InterpolableValue> {
        return ToColor(color).CreateNeutral();
      });
}

InterpolationValue CssGapColorListInterpolationType::MaybeConvertStyle(
    const ComputedStyle& style,
    const InterpolationEnvironment& environment) const {
  return InterpolableGapData::ConvertList<StyleColor>(
      environment.property().id() == CssPropertyId::kColumnRuleColor
          ? style.ColumnRuleColor()
          : style.RowRuleColor(),
      [&environment](const StyleColor& color) {
        return ValueOf(color, environment);
      });
}

InterpolationValue CssGapColorListInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  StyleResolverState& state = environment.state();
  return InterpolableGapData::MaybeConvertCssValue(
      value, state.LengthConversionData(),
      [&environment](
          const CssValue& color_value) -> std::unique_ptr<InterpolableValue> {
        const std::optional<StyleColor> color =
            CssColorInterpolationType::MaybeConvertColor(color_value,
                                                         environment);
        return color ? ValueOf(*color, environment) : nullptr;
      },
      [&environment, &state](const CssValue& color_value) {
        return ValueOf(
            style_builder_converter::ConvertStyleColor(state, color_value),
            environment);
      });
}

PairwiseInterpolationValue CssGapColorListInterpolationType::MaybeMergeSingles(
    InterpolationValue start,
    InterpolationValue end) const {
  return InterpolableGapData::MaybeMerge(
      std::move(start), std::move(end),
      [](std::unique_ptr<InterpolableValue> start_color,
         std::unique_ptr<InterpolableValue> end_color) {
        InterpolableColor::MakeCompatible(ToColor(*start_color),
                                          ToColor(*end_color));
        return PairwiseInterpolationValue(std::move(start_color),
                                          std::move(end_color));
      });
}

void CssGapColorListInterpolationType::Composite(
    InterpolationValue& underlying,
    double underlying_fraction,
    InterpolationValue value,
    double interpolation_fraction) const {
  InterpolableGapData::Composite(
      underlying, underlying_fraction, std::move(value),
      [](InterpolableValue& color, double scale,
         const InterpolableValue& other) {
        ToColor(color).Composite(scale, ToColor(other));
      });
}

void CssGapColorListInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  GapDataList<StyleColor> colors =
      InterpolableGapData::CreateGapDataList<StyleColor>(
          value, [](const InterpolableValue& color) {
            return StyleColor(ToColor(color).Resolve());
          });
  ComputedStyleBuilder& builder = environment.state().builder();
  if (environment.property().id() == CssPropertyId::kColumnRuleColor) {
    builder.SetColumnRuleColor(std::move(colors));
  } else {
    DCHECK_EQ(environment.property().id(), CssPropertyId::kRowRuleColor);
    builder.SetRowRuleColor(std::move(colors));
  }
}

}  // namespace mitto
