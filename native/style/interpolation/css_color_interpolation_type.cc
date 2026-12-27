// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/interpolation/css_color_interpolation_type.h"

#include <memory>
#include <optional>
#include <utility>

#include "base/memory/ref_counted.h"
#include "mitto/css/color.h"
#include "mitto/css/css_color_values.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/style_color.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/interpolation/color_property_functions.h"
#include "mitto/style/interpolation/interpolable_color.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/style_builder.h"
#include "mitto/style/style_builder_converter.h"
#include "mitto/style/style_color.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

namespace {

InterpolableColor& ToColor(const InterpolationValue& value) {
  return static_cast<InterpolableColor&>(*value.interpolable_value);
}

InterpolationValue ValueOf(const StyleColor& color,
                           const InterpolationEnvironment& environment) {
  return InterpolationValue(std::make_unique<InterpolableColor>(
      color, GetCurrentColorFor(environment.property().id(),
                                environment.state().builder())));
}

// Whether `value` is one of the functions that Blink's
// MaybeCreateInterpolableColor() takes, which a color function with a channel
// that waits for the element, such as rgb(calc(1em / 1px) 0 0), is not.
bool IsInterpolableColorFunction(const CssValue& value) {
  return CssLightDarkValuePair::Is(value) || CssAlphaColorValue::Is(value) ||
         CssColorMixValue::Is(value) || CssRelativeColorValue::Is(value) ||
         CssContrastColorValue::Is(value);
}

}  // namespace

// static
std::optional<StyleColor> CssColorInterpolationType::MaybeConvertColor(
    const CssValue& value,
    const InterpolationEnvironment& environment) {
  if (const auto* const color = DynamicTo<CssColor>(&value)) {
    return StyleColor(color->Value());
  }
  const auto* const identifier = DynamicTo<CssIdentifierValue>(&value);
  if (identifier ? !IsColorKeyword(identifier->value_id())
                 : !IsInterpolableColorFunction(value)) {
    return std::nullopt;
  }
  return style_builder_converter::ConvertStyleColor(environment.state(), value);
}

InterpolationValue CssColorInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  return InterpolationValue(
      std::make_unique<InterpolableColor>(Color::kTransparent));
}

InterpolationValue CssColorInterpolationType::MaybeConvertStyle(
    const ComputedStyle& style,
    const InterpolationEnvironment& environment) const {
  const std::optional<StyleColor> color =
      GetColorOf(environment.property().id(), style);
  return color ? ValueOf(*color, environment) : InterpolationValue();
}

InterpolationValue CssColorInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  const auto* const identifier = DynamicTo<CssIdentifierValue>(&value);
  if (identifier && identifier->value_id() == CssValueId::kCurrentcolor &&
      environment.property().id() == CssPropertyId::kColor) {
    // As in Blink, a function with currentcolor in it does not come here, and
    // takes the element's own color.
    const ComputedStyle* const parent_style = environment.ParentStyle();
    return parent_style ? MaybeConvertStyle(*parent_style, environment)
                        : InterpolationValue();
  }
  const std::optional<StyleColor> color = MaybeConvertColor(value, environment);
  return color ? ValueOf(*color, environment) : InterpolationValue();
}

PairwiseInterpolationValue CssColorInterpolationType::MaybeMergeSingles(
    InterpolationValue start,
    InterpolationValue end) const {
  InterpolableColor::MakeCompatible(ToColor(start), ToColor(end));
  return PairwiseInterpolationValue(std::move(start.interpolable_value),
                                    std::move(end.interpolable_value));
}

void CssColorInterpolationType::Composite(InterpolationValue& underlying,
                                          double underlying_fraction,
                                          InterpolationValue value,
                                          double interpolation_fraction) const {
  InterpolableColor::MakeCompatibleToComposite(ToColor(underlying),
                                               ToColor(value));
  ToColor(underlying).Composite(underlying_fraction, ToColor(value));
}

void CssColorInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  ApplyProperty(environment.property(),
                *base::MakeRefCounted<CssColor>(ToColor(value).Resolve()),
                environment.state());
}

}  // namespace mitto
