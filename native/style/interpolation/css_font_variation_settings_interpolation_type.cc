// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_font_variation_settings_interpolation_type.cc

#include "mitto/style/interpolation/css_font_variation_settings_interpolation_type.h"

#include <stddef.h>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "base/check_op.h"
#include "base/memory/ref_counted.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_clamping.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/font_builder.h"
#include "mitto/style/interpolation/interpolable_list.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/style_builder_converter.h"
#include "mitto/style/style_font.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

namespace {

using Setting = StyleFontDescription::Setting<float>;

// The axes, whose values go over only into those of the same ones.
class AxesValue final : public NonInterpolableValue {
 public:
  explicit AxesValue(std::vector<std::string> tags) : tags_(std::move(tags)) {}

  const std::vector<std::string>& tags() const { return tags_; }

 private:
  ~AxesValue() override = default;

  const std::vector<std::string> tags_;
};

const std::vector<std::string>& TagsOf(const InterpolationValue& value) {
  return static_cast<const AxesValue&>(*value.non_interpolable_value).tags();
}

// `normal` goes over into nothing.
InterpolationValue ValueOf(const std::vector<Setting>& settings) {
  if (settings.empty()) {
    return {};
  }
  InterpolableList::Items numbers;
  std::vector<std::string> tags;
  for (const Setting& setting : settings) {
    numbers.push_back(std::make_unique<InterpolableNumber>(setting.value));
    tags.push_back(setting.tag);
  }
  return InterpolationValue(
      std::make_unique<InterpolableList>(std::move(numbers)),
      base::MakeRefCounted<AxesValue>(std::move(tags)));
}

}  // namespace

InterpolationValue
CssFontVariationSettingsInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  if (!underlying) {
    return {};
  }
  InterpolableList::Items zeros;
  for (size_t i = 0; i < TagsOf(underlying).size(); ++i) {
    zeros.push_back(std::make_unique<InterpolableNumber>(0));
  }
  return InterpolationValue(
      std::make_unique<InterpolableList>(std::move(zeros)),
      underlying.non_interpolable_value);
}

InterpolationValue CssFontVariationSettingsInterpolationType::MaybeConvertStyle(
    const ComputedStyle& style,
    const InterpolationEnvironment& environment) const {
  return ValueOf(style.GetFontDescription().variation_settings);
}

InterpolationValue CssFontVariationSettingsInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  return ValueOf(style_builder_converter::ConvertFontVariationSettings(
      environment.state(), value));
}

PairwiseInterpolationValue
CssFontVariationSettingsInterpolationType::MaybeMergeSingles(
    InterpolationValue start,
    InterpolationValue end) const {
  if (TagsOf(start) != TagsOf(end)) {
    return {};
  }
  return PairwiseInterpolationValue(std::move(start.interpolable_value),
                                    std::move(end.interpolable_value),
                                    std::move(start.non_interpolable_value));
}

void CssFontVariationSettingsInterpolationType::Composite(
    InterpolationValue& underlying,
    double underlying_fraction,
    InterpolationValue value,
    double interpolation_fraction) const {
  if (TagsOf(underlying) != TagsOf(value)) {
    underlying = std::move(value);
    return;
  }
  underlying.interpolable_value->ScaleAndAdd(underlying_fraction,
                                             *value.interpolable_value);
}

void CssFontVariationSettingsInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  const InterpolableList::Items& numbers =
      InterpolableList::From(*value.interpolable_value).items();
  const std::vector<std::string>& tags = TagsOf(value);
  DCHECK_EQ(numbers.size(), tags.size());
  std::vector<Setting> settings;
  for (size_t i = 0; i < tags.size(); ++i) {
    settings.push_back(
        {.tag = tags[i],
         .value = ClampToFloat(
             static_cast<const InterpolableNumber&>(*numbers[i]).Value())});
  }
  environment.state().font_builder().Description().variation_settings =
      std::move(settings);
}

}  // namespace mitto
