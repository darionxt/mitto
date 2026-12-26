// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_scale_interpolation_type.cc

#include "mitto/style/interpolation/css_scale_interpolation_type.h"

#include <stddef.h>

#include <array>
#include <memory>
#include <optional>
#include <utility>

#include "base/check_op.h"
#include "base/memory/ref_counted.h"
#include "base/notreached.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/style/css_length_conversion.h"
#include "mitto/style/interpolation/composite_operation.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/style_builder.h"
#include "mitto/style/style_resolver_state.h"
#include "mitto/style/transform_operations.h"

namespace mitto {

namespace {

// Of the three axes.
using Factors = std::array<double, 3>;

constexpr Factors kIdentity = {1, 1, 1};

Factors InterpolateFactors(const Factors& start,
                           const Factors& end,
                           double progress) {
  Factors result;
  for (size_t i = 0; i < result.size(); ++i) {
    result[i] = InterpolableNumber::Interpolate(start[i], end[i], progress);
  }
  return result;
}

Factors Multiply(const Factors& a, const Factors& b) {
  Factors result;
  for (size_t i = 0; i < result.size(); ++i) {
    result[i] = a[i] * b[i];
  }
  return result;
}

// What two scales come to on the way from one to the other, and both of them,
// as what is underneath each multiplies it.
class InterpolableScale final : public InterpolableValue {
 public:
  // nullopt for none.
  explicit InterpolableScale(const std::optional<Factors>& factors)
      : factors_(factors), start_(factors), end_(factors) {}
  InterpolableScale(const InterpolableScale&) = delete;
  InterpolableScale& operator=(const InterpolableScale&) = delete;
  ~InterpolableScale() override = default;

  static InterpolableScale& From(const InterpolationValue& value) {
    return static_cast<InterpolableScale&>(*value.interpolable_value);
  }

  const std::optional<Factors>& factors() const { return factors_; }

  // Of one scale alone.
  void SetIsAdditive() {
    is_start_additive_ = true;
    is_end_additive_ = true;
  }

  // Puts `value` on top, which is at `progress` on its way.
  void Composite(const InterpolableScale& value, double progress) {
    const Factors underlying = factors_.value_or(kIdentity);
    const auto multiply = [&](const std::optional<Factors>& factors,
                              bool is_additive) {
      return Multiply(is_additive ? underlying : kIdentity,
                      factors.value_or(kIdentity));
    };
    factors_ = InterpolateFactors(
        multiply(value.start_, value.is_start_additive_),
        multiply(value.end_, value.is_end_additive_), progress);
  }

  // InterpolableValue:
  std::unique_ptr<InterpolableValue> Clone() const override {
    auto clone = std::make_unique<InterpolableScale>(factors_);
    clone->CopyEnds(*this, *this);
    return clone;
  }
  std::unique_ptr<InterpolableValue> Interpolate(
      const InterpolableValue& to,
      double progress) const override {
    const auto& end = static_cast<const InterpolableScale&>(to);
    std::optional<Factors> factors;
    if (factors_ || end.factors_) {
      factors = InterpolateFactors(factors_.value_or(kIdentity),
                                   end.factors_.value_or(kIdentity), progress);
    }
    auto result = std::make_unique<InterpolableScale>(factors);
    result->CopyEnds(*this, end);
    return result;
  }
  void ScaleAndAdd(double scale, const InterpolableValue& other) override {
    NOTREACHED();
  }

 private:
  void CopyEnds(const InterpolableScale& start, const InterpolableScale& end) {
    start_ = start.start_;
    is_start_additive_ = start.is_start_additive_;
    end_ = end.end_;
    is_end_additive_ = end.is_end_additive_;
  }

  std::optional<Factors> factors_;
  std::optional<Factors> start_;
  std::optional<Factors> end_;
  bool is_start_additive_ = false;
  bool is_end_additive_ = false;
};

InterpolationValue ValueOf(const std::optional<Factors>& factors) {
  return InterpolationValue(std::make_unique<InterpolableScale>(factors));
}

}  // namespace

InterpolationValue CssScaleInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  return ValueOf(kIdentity);
}

InterpolationValue CssScaleInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  const auto* const list = DynamicTo<CssValueList>(&value);
  if (!list) {
    return ValueOf(std::nullopt);
  }
  const auto number_at = [&](size_t index) {
    return ComputeNumber(To<CssPrimitiveValue>(list->Item(index)),
                         environment.state().LengthConversionData());
  };
  DCHECK_GE(list->size(), 1u);
  DCHECK_LE(list->size(), 3u);
  const double x = number_at(0);
  return ValueOf(Factors{x, list->size() > 1 ? number_at(1) : x,
                         list->size() > 2 ? number_at(2) : 1});
}

InterpolationValue CssScaleInterpolationType::AddBeforeInterpolation(
    InterpolationValue value,
    const InterpolationValue& underlying,
    CompositeOperation composite) const {
  InterpolableScale::From(value).SetIsAdditive();
  return value;
}

void CssScaleInterpolationType::Composite(InterpolationValue& underlying,
                                          double underlying_fraction,
                                          InterpolationValue value,
                                          double interpolation_fraction) const {
  InterpolableScale::From(underlying)
      .Composite(InterpolableScale::From(value), interpolation_fraction);
}

void CssScaleInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  const std::optional<Factors>& factors =
      InterpolableScale::From(value).factors();
  environment.state().builder().SetScale(
      factors
          ? base::MakeRefCounted<SharedTransformOperation>(TransformOperation(
                CssValueId::kScale3d,
                TransformOperation::Scale{.x = (*factors)[0],
                                          .y = (*factors)[1],
                                          .z = (*factors)[2]}))
          : nullptr);
}

}  // namespace mitto
