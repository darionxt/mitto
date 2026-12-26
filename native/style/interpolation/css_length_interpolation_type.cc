// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/interpolation/css_length_interpolation_type.h"

#include <memory>
#include <optional>
#include <utility>

#include "base/memory/ptr_util.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_value.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/css_length_value.h"
#include "mitto/style/interpolation/interpolable_length.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/length_property_functions.h"
#include "mitto/style/length.h"
#include "mitto/style/style_builder.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

namespace {

InterpolableLength& ToLength(InterpolableValue& value) {
  return static_cast<InterpolableLength&>(value);
}

const InterpolableLength& ToLength(const InterpolableValue& value) {
  return static_cast<const InterpolableLength&>(value);
}

std::unique_ptr<InterpolableLength> TakeLength(InterpolationValue value) {
  return base::WrapUnique(
      static_cast<InterpolableLength*>(value.interpolable_value.release()));
}

float ZoomOf(CssPropertyId property_id, const ComputedStyleGetters& style) {
  return IsZoomedLength(property_id) ? style.EffectiveZoom() : 1;
}

}  // namespace

InterpolationValue CssLengthInterpolationType::MaybeConvertUnderlyingValue(
    InterpolationEnvironment& environment) const {
  InterpolationValue value =
      CssInterpolationType::MaybeConvertUnderlyingValue(environment);
  if (value) {
    ToLength(*value.interpolable_value)
        .SetInterpolateSize(environment.base_style().InterpolateSize());
  }
  return value;
}

InterpolationValue CssLengthInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  return InterpolationValue(InterpolableLength::CreateNeutral());
}

InterpolationValue CssLengthInterpolationType::MaybeConvertStyle(
    const ComputedStyle& style,
    const InterpolationEnvironment& environment) const {
  const CssPropertyId property_id = environment.property().id();
  const std::optional<Length> length = GetLengthOf(property_id, style);
  return length ? InterpolationValue(InterpolableLength::MaybeConvertLength(
                      *length, property_id, ZoomOf(property_id, style),
                      environment.state().builder().InterpolateSize()))
                : InterpolationValue();
}

InterpolationValue CssLengthInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  const auto* const identifier = DynamicTo<CssIdentifierValue>(&value);
  if (!identifier) {
    return InterpolationValue(InterpolableLength::MaybeConvertCssValue(value));
  }
  const CssPropertyId property_id = environment.property().id();
  const CssValueId keyword = identifier->value_id();
  if (IsInterpolableSizeKeyword(property_id, keyword)) {
    return InterpolationValue(InterpolableLength::CreateKeyword(
        keyword, environment.state().builder().InterpolateSize()));
  }
  const std::optional<double> pixels = GetPixelsOfKeyword(property_id, keyword);
  return pixels ? InterpolationValue(InterpolableLength::CreatePixels(*pixels))
                : InterpolationValue();
}

InterpolationValue CssLengthInterpolationType::AddBeforeInterpolation(
    InterpolationValue value,
    const InterpolationValue& underlying) const {
  if (!underlying) {
    return value;
  }
  InterpolableLength& length = ToLength(*value.interpolable_value);
  const InterpolableLength& underlying_length =
      ToLength(*underlying.interpolable_value);
  if (length.IsNeutral()) {
    return InterpolationValue(underlying_length.Clone());
  }
  if (InterpolableLength::CanMerge(underlying_length, length)) {
    length.Add(underlying_length);
  }
  return value;
}

PairwiseInterpolationValue CssLengthInterpolationType::MaybeMergeSingles(
    InterpolationValue start,
    InterpolationValue end) const {
  return InterpolableLength::MaybeMerge(TakeLength(std::move(start)),
                                        TakeLength(std::move(end)));
}

void CssLengthInterpolationType::Composite(
    InterpolationValue& underlying,
    double underlying_fraction,
    InterpolationValue value,
    double interpolation_fraction) const {
  // AddBeforeInterpolation() has added what is underneath.
  underlying = std::move(value);
}

void CssLengthInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  const CssPropertyId property_id = environment.property().id();
  StyleResolverState& state = environment.state();
  const float zoom = ZoomOf(property_id, state.builder());
  const Length length =
      ToLength(*value.interpolable_value)
          .CreateLength(state.LengthConversionData().CopyWithAdjustedZoom(zoom),
                        LengthRangeOf(property_id));
  ApplyProperty(environment.property(), *CssValueOfLength(length, zoom), state);
}

}  // namespace mitto
