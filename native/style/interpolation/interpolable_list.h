// Copyright 2014 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A value of several parts that go over one by one, and the lists that repeat
// theirs to be of one length.
//
// Upstream: third_party/blink/renderer/core/animation/interpolable_value.h
// Upstream: third_party/blink/renderer/core/animation/list_interpolation_functions.h

#ifndef MITTO_STYLE_INTERPOLATION_INTERPOLABLE_LIST_H_
#define MITTO_STYLE_INTERPOLATION_INTERPOLABLE_LIST_H_

#include <stddef.h>

#include <memory>
#include <vector>

#include "base/functional/function_ref.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_value.h"

namespace mitto {

class InterpolableList final : public InterpolableValue {
 public:
  using Items = std::vector<std::unique_ptr<InterpolableValue>>;

  // How two items go over into each other, or no value if they do not.
  using MergeItems = base::FunctionRef<PairwiseInterpolationValue(
      std::unique_ptr<InterpolableValue> start,
      std::unique_ptr<InterpolableValue> end)>;
  using AreCompatible = base::FunctionRef<bool(const InterpolableValue& a,
                                               const InterpolableValue& b)>;

  explicit InterpolableList(Items items);
  ~InterpolableList() override;

  // `value` as the list that it is.
  static InterpolableList& From(InterpolableValue& value);
  static const InterpolableList& From(const InterpolableValue& value);

  // Two values that are lists with items, repeated up to the lowest common
  // multiple of their lengths, or no value if some items do not go over.
  static PairwiseInterpolationValue MaybeMerge(InterpolationValue start,
                                               InterpolationValue end,
                                               MergeItems merge_items);
  // Puts `value` on top of `underlying`, of which `underlying_fraction` stays,
  // with both repeated in the same way, or in its place if some items do not go
  // together.
  static void Composite(InterpolationValue& underlying,
                        double underlying_fraction,
                        InterpolationValue value,
                        AreCompatible are_compatible);

  const Items& items() const { return items_; }

  // InterpolableValue, for lists of one length:
  std::unique_ptr<InterpolableValue> Clone() const override;
  std::unique_ptr<InterpolableValue> Interpolate(
      const InterpolableValue& to,
      double progress) const override;
  void ScaleAndAdd(double scale, const InterpolableValue& other) override;

 private:
  void RepeatTo(size_t length);

  Items items_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_INTERPOLATION_INTERPOLABLE_LIST_H_
