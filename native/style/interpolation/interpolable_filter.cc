// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/interpolable_filter.cc

#include "mitto/style/interpolation/interpolable_filter.h"

#include <algorithm>
#include <utility>
#include <variant>

#include "base/check_op.h"
#include "mitto/css/css_function_value.h"
#include "mitto/css/css_math_expression.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_text_values.h"
#include "mitto/css/css_uri_value.h"
#include "mitto/css/css_value_clamping.h"
#include "mitto/style/css_length_conversion.h"
#include "mitto/style/css_to_length_conversion_data.h"
#include "mitto/style/interpolation/color_property_functions.h"
#include "mitto/style/interpolation/interpolable_length.h"
#include "mitto/style/interpolation/interpolable_shadow.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/length.h"
#include "mitto/style/shadow_list.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

namespace {

double NumberOf(const InterpolableValue& value) {
  return static_cast<const InterpolableNumber&>(value).Value();
}

// The number that a `function` with one has to change nothing.
double NeutralNumberOf(CssValueId function) {
  switch (function) {
    case CssValueId::kBrightness:
    case CssValueId::kContrast:
    case CssValueId::kOpacity:
    case CssValueId::kSaturate:
      return 1;
    default:
      return 0;
  }
}

// The number that a page gives a function, which may be out of the function's
// range: only what comes of the keyframes is brought into it.
double ConvertNumber(const CssPrimitiveValue& value,
                     const CssLengthResolver& resolver) {
  const auto* const math = DynamicTo<CssMathFunctionValue>(&value);
  const double number = math ? math->function().ComputeUnclampedValue(resolver)
                             : value.ComputeValueInCanonicalUnit(resolver);
  return ClampCssNumber(value.IsPercentage() ? number / 100 : number);
}

double ClampNumber(CssValueId function, double number) {
  switch (function) {
    case CssValueId::kBrightness:
    case CssValueId::kContrast:
    case CssValueId::kSaturate:
      return std::max(number, 0.0);
    case CssValueId::kHueRotate:
      return number;
    default:
      return std::clamp(number, 0.0, 1.0);
  }
}

}  // namespace

InterpolableFilter::InterpolableFilter(CssValueId function,
                                       std::unique_ptr<InterpolableValue> value)
    : function_(function), value_(std::move(value)) {
  DCHECK(value_);
}

InterpolableFilter::~InterpolableFilter() = default;

// static
std::unique_ptr<InterpolableFilter> InterpolableFilter::MaybeConvertCssValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) {
  if (CssUriValue::Is(value)) {
    return nullptr;
  }
  const auto& filter = To<CssFunctionValue>(value);
  const CssValueId function = filter.FunctionType();
  if (function == CssValueId::kDropShadow) {
    std::unique_ptr<InterpolableShadow> shadow =
        InterpolableShadow::MaybeConvertCssValue(
            To<CssShadowValue>(filter.First()), environment);
    return shadow ? std::make_unique<InterpolableFilter>(function,
                                                         std::move(shadow))
                  : nullptr;
  }
  const CssPrimitiveValue* const argument =
      filter.size() ? &To<CssPrimitiveValue>(filter.First()) : nullptr;
  if (function == CssValueId::kBlur) {
    return std::make_unique<InterpolableFilter>(
        function, argument ? InterpolableLength::MaybeConvertCssValue(*argument)
                           : InterpolableLength::CreateNeutral());
  }
  const CssToLengthConversionData& conversion =
      environment.state().LengthConversionData();
  double number = function == CssValueId::kHueRotate ? 0 : 1;
  if (argument && function == CssValueId::kHueRotate) {
    number = ComputeDegrees(*argument, conversion);
  } else if (argument) {
    number = ConvertNumber(*argument, conversion);
  }
  return std::make_unique<InterpolableFilter>(
      function, std::make_unique<InterpolableNumber>(number));
}

// static
std::unique_ptr<InterpolableFilter> InterpolableFilter::MaybeConvertOperation(
    const FilterOperation& operation,
    float zoom,
    const InterpolationEnvironment& environment) {
  std::unique_ptr<InterpolableValue> value;
  if (const auto* const number = std::get_if<double>(&operation.value)) {
    value = std::make_unique<InterpolableNumber>(*number);
  } else if (const auto* const radius = std::get_if<Length>(&operation.value)) {
    value = InterpolableLength::CreatePixels(radius->Pixels() / zoom);
  } else if (const auto* const shadow =
                 std::get_if<ShadowData>(&operation.value)) {
    value = std::make_unique<InterpolableShadow>(
        *shadow, zoom,
        GetCurrentColorFor(environment.property().id(),
                           environment.state().builder()));
  } else {
    return nullptr;
  }
  return std::make_unique<InterpolableFilter>(operation.function,
                                              std::move(value));
}

// static
InterpolableFilter& InterpolableFilter::From(InterpolableValue& value) {
  return static_cast<InterpolableFilter&>(value);
}

// static
const InterpolableFilter& InterpolableFilter::From(
    const InterpolableValue& value) {
  return static_cast<const InterpolableFilter&>(value);
}

// static
bool InterpolableFilter::AreCompatible(const InterpolableFilter& a,
                                       const InterpolableFilter& b) {
  return a.function_ == b.function_;
}

// static
bool InterpolableFilter::MakeCompatible(InterpolableFilter& a,
                                        InterpolableFilter& b) {
  if (!AreCompatible(a, b)) {
    return false;
  }
  return a.function_ != CssValueId::kDropShadow ||
         InterpolableShadow::MakeCompatible(
             InterpolableShadow::From(*a.value_),
             InterpolableShadow::From(*b.value_));
}

std::unique_ptr<InterpolableFilter> InterpolableFilter::CreateNeutral() const {
  std::unique_ptr<InterpolableValue> value;
  switch (function_) {
    case CssValueId::kBlur:
      value = InterpolableLength::CreateNeutral();
      break;
    case CssValueId::kDropShadow:
      value = InterpolableShadow::From(*value_).CreateNeutral();
      break;
    default:
      value = std::make_unique<InterpolableNumber>(NeutralNumberOf(function_));
  }
  return std::make_unique<InterpolableFilter>(function_, std::move(value));
}

FilterOperation InterpolableFilter::CreateOperation(
    const CssToLengthConversionData& conversion) const {
  switch (function_) {
    case CssValueId::kBlur:
      return FilterOperation(function_,
                             InterpolableLength::From(*value_).CreateLength(
                                 conversion, Length::ValueRange::kNonNegative));
    case CssValueId::kDropShadow:
      return FilterOperation(
          function_,
          InterpolableShadow::From(*value_).CreateShadowData(conversion));
    default:
      return FilterOperation(function_,
                             ClampNumber(function_, NumberOf(*value_)));
  }
}

std::unique_ptr<InterpolableValue> InterpolableFilter::Clone() const {
  return std::make_unique<InterpolableFilter>(function_, value_->Clone());
}

std::unique_ptr<InterpolableValue> InterpolableFilter::Interpolate(
    const InterpolableValue& to,
    double progress) const {
  const InterpolableFilter& to_filter = From(to);
  DCHECK_EQ(function_, to_filter.function_);
  return std::make_unique<InterpolableFilter>(
      function_, value_->Interpolate(*to_filter.value_, progress));
}

void InterpolableFilter::ScaleAndAdd(double scale,
                                     const InterpolableValue& other) {
  const InterpolableFilter& other_filter = From(other);
  DCHECK_EQ(function_, other_filter.function_);
  const double neutral = NeutralNumberOf(function_);
  if (neutral == 0) {
    value_->ScaleAndAdd(scale, *other_filter.value_);
    return;
  }
  value_ = std::make_unique<InterpolableNumber>(
      (NumberOf(*value_) - neutral) * scale + NumberOf(*other_filter.value_));
}

}  // namespace mitto
