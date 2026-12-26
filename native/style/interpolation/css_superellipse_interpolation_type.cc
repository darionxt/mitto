// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_superellipse_interpolation_type.cc

#include "mitto/style/interpolation/css_superellipse_interpolation_type.h"

#include <cmath>
#include <memory>

#include "base/memory/ref_counted.h"
#include "mitto/css/css_box_values.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/style_box_types.h"
#include "mitto/style/style_builder.h"
#include "mitto/style/style_builder_converter.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

namespace {

// https://drafts.csswg.org/css-borders-4/#corner-shape-interpolation

constexpr double kNotch = 0;
constexpr double kSquare = 1;

double HalfCornerOf(double parameter) {
  // Superellipse::kHighCurvatureThreshold
  constexpr double kStraight = 16;
  if (parameter >= kStraight) {
    return kSquare;
  }
  if (parameter <= -kStraight) {
    return kNotch;
  }
  const double convex_half_corner =
      std::pow(0.5, std::pow(0.5, std::abs(parameter)));
  return parameter >= 0 ? convex_half_corner : 1 - convex_half_corner;
}

Superellipse ShapeOf(double half_corner) {
  if (half_corner <= kNotch) {
    return Superellipse::Notch();
  }
  if (half_corner >= kSquare) {
    return Superellipse::Square();
  }
  const bool is_convex = half_corner > 0.5;
  const double log_half = std::log(0.5);
  const double convex_half_corner = is_convex ? half_corner : 1 - half_corner;
  // The logarithm to the base of 1/2, twice.
  const double parameter =
      std::log(std::log(convex_half_corner) / log_half) / log_half;
  return Superellipse(is_convex ? parameter : -parameter);
}

}  // namespace

InterpolationValue CssSuperellipseInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  return InterpolationValue(std::make_unique<InterpolableNumber>(0));
}

InterpolationValue CssSuperellipseInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  return InterpolationValue(std::make_unique<InterpolableNumber>(HalfCornerOf(
      style_builder_converter::ConvertCornerShape(environment.state(), value)
          .Parameter())));
}

void CssSuperellipseInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  const Superellipse shape =
      ShapeOf(static_cast<const InterpolableNumber&>(*value.interpolable_value)
                  .Value());
  ApplyProperty(
      environment.property(),
      *base::MakeRefCounted<CssSuperellipseValue>(
          CssNumericLiteralValue::Create(shape.Parameter(), CssUnit::kNumber)),
      environment.state());
}

}  // namespace mitto
