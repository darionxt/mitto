// Copyright 2016 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the interpolation types of registered custom properties have in common:
// a keyframe's value is read by the syntax of the property, and what comes out
// is made a value of the property again.
//
// Upstream: third_party/blink/renderer/core/animation/css_interpolation_type.h
// Upstream: third_party/blink/renderer/core/animation/css_interpolation_type.cc

#ifndef MITTO_STYLE_INTERPOLATION_REGISTERED_INTERPOLATION_TYPE_H_
#define MITTO_STYLE_INTERPOLATION_REGISTERED_INTERPOLATION_TYPE_H_

#include "base/memory/scoped_refptr.h"
#include "mitto/style/interpolation/composite_operation.h"
#include "mitto/style/interpolation/interpolation_type.h"

namespace mitto {

class ComputedStyle;
class CssValue;
class InterpolableValue;

// The environment of each call is of a registered property. The conversions
// that are public here also serve a list, for each of its items.
class RegisteredInterpolationType : public InterpolationType {
 public:
  // InterpolationType:
  InterpolationValue MaybeConvertSingle(
      const KeyframeValue& keyframe,
      const InterpolationValue& underlying,
      InterpolationEnvironment& environment) const final;
  InterpolationValue MaybeConvertUnderlyingValue(
      InterpolationEnvironment& environment) const final;
  void Apply(const InterpolationValue& value,
             InterpolationEnvironment& environment) const final;

  // The value that leaves `underlying`, which is of this type or no value, as
  // it is when it is added to that.
  virtual InterpolationValue MaybeConvertNeutral(
      const InterpolationValue& underlying) const = 0;
  // `value` is one that the syntax gives.
  virtual InterpolationValue MaybeConvertValue(
      const CssValue& value,
      const InterpolationEnvironment& environment) const = 0;
  // The same for the property's value in a style.
  virtual InterpolationValue MaybeConvertComputedValue(
      const CssValue& value,
      const InterpolationEnvironment& environment) const;
  // As CssInterpolationType has it.
  virtual InterpolationValue AddBeforeInterpolation(
      InterpolationValue value,
      const InterpolationValue& underlying,
      CompositeOperation composite) const;
  // The value of the property that `value` is, which need not be computed.
  virtual scoped_refptr<const CssValue> CreateCssValue(
      const InterpolableValue& value,
      const InterpolationEnvironment& environment) const = 0;

 protected:
  constexpr RegisteredInterpolationType() = default;
  ~RegisteredInterpolationType() = default;

 private:
  InterpolationValue MaybeConvertDeclaration(
      const KeyframeValue& keyframe,
      InterpolationEnvironment& environment) const;
  InterpolationValue MaybeConvertStyle(
      const ComputedStyle& style,
      const InterpolationEnvironment& environment) const;
};

}  // namespace mitto

#endif  // MITTO_STYLE_INTERPOLATION_REGISTERED_INTERPOLATION_TYPE_H_
