// Copyright 2015 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// One way of a property's values to go over into each other, such as by a
// number. A property has several, of which the first that takes in the values
// of both keyframes counts.
//
// Upstream: third_party/blink/renderer/core/animation/interpolation_type.h
// Upstream: third_party/blink/renderer/core/animation/interpolation_type.cc

#ifndef MITTO_STYLE_INTERPOLATION_INTERPOLATION_TYPE_H_
#define MITTO_STYLE_INTERPOLATION_INTERPOLATION_TYPE_H_

#include "mitto/style/interpolation/interpolation_value.h"

namespace mitto {

class InterpolationEnvironment;
struct KeyframeValue;

// The objects are constants, each for all the properties whose values it takes
// in, and are compared by their addresses.
class InterpolationType {
 public:
  InterpolationType(const InterpolationType&) = delete;
  InterpolationType& operator=(const InterpolationType&) = delete;

  // The conversions give no value for what the type does not take in.
  // `underlying` is what is underneath the keyframe, or no value if that is of
  // another type.
  virtual InterpolationValue MaybeConvertSingle(
      const KeyframeValue& keyframe,
      const InterpolationValue& underlying,
      InterpolationEnvironment& environment) const = 0;
  virtual PairwiseInterpolationValue MaybeConvertPairwise(
      const KeyframeValue& start,
      const KeyframeValue& end,
      const InterpolationValue& underlying,
      InterpolationEnvironment& environment) const;
  // Both as they go over into each other, or none if they do not.
  virtual PairwiseInterpolationValue MaybeMergeSingles(
      InterpolationValue start,
      InterpolationValue end) const;
  // The element's value without any animation.
  virtual InterpolationValue MaybeConvertUnderlyingValue(
      InterpolationEnvironment& environment) const = 0;

  // Puts `value` on top of `underlying`, of which `underlying_fraction` stays.
  // `interpolation_fraction` is that of the interpolation of `value`.
  virtual void Composite(InterpolationValue& underlying,
                         double underlying_fraction,
                         InterpolationValue value,
                         double interpolation_fraction) const;

  // Gives the property of `environment` the value.
  virtual void Apply(const InterpolationValue& value,
                     InterpolationEnvironment& environment) const = 0;

  // Whether a transition between the two values of `pair` takes
  // `allow-discrete`, though the type takes both in at once.
  virtual bool IsDiscrete(const PairwiseInterpolationValue& pair) const;

 protected:
  constexpr InterpolationType() = default;
  ~InterpolationType() = default;
};

}  // namespace mitto

#endif  // MITTO_STYLE_INTERPOLATION_INTERPOLATION_TYPE_H_
