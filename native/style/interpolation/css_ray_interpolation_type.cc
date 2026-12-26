// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_ray_interpolation_type.cc

#include "mitto/style/interpolation/css_ray_interpolation_type.h"

#include <memory>
#include <utility>

#include "base/memory/ref_counted.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_shape_values.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/css_length_conversion.h"
#include "mitto/style/css_length_value.h"
#include "mitto/style/css_to_length_conversion_data.h"
#include "mitto/style/interpolation/interpolable_length.h"
#include "mitto/style/interpolation/interpolable_shape.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/interpolation/shape_interpolation_functions.h"
#include "mitto/style/length.h"
#include "mitto/style/style_builder.h"
#include "mitto/style/style_builder_converter.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

namespace {

using style_builder_converter::ConvertPositionLength;

// What of a ray does not go over.
struct RayMode {
  bool operator==(const RayMode&) const = default;

  CssValueId size;
  bool contain;
  CssValueId box;
};

class RayModeValue final : public NonInterpolableValue {
 public:
  explicit RayModeValue(const RayMode& mode) : mode_(mode) {}

  static const RayMode& ModeOf(const InterpolationValue& value) {
    return static_cast<const RayModeValue&>(*value.non_interpolable_value)
        .mode_;
  }

 private:
  ~RayModeValue() override = default;

  const RayMode mode_;
};

// `ray` with its center at `center`, in pixels without a zoom.
InterpolationValue ConvertRay(const CssRayValue& ray,
                              const CssPosition& center,
                              CssValueId box,
                              const InterpolationEnvironment& environment) {
  // The center is in the middle where none is given.
  InterpolableShape::Lengths axes;
  for (const CssValue* const axis : {center.x.get(), center.y.get()}) {
    axes.push_back(axis ? InterpolableLength::ConvertPositionAxis(*axis)
                        : InterpolableLength::CreatePercent(50));
  }
  InterpolableShape::Numbers angle_and_has_center = {
      ComputeDegrees(ray.Angle(), environment.state().LengthConversionData()),
      center.IsExplicit() ? 1.0 : 0.0};
  return InterpolationValue(
      std::make_unique<InterpolableShape>(std::move(axes),
                                          std::move(angle_and_has_center)),
      base::MakeRefCounted<RayModeValue>(
          RayMode{.size = ray.Size(), .contain = ray.Contain(), .box = box}));
}

}  // namespace

InterpolationValue CssRayInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  if (!underlying) {
    return {};
  }
  return InterpolationValue(
      InterpolableShape::From(*underlying.interpolable_value).CreateNeutral(),
      underlying.non_interpolable_value);
}

InterpolationValue CssRayInterpolationType::MaybeConvertStyle(
    const ComputedStyle& style,
    const InterpolationEnvironment& environment) const {
  if (!style.OffsetPath()) {
    return {};
  }
  const ShapeInBox shape =
      ShapeInBoxOf(environment.property().id(), *style.OffsetPath());
  const auto* const ray = DynamicTo<CssRayValue>(shape.shape.get());
  return ray ? ConvertRay(*ray, ray->Center(), shape.box, environment)
             : InterpolationValue();
}

InterpolationValue CssRayInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  const ShapeInBox shape = ShapeInBoxOf(environment.property().id(), value);
  const auto* const ray = DynamicTo<CssRayValue>(shape.shape.get());
  if (!ray) {
    return {};
  }
  CssPosition center = ray->Center();
  if (center.x) {
    // As Blink's, which computes the center with the element's zoom and takes
    // the parent's off, so that a zoom of the element's own counts twice.
    StyleResolverState& state = environment.state();
    const auto compute = [&](const CssValue& axis) {
      return CssValueOfLength(ConvertPositionLength(state, axis),
                              state.parent_style().EffectiveZoom());
    };
    center = {.x = compute(*center.x), .y = compute(*center.y)};
  }
  return ConvertRay(*ray, center, shape.box, environment);
}

PairwiseInterpolationValue CssRayInterpolationType::MaybeMergeSingles(
    InterpolationValue start,
    InterpolationValue end) const {
  if (RayModeValue::ModeOf(start) != RayModeValue::ModeOf(end)) {
    return {};
  }
  return PairwiseInterpolationValue(std::move(start.interpolable_value),
                                    std::move(end.interpolable_value),
                                    std::move(start.non_interpolable_value));
}

void CssRayInterpolationType::Composite(InterpolationValue& underlying,
                                        double underlying_fraction,
                                        InterpolationValue value,
                                        double interpolation_fraction) const {
  if (RayModeValue::ModeOf(underlying) != RayModeValue::ModeOf(value)) {
    underlying = std::move(value);
    return;
  }
  underlying.interpolable_value->ScaleAndAdd(underlying_fraction,
                                             *value.interpolable_value);
}

void CssRayInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  StyleResolverState& state = environment.state();
  const CssToLengthConversionData& resolver = state.LengthConversionData();
  const auto& parts = InterpolableShape::From(*value.interpolable_value);
  const double angle = parts.numbers()[0];
  const auto coordinate = [&](size_t index) {
    return CssValueOfLength(parts.lengths()[index]->CreateLength(
                                resolver, Length::ValueRange::kAll),
                            resolver.zoom());
  };
  CssPosition center = {.x = coordinate(0),
                        .y = coordinate(1),
                        .is_implied = parts.numbers()[1] == 0};
  const RayMode& mode = RayModeValue::ModeOf(value);
  const auto ray = base::MakeRefCounted<CssRayValue>(
      CssNumericLiteralValue::Create(angle, CssUnit::kDegrees), mode.size,
      mode.contain, std::move(center));
  ApplyProperty(environment.property(),
                *ValueOfShape(environment.property().id(),
                              {.shape = ray, .box = mode.box}),
                state);
}

}  // namespace mitto
