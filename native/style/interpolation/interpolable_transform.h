// Copyright 2016 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The transform functions of a keyframe, which go over into another list of
// them.
//
// Upstream: third_party/blink/renderer/core/animation/css_transform_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/interpolable_transform_list.cc
// Upstream: third_party/blink/renderer/core/animation/interpolable_transform_list.h

#ifndef MITTO_STYLE_INTERPOLATION_INTERPOLABLE_TRANSFORM_H_
#define MITTO_STYLE_INTERPOLATION_INTERPOLABLE_TRANSFORM_H_

#include <memory>

#include "mitto/style/interpolation/composite_operation.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/transform_blending.h"
#include "mitto/style/transform_operations.h"

namespace mitto {

class InterpolableTransform final : public InterpolableValue {
 public:
  explicit InterpolableTransform(
      TransformOperations operations,
      BoxDependentMatrix box_dependent_matrix = BoxDependentMatrix::kAllow);
  ~InterpolableTransform() override;

  // `value` as the transform that it is.
  static const InterpolableTransform& From(const InterpolableValue& value);

  // `value` on top of `underlying`, both of which are transforms.
  static InterpolationValue AddTo(const InterpolationValue& underlying,
                                  InterpolationValue value,
                                  CompositeOperation composite);
  // Whether the two of `pair`, which are transforms, have nothing in between
  // that a transition could go through.
  static bool IsDiscrete(const PairwiseInterpolationValue& pair);

  const TransformOperations& operations() const { return operations_; }

  // InterpolableValue:
  std::unique_ptr<InterpolableValue> Clone() const override;
  std::unique_ptr<InterpolableValue> Interpolate(
      const InterpolableValue& to,
      double progress) const override;
  void ScaleAndAdd(double scale, const InterpolableValue& other) override;

 private:
  const TransformOperations operations_;
  const BoxDependentMatrix box_dependent_matrix_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_INTERPOLATION_INTERPOLABLE_TRANSFORM_H_
