// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A function of filter or backdrop-filter on its way between two.
//
// Upstream: third_party/blink/renderer/core/animation/interpolable_filter.h

#ifndef MITTO_STYLE_INTERPOLATION_INTERPOLABLE_FILTER_H_
#define MITTO_STYLE_INTERPOLATION_INTERPOLABLE_FILTER_H_

#include <memory>

#include "mitto/css/css_value_id.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/style_paint_types.h"

namespace mitto {

class CssToLengthConversionData;
class CssValue;
class InterpolationEnvironment;

class InterpolableFilter final : public InterpolableValue {
 public:
  // `value` is the InterpolableLength of blur(), the InterpolableShadow of
  // drop-shadow() or the InterpolableNumber of any other `function`: degrees
  // for hue-rotate(), and else a number, of which 1 is 100%.
  InterpolableFilter(CssValueId function,
                     std::unique_ptr<InterpolableValue> value);
  ~InterpolableFilter() override;

  // The function that a keyframe gives with `value`, or null for a filter of
  // SVG's and for a shadow that does not go over.
  static std::unique_ptr<InterpolableFilter> MaybeConvertCssValue(
      const CssValue& value,
      const InterpolationEnvironment& environment);
  // The same for one of a style, whose lengths have `zoom` in them.
  static std::unique_ptr<InterpolableFilter> MaybeConvertOperation(
      const FilterOperation& operation,
      float zoom,
      const InterpolationEnvironment& environment);
  // `value` as the filter that it is.
  static InterpolableFilter& From(InterpolableValue& value);
  static const InterpolableFilter& From(const InterpolableValue& value);

  // Whether both are of one function, as only those go together.
  static bool AreCompatible(const InterpolableFilter& a,
                            const InterpolableFilter& b);
  // The same, which readies two of one function to go over into each other.
  static bool MakeCompatible(InterpolableFilter& a, InterpolableFilter& b);

  // The filter of the same function that changes nothing, such as opacity(1).
  std::unique_ptr<InterpolableFilter> CreateNeutral() const;

  FilterOperation CreateOperation(
      const CssToLengthConversionData& conversion) const;

  // InterpolableValue. Where a filter that changes nothing has a 1, amounts
  // count from there.
  std::unique_ptr<InterpolableValue> Clone() const override;
  std::unique_ptr<InterpolableValue> Interpolate(
      const InterpolableValue& to,
      double progress) const override;
  void ScaleAndAdd(double scale, const InterpolableValue& other) override;

 private:
  const CssValueId function_;
  std::unique_ptr<InterpolableValue> value_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_INTERPOLATION_INTERPOLABLE_FILTER_H_
