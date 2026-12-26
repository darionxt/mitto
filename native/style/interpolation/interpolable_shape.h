// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The lengths and the numbers of a shape, each of which goes over by itself.
//
// Upstream: third_party/blink/renderer/core/animation/interpolable_value.h

#ifndef MITTO_STYLE_INTERPOLATION_INTERPOLABLE_SHAPE_H_
#define MITTO_STYLE_INTERPOLATION_INTERPOLABLE_SHAPE_H_

#include <memory>
#include <vector>

#include "mitto/style/interpolation/interpolable_length.h"
#include "mitto/style/interpolation/interpolable_value.h"

namespace mitto {

class InterpolableShape final : public InterpolableValue {
 public:
  using Lengths = std::vector<std::unique_ptr<InterpolableLength>>;
  using Numbers = std::vector<double>;

  // None of `lengths` is null.
  InterpolableShape(Lengths lengths, Numbers numbers);
  ~InterpolableShape() override;

  // `value` as the shape that it is.
  static InterpolableShape& From(InterpolableValue& value);
  static const InterpolableShape& From(const InterpolableValue& value);

  const Lengths& lengths() const { return lengths_; }
  const Numbers& numbers() const { return numbers_; }

  // A shape of as many parts that leaves what it is added to as it is.
  std::unique_ptr<InterpolableShape> CreateNeutral() const;

  // InterpolableValue, for shapes of as many lengths and numbers:
  std::unique_ptr<InterpolableValue> Clone() const override;
  std::unique_ptr<InterpolableValue> Interpolate(
      const InterpolableValue& to,
      double progress) const override;
  void ScaleAndAdd(double scale, const InterpolableValue& other) override;

 private:
  Lengths lengths_;
  Numbers numbers_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_INTERPOLATION_INTERPOLABLE_SHAPE_H_
