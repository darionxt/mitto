// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/interpolable_value.cc

#include "mitto/style/interpolation/interpolable_shape.h"

#include <stddef.h>

#include <algorithm>
#include <memory>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"

namespace mitto {

InterpolableShape::InterpolableShape(Lengths lengths, Numbers numbers)
    : lengths_(std::move(lengths)), numbers_(std::move(numbers)) {
  DCHECK(std::ranges::all_of(lengths_,
                             [](const auto& length) { return !!length; }));
}

InterpolableShape::~InterpolableShape() = default;

// static
InterpolableShape& InterpolableShape::From(InterpolableValue& value) {
  return static_cast<InterpolableShape&>(value);
}

// static
const InterpolableShape& InterpolableShape::From(
    const InterpolableValue& value) {
  return static_cast<const InterpolableShape&>(value);
}

std::unique_ptr<InterpolableShape> InterpolableShape::CreateNeutral() const {
  Lengths lengths;
  for (size_t i = 0; i < lengths_.size(); ++i) {
    lengths.push_back(InterpolableLength::CreateNeutral());
  }
  return std::make_unique<InterpolableShape>(std::move(lengths),
                                             Numbers(numbers_.size()));
}

std::unique_ptr<InterpolableValue> InterpolableShape::Clone() const {
  Lengths lengths;
  for (const std::unique_ptr<InterpolableLength>& length : lengths_) {
    lengths.push_back(InterpolableLength::From(length->Clone()));
  }
  return std::make_unique<InterpolableShape>(std::move(lengths), numbers_);
}

std::unique_ptr<InterpolableValue> InterpolableShape::Interpolate(
    const InterpolableValue& to,
    double progress) const {
  const InterpolableShape& to_shape = From(to);
  DCHECK_EQ(lengths_.size(), to_shape.lengths_.size());
  DCHECK_EQ(numbers_.size(), to_shape.numbers_.size());
  Lengths lengths;
  for (size_t i = 0; i < lengths_.size(); ++i) {
    lengths.push_back(InterpolableLength::From(
        lengths_[i]->Interpolate(*to_shape.lengths_[i], progress)));
  }
  Numbers numbers;
  for (size_t i = 0; i < numbers_.size(); ++i) {
    numbers.push_back(InterpolableNumber::Interpolate(
        numbers_[i], to_shape.numbers_[i], progress));
  }
  return std::make_unique<InterpolableShape>(std::move(lengths),
                                             std::move(numbers));
}

void InterpolableShape::ScaleAndAdd(double scale,
                                    const InterpolableValue& other) {
  const InterpolableShape& other_shape = From(other);
  DCHECK_EQ(lengths_.size(), other_shape.lengths_.size());
  DCHECK_EQ(numbers_.size(), other_shape.numbers_.size());
  for (size_t i = 0; i < lengths_.size(); ++i) {
    lengths_[i]->ScaleAndAdd(scale, *other_shape.lengths_[i]);
  }
  for (size_t i = 0; i < numbers_.size(); ++i) {
    numbers_[i] = numbers_[i] * scale + other_shape.numbers_[i];
  }
}

}  // namespace mitto
