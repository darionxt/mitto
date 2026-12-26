// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A shadow of box-shadow, text-shadow or drop-shadow() on its way between two.
//
// Upstream: third_party/blink/renderer/core/animation/interpolable_shadow.h

#ifndef MITTO_STYLE_INTERPOLATION_INTERPOLABLE_SHADOW_H_
#define MITTO_STYLE_INTERPOLATION_INTERPOLABLE_SHADOW_H_

#include <array>
#include <memory>

#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/shadow_list.h"

namespace mitto {

class Color;
class CssLengthResolver;
class CssShadowValue;
class InterpolableColor;
class InterpolableLength;
class InterpolationEnvironment;

class InterpolableShadow final : public InterpolableValue {
 public:
  // A shadow of a style, whose lengths have `zoom` in them. `current_color` is
  // what currentcolor is on the element.
  InterpolableShadow(const ShadowData& shadow,
                     float zoom,
                     const Color& current_color);
  ~InterpolableShadow() override;

  // The shadow that a keyframe gives with `value`, or null if its color goes
  // over in no color space, or is a function that waits for currentcolor, which
  // Blink does not take here.
  static std::unique_ptr<InterpolableShadow> MaybeConvertCssValue(
      const CssShadowValue& value,
      const InterpolationEnvironment& environment);
  // `value` as the shadow that it is.
  static InterpolableShadow& From(InterpolableValue& value);
  static const InterpolableShadow& From(const InterpolableValue& value);

  // Whether both are inner shadows or both are outer ones, as only those go
  // together.
  static bool AreCompatible(const InterpolableShadow& a,
                            const InterpolableShadow& b);
  // Gives both colors one form to go over into each other, or returns false for
  // shadows that do not go together.
  static bool MakeCompatible(InterpolableShadow& a, InterpolableShadow& b);

  // The shadow that adds nothing to this one.
  std::unique_ptr<InterpolableShadow> CreateNeutral() const;

  ShadowData CreateShadowData(const CssLengthResolver& resolver) const;

  // InterpolableValue:
  std::unique_ptr<InterpolableValue> Clone() const override;
  std::unique_ptr<InterpolableValue> Interpolate(
      const InterpolableValue& to,
      double progress) const override;
  void ScaleAndAdd(double scale, const InterpolableValue& other) override;

 private:
  // x, y, the blur's radius and the spread.
  using Lengths = std::array<std::unique_ptr<InterpolableLength>, 4>;

  InterpolableShadow(Lengths lengths,
                     std::unique_ptr<InterpolableColor> color,
                     ShadowStyle style);

  Lengths lengths_;
  std::unique_ptr<InterpolableColor> color_;
  const ShadowStyle style_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_INTERPOLATION_INTERPOLABLE_SHADOW_H_
