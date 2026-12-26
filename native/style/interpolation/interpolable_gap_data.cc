// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/gap_data_list_interpolation_functions.cc
// Upstream: third_party/blink/renderer/core/animation/interpolable_gap_data_auto_repeater.cc
// Upstream: third_party/blink/renderer/core/css/css_gap_decoration_property_utils.cc

#include "mitto/style/interpolation/interpolable_gap_data.h"

#include <stddef.h>

#include <algorithm>
#include <memory>
#include <optional>
#include <utility>

#include "base/check_op.h"
#include "base/memory/ptr_util.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_repeat_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_list.h"
#include "mitto/style/css_length_conversion.h"

namespace mitto {

InterpolableGapData::ListBuilder::ListBuilder() = default;
InterpolableGapData::ListBuilder::~ListBuilder() = default;

void InterpolableGapData::ListBuilder::AddValue(
    std::unique_ptr<InterpolableValue> value) {
  InterpolableList::Items values;
  values.push_back(std::move(value));
  AddRepeater(std::move(values), /*count=*/1);
}

void InterpolableGapData::ListBuilder::AddRepeater(
    InterpolableList::Items values,
    std::optional<int> count) {
  if (std::ranges::any_of(values,
                          [](const std::unique_ptr<InterpolableValue>& value) {
                            return !value;
                          })) {
    has_null_ = true;
    return;
  }
  if (!count) {
    items_.push_back(base::WrapUnique(new InterpolableGapData(
        /*is_auto_repeater=*/true,
        std::make_unique<InterpolableList>(std::move(values)))));
    return;
  }
  // No list goes over with more, so that a large number need not come to as
  // many.
  for (int i = 0;
       i < *count && items_.size() < InterpolableList::kMaxRepeatedLength;
       ++i) {
    for (const std::unique_ptr<InterpolableValue>& value : values) {
      InterpolableList::Items item;
      item.push_back(value->Clone());
      items_.push_back(base::WrapUnique(new InterpolableGapData(
          /*is_auto_repeater=*/false,
          std::make_unique<InterpolableList>(std::move(item)))));
    }
  }
}

InterpolationValue InterpolableGapData::ListBuilder::Build() && {
  if (has_null_) {
    return {};
  }
  DCHECK(!items_.empty());
  return InterpolationValue(
      std::make_unique<InterpolableList>(std::move(items_)));
}

InterpolableGapData::InterpolableGapData(
    bool is_auto_repeater,
    std::unique_ptr<InterpolableValue> values)
    : is_auto_repeater_(is_auto_repeater), values_(std::move(values)) {
  DCHECK(is_auto_repeater_ || Values().size() == 1);
}

InterpolableGapData::~InterpolableGapData() = default;

// static
InterpolationValue InterpolableGapData::MaybeConvertCssValue(
    const CssValue& value,
    const CssLengthResolver& resolver,
    ConvertCssValue convert,
    ConvertCssValue convert_repeated) {
  ListBuilder builder;
  const auto* const list = DynamicTo<CssValueList>(&value);
  if (!list) {
    builder.AddValue(convert(value));
    return std::move(builder).Build();
  }
  for (const scoped_refptr<const CssValue>& item : *list) {
    const auto* const repeat = DynamicTo<CssRepeatValue>(item.get());
    if (!repeat) {
      builder.AddValue(convert(*item));
      continue;
    }
    InterpolableList::Items values;
    for (const scoped_refptr<const CssValue>& repeated : repeat->Values()) {
      values.push_back(repeat->IsAutoRepeat() ? convert_repeated(*repeated)
                                              : convert(*repeated));
    }
    builder.AddRepeater(std::move(values),
                        repeat->IsAutoRepeat()
                            ? std::nullopt
                            : std::optional<int>(ComputeInteger(
                                  *repeat->Repetitions(), resolver)));
  }
  return std::move(builder).Build();
}

// static
InterpolationValue InterpolableGapData::CreateNeutral(
    const InterpolationValue& underlying,
    InterpolableList::CreateNeutral create_neutral) {
  if (!underlying) {
    return {};
  }
  InterpolableList::Items items;
  for (const std::unique_ptr<InterpolableValue>& item :
       InterpolableList::From(*underlying.interpolable_value).items()) {
    const InterpolableGapData& data = From(*item);
    InterpolableList::Items values;
    for (const std::unique_ptr<InterpolableValue>& value : data.Values()) {
      values.push_back(create_neutral(*value));
    }
    items.push_back(base::WrapUnique(new InterpolableGapData(
        data.is_auto_repeater_,
        std::make_unique<InterpolableList>(std::move(values)))));
  }
  return InterpolationValue(
      std::make_unique<InterpolableList>(std::move(items)));
}

// static
PairwiseInterpolationValue InterpolableGapData::MaybeMerge(
    InterpolationValue start,
    InterpolationValue end,
    InterpolableList::MergeItems merge_values) {
  return InterpolableList::MaybeMerge(
      std::move(start), std::move(end),
      [merge_values](std::unique_ptr<InterpolableValue> start_item,
                     std::unique_ptr<InterpolableValue> end_item) {
        if (!AreCompatible(*start_item, *end_item)) {
          return PairwiseInterpolationValue();
        }
        InterpolableGapData& start_data = From(*start_item);
        InterpolableGapData& end_data = From(*end_item);
        PairwiseInterpolationValue values = InterpolableList::MaybeMerge(
            InterpolationValue(std::move(start_data.values_)),
            InterpolationValue(std::move(end_data.values_)), merge_values);
        if (!values) {
          return values;
        }
        start_data.values_ = std::move(values.start);
        end_data.values_ = std::move(values.end);
        return PairwiseInterpolationValue(std::move(start_item),
                                          std::move(end_item));
      });
}

// static
void InterpolableGapData::Composite(
    InterpolationValue& underlying,
    double underlying_fraction,
    InterpolationValue value,
    InterpolableList::CompositeItems composite_values) {
  InterpolableList::Composite(
      underlying, underlying_fraction, std::move(value), &AreCompatible,
      [composite_values](InterpolableValue& item, double scale,
                         const InterpolableValue& other) {
        InterpolableGapData& data = From(item);
        InterpolationValue values(std::move(data.values_));
        InterpolableList::Composite(
            values, scale, InterpolationValue(From(other).values_->Clone()),
            [](const InterpolableValue& a, const InterpolableValue& b) {
              return true;
            },
            composite_values);
        data.values_ = std::move(values.interpolable_value);
      });
}

std::unique_ptr<InterpolableValue> InterpolableGapData::Clone() const {
  return base::WrapUnique(
      new InterpolableGapData(is_auto_repeater_, values_->Clone()));
}

std::unique_ptr<InterpolableValue> InterpolableGapData::Interpolate(
    const InterpolableValue& to,
    double progress) const {
  DCHECK(AreCompatible(*this, to));
  return base::WrapUnique(new InterpolableGapData(
      is_auto_repeater_, values_->Interpolate(*From(to).values_, progress)));
}

void InterpolableGapData::ScaleAndAdd(double scale,
                                      const InterpolableValue& other) {
  DCHECK(AreCompatible(*this, other));
  values_->ScaleAndAdd(scale, *From(other).values_);
}

// static
InterpolableGapData& InterpolableGapData::From(InterpolableValue& value) {
  return static_cast<InterpolableGapData&>(value);
}

// static
const InterpolableGapData& InterpolableGapData::From(
    const InterpolableValue& value) {
  return static_cast<const InterpolableGapData&>(value);
}

// static
bool InterpolableGapData::AreCompatible(const InterpolableValue& a,
                                        const InterpolableValue& b) {
  return From(a).is_auto_repeater_ == From(b).is_auto_repeater_;
}

const InterpolableList::Items& InterpolableGapData::Values() const {
  return InterpolableList::From(*values_).items();
}

}  // namespace mitto
