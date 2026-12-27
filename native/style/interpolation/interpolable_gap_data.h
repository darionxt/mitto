// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The items of the colors and widths of the rules in gaps, which go over into
// each other one by one.
//
// Upstream: third_party/blink/renderer/core/animation/gap_data_list_interpolation_functions.h
// Upstream: third_party/blink/renderer/core/animation/interpolable_gap_data_auto_repeater.h
// Upstream: third_party/blink/renderer/core/css/css_gap_decoration_property_utils.h

#ifndef MITTO_STYLE_INTERPOLATION_INTERPOLABLE_GAP_DATA_H_
#define MITTO_STYLE_INTERPOLATION_INTERPOLABLE_GAP_DATA_H_

#include <memory>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "base/check_op.h"
#include "base/functional/function_ref.h"
#include "mitto/style/gap_data_list.h"
#include "mitto/style/interpolation/interpolable_list.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_value.h"

namespace mitto {

class CssLengthResolver;
class CssValue;

// One value, or all those of a repeat(auto, ...). A repeat() with a number is
// no item of its own but as many as it comes to.
//
// The static functions are for an InterpolationValue that is an
// InterpolableList of such items.
class InterpolableGapData final : public InterpolableValue {
 public:
  // Null for one that does not go over.
  using ConvertCssValue = base::FunctionRef<std::unique_ptr<InterpolableValue>(
      const CssValue& value)>;

  ~InterpolableGapData() override;

  template <typename T>
  static InterpolationValue ConvertList(
      const GapDataList<T>& list,
      base::FunctionRef<std::unique_ptr<InterpolableValue>(const T& value)>
          convert);
  // `value` is a list, or one value alone. `convert_repeated` is for the values
  // of a repeat(auto, ...), and `convert` for all others.
  static InterpolationValue MaybeConvertCssValue(
      const CssValue& value,
      const CssLengthResolver& resolver,
      ConvertCssValue convert,
      ConvertCssValue convert_repeated);
  template <typename T>
  static GapDataList<T> CreateGapDataList(
      const InterpolationValue& value,
      base::FunctionRef<T(const InterpolableValue& value)> create);

  // A list that leaves `underlying`, whose values `create_neutral` takes, as it
  // is.
  static InterpolationValue CreateNeutral(
      const InterpolationValue& underlying,
      InterpolableList::CreateNeutral create_neutral);
  // As InterpolableList's, but a list with a repeat(auto, ...), which has no
  // more than one, goes together only with one that has as many items before
  // and after its own.
  static PairwiseInterpolationValue MaybeMerge(
      InterpolationValue start,
      InterpolationValue end,
      InterpolableList::MergeItems merge_values);
  static void Composite(InterpolationValue& underlying,
                        double underlying_fraction,
                        InterpolationValue value,
                        InterpolableList::CompositeItems composite_values);

  // InterpolableValue:
  std::unique_ptr<InterpolableValue> Clone() const override;
  std::unique_ptr<InterpolableValue> Interpolate(
      const InterpolableValue& to,
      double progress) const override;
  void ScaleAndAdd(double scale, const InterpolableValue& other) override;

 private:
  // Adds items to a list as the parts of a value give them.
  class ListBuilder {
   public:
    ListBuilder();
    ListBuilder(const ListBuilder&) = delete;
    ListBuilder& operator=(const ListBuilder&) = delete;
    ~ListBuilder();

    void AddValue(std::unique_ptr<InterpolableValue> value);
    // `count` is null for a repeat(auto, ...).
    void AddRepeater(InterpolableList::Items values, std::optional<int> count);

    // No value if one of those that went in is null, or if the list has a
    // repeat(auto, ...) and more items than this makes of any.
    InterpolationValue Build() &&;

   private:
    InterpolableList::Items items_;
    bool has_auto_repeater_ = false;
    bool has_all_items_ = true;
    bool has_null_ = false;
  };

  InterpolableGapData(bool is_auto_repeater,
                      std::unique_ptr<InterpolableValue> values);

  static InterpolableGapData& From(InterpolableValue& value);
  static const InterpolableGapData& From(const InterpolableValue& value);
  static bool AreCompatible(const InterpolableValue& a,
                            const InterpolableValue& b);
  // GapDataListInterpolationFunctions: how two lists come to one length, or
  // null if they do not go together.
  static std::optional<InterpolableList::LengthMatching> MatchLengths(
      const InterpolationValue& a,
      const InterpolationValue& b);

  const InterpolableList::Items& Values() const;

  const bool is_auto_repeater_;
  // An InterpolableList, of one item unless it repeats.
  std::unique_ptr<InterpolableValue> values_;
};

// static
template <typename T>
InterpolationValue InterpolableGapData::ConvertList(
    const GapDataList<T>& list,
    base::FunctionRef<std::unique_ptr<InterpolableValue>(const T& value)>
        convert) {
  ListBuilder builder;
  for (const typename GapDataList<T>::Item& item : list.Items()) {
    if (const T* const value = std::get_if<T>(&item)) {
      builder.AddValue(convert(*value));
      continue;
    }
    const auto& repeater = std::get<typename GapDataList<T>::Repeater>(item);
    InterpolableList::Items values;
    for (const T& value : repeater.values) {
      values.push_back(convert(value));
    }
    builder.AddRepeater(std::move(values), repeater.count);
  }
  return std::move(builder).Build();
}

// static
template <typename T>
GapDataList<T> InterpolableGapData::CreateGapDataList(
    const InterpolationValue& value,
    base::FunctionRef<T(const InterpolableValue& value)> create) {
  std::vector<typename GapDataList<T>::Item> items;
  for (const std::unique_ptr<InterpolableValue>& item :
       InterpolableList::From(*value.interpolable_value).items()) {
    const InterpolableGapData& data = From(*item);
    std::vector<T> values;
    for (const std::unique_ptr<InterpolableValue>& data_value : data.Values()) {
      values.push_back(create(*data_value));
    }
    if (data.is_auto_repeater_) {
      items.emplace_back(typename GapDataList<T>::Repeater{
          .values = std::move(values), .count = std::nullopt});
    } else {
      DCHECK_EQ(values.size(), 1u);
      items.emplace_back(std::move(values.front()));
    }
  }
  return GapDataList<T>(std::move(items));
}

}  // namespace mitto

#endif  // MITTO_STYLE_INTERPOLATION_INTERPOLABLE_GAP_DATA_H_
