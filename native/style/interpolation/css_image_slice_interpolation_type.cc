// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_image_slice_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/image_slice_property_functions.h

#include "mitto/style/interpolation/css_image_slice_interpolation_type.h"

#include <stddef.h>

#include <algorithm>
#include <array>
#include <memory>
#include <utility>

#include "base/check_op.h"
#include "base/memory/ref_counted.h"
#include "mitto/css/css_border_image_slice_value.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_clamping.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/css_to_length_conversion_data.h"
#include "mitto/style/interpolation/interpolable_list.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/length.h"
#include "mitto/style/length_types.h"
#include "mitto/style/nine_piece_image.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

namespace {

constexpr size_t kSideCount = 4;

// Slices go over only into ones with the same types.
struct SliceTypes {
  bool operator==(const SliceTypes& other) const = default;

  // From the top, clockwise. A side is a percentage otherwise.
  std::array<bool, kSideCount> is_number = {};
  bool fill = false;
};

class SliceTypesValue final : public NonInterpolableValue {
 public:
  explicit SliceTypesValue(const SliceTypes& types) : types_(types) {}

  const SliceTypes& types() const { return types_; }

 private:
  ~SliceTypesValue() override = default;

  const SliceTypes types_;
};

const SliceTypes& TypesOf(const InterpolationValue& value) {
  return static_cast<const SliceTypesValue&>(*value.non_interpolable_value)
      .types();
}

InterpolationValue ValueOf(InterpolableList::Items items,
                           const SliceTypes& types) {
  DCHECK_EQ(items.size(), kSideCount);
  return InterpolationValue(
      std::make_unique<InterpolableList>(std::move(items)),
      base::MakeRefCounted<SliceTypesValue>(types));
}

}  // namespace

InterpolationValue CssImageSliceInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  if (!underlying) {
    return {};
  }
  InterpolableList::Items items;
  for (size_t i = 0; i < kSideCount; ++i) {
    items.push_back(std::make_unique<InterpolableNumber>(0));
  }
  return ValueOf(std::move(items), TypesOf(underlying));
}

InterpolationValue CssImageSliceInterpolationType::MaybeConvertStyle(
    const ComputedStyle& style,
    const InterpolationEnvironment& environment) const {
  const NinePieceImage& image =
      environment.property().id() == CssPropertyId::kBorderImageSlice
          ? style.BorderImage()
          : style.MaskBoxImage();
  const LengthBox& slices = image.ImageSlices();
  // As Blink, to which a number is a zoomed one here and in Apply(), though not
  // where a declaration gives it.
  const float zoom = style.EffectiveZoom();
  const std::array<const Length*, kSideCount> lengths = {
      &slices.Top(), &slices.Right(), &slices.Bottom(), &slices.Left()};
  InterpolableList::Items items;
  SliceTypes types = {.fill = image.Fill()};
  for (size_t i = 0; i < kSideCount; ++i) {
    const Length& length = *lengths[i];
    if (length.IsCalculated()) {
      return {};
    }
    types.is_number[i] = length.IsFixed();
    items.push_back(std::make_unique<InterpolableNumber>(
        length.IsFixed() ? length.Pixels() / zoom : length.Percent()));
  }
  return ValueOf(std::move(items), types);
}

InterpolationValue CssImageSliceInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  const auto* const slice = DynamicTo<CssBorderImageSliceValue>(&value);
  if (!slice) {
    return {};
  }
  const CssQuadValue& slices = slice->Slices();
  const std::array<const CssValue*, kSideCount> values = {
      &slices.Top(), &slices.Right(), &slices.Bottom(), &slices.Left()};
  InterpolableList::Items items;
  SliceTypes types = {.fill = slice->Fill()};
  for (size_t i = 0; i < kSideCount; ++i) {
    const auto& side = To<CssPrimitiveValue>(*values[i]);
    types.is_number[i] = side.IsNumber();
    items.push_back(InterpolableNumber::Convert(
        side, environment.state().LengthConversionData()));
  }
  return ValueOf(std::move(items), types);
}

PairwiseInterpolationValue CssImageSliceInterpolationType::MaybeMergeSingles(
    InterpolationValue start,
    InterpolationValue end) const {
  if (TypesOf(start) != TypesOf(end)) {
    return {};
  }
  return PairwiseInterpolationValue(std::move(start.interpolable_value),
                                    std::move(end.interpolable_value),
                                    std::move(start.non_interpolable_value));
}

void CssImageSliceInterpolationType::Composite(
    InterpolationValue& underlying,
    double underlying_fraction,
    InterpolationValue value,
    double interpolation_fraction) const {
  if (TypesOf(underlying) != TypesOf(value)) {
    underlying = std::move(value);
    return;
  }
  underlying.interpolable_value->ScaleAndAdd(underlying_fraction,
                                             *value.interpolable_value);
}

void CssImageSliceInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  ComputedStyleBuilder& builder = environment.state().builder();
  const InterpolableList::Items& items =
      InterpolableList::From(*value.interpolable_value).items();
  DCHECK_EQ(items.size(), kSideCount);
  const SliceTypes& types = TypesOf(value);
  const auto side = [&items, &types, zoom = builder.EffectiveZoom()](size_t i) {
    const float number = ClampToFloat(std::max(
        static_cast<const InterpolableNumber&>(*items[i]).Value(), 0.0));
    return types.is_number[i] ? Length::Fixed(number * zoom)
                              : Length::Percent(number);
  };
  LengthBox slices(side(0), side(1), side(2), side(3));
  if (environment.property().id() == CssPropertyId::kBorderImageSlice) {
    NinePieceImage image = builder.BorderImage();
    image.SetImageSlices(std::move(slices), types.fill);
    builder.SetBorderImage(std::move(image));
  } else {
    DCHECK_EQ(environment.property().id(),
              CssPropertyId::kWebkitMaskBoxImageSlice);
    NinePieceImage image = builder.MaskBoxImage();
    image.SetImageSlices(std::move(slices), types.fill);
    builder.SetMaskBoxImage(std::move(image));
  }
}

}  // namespace mitto
