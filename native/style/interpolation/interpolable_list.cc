// Copyright 2014 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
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
constexpr size_t kMaxRepeatedLength = 1000;

size_t CommonLength(size_t a, size_t b) {
  return std::min(std::lcm(a, b), kMaxRepeatedLength);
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
    MergeItems merge_items) {
  const Items& start_items = From(*start.interpolable_value).items_;
  const Items& end_items = From(*end.interpolable_value).items_;
  DCHECK(!start_items.empty());
  DCHECK(!end_items.empty());
  Items merged_start;
  Items merged_end;
  const size_t length = CommonLength(start_items.size(), end_items.size());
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
  InterpolableList& list = From(*underlying.interpolable_value);
  const Items& items = From(*value.interpolable_value).items_;
  DCHECK(!list.items_.empty());
  DCHECK(!items.empty());
  const size_t length = CommonLength(list.items_.size(), items.size());
  for (size_t i = 0; i < length; ++i) {
    if (!are_compatible(*list.items_[i % list.items_.size()],
                        *items[i % items.size()])) {
      underlying = std::move(value);
      return;
    }
  }
  list.RepeatTo(length);
  for (size_t i = 0; i < length; ++i) {
    list.items_[i]->ScaleAndAdd(underlying_fraction, *items[i % items.size()]);
  }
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
