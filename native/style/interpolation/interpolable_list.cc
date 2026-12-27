// Copyright 2014 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_filter_list_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/css_shadow_list_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/interpolable_value.cc
// Upstream: third_party/blink/renderer/core/animation/list_interpolation_functions.cc

#include "mitto/style/interpolation/interpolable_list.h"

#include <stddef.h>

#include <algorithm>
#include <memory>
#include <numeric>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"

namespace mitto {

namespace {

// Blink's bound of a list that repeats, without which transitions between
// lists that are on their way could use up all memory.
size_t CommonLength(size_t a,
                    size_t b,
                    InterpolableList::LengthMatching length_matching) {
  if (length_matching == InterpolableList::LengthMatching::kEqual) {
    DCHECK_EQ(a, b);
    return a;
  }
  return std::min(std::lcm(a, b), InterpolableList::kMaxRepeatedLength);
}

}  // namespace

InterpolableList::InterpolableList(Items items) : items_(std::move(items)) {}

InterpolableList::~InterpolableList() = default;

// static
InterpolableList& InterpolableList::From(InterpolableValue& value) {
  return static_cast<InterpolableList&>(value);
}

// static
const InterpolableList& InterpolableList::From(const InterpolableValue& value) {
  return static_cast<const InterpolableList&>(value);
}

// static
PairwiseInterpolationValue InterpolableList::MaybeMerge(
    InterpolationValue start,
    InterpolationValue end,
    MergeItems merge_items,
    LengthMatching length_matching) {
  const Items& start_items = From(*start.interpolable_value).items_;
  const Items& end_items = From(*end.interpolable_value).items_;
  DCHECK(!start_items.empty());
  DCHECK(!end_items.empty());
  Items merged_start;
  Items merged_end;
  const size_t length =
      CommonLength(start_items.size(), end_items.size(), length_matching);
  for (size_t i = 0; i < length; ++i) {
    PairwiseInterpolationValue merged =
        merge_items(start_items[i % start_items.size()]->Clone(),
                    end_items[i % end_items.size()]->Clone());
    if (!merged) {
      return {};
    }
    merged_start.push_back(std::move(merged.start));
    merged_end.push_back(std::move(merged.end));
  }
  return PairwiseInterpolationValue(
      std::make_unique<InterpolableList>(std::move(merged_start)),
      std::make_unique<InterpolableList>(std::move(merged_end)));
}

// static
void InterpolableList::Composite(InterpolationValue& underlying,
                                 double underlying_fraction,
                                 InterpolationValue value,
                                 AreCompatible are_compatible) {
  Composite(
      underlying, underlying_fraction, std::move(value), are_compatible,
      [](InterpolableValue& item, double scale,
         const InterpolableValue& other) { item.ScaleAndAdd(scale, other); });
}

void InterpolableList::Composite(InterpolationValue& underlying,
                                 double underlying_fraction,
                                 InterpolationValue value,
                                 AreCompatible are_compatible,
                                 CompositeItems composite_items,
                                 LengthMatching length_matching) {
  InterpolableList& list = From(*underlying.interpolable_value);
  const Items& items = From(*value.interpolable_value).items_;
  DCHECK(!list.items_.empty());
  DCHECK(!items.empty());
  const size_t length =
      CommonLength(list.items_.size(), items.size(), length_matching);
  for (size_t i = 0; i < length; ++i) {
    if (!are_compatible(*list.items_[i % list.items_.size()],
                        *items[i % items.size()])) {
      underlying = std::move(value);
      return;
    }
  }
  list.RepeatTo(length);
  for (size_t i = 0; i < length; ++i) {
    composite_items(*list.items_[i], underlying_fraction,
                    *items[i % items.size()]);
  }
}

// static
PairwiseInterpolationValue InterpolableList::MaybeMergePadded(
    InterpolationValue start,
    InterpolationValue end,
    MakeCompatible make_compatible,
    CreateNeutral create_neutral) {
  Items& start_items = From(*start.interpolable_value).items_;
  Items& end_items = From(*end.interpolable_value).items_;
  for (size_t i = 0; i < std::min(start_items.size(), end_items.size()); ++i) {
    if (!make_compatible(*start_items[i], *end_items[i])) {
      return {};
    }
  }
  while (start_items.size() < end_items.size()) {
    start_items.push_back(create_neutral(*end_items[start_items.size()]));
  }
  while (end_items.size() < start_items.size()) {
    end_items.push_back(create_neutral(*start_items[end_items.size()]));
  }
  return PairwiseInterpolationValue(std::move(start.interpolable_value),
                                    std::move(end.interpolable_value));
}

// static
InterpolationValue InterpolableList::AddTo(const InterpolationValue& underlying,
                                           InterpolationValue value,
                                           CompositeOperation composite,
                                           AreCompatible are_compatible) {
  InterpolationValue sum(underlying.interpolable_value->Clone());
  Items& sum_items = From(*sum.interpolable_value).items_;
  Items& items = From(*value.interpolable_value).items_;
  size_t added = 0;
  if (composite == CompositeOperation::kAccumulate) {
    added = std::min(sum_items.size(), items.size());
    for (size_t i = 0; i < added; ++i) {
      if (!are_compatible(*sum_items[i], *items[i])) {
        return value;
      }
    }
    for (size_t i = 0; i < added; ++i) {
      sum_items[i]->ScaleAndAdd(1, *items[i]);
    }
  } else {
    DCHECK_EQ(composite, CompositeOperation::kAdd);
  }
  for (size_t i = added; i < items.size(); ++i) {
    sum_items.push_back(std::move(items[i]));
  }
  return sum;
}

std::unique_ptr<InterpolableValue> InterpolableList::Clone() const {
  Items items;
  for (const std::unique_ptr<InterpolableValue>& item : items_) {
    items.push_back(item->Clone());
  }
  return std::make_unique<InterpolableList>(std::move(items));
}

std::unique_ptr<InterpolableValue> InterpolableList::Interpolate(
    const InterpolableValue& to,
    double progress) const {
  const Items& to_items = From(to).items_;
  DCHECK_EQ(items_.size(), to_items.size());
  Items items;
  for (size_t i = 0; i < items_.size(); ++i) {
    items.push_back(items_[i]->Interpolate(*to_items[i], progress));
  }
  return std::make_unique<InterpolableList>(std::move(items));
}

void InterpolableList::ScaleAndAdd(double scale,
                                   const InterpolableValue& other) {
  const Items& other_items = From(other).items_;
  DCHECK_EQ(items_.size(), other_items.size());
  for (size_t i = 0; i < items_.size(); ++i) {
    items_[i]->ScaleAndAdd(scale, *other_items[i]);
  }
}

void InterpolableList::RepeatTo(size_t length) {
  const size_t own_length = items_.size();
  for (size_t i = own_length; i < length; ++i) {
    items_.push_back(items_[i % own_length]->Clone());
  }
}

}  // namespace mitto
