// Copyright 2014 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/interpolation/interpolable_color.h"

#include <stddef.h>

#include <algorithm>
#include <optional>
#include <utility>

#include "base/check.h"
#include "base/memory/ptr_util.h"
#include "mitto/style/style_color.h"

namespace mitto {

namespace {

using ColorSpace = Color::ColorSpace;

const InterpolableColor& ToColor(const InterpolableValue& value) {
  return static_cast<const InterpolableColor&>(value);
}

std::array<float, 3> ComponentsOf(const Color& color) {
  return {color.Param0(), color.Param1(), color.Param2()};
}

// As Blink's SetupColorInterpolationSpaces(): of the two spaces that a color
// interpolates in, Oklab unless both are in the other.
void MatchSpaces(Color& first, Color& second) {
  if (first.GetColorSpace() != second.GetColorSpace()) {
    first.ConvertToColorSpace(ColorSpace::kOklab);
    second.ConvertToColorSpace(ColorSpace::kOklab);
  }
}

// `scale` of `first` with `second` on top.
Color AddColors(Color first, Color second, double scale) {
  MatchSpaces(first, second);
  const float first_scale = scale * first.Alpha();
  const float second_scale = second.Alpha();
  float alpha = first_scale + second_scale;
  if (alpha == 0) {
    return Color::kTransparent;
  }
  alpha = std::min(alpha, 1.f);
  const auto add = [&](float first_component, float second_component) {
    return (first_component * first_scale + second_component * second_scale) /
           alpha;
  };
  return Color::FromColorSpace(first.GetColorSpace(),
                               add(first.Param0(), second.Param0()),
                               add(first.Param1(), second.Param1()),
                               add(first.Param2(), second.Param2()), alpha);
}

}  // namespace

InterpolableColor::InterpolableColor(const StyleColor& color,
                                     const Color& current_color)
    : current_color_(current_color) {
  if (color.IsCurrentColor()) {
    value_ = Sum{.current_color = 1};
  } else if (color.IsUnresolvedColorFunction()) {
    Color resolved = color.Resolve(current_color);
    resolved.ConvertToColorSpace(resolved.GetColorInterpolationSpace());
    value_ = Blend{.color = resolved, .first = resolved};
  } else {
    value_ = SumOf(color.GetColor());
  }
}

InterpolableColor::InterpolableColor(const Color& color)
    : value_(SumOf(color)) {}

InterpolableColor::InterpolableColor(std::variant<Sum, Blend> value,
                                     const Color& current_color)
    : value_(std::move(value)), current_color_(current_color) {}

InterpolableColor::~InterpolableColor() = default;

// static
std::unique_ptr<InterpolableColor> InterpolableColor::From(
    std::unique_ptr<InterpolableValue> value) {
  return base::WrapUnique(static_cast<InterpolableColor*>(value.release()));
}

// static
void InterpolableColor::MakeCompatible(InterpolableColor& a,
                                       InterpolableColor& b) {
  auto* const a_sum = std::get_if<Sum>(&a.value_);
  auto* const b_sum = std::get_if<Sum>(&b.value_);
  if (!a_sum || !b_sum) {
    a.ConvertToBlend();
    b.ConvertToBlend();
    return;
  }
  if (a_sum->space == b_sum->space) {
    return;
  }
  for (Sum* const sum : {a_sum, b_sum}) {
    if (sum->space == ColorSpace::kOklab) {
      continue;
    }
    Color color = Color::kTransparent;
    if (sum->alpha != 0) {
      color = Color::FromColorSpace(sum->space, sum->components[0] / sum->alpha,
                                    sum->components[1] / sum->alpha,
                                    sum->components[2] / sum->alpha,
                                    std::clamp(sum->alpha, 0.0, 1.0));
    }
    color.ConvertToColorSpace(ColorSpace::kOklab);
    const double current_color = sum->current_color;
    *sum = SumOf(color);
    sum->current_color = current_color;
  }
}

void InterpolableColor::AssumeSpaceOf(const InterpolableColor& other) {
  std::get<Sum>(value_).space = std::get<Sum>(other.value_).space;
}

// static
void InterpolableColor::MakeCompatibleToComposite(InterpolableColor& underlying,
                                                  InterpolableColor& value) {
  const auto* const underlying_sum = std::get_if<Sum>(&underlying.value_);
  const auto* const sum = std::get_if<Sum>(&value.value_);
  const auto space_of = [](const Sum& color) {
    return color.alpha == 0 ? ColorSpace::kSRGBLegacy : color.space;
  };
  if (!underlying_sum || !sum || space_of(*underlying_sum) != space_of(*sum)) {
    MakeCompatible(underlying, value);
  }
}

std::unique_ptr<InterpolableColor> InterpolableColor::CreateNeutral() const {
  const auto* const sum = std::get_if<Sum>(&value_);
  auto neutral = base::WrapUnique(new InterpolableColor(
      sum ? Sum{.space = sum->space} : Sum(), current_color_));
  if (!sum) {
    neutral->ConvertToBlend();
  }
  return neutral;
}

Color InterpolableColor::Resolve() const {
  if (const auto* const blend = std::get_if<Blend>(&value_)) {
    return blend->color;
  }
  Sum sum = std::get<Sum>(value_);
  if (sum.current_color != 0) {
    Color color = current_color_;
    color.ConvertToColorSpace(sum.space);
    const std::array<float, 3> components = ComponentsOf(color);
    for (size_t i = 0; i < components.size(); ++i) {
      sum.components[i] += sum.current_color * components[i] * color.Alpha();
    }
    sum.alpha += sum.current_color * color.Alpha();
  }
  const double alpha = std::clamp(sum.alpha, 0.0, 1.0);
  if (alpha != 0) {
    for (double& component : sum.components) {
      component /= alpha;
    }
  }
  return Color::FromColorSpace(sum.space, sum.components[0], sum.components[1],
                               sum.components[2], alpha);
}

void InterpolableColor::Composite(double scale,
                                  const InterpolableColor& other) {
  auto* const sum = std::get_if<Sum>(&value_);
  const auto* const other_sum = std::get_if<Sum>(&other.value_);
  const bool keeps_alpha = sum && other_sum && sum->alpha == other_sum->alpha;
  ScaleAndAdd(scale, other);
  if (keeps_alpha) {
    sum->alpha = other_sum->alpha;
  }
}

std::unique_ptr<InterpolableValue> InterpolableColor::Clone() const {
  return base::WrapUnique(new InterpolableColor(value_, current_color_));
}

std::unique_ptr<InterpolableValue> InterpolableColor::Interpolate(
    const InterpolableValue& to,
    double progress) const {
  const InterpolableColor& to_color = ToColor(to);
  if (const auto* const blend = std::get_if<Blend>(&value_)) {
    Color first = blend->color;
    Color second = std::get<Blend>(to_color.value_).color;
    MatchSpaces(first, second);
    return base::WrapUnique(new InterpolableColor(
        Blend{.color = Color::InterpolateColors(first.GetColorSpace(),
                                                /*hue_method=*/std::nullopt,
                                                first, second, progress),
              .first = blend->color},
        Color()));
  }

  const Sum& from_sum = std::get<Sum>(value_);
  const Sum& to_sum = std::get<Sum>(to_color.value_);
  DCHECK(from_sum.space == to_sum.space);
  const auto interpolate = [progress](double from_amount, double to_amount) {
    return InterpolableNumber::Interpolate(from_amount, to_amount, progress);
  };
  Sum result{.space = from_sum.space,
             .alpha = interpolate(from_sum.alpha, to_sum.alpha),
             .current_color =
                 interpolate(from_sum.current_color, to_sum.current_color)};
  for (size_t i = 0; i < result.components.size(); ++i) {
    result.components[i] =
        interpolate(from_sum.components[i], to_sum.components[i]);
  }
  return base::WrapUnique(new InterpolableColor(
      result,
      from_sum.current_color != 0 ? current_color_ : to_color.current_color_));
}

void InterpolableColor::ScaleAndAdd(double scale,
                                    const InterpolableValue& other) {
  const InterpolableColor& other_color = ToColor(other);
  if (value_.index() != other_color.value_.index()) {
    InterpolableColor blend(other_color.value_, other_color.current_color_);
    MakeCompatible(*this, blend);
    ScaleAndAdd(scale, blend);
    return;
  }
  if (auto* const blend = std::get_if<Blend>(&value_)) {
    blend->color = AddColors(blend->first,
                             std::get<Blend>(other_color.value_).color, scale);
    return;
  }

  Sum& sum = std::get<Sum>(value_);
  const Sum& other_sum = std::get<Sum>(other_color.value_);
  if (sum.current_color == 0) {
    current_color_ = other_color.current_color_;
  }
  for (size_t i = 0; i < sum.components.size(); ++i) {
    sum.components[i] = sum.components[i] * scale + other_sum.components[i];
  }
  sum.alpha = sum.alpha * scale + other_sum.alpha;
  sum.current_color = sum.current_color * scale + other_sum.current_color;
}

// static
InterpolableColor::Sum InterpolableColor::SumOf(Color color) {
  Sum sum{.space = color.GetColorInterpolationSpace()};
  color.ConvertToColorSpace(sum.space);
  std::ranges::transform(
      ComponentsOf(color), sum.components.begin(),
      [&](float component) { return component * color.Alpha(); });
  sum.alpha = color.Alpha();
  return sum;
}

void InterpolableColor::ConvertToBlend() {
  if (std::holds_alternative<Sum>(value_)) {
    const Color color = Resolve();
    value_ = Blend{.color = color, .first = color};
  }
}

}  // namespace mitto
