// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_translate_interpolation_type.cc

#include "mitto/style/interpolation/css_translate_interpolation_type.h"

#include <stddef.h>

#include <memory>
#include <utility>

#include "base/check_op.h"
#include "base/memory/ref_counted.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/style/css_to_length_conversion_data.h"
#include "mitto/style/interpolation/interpolable_length.h"
#include "mitto/style/interpolation/interpolable_list.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/length.h"
#include "mitto/style/style_builder.h"
#include "mitto/style/style_resolver_state.h"
#include "mitto/style/transform_operations.h"

namespace mitto {

namespace {

constexpr size_t kAxisCount = 3;

// Lengths along the three axes, or no items for none.
InterpolationValue ValueOf(InterpolableList::Items lengths) {
  return InterpolationValue(
      std::make_unique<InterpolableList>(std::move(lengths)));
}

InterpolationValue IdentityValue() {
  InterpolableList::Items lengths;
  for (size_t i = 0; i < kAxisCount; ++i) {
    lengths.push_back(InterpolableLength::CreateNeutral());
  }
  return ValueOf(std::move(lengths));
}

const InterpolableList::Items& LengthsOf(const InterpolationValue& value) {
  return InterpolableList::From(*value.interpolable_value).items();
}

bool IsNone(const InterpolationValue& value) {
  return LengthsOf(value).empty();
}

}  // namespace

InterpolationValue CssTranslateInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  return IdentityValue();
}

InterpolationValue CssTranslateInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  InterpolableList::Items lengths;
  if (const auto* const list = DynamicTo<CssValueList>(&value)) {
    DCHECK_LE(list->size(), kAxisCount);
    for (size_t i = 0; i < kAxisCount; ++i) {
      lengths.push_back(
          i < list->size()
              ? InterpolableLength::MaybeConvertCssValue(list->Item(i))
              : InterpolableLength::CreateNeutral());
    }
  }
  return ValueOf(std::move(lengths));
}

PairwiseInterpolationValue CssTranslateInterpolationType::MaybeMergeSingles(
    InterpolationValue start,
    InterpolationValue end) const {
  if (IsNone(start) && !IsNone(end)) {
    start = IdentityValue();
  } else if (IsNone(end) && !IsNone(start)) {
    end = IdentityValue();
  }
  return CssInterpolationType::MaybeMergeSingles(std::move(start),
                                                 std::move(end));
}

void CssTranslateInterpolationType::Composite(
    InterpolationValue& underlying,
    double underlying_fraction,
    InterpolationValue value,
    double interpolation_fraction) const {
  if (IsNone(value)) {
    return;
  }
  if (IsNone(underlying)) {
    underlying = IdentityValue();
  }
  CssInterpolationType::Composite(underlying, underlying_fraction,
                                  std::move(value), interpolation_fraction);
}

void CssTranslateInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  ComputedStyleBuilder& builder = environment.state().builder();
  if (IsNone(value)) {
    builder.SetTranslate(nullptr);
    return;
  }
  const auto length_at = [&](size_t index) {
    return InterpolableLength::From(*LengthsOf(value)[index])
        .CreateLength(environment.state().LengthConversionData(),
                      Length::ValueRange::kAll);
  };
  builder.SetTranslate(
      base::MakeRefCounted<SharedTransformOperation>(TransformOperation(
          CssValueId::kTranslate3d,
          TransformOperation::Translate{.x = length_at(0),
                                        .y = length_at(1),
                                        .z = length_at(2).Pixels()})));
}

}  // namespace mitto
