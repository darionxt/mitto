// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/interpolable_shadow.cc

#include "mitto/style/interpolation/interpolable_shadow.h"

#include <stddef.h>

#include <optional>
#include <utility>

#include "base/check_op.h"
#include "base/memory/ptr_util.h"
#include "mitto/css/color.h"
#include "mitto/css/css_length_resolver.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_text_values.h"
#include "mitto/style/interpolation/color_property_functions.h"
#include "mitto/style/interpolation/css_color_interpolation_type.h"
#include "mitto/style/interpolation/interpolable_color.h"
#include "mitto/style/interpolation/interpolable_length.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/length.h"
#include "mitto/style/style_color.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

InterpolableShadow::InterpolableShadow(const ShadowData& shadow,
                                       float zoom,
                                       const Color& current_color)
    : color_(std::make_unique<InterpolableColor>(shadow.color, current_color)),
      style_(shadow.style) {
  const std::array<double, 4> pixels = {shadow.offset.x(), shadow.offset.y(),
                                        shadow.blur, shadow.spread};
  for (size_t i = 0; i < pixels.size(); ++i) {
    lengths_[i] = InterpolableLength::CreatePixels(pixels[i] / zoom);
  }
}

InterpolableShadow::InterpolableShadow(Lengths lengths,
                                       std::unique_ptr<InterpolableColor> color,
                                       ShadowStyle style)
    : lengths_(std::move(lengths)), color_(std::move(color)), style_(style) {}

InterpolableShadow::~InterpolableShadow() = default;

// static
std::unique_ptr<InterpolableShadow> InterpolableShadow::MaybeConvertCssValue(
    const CssShadowValue& value,
    const InterpolationEnvironment& environment) {
  std::optional<StyleColor> color = StyleColor::CurrentColor();
  if (value.ShadowColor()) {
    color = CssColorInterpolationType::MaybeConvertColor(*value.ShadowColor(),
                                                         environment);
  }
  if (!color || color->IsUnresolvedColorFunction()) {
    return nullptr;
  }
  const std::array<const CssPrimitiveValue*, 4> values = {
      &value.X(), &value.Y(), value.Blur(), value.Spread()};
  Lengths lengths;
  for (size_t i = 0; i < values.size(); ++i) {
    lengths[i] = values[i]
                     ? InterpolableLength::MaybeConvertCssValue(*values[i])
                     : InterpolableLength::CreatePixels(0);
  }
  return base::WrapUnique(new InterpolableShadow(
      std::move(lengths),
      std::make_unique<InterpolableColor>(
          *color, GetCurrentColorFor(environment.property().id(),
                                     environment.state().builder())),
      value.Style() ? ShadowStyle::kInset : ShadowStyle::kNormal));
}

// static
InterpolableShadow& InterpolableShadow::From(InterpolableValue& value) {
  return static_cast<InterpolableShadow&>(value);
}

// static
const InterpolableShadow& InterpolableShadow::From(
    const InterpolableValue& value) {
  return static_cast<const InterpolableShadow&>(value);
}

// static
bool InterpolableShadow::AreCompatible(const InterpolableShadow& a,
                                       const InterpolableShadow& b) {
  return a.style_ == b.style_;
}

// static
bool InterpolableShadow::MakeCompatible(InterpolableShadow& a,
                                        InterpolableShadow& b) {
  if (!AreCompatible(a, b)) {
    return false;
  }
  InterpolableColor::MakeCompatible(*a.color_, *b.color_);
  return true;
}

std::unique_ptr<InterpolableShadow> InterpolableShadow::CreateNeutral() const {
  Lengths lengths;
  for (std::unique_ptr<InterpolableLength>& length : lengths) {
    length = InterpolableLength::CreateNeutral();
  }
  return base::WrapUnique(new InterpolableShadow(
      std::move(lengths), color_->CreateNeutral(), style_));
}

ShadowData InterpolableShadow::CreateShadowData(
    const CssLengthResolver& resolver) const {
  const auto pixels = [&](size_t index, Length::ValueRange range) {
    return lengths_[index]->CreateLength(resolver, range).Pixels();
  };
  ShadowData shadow;
  shadow.offset = {pixels(0, Length::ValueRange::kAll),
                   pixels(1, Length::ValueRange::kAll)};
  shadow.blur = pixels(2, Length::ValueRange::kNonNegative);
  shadow.spread = pixels(3, Length::ValueRange::kAll);
  shadow.style = style_;
  shadow.color = StyleColor(color_->Resolve());
  return shadow;
}

std::unique_ptr<InterpolableValue> InterpolableShadow::Clone() const {
  Lengths lengths;
  for (size_t i = 0; i < lengths.size(); ++i) {
    lengths[i] = InterpolableLength::From(lengths_[i]->Clone());
  }
  return base::WrapUnique(new InterpolableShadow(
      std::move(lengths), InterpolableColor::From(color_->Clone()), style_));
}

std::unique_ptr<InterpolableValue> InterpolableShadow::Interpolate(
    const InterpolableValue& to,
    double progress) const {
  const InterpolableShadow& to_shadow = From(to);
  DCHECK(style_ == to_shadow.style_);
  Lengths lengths;
  for (size_t i = 0; i < lengths.size(); ++i) {
    lengths[i] = InterpolableLength::From(
        lengths_[i]->Interpolate(*to_shadow.lengths_[i], progress));
  }
  return base::WrapUnique(new InterpolableShadow(
      std::move(lengths),
      InterpolableColor::From(color_->Interpolate(*to_shadow.color_, progress)),
      style_));
}

void InterpolableShadow::ScaleAndAdd(double scale,
                                     const InterpolableValue& other) {
  const InterpolableShadow& other_shadow = From(other);
  DCHECK(style_ == other_shadow.style_);
  for (size_t i = 0; i < lengths_.size(); ++i) {
    lengths_[i]->ScaleAndAdd(scale, *other_shadow.lengths_[i]);
  }
  color_->ScaleAndAdd(scale, *other_shadow.color_);
}

}  // namespace mitto
