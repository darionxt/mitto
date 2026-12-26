// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What goes over from the value of one keyframe to that of the next: a number,
// or a value made of numbers.
//
// Upstream: third_party/blink/renderer/core/animation/interpolable_value.cc
// Upstream: third_party/blink/renderer/core/animation/interpolable_value.h

#ifndef MITTO_STYLE_INTERPOLATION_INTERPOLABLE_VALUE_H_
#define MITTO_STYLE_INTERPOLATION_INTERPOLABLE_VALUE_H_

#include <memory>

namespace mitto {

// Two values that meet in a call are of the same class and shape, which the
// interpolation type that made them sees to.
class InterpolableValue {
 public:
  InterpolableValue(const InterpolableValue&) = delete;
  InterpolableValue& operator=(const InterpolableValue&) = delete;
  virtual ~InterpolableValue();

  // The value at `progress` of the way to `to`, which may be before 0 or after
  // 1.
  virtual std::unique_ptr<InterpolableValue> Interpolate(
      const InterpolableValue& to,
      double progress) const = 0;

  virtual void Scale(double scale) = 0;
  virtual void Add(const InterpolableValue& other) = 0;
  virtual void ScaleAndAdd(double scale, const InterpolableValue& other);

 protected:
  InterpolableValue();
};

class InterpolableNumber final : public InterpolableValue {
 public:
  explicit InterpolableNumber(double value);
  ~InterpolableNumber() override;

  // Exactly one of the two at a `progress` of 0 or 1.
  static double Interpolate(double from, double to, double progress);

  double Value() const { return value_; }

  // InterpolableValue:
  std::unique_ptr<InterpolableValue> Interpolate(
      const InterpolableValue& to,
      double progress) const override;
  void Scale(double scale) override;
  void Add(const InterpolableValue& other) override;

 private:
  double value_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_INTERPOLATION_INTERPOLABLE_VALUE_H_
