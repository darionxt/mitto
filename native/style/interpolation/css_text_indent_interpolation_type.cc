// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_text_indent_interpolation_type.cc

#include "mitto/style/interpolation/css_text_indent_interpolation_type.h"

#include <memory>
#include <utility>

#include "base/check.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_list.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/interpolation/interpolable_length.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/length.h"
#include "mitto/style/style_builder_converter.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

namespace {

// `hanging` and `each-line`, of which two values have to have the same.
class FlagsValue final : public NonInterpolableValue {
 public:
  explicit FlagsValue(TextIndentFlags flags) : flags_(flags) {}

  TextIndentFlags flags() const { return flags_; }

 private:
  ~FlagsValue() override = default;

  const TextIndentFlags flags_;
};

TextIndentFlags FlagsOf(const InterpolationValue& value) {
  return static_cast<const FlagsValue&>(*value.non_interpolable_value).flags();
}

InterpolationValue ValueOf(std::unique_ptr<InterpolableLength> length,
                           TextIndentFlags flags) {
  DCHECK(length);
  return InterpolationValue(std::move(length),
                            base::MakeRefCounted<FlagsValue>(flags));
}

}  // namespace

InterpolationValue CssTextIndentInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  // As in Blink, one without a keyword, which takes the place of one with it.
  return ValueOf(InterpolableLength::CreatePixels(0),
                 TextIndentFlags::kDefault);
}

InterpolationValue CssTextIndentInterpolationType::MaybeConvertStyle(
    const ComputedStyle& style,
    const InterpolationEnvironment& environment) const {
  return ValueOf(InterpolableLength::MaybeConvertLength(
                     style.TextIndent(), environment.property().id(),
                     style.EffectiveZoom(), EInterpolateSize::kNumericOnly),
                 style.GetTextIndentFlags());
}

InterpolationValue CssTextIndentInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  const auto* const list = DynamicTo<CssValueList>(&value);
  if (!list) {
    return ValueOf(InterpolableLength::MaybeConvertCssValue(value),
                   TextIndentFlags::kDefault);
  }
  std::unique_ptr<InterpolableLength> length;
  TextIndentFlags flags = TextIndentFlags::kDefault;
  for (const scoped_refptr<const CssValue>& item : *list) {
    if (CssIdentifierValue::Is(*item)) {
      flags |= style_builder_converter::ConvertKeyword<TextIndentFlags>(*item);
    } else {
      length = InterpolableLength::MaybeConvertCssValue(*item);
    }
  }
  return ValueOf(std::move(length), flags);
}

PairwiseInterpolationValue CssTextIndentInterpolationType::MaybeMergeSingles(
    InterpolationValue start,
    InterpolationValue end) const {
  if (FlagsOf(start) != FlagsOf(end)) {
    return {};
  }
  PairwiseInterpolationValue lengths = InterpolableLength::MaybeMerge(
      InterpolableLength::From(std::move(start.interpolable_value)),
      InterpolableLength::From(std::move(end.interpolable_value)));
  lengths.non_interpolable_value = std::move(start.non_interpolable_value);
  return lengths;
}

void CssTextIndentInterpolationType::Composite(
    InterpolationValue& underlying,
    double underlying_fraction,
    InterpolationValue value,
    double interpolation_fraction) const {
  if (FlagsOf(underlying) != FlagsOf(value)) {
    underlying = std::move(value);
    return;
  }
  underlying.interpolable_value->ScaleAndAdd(underlying_fraction,
                                             *value.interpolable_value);
}

void CssTextIndentInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  StyleResolverState& state = environment.state();
  state.builder().SetTextIndent(
      InterpolableLength::From(*value.interpolable_value)
          .CreateLength(state.LengthConversionData(),
                        Length::ValueRange::kAll));
  state.builder().SetTextIndentFlags(FlagsOf(value));
}

}  // namespace mitto
