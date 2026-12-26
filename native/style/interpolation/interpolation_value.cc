// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/interpolation/interpolation_value.h"

#include <utility>

namespace mitto {

NonInterpolableValue::NonInterpolableValue() = default;

NonInterpolableValue::~NonInterpolableValue() = default;

InterpolationValue::InterpolationValue() = default;

InterpolationValue::InterpolationValue(
    std::unique_ptr<InterpolableValue> interpolable_value,
    scoped_refptr<const NonInterpolableValue> non_interpolable_value)
    : interpolable_value(std::move(interpolable_value)),
      non_interpolable_value(std::move(non_interpolable_value)) {}

InterpolationValue::InterpolationValue(InterpolationValue&&) = default;

InterpolationValue& InterpolationValue::operator=(InterpolationValue&&) =
    default;

InterpolationValue::~InterpolationValue() = default;

PairwiseInterpolationValue::PairwiseInterpolationValue() = default;

PairwiseInterpolationValue::PairwiseInterpolationValue(
    std::unique_ptr<InterpolableValue> start,
    std::unique_ptr<InterpolableValue> end,
    scoped_refptr<const NonInterpolableValue> non_interpolable_value)
    : start(std::move(start)),
      end(std::move(end)),
      non_interpolable_value(std::move(non_interpolable_value)) {}

PairwiseInterpolationValue::PairwiseInterpolationValue(
    PairwiseInterpolationValue&&) = default;

PairwiseInterpolationValue& PairwiseInterpolationValue::operator=(
    PairwiseInterpolationValue&&) = default;

PairwiseInterpolationValue::~PairwiseInterpolationValue() = default;

}  // namespace mitto
