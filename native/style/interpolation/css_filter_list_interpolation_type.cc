// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_filter_list_interpolation_type.cc

#include "mitto/style/interpolation/css_filter_list_interpolation_type.h"

#include <memory>
#include <utility>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_list.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/css_to_length_conversion_data.h"
#include "mitto/style/interpolation/interpolable_filter.h"
#include "mitto/style/interpolation/interpolable_list.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/style_paint_types.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

namespace {

InterpolationValue ValueOf(InterpolableList::Items filters) {
  return InterpolationValue(
      std::make_unique<InterpolableList>(std::move(filters)));
}

bool AreCompatible(const InterpolableValue& a, const InterpolableValue& b) {
  return InterpolableFilter::AreCompatible(InterpolableFilter::From(a),
                                           InterpolableFilter::From(b));
}

bool MakeCompatible(InterpolableValue& a, InterpolableValue& b) {
  return InterpolableFilter::MakeCompatible(InterpolableFilter::From(a),
                                            InterpolableFilter::From(b));
}

}  // namespace

InterpolationValue CssFilterListInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  return ValueOf({});
}

InterpolationValue CssFilterListInterpolationType::MaybeConvertStyle(
    const ComputedStyle& style,
    const InterpolationEnvironment& environment) const {
  // As in Blink, `inherit` in a keyframe takes the element's zoom off the
  // parent's zoomed pixels, where `inherit` elsewhere takes the parent's off.
  const float zoom = &style == environment.ParentStyle()
                         ? environment.state().builder().EffectiveZoom()
                         : style.EffectiveZoom();
  InterpolableList::Items filters;
  for (const FilterOperation& operation :
       environment.property().id() == CssPropertyId::kFilter
           ? style.Filter()
           : style.BackdropFilter()) {
    std::unique_ptr<InterpolableFilter> filter =
        InterpolableFilter::MaybeConvertOperation(operation, zoom, environment);
    if (!filter) {
      return {};
    }
    filters.push_back(std::move(filter));
  }
  return ValueOf(std::move(filters));
}

InterpolationValue CssFilterListInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  // `none`
  if (CssIdentifierValue::Is(value)) {
    return ValueOf({});
  }
  InterpolableList::Items filters;
  for (const scoped_refptr<const CssValue>& item : To<CssValueList>(value)) {
    std::unique_ptr<InterpolableFilter> filter =
        InterpolableFilter::MaybeConvertCssValue(*item, environment);
    if (!filter) {
      return {};
    }
    filters.push_back(std::move(filter));
  }
  return ValueOf(std::move(filters));
}

PairwiseInterpolationValue CssFilterListInterpolationType::MaybeMergeSingles(
    InterpolationValue start,
    InterpolationValue end) const {
  return InterpolableList::MaybeMergePadded(
      std::move(start), std::move(end), &MakeCompatible,
      [](const InterpolableValue& item) -> std::unique_ptr<InterpolableValue> {
        return InterpolableFilter::From(item).CreateNeutral();
      });
}

InterpolationValue CssFilterListInterpolationType::AddBeforeInterpolation(
    InterpolationValue value,
    const InterpolationValue& underlying,
    CompositeOperation composite) const {
  // One of a filter of SVG's has no value.
  return underlying ? InterpolableList::AddTo(underlying, std::move(value),
                                              composite, &AreCompatible)
                    : InterpolationValue();
}

void CssFilterListInterpolationType::Composite(
    InterpolationValue& underlying,
    double underlying_fraction,
    InterpolationValue value,
    double interpolation_fraction) const {
  underlying = std::move(value);
}

void CssFilterListInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  StyleResolverState& state = environment.state();
  FilterOperations operations;
  for (const std::unique_ptr<InterpolableValue>& filter :
       InterpolableList::From(*value.interpolable_value).items()) {
    operations.push_back(InterpolableFilter::From(*filter).CreateOperation(
        state.LengthConversionData()));
  }
  if (environment.property().id() == CssPropertyId::kFilter) {
    state.builder().SetFilter(std::move(operations));
  } else {
    state.builder().SetBackdropFilter(std::move(operations));
  }
}

}  // namespace mitto
