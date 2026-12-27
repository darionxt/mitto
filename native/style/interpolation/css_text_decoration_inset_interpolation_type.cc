// Copyright 2026 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_text_decoration_inset_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/style/text_decoration_inset.h
// Upstream: third_party/blink/renderer/core/style/text_decoration_thickness.cc

#include "mitto/style/interpolation/css_text_decoration_inset_interpolation_type.h"

#include <stddef.h>
#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

#include "base/memory/ref_counted.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/computed_style_getters.h"
#include "mitto/style/interpolation/interpolable_length.h"
#include "mitto/style/interpolation/interpolable_list.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/length.h"
#include "mitto/style/length_functions.h"
#include "mitto/style/style_font.h"
#include "mitto/style/style_resolver_state.h"
#include "mitto/style/style_text_types.h"

namespace mitto {

namespace {

// The places of an inset's parts in a list.
constexpr size_t kStart = 0;
constexpr size_t kEnd = 1;
// How much of what auto stands for comes on top of both lengths.
constexpr size_t kAutoShare = 2;

// Beside a value that is auto all the way.
class AutoInsetValue final : public NonInterpolableValue {
 public:
  AutoInsetValue() = default;

 private:
  ~AutoInsetValue() override = default;
};

bool IsAuto(const InterpolationValue& value) {
  return !!value.non_interpolable_value;
}

InterpolationValue ValueOf(std::unique_ptr<InterpolableValue> start,
                           std::unique_ptr<InterpolableValue> end) {
  InterpolableList::Items items;
  items.push_back(std::move(start));
  items.push_back(std::move(end));
  items.push_back(std::make_unique<InterpolableNumber>(0));
  return InterpolationValue(
      std::make_unique<InterpolableList>(std::move(items)));
}

InterpolationValue AutoValue() {
  InterpolableList::Items items;
  items.push_back(InterpolableLength::CreateNeutral());
  items.push_back(InterpolableLength::CreateNeutral());
  items.push_back(std::make_unique<InterpolableNumber>(1));
  return InterpolationValue(
      std::make_unique<InterpolableList>(std::move(items)),
      base::MakeRefCounted<AutoInsetValue>());
}

// TextDecorationThickness::Resolve()
float DecorationThicknessOf(const ComputedStyleGetters& style) {
  const TextDecorationThickness& thickness = style.GetTextDecorationThickness();
  if (thickness.IsFromFont()) {
    return style.GetFont()
        ->GetFont()
        .PrimaryFont()
        .metrics()
        .underline_thickness;
  }
  const float font_size = style.GetFontDescription().computed_size;
  return thickness.IsAuto() ? font_size / 10
                            : std::round(FloatValueForLength(
                                  thickness.Thickness(), font_size));
}

// What auto stands for, in CSS pixels.
float AutoInsetOf(const ComputedStyleGetters& style) {
  return std::clamp(DecorationThicknessOf(style) / 2, 1.0f, 2.0f) /
         style.EffectiveZoom();
}

}  // namespace

InterpolationValue CssTextDecorationInsetInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  return ValueOf(InterpolableLength::CreateNeutral(),
                 InterpolableLength::CreateNeutral());
}

InterpolationValue CssTextDecorationInsetInterpolationType::MaybeConvertStyle(
    const ComputedStyle& style,
    const InterpolationEnvironment& environment) const {
  const TextDecorationInset& inset = style.GetTextDecorationInset();
  if (inset.GetStart().IsAuto()) {
    return AutoValue();
  }
  const auto convert = [&](const Length& length) {
    return InterpolableLength::MaybeConvertLength(
        length, environment.property().id(), style.EffectiveZoom(),
        EInterpolateSize::kNumericOnly);
  };
  return ValueOf(convert(inset.GetStart()), convert(inset.GetEnd()));
}

InterpolationValue CssTextDecorationInsetInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  const auto* const pair = DynamicTo<CssValuePair>(&value);
  if (!pair) {
    const auto* const identifier = DynamicTo<CssIdentifierValue>(&value);
    return identifier && identifier->value_id() == CssValueId::kAuto
               ? AutoValue()
               : InterpolationValue();
  }
  std::unique_ptr<InterpolableLength> start =
      InterpolableLength::MaybeConvertCssValue(pair->First());
  std::unique_ptr<InterpolableLength> end =
      InterpolableLength::MaybeConvertCssValue(pair->Second());
  return start && end ? ValueOf(std::move(start), std::move(end))
                      : InterpolationValue();
}

PairwiseInterpolationValue
CssTextDecorationInsetInterpolationType::MaybeMergeSingles(
    InterpolationValue start,
    InterpolationValue end) const {
  const InterpolableList::Items& start_items =
      InterpolableList::From(*start.interpolable_value).items();
  const InterpolableList::Items& end_items =
      InterpolableList::From(*end.interpolable_value).items();
  InterpolableList::Items merged_start;
  InterpolableList::Items merged_end;
  for (const size_t side : {kStart, kEnd}) {
    PairwiseInterpolationValue lengths = InterpolableLength::MaybeMerge(
        InterpolableLength::From(start_items[side]->Clone()),
        InterpolableLength::From(end_items[side]->Clone()));
    if (!lengths) {
      return {};
    }
    merged_start.push_back(std::move(lengths.start));
    merged_end.push_back(std::move(lengths.end));
  }
  merged_start.push_back(start_items[kAutoShare]->Clone());
  merged_end.push_back(end_items[kAutoShare]->Clone());
  return PairwiseInterpolationValue(
      std::make_unique<InterpolableList>(std::move(merged_start)),
      std::make_unique<InterpolableList>(std::move(merged_end)),
      IsAuto(start) && IsAuto(end) ? std::move(start.non_interpolable_value)
                                   : nullptr);
}

void CssTextDecorationInsetInterpolationType::Composite(
    InterpolationValue& underlying,
    double underlying_fraction,
    InterpolationValue value,
    double interpolation_fraction) const {
  if (IsAuto(underlying) && IsAuto(value)) {
    return;
  }
  underlying.interpolable_value->ScaleAndAdd(underlying_fraction,
                                             *value.interpolable_value);
  underlying.non_interpolable_value = nullptr;
}

void CssTextDecorationInsetInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  StyleResolverState& state = environment.state();
  ComputedStyleBuilder& builder = state.builder();
  if (IsAuto(value)) {
    builder.SetTextDecorationInset(
        TextDecorationInset(Length::Auto(), Length::Auto()));
    return;
  }
  const InterpolableList::Items& items =
      InterpolableList::From(*value.interpolable_value).items();
  const std::unique_ptr<InterpolableLength> auto_part =
      InterpolableLength::CreatePixels(
          static_cast<const InterpolableNumber&>(*items[kAutoShare]).Value() *
          AutoInsetOf(builder));
  const auto resolve = [&](size_t side) {
    const std::unique_ptr<InterpolableLength> length =
        InterpolableLength::From(items[side]->Clone());
    length->Add(*auto_part);
    return length->CreateLength(state.LengthConversionData(),
                                Length::ValueRange::kAll);
  };
  builder.SetTextDecorationInset(
      TextDecorationInset(resolve(kStart), resolve(kEnd)));
}

}  // namespace mitto
