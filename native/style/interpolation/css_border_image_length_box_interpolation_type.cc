// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_border_image_length_box_interpolation_type.cc

#include "mitto/style/interpolation/css_border_image_length_box_interpolation_type.h"

#include <stddef.h>

#include <algorithm>
#include <array>
#include <memory>
#include <utility>

#include "base/check_op.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "base/notreached.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_quad_value.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/style/css_length_value.h"
#include "mitto/style/css_to_length_conversion_data.h"
#include "mitto/style/interpolation/interpolable_length.h"
#include "mitto/style/interpolation/interpolable_list.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/length.h"
#include "mitto/style/style_builder.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

namespace {

enum class SideType { kNumber, kAuto, kLength };

// From the top, clockwise. Sides go over only into ones of the same types.
using SideTypes = std::array<SideType, 4>;

class SideTypesValue final : public NonInterpolableValue {
 public:
  explicit SideTypesValue(const SideTypes& types) : types_(types) {}

  const SideTypes& types() const { return types_; }

 private:
  ~SideTypesValue() override = default;

  const SideTypes types_;
};

const SideTypes& TypesOf(const InterpolationValue& value) {
  return static_cast<const SideTypesValue&>(*value.non_interpolable_value)
      .types();
}

SideType TypeOf(const CssValue& side) {
  const auto* const primitive = DynamicTo<CssPrimitiveValue>(&side);
  if (primitive && primitive->IsNumber()) {
    return SideType::kNumber;
  }
  return CssIdentifierValue::Is(side) ? SideType::kAuto : SideType::kLength;
}

InterpolationValue ValueOf(InterpolableList::Items items,
                           const SideTypes& types) {
  return InterpolationValue(
      std::make_unique<InterpolableList>(std::move(items)),
      base::MakeRefCounted<SideTypesValue>(types));
}

std::unique_ptr<InterpolableValue> AutoSide() {
  return std::make_unique<InterpolableList>(InterpolableList::Items());
}

}  // namespace

InterpolationValue
CssBorderImageLengthBoxInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  if (!underlying) {
    return {};
  }
  const SideTypes& types = TypesOf(underlying);
  InterpolableList::Items items;
  for (const SideType type : types) {
    switch (type) {
      case SideType::kNumber:
        items.push_back(std::make_unique<InterpolableNumber>(0));
        break;
      case SideType::kAuto:
        items.push_back(AutoSide());
        break;
      case SideType::kLength:
        items.push_back(InterpolableLength::CreateNeutral());
        break;
    }
  }
  return ValueOf(std::move(items), types);
}

InterpolationValue CssBorderImageLengthBoxInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  const auto* const quad = DynamicTo<CssQuadValue>(&value);
  if (!quad) {
    return {};
  }
  const std::array<const CssValue*, 4> sides = {&quad->Top(), &quad->Right(),
                                                &quad->Bottom(), &quad->Left()};
  SideTypes types;
  InterpolableList::Items items;
  for (size_t i = 0; i < sides.size(); ++i) {
    const CssValue& side = *sides[i];
    types[i] = TypeOf(side);
    switch (types[i]) {
      case SideType::kNumber:
        items.push_back(InterpolableNumber::Convert(
            To<CssPrimitiveValue>(side),
            environment.state().LengthConversionData()));
        break;
      case SideType::kAuto:
        items.push_back(AutoSide());
        break;
      case SideType::kLength: {
        std::unique_ptr<InterpolableLength> length =
            InterpolableLength::MaybeConvertCssValue(side);
        if (!length) {
          return {};
        }
        items.push_back(std::move(length));
        break;
      }
    }
  }
  return ValueOf(std::move(items), types);
}

PairwiseInterpolationValue
CssBorderImageLengthBoxInterpolationType::MaybeMergeSingles(
    InterpolationValue start,
    InterpolationValue end) const {
  if (TypesOf(start) != TypesOf(end)) {
    return {};
  }
  return PairwiseInterpolationValue(std::move(start.interpolable_value),
                                    std::move(end.interpolable_value),
                                    std::move(start.non_interpolable_value));
}

void CssBorderImageLengthBoxInterpolationType::Composite(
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

void CssBorderImageLengthBoxInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  StyleResolverState& state = environment.state();
  const InterpolableList::Items& items =
      InterpolableList::From(*value.interpolable_value).items();
  const SideTypes& types = TypesOf(value);
  DCHECK_EQ(items.size(), types.size());
  const auto side = [&](size_t i) -> scoped_refptr<const CssValue> {
    switch (types[i]) {
      case SideType::kNumber:
        return CssNumericLiteralValue::Create(
            std::max(static_cast<const InterpolableNumber&>(*items[i]).Value(),
                     0.0),
            CssUnit::kNumber);
      case SideType::kAuto:
        return base::MakeRefCounted<CssIdentifierValue>(CssValueId::kAuto);
      case SideType::kLength: {
        const CssToLengthConversionData& resolver =
            state.LengthConversionData();
        return CssValueOfLength(
            InterpolableLength::From(*items[i]).CreateLength(
                resolver, Length::ValueRange::kNonNegative),
            resolver.zoom());
      }
    }
    NOTREACHED();
  };
  ApplyProperty(environment.property(),
                *base::MakeRefCounted<CssQuadValue>(
                    side(0), side(1), side(2), side(3),
                    CssQuadValue::TypeForSerialization::kSerializeAsQuad),
                state);
}

}  // namespace mitto
