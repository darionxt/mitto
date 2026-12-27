// Copyright 2016 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2013 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Upstream: third_party/blink/renderer/core/animation/css/css_animations.cc
// Upstream: third_party/blink/renderer/core/animation/css_transform_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/interpolable_transform_list.cc

#include "mitto/style/interpolation/interpolable_transform.h"

#include <utility>

#include "base/check_op.h"
#include "base/notreached.h"

namespace mitto {

InterpolableTransform::InterpolableTransform(
    TransformOperations operations,
    BoxDependentMatrix box_dependent_matrix)
    : operations_(std::move(operations)),
      box_dependent_matrix_(box_dependent_matrix) {}

InterpolableTransform::~InterpolableTransform() = default;

// static
const InterpolableTransform& InterpolableTransform::From(
    const InterpolableValue& value) {
  return static_cast<const InterpolableTransform&>(value);
}

// static
InterpolationValue InterpolableTransform::AddTo(
    const InterpolationValue& underlying,
    InterpolationValue value,
    CompositeOperation composite) {
  const InterpolableTransform& transform = From(*value.interpolable_value);
  TransformOperations sum = From(*underlying.interpolable_value).operations_;
  if (composite == CompositeOperation::kAccumulate) {
    sum = AccumulateTransforms(sum, transform.operations_);
  } else {
    DCHECK_EQ(composite, CompositeOperation::kAdd);
    sum.insert(sum.end(), transform.operations_.begin(),
               transform.operations_.end());
  }
  value.interpolable_value = std::make_unique<InterpolableTransform>(
      std::move(sum), transform.box_dependent_matrix_);
  return value;
}

// static
bool InterpolableTransform::IsDiscrete(const PairwiseInterpolationValue& pair) {
  return !CanSmoothlyBlendTransforms(From(*pair.start).operations_,
                                     From(*pair.end).operations_);
}

std::unique_ptr<InterpolableValue> InterpolableTransform::Clone() const {
  return std::make_unique<InterpolableTransform>(operations_,
                                                 box_dependent_matrix_);
}

std::unique_ptr<InterpolableValue> InterpolableTransform::Interpolate(
    const InterpolableValue& to,
    double progress) const {
  return std::make_unique<InterpolableTransform>(
      BlendTransforms(operations_, From(to).operations_, progress,
                      box_dependent_matrix_),
      box_dependent_matrix_);
}

void InterpolableTransform::ScaleAndAdd(double scale,
                                        const InterpolableValue& other) {
  NOTREACHED();
}

}  // namespace mitto
