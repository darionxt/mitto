// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_clip_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/css_size_list_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/size_interpolation_functions.cc

#include "mitto/style/interpolation/css_length_or_keyword_list_interpolation_type.h"

#include <stddef.h>

#include <memory>
#include <utility>

#include "base/check_op.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_quad_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/style/css_to_length_conversion_data.h"
#include "mitto/style/interpolation/interpolable_length_or_keyword.h"
#include "mitto/style/interpolation/interpolable_list.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/length.h"
#include "mitto/style/style_builder.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

namespace {

InterpolationValue ValueOf(InterpolableList::Items items) {
  return InterpolationValue(
      std::make_unique<InterpolableList>(std::move(items)));
}

// The width and the height that one size of a background stands for, where a
// keyword for both is there twice.
void AppendSize(const CssValue& value, InterpolableList::Items& items) {
  if (const auto* const pair = DynamicTo<CssValuePair>(&value)) {
    items.push_back(
        std::make_unique<InterpolableLengthOrKeyword>(pair->First()));
    items.push_back(
        std::make_unique<InterpolableLengthOrKeyword>(pair->Second()));
    return;
  }
  items.push_back(std::make_unique<InterpolableLengthOrKeyword>(value));
  if (CssIdentifierValue::Is(value)) {
    items.push_back(std::make_unique<InterpolableLengthOrKeyword>(value));
  } else {
    items.push_back(
        std::make_unique<InterpolableLengthOrKeyword>(CssValueId::kAuto));
  }
}

scoped_refptr<const CssValue> CreateSize(scoped_refptr<const CssValue> width,
                                         scoped_refptr<const CssValue> height) {
  const auto* const identifier = DynamicTo<CssIdentifierValue>(width.get());
  if (identifier && identifier->value_id() != CssValueId::kAuto) {
    return width;
  }
  return base::MakeRefCounted<CssValuePair>(
      std::move(width), std::move(height),
      CssValuePair::IdenticalValuesPolicy::kKeepIdenticalValues);
}

}  // namespace

InterpolationValue CssLengthOrKeywordListInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  if (!underlying) {
    return {};
  }
  InterpolableList::Items items;
  for (const std::unique_ptr<InterpolableValue>& item :
       InterpolableList::From(*underlying.interpolable_value).items()) {
    items.push_back(InterpolableLengthOrKeyword::From(*item).CreateNeutral());
  }
  return ValueOf(std::move(items));
}

InterpolationValue CssLengthOrKeywordListInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  InterpolableList::Items items;
  if (environment.property().id() == CssPropertyId::kClip) {
    const auto* const sides = DynamicTo<CssQuadValue>(&value);
    if (!sides) {
      return {};
    }
    items.push_back(
        std::make_unique<InterpolableLengthOrKeyword>(sides->Top()));
    items.push_back(
        std::make_unique<InterpolableLengthOrKeyword>(sides->Right()));
    items.push_back(
        std::make_unique<InterpolableLengthOrKeyword>(sides->Bottom()));
    items.push_back(
        std::make_unique<InterpolableLengthOrKeyword>(sides->Left()));
  } else if (const auto* const layers = DynamicTo<CssValueList>(&value)) {
    for (const scoped_refptr<const CssValue>& size : *layers) {
      AppendSize(*size, items);
    }
  } else {
    AppendSize(value, items);
  }
  return ValueOf(std::move(items));
}

PairwiseInterpolationValue
CssLengthOrKeywordListInterpolationType::MaybeMergeSingles(
    InterpolationValue start,
    InterpolationValue end) const {
  return InterpolableList::MaybeMerge(std::move(start), std::move(end),
                                      InterpolableLengthOrKeyword::MaybeMerge);
}

void CssLengthOrKeywordListInterpolationType::Composite(
    InterpolationValue& underlying,
    double underlying_fraction,
    InterpolationValue value,
    double interpolation_fraction) const {
  InterpolableList::Composite(underlying, underlying_fraction, std::move(value),
                              InterpolableLengthOrKeyword::AreCompatible);
}

void CssLengthOrKeywordListInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  StyleResolverState& state = environment.state();
  const bool is_clip = environment.property().id() == CssPropertyId::kClip;
  CssValueList::Values sides;
  for (const std::unique_ptr<InterpolableValue>& item :
       InterpolableList::From(*value.interpolable_value).items()) {
    sides.push_back(InterpolableLengthOrKeyword::From(*item).CreateCssValue(
        state.LengthConversionData(),
        is_clip ? Length::ValueRange::kAll : Length::ValueRange::kNonNegative));
  }
  if (is_clip) {
    DCHECK_EQ(sides.size(), 4u);
    ApplyProperty(environment.property(),
                  *base::MakeRefCounted<CssQuadValue>(
                      std::move(sides[0]), std::move(sides[1]),
                      std::move(sides[2]), std::move(sides[3]),
                      CssQuadValue::TypeForSerialization::kSerializeAsRect),
                  state);
    return;
  }
  DCHECK_EQ(sides.size() % 2, 0u);
  CssValueList::Values sizes;
  for (size_t i = 0; i < sides.size(); i += 2) {
    sizes.push_back(CreateSize(std::move(sides[i]), std::move(sides[i + 1])));
  }
  ApplyProperty(environment.property(),
                *base::MakeRefCounted<CssValueList>(
                    CssValueList::Separator::kComma, std::move(sizes)),
                state);
}

}  // namespace mitto
