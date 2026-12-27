// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The value of a keyframe as an interpolation type takes it: a part that goes
// over into that of the next keyframe, and one that both have in common.
//
// Upstream: third_party/blink/renderer/core/animation/interpolation_value.h
// Upstream: third_party/blink/renderer/core/animation/non_interpolable_value.h
// Upstream: third_party/blink/renderer/core/animation/pairwise_interpolation_value.h

#ifndef MITTO_STYLE_INTERPOLATION_INTERPOLATION_VALUE_H_
#define MITTO_STYLE_INTERPOLATION_INTERPOLATION_VALUE_H_

#include <memory>

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/style/interpolation/interpolable_value.h"

namespace mitto {

// Only the interpolation type that made one looks into it.
class NonInterpolableValue : public base::RefCounted<NonInterpolableValue> {
 public:
  NonInterpolableValue(const NonInterpolableValue&) = delete;
  NonInterpolableValue& operator=(const NonInterpolableValue&) = delete;

 protected:
  friend class base::RefCounted<NonInterpolableValue>;
  NonInterpolableValue();
  virtual ~NonInterpolableValue();
};

// One without either part stands for no value, which the type cannot take in.
struct InterpolationValue {
  InterpolationValue();
  explicit InterpolationValue(
      std::unique_ptr<InterpolableValue> interpolable_value,
      scoped_refptr<const NonInterpolableValue> non_interpolable_value =
          nullptr);
  InterpolationValue(InterpolationValue&&);
  InterpolationValue& operator=(InterpolationValue&&);
  ~InterpolationValue();

  explicit operator bool() const {
    return interpolable_value || non_interpolable_value;
  }

  std::unique_ptr<InterpolableValue> interpolable_value;
  scoped_refptr<const NonInterpolableValue> non_interpolable_value;
  // Whether something of it came from attr(), as KeyframeValue has it.
  bool is_attr_tainted = false;
};

// Those of two keyframes, or none if they do not go over into each other.
struct PairwiseInterpolationValue {
  PairwiseInterpolationValue();
  PairwiseInterpolationValue(std::unique_ptr<InterpolableValue> start,
                             std::unique_ptr<InterpolableValue> end,
                             scoped_refptr<const NonInterpolableValue>
                                 non_interpolable_value = nullptr);
  PairwiseInterpolationValue(PairwiseInterpolationValue&&);
  PairwiseInterpolationValue& operator=(PairwiseInterpolationValue&&);
  ~PairwiseInterpolationValue();

  explicit operator bool() const { return !!start; }

  std::unique_ptr<InterpolableValue> start;
  std::unique_ptr<InterpolableValue> end;
  scoped_refptr<const NonInterpolableValue> non_interpolable_value;
  // Whether something of either came from attr().
  bool is_attr_tainted = false;
};

}  // namespace mitto

#endif  // MITTO_STYLE_INTERPOLATION_INTERPOLATION_VALUE_H_
