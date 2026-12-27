// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/interpolation/interpolable_value.h"

#include "mitto/css/css_math_expression.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value_clamping.h"

namespace mitto {

namespace {

const InterpolableNumber& ToNumber(const InterpolableValue& value) {
  return static_cast<const InterpolableNumber&>(value);
}

}  // namespace

InterpolableValue::InterpolableValue() = default;

InterpolableValue::~InterpolableValue() = default;

InterpolableNumber::InterpolableNumber(double value) : value_(value) {}

InterpolableNumber::~InterpolableNumber() = default;

// static
std::unique_ptr<InterpolableNumber> InterpolableNumber::Convert(
    const CssPrimitiveValue& value,
    const CssLengthResolver& resolver) {
  const auto* const math = DynamicTo<CssMathFunctionValue>(&value);
  return std::make_unique<InterpolableNumber>(ClampCssNumber(
      math ? ComputeValueInCanonicalUnit(math->function().root(), resolver)
                 .value_or(0)
           : value.ComputeValueInCanonicalUnit(resolver)));
}

// static
double InterpolableNumber::Interpolate(double from,
                                       double to,
                                       double progress) {
  if (progress == 0 || from == to) {
    return from;
  }
  if (progress == 1) {
    return to;
  }
  return from * (1 - progress) + to * progress;
}

std::unique_ptr<InterpolableValue> InterpolableNumber::Clone() const {
  return std::make_unique<InterpolableNumber>(value_);
}

std::unique_ptr<InterpolableValue> InterpolableNumber::Interpolate(
    const InterpolableValue& to,
    double progress) const {
  return std::make_unique<InterpolableNumber>(
      Interpolate(value_, ToNumber(to).value_, progress));
}

void InterpolableNumber::ScaleAndAdd(double scale,
                                     const InterpolableValue& other) {
  value_ = value_ * scale + ToNumber(other).value_;
}

}  // namespace mitto
