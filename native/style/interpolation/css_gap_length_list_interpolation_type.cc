// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_gap_length_list_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/interpolable_gap_data_auto_repeater.cc

#include "mitto/style/interpolation/css_gap_length_list_interpolation_type.h"

#include <stdint.h>

#include <memory>
#include <optional>
#include <utility>

#include "base/check_op.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_list.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/css_to_length_conversion_data.h"
#include "mitto/style/gap_data_list.h"
#include "mitto/style/interpolation/interpolable_gap_data.h"
#include "mitto/style/interpolation/interpolable_length.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/interpolation/length_property_functions.h"
#include "mitto/style/length.h"
#include "mitto/style/style_builder_converter.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

InterpolationValue CssGapLengthListInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  return InterpolableGapData::CreateNeutral(
      underlying,
      [](const InterpolableValue& width) -> std::unique_ptr<InterpolableValue> {
        return InterpolableLength::CreateNeutral();
      });
}

InterpolationValue CssGapLengthListInterpolationType::MaybeConvertStyle(
    const ComputedStyle& style,
    const InterpolationEnvironment& environment) const {
  // As Blink, which takes the pixels of an inherited width as they are.
  const float zoom =
      &style == environment.ParentStyle() ? 1 : style.EffectiveZoom();
  return InterpolableGapData::ConvertList<int>(
      environment.property().id() == CssPropertyId::kColumnRuleWidth
          ? style.ColumnRuleWidth()
          : style.RowRuleWidth(),
      [zoom](const int& width) -> std::unique_ptr<InterpolableValue> {
        return InterpolableLength::CreatePixels(width / zoom);
      });
}

InterpolationValue CssGapLengthListInterpolationType::MaybeConvertInitial(
    const InterpolationEnvironment& environment) const {
  // The initial style has the width, `medium`, in the pixels of the display.
  return InterpolableGapData::ConvertList<int>(
      GapDataList<int>(3),
      [](const int& width) -> std::unique_ptr<InterpolableValue> {
        return InterpolableLength::CreatePixels(width);
      });
}

InterpolationValue CssGapLengthListInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  if (!CssValueList::Is(value)) {
    return {};
  }
  StyleResolverState& state = environment.state();
  return InterpolableGapData::MaybeConvertCssValue(
      value, state.LengthConversionData(),
      [&environment](
          const CssValue& width) -> std::unique_ptr<InterpolableValue> {
        const auto* const keyword = DynamicTo<CssIdentifierValue>(&width);
        if (!keyword) {
          return InterpolableLength::MaybeConvertCssValue(width);
        }
        const std::optional<double> pixels = GetPixelsOfKeyword(
            environment.property().id(), keyword->value_id());
        return pixels ? InterpolableLength::CreatePixels(*pixels) : nullptr;
      },
      // As Blink, whose pixels of such a width are zoomed ones already.
      [&state](const CssValue& width) -> std::unique_ptr<InterpolableValue> {
        return InterpolableLength::CreatePixels(base::saturated_cast<uint16_t>(
            style_builder_converter::ConvertBorderWidth(state, width)));
      });
}

PairwiseInterpolationValue CssGapLengthListInterpolationType::MaybeMergeSingles(
    InterpolationValue start,
    InterpolationValue end) const {
  return InterpolableGapData::MaybeMerge(
      std::move(start), std::move(end),
      [](std::unique_ptr<InterpolableValue> start_width,
         std::unique_ptr<InterpolableValue> end_width) {
        return InterpolableLength::MaybeMerge(
            InterpolableLength::From(std::move(start_width)),
            InterpolableLength::From(std::move(end_width)));
      });
}

void CssGapLengthListInterpolationType::Composite(
    InterpolationValue& underlying,
    double underlying_fraction,
    InterpolationValue value,
    double interpolation_fraction) const {
  InterpolableGapData::Composite(
      underlying, underlying_fraction, std::move(value),
      [](InterpolableValue& width, double scale,
         const InterpolableValue& other) { width.ScaleAndAdd(scale, other); });
}

void CssGapLengthListInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  StyleResolverState& state = environment.state();
  const CssToLengthConversionData& resolver = state.LengthConversionData();
  GapDataList<int> widths = InterpolableGapData::CreateGapDataList<int>(
      value, [&resolver](const InterpolableValue& width) {
        return static_cast<int>(
            InterpolableLength::From(width)
                .CreateLength(resolver, Length::ValueRange::kNonNegative)
                .Pixels());
      });
  if (environment.property().id() == CssPropertyId::kColumnRuleWidth) {
    state.builder().SetColumnRuleWidth(std::move(widths));
  } else {
    DCHECK_EQ(environment.property().id(), CssPropertyId::kRowRuleWidth);
    state.builder().SetRowRuleWidth(std::move(widths));
  }
}

}  // namespace mitto
