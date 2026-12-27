// Copyright 2014 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A value of several parts that go over one by one, and the lists that repeat
// theirs, or take in neutral ones, to be of one length.
//
// Upstream: third_party/blink/renderer/core/animation/css_filter_list_interpolation_type.h
// Upstream: third_party/blink/renderer/core/animation/css_shadow_list_interpolation_type.h
// Upstream: third_party/blink/renderer/core/animation/interpolable_value.h
// Upstream: third_party/blink/renderer/core/animation/list_interpolation_functions.h

#ifndef MITTO_STYLE_INTERPOLATION_INTERPOLABLE_LIST_H_
#define MITTO_STYLE_INTERPOLATION_INTERPOLABLE_LIST_H_

#include <stddef.h>

#include <memory>
#include <vector>

#include "base/functional/function_ref.h"
#include "mitto/style/interpolation/composite_operation.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_value.h"

namespace mitto {

class InterpolableList final : public InterpolableValue {
 public:
  using Items = std::vector<std::unique_ptr<InterpolableValue>>;

  // The most items that a list repeats up to. The rest of a longer one is lost.
  static constexpr size_t kMaxRepeatedLength = 1000;

  // How two lists come to one length.
  enum class LengthMatching {
    // Both repeat up to the lowest common multiple of their lengths.
    kLowestCommonMultiple,
    // They have one already, which may be a longer one than lists repeat up to.
    kEqual,
  };

  // How two items go over into each other, or no value if they do not.
  using MergeItems = base::FunctionRef<PairwiseInterpolationValue(
      std::unique_ptr<InterpolableValue> start,
      std::unique_ptr<InterpolableValue> end)>;
  using AreCompatible = base::FunctionRef<bool(const InterpolableValue& a,
                                               const InterpolableValue& b)>;
  // Puts `other` on top of `item`, of which `scale` stays.
  using CompositeItems =
      base::FunctionRef<void(InterpolableValue& item,
                             double scale,
                             const InterpolableValue& other)>;
  // Gives two items the form in which they go over into each other, or returns
  // false if they do not.
  using MakeCompatible =
      base::FunctionRef<bool(InterpolableValue& a, InterpolableValue& b)>;
  // One that goes over into `item` from nothing.
  using CreateNeutral = base::FunctionRef<std::unique_ptr<InterpolableValue>(
      const InterpolableValue& item)>;

  explicit InterpolableList(Items items);
  ~InterpolableList() override;

  // `value` as the list that it is.
  static InterpolableList& From(InterpolableValue& value);
  static const InterpolableList& From(const InterpolableValue& value);

  // Two values that are lists with items, brought to one length, or no value if
  // some items do not go over.
  static PairwiseInterpolationValue MaybeMerge(
      InterpolationValue start,
      InterpolationValue end,
      MergeItems merge_items,
      LengthMatching length_matching = LengthMatching::kLowestCommonMultiple);
  // Puts `value` on top of `underlying`, of which `underlying_fraction` stays,
  // with both repeated in the same way, or in its place if some items do not go
  // together.
  static void Composite(InterpolationValue& underlying,
                        double underlying_fraction,
                        InterpolationValue value,
                        AreCompatible are_compatible);
  // As above, for items that do not simply add up.
  static void Composite(
      InterpolationValue& underlying,
      double underlying_fraction,
      InterpolationValue value,
      AreCompatible are_compatible,
      CompositeItems composite_items,
      LengthMatching length_matching = LengthMatching::kLowestCommonMultiple);

  // The two functions for lists that do not repeat, such as one of shadows. Any
  // list may be empty.

  // Two values with neutral items at the end of the shorter one, or no value if
  // some items do not go over.
  static PairwiseInterpolationValue MaybeMergePadded(
      InterpolationValue start,
      InterpolationValue end,
      MakeCompatible make_compatible,
      CreateNeutral create_neutral);
  // `value` on top of `underlying`: after its items to add, or added to them
  // one by one to accumulate, but for items that do not add up, where it stays
  // as it is.
  static InterpolationValue AddTo(const InterpolationValue& underlying,
                                  InterpolationValue value,
                                  CompositeOperation composite,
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
