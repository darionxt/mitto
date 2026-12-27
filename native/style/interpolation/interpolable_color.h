// Copyright 2014 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A color that goes over from one keyframe to the next.
//
// Upstream: third_party/blink/renderer/core/animation/base_interpolable_color.h
// Upstream: third_party/blink/renderer/core/animation/interpolable_color.cc
// Upstream: third_party/blink/renderer/core/animation/interpolable_color.h
// Upstream: third_party/blink/renderer/core/animation/interpolable_style_color.cc
// Upstream: third_party/blink/renderer/core/animation/interpolable_style_color.h

#ifndef MITTO_STYLE_INTERPOLATION_INTERPOLABLE_COLOR_H_
#define MITTO_STYLE_INTERPOLATION_INTERPOLABLE_COLOR_H_

#include <array>
#include <memory>
#include <variant>

#include "mitto/css/color.h"
#include "mitto/style/interpolation/interpolable_value.h"

namespace mitto {

class StyleColor;

class InterpolableColor final : public InterpolableValue {
 public:
  // `current_color` is what currentcolor is for the property, on the element
  // that the color is for.
  InterpolableColor(const StyleColor& color, const Color& current_color);
  explicit InterpolableColor(const Color& color);
  ~InterpolableColor() override;

  // `value` as the color that it is.
  static std::unique_ptr<InterpolableColor> From(
      std::unique_ptr<InterpolableValue> value);

  // Gives both one form and color space, as two that meet in a call of an
  // InterpolableValue have.
  static void MakeCompatible(InterpolableColor& a, InterpolableColor& b);
  // Takes this color's components for ones of the color space of `other`, as
  // they are. Neither depends on currentcolor.
  void AssumeSpaceOf(const InterpolableColor& other);

  // The same before a Composite(). As in Blink, one without alpha counts as a
  // legacy color there, so that a legacy color underneath stays one at the end
  // of an animation that has no keyframe of its own.
  static void MakeCompatibleToComposite(InterpolableColor& underlying,
                                        InterpolableColor& value);

  // The color that adds nothing to this one, of the same form and color space.
  std::unique_ptr<InterpolableColor> CreateNeutral() const;

  Color Resolve() const;

  // As ScaleAndAdd(), but two colors of the same alpha keep it, as they do in
  // Blink where a whole value or an item of a list is a color.
  void Composite(double scale, const InterpolableColor& other);

  // InterpolableValue:
  std::unique_ptr<InterpolableValue> Clone() const override;
  std::unique_ptr<InterpolableValue> Interpolate(
      const InterpolableValue& to,
      double progress) const override;
  // As Blink's, which adds up the components of two color spaces as they are
  // and keeps this color's: only colors that are made compatible before give a
  // color between the two.
  void ScaleAndAdd(double scale, const InterpolableValue& other) override;

 private:
  // Amounts of the components, multiplied by the alpha, and of currentcolor,
  // which comes on top of them once all is added up. A sum may leave the range
  // of a color on the way.
  struct Sum {
    Color::ColorSpace space = Color::ColorSpace::kSRGBLegacy;
    std::array<double, 3> components = {};
    double alpha = 0;
    double current_color = 0;
  };
  // What color-mix() and the other functions give that wait for currentcolor,
  // and any color that meets one. They blend as whole colors.
  struct Blend {
    Color color;
    // The color without what the last step has blended into it. Blink adds the
    // next one to this, as its copies do not keep what blends their colors.
    Color first;
  };

  InterpolableColor(std::variant<Sum, Blend> value, const Color& current_color);

  static Sum SumOf(Color color);

  void ConvertToBlend();

  std::variant<Sum, Blend> value_;
  // Where a sum has some of it.
  Color current_color_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_INTERPOLATION_INTERPOLABLE_COLOR_H_
