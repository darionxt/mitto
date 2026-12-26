// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_rotate_interpolation_type.cc

#include "mitto/style/interpolation/css_rotate_interpolation_type.h"

#include <memory>
#include <optional>
#include <utility>
#include <variant>

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "base/notreached.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/interpolation/composite_operation.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/rotation.h"
#include "mitto/style/style_builder.h"
#include "mitto/style/style_builder_paint_converter.h"
#include "mitto/style/style_resolver_state.h"
#include "mitto/style/transform_operations.h"

namespace mitto {

namespace {

// Two rotations on the way from one to the other, which stay apart until what
// is underneath each is known. `none` is no rotation.
class InterpolableRotation final : public InterpolableValue {
 public:
  explicit InterpolableRotation(const std::optional<Rotation>& rotation)
      : start_(rotation) {}
  InterpolableRotation(const InterpolableRotation&) = delete;
  InterpolableRotation& operator=(const InterpolableRotation&) = delete;
  ~InterpolableRotation() override = default;

  static InterpolableRotation& From(const InterpolationValue& value) {
    return static_cast<InterpolableRotation&>(*value.interpolable_value);
  }

  // Of one rotation alone.
  void SetIsAdditive() { is_start_additive_ = true; }

  // Puts the value on top of `underlying`. Where that is on its way itself,
  // Blink takes its start for all of it, and leaves the sum as far on the way
  // to no rotation as `underlying` was on its own.
  void CompositeOnto(const InterpolableRotation& underlying) {
    const auto add = [&](const std::optional<Rotation>& rotation,
                         bool is_additive) {
      if (!is_additive || !underlying.start_) {
        return rotation;
      }
      return rotation ? AddRotations(*underlying.start_, *rotation)
                      : underlying.start_;
    };
    start_ = Slerp(add(start_, is_start_additive_), add(end_, is_end_additive_),
                   progress_);
    end_ = std::nullopt;
    progress_ = underlying.progress_;
    is_start_additive_ = false;
    is_end_additive_ = false;
  }

  std::optional<Rotation> Get() const { return Slerp(start_, end_, progress_); }

  // InterpolableValue:
  std::unique_ptr<InterpolableValue> Clone() const override {
    auto clone = std::make_unique<InterpolableRotation>(start_);
    clone->end_ = end_;
    clone->progress_ = progress_;
    clone->is_start_additive_ = is_start_additive_;
    clone->is_end_additive_ = is_end_additive_;
    return clone;
  }
  std::unique_ptr<InterpolableValue> Interpolate(
      const InterpolableValue& to,
      double progress) const override {
    const auto& end = static_cast<const InterpolableRotation&>(to);
    auto result = std::make_unique<InterpolableRotation>(start_);
    result->end_ = end.start_;
    result->progress_ = progress;
    result->is_start_additive_ = is_start_additive_;
    result->is_end_additive_ = end.is_start_additive_;
    return result;
  }
  void ScaleAndAdd(double scale, const InterpolableValue& other) override {
    NOTREACHED();
  }

 private:
  static std::optional<Rotation> Slerp(const std::optional<Rotation>& start,
                                       const std::optional<Rotation>& end,
                                       double progress) {
    if (!start && !end) {
      return std::nullopt;
    }
    return mitto::Slerp(start.value_or(Rotation()), end.value_or(Rotation()),
                        progress);
  }

  std::optional<Rotation> start_;
  std::optional<Rotation> end_;
  double progress_ = 0;
  bool is_start_additive_ = false;
  bool is_end_additive_ = false;
};

// `operation` is null for none.
InterpolationValue ValueOf(const SharedTransformOperation* operation) {
  std::optional<Rotation> rotation;
  if (operation) {
    const auto& rotate =
        std::get<TransformOperation::Rotate>(operation->data.parts);
    rotation = Rotation{.axis = rotate.axis, .angle = rotate.angle};
  }
  return InterpolationValue(std::make_unique<InterpolableRotation>(rotation));
}

}  // namespace

InterpolationValue CssRotateInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  return InterpolationValue(std::make_unique<InterpolableRotation>(Rotation()));
}

InterpolationValue CssRotateInterpolationType::MaybeConvertStyle(
    const ComputedStyle& style,
    const InterpolationEnvironment& environment) const {
  return ValueOf(style.Rotate());
}

InterpolationValue CssRotateInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  return ValueOf(
      style_builder_converter::ConvertRotate(environment.state(), value).get());
}

InterpolationValue CssRotateInterpolationType::AddBeforeInterpolation(
    InterpolationValue value,
    const InterpolationValue& underlying,
    CompositeOperation composite) const {
  InterpolableRotation::From(value).SetIsAdditive();
  return value;
}

void CssRotateInterpolationType::Composite(
    InterpolationValue& underlying,
    double underlying_fraction,
    InterpolationValue value,
    double interpolation_fraction) const {
  InterpolableRotation::From(value).CompositeOnto(
      InterpolableRotation::From(underlying));
  underlying = std::move(value);
}

void CssRotateInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  const std::optional<Rotation> rotation =
      InterpolableRotation::From(value).Get();
  environment.state().builder().SetRotate(
      rotation
          ? base::MakeRefCounted<SharedTransformOperation>(TransformOperation(
                CssValueId::kRotate3d,
                TransformOperation::Rotate{.axis = rotation->axis,
                                           .angle = rotation->angle}))
          : nullptr);
}

}  // namespace mitto
