// Copyright 2015 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the interpolation types of CSS properties have in common: the keywords
// that any property takes.
//
// Upstream: third_party/blink/renderer/core/animation/css_interpolation_type.h
// Upstream: third_party/blink/renderer/core/animation/css_interpolation_type.cc

#ifndef MITTO_STYLE_INTERPOLATION_CSS_INTERPOLATION_TYPE_H_
#define MITTO_STYLE_INTERPOLATION_CSS_INTERPOLATION_TYPE_H_

#include "mitto/css/css_property_id.h"
#include "mitto/style/interpolation/composite_operation.h"
#include "mitto/style/interpolation/interpolation_type.h"

namespace mitto {

class ComputedStyle;
class CssValue;
class StyleResolverState;

// The base of the types of standard properties. Those of a registered custom
// property are RegisteredInterpolationTypes.
class CssInterpolationType : public InterpolationType {
 public:
  // InterpolationType:
  InterpolationValue MaybeConvertSingle(
      const KeyframeValue& keyframe,
      const InterpolationValue& underlying,
      InterpolationEnvironment& environment) const final;
  InterpolationValue MaybeConvertUnderlyingValue(
      InterpolationEnvironment& environment) const override;

 protected:
  constexpr CssInterpolationType() = default;
  ~CssInterpolationType() = default;

  // The value that leaves `underlying`, which is of this type, as it is when
  // it is added to that.
  virtual InterpolationValue MaybeConvertNeutral(
      const InterpolationValue& underlying) const = 0;
  // The value that the property has in `style`: the element's own without
  // animations, or its parent's for `inherit`. This converts the computed value
  // as it would that of a keyframe.
  virtual InterpolationValue MaybeConvertStyle(
      const ComputedStyle& style,
      const InterpolationEnvironment& environment) const;
  // The initial value, by default that of the initial style.
  virtual InterpolationValue MaybeConvertInitial(
      const InterpolationEnvironment& environment) const;
  // Has `value`, which MaybeConvertStyle() gave, go by those properties of
  // `style` that say how others are animated.
  virtual void SetAnimationControls(const ComputedStyle& style,
                                    InterpolationValue& value) const;
  // `value` is no keyword that every property takes, and has no reference.
  virtual InterpolationValue MaybeConvertValue(
      const CssValue& value,
      const InterpolationEnvironment& environment) const = 0;
  // `value`, of a keyframe that adds to `underlying` by `composite`, on top of
  // that, for a type that cannot do so after the interpolation: whether two
  // lengths go over into each other may depend on what is underneath.
  virtual InterpolationValue AddBeforeInterpolation(
      InterpolationValue value,
      const InterpolationValue& underlying,
      CompositeOperation composite) const;

 private:
  InterpolationValue MaybeConvertKeyframe(
      const KeyframeValue& keyframe,
      const InterpolationValue& underlying,
      InterpolationEnvironment& environment) const;
};

}  // namespace mitto

#endif  // MITTO_STYLE_INTERPOLATION_CSS_INTERPOLATION_TYPE_H_
