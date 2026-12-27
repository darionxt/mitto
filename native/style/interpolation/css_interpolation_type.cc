// Copyright 2016 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/interpolation/css_interpolation_type.h"

#include <utility>

#include "base/check.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_wide_keyword_value.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_value.h"
#include "mitto/style/computed_value_paint.h"
#include "mitto/style/fill_layers.h"
#include "mitto/style/interpolation/composite_operation.h"
#include "mitto/style/interpolation/interpolation.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

namespace {

// Of a background or a mask without the layers that repeat values, as only the
// others go over.
scoped_refptr<const CssValue> ComputedValueOf(CssPropertyId property_id,
                                              const ComputedStyle& style) {
  using computed_value_conversion::OwnLayersValue;
  using Property = FillLayer::Property;
  switch (property_id) {
    case CssPropertyId::kBackgroundPositionX:
      return OwnLayersValue(style.BackgroundLayers(), Property::kPositionX,
                            style);
    case CssPropertyId::kBackgroundPositionY:
      return OwnLayersValue(style.BackgroundLayers(), Property::kPositionY,
                            style);
    case CssPropertyId::kBackgroundSize:
      return OwnLayersValue(style.BackgroundLayers(), Property::kSize, style);
    case CssPropertyId::kMaskSize:
      return OwnLayersValue(style.MaskLayers(), Property::kSize, style);
    case CssPropertyId::kWebkitMaskPositionX:
      return OwnLayersValue(style.MaskLayers(), Property::kPositionX, style);
    case CssPropertyId::kWebkitMaskPositionY:
      return OwnLayersValue(style.MaskLayers(), Property::kPositionY, style);
    default:
      return ComputedValue(property_id, style, CssValuePhase::kComputedValue);
  }
}

}  // namespace

InterpolationValue CssInterpolationType::MaybeConvertSingle(
    const KeyframeValue& keyframe,
    const InterpolationValue& underlying,
    InterpolationEnvironment& environment) const {
  InterpolationValue value =
      MaybeConvertKeyframe(keyframe, underlying, environment);
  return value && keyframe.composite != CompositeOperation::kReplace
             ? AddBeforeInterpolation(std::move(value), underlying,
                                      keyframe.composite)
             : std::move(value);
}

InterpolationValue CssInterpolationType::AddBeforeInterpolation(
    InterpolationValue value,
    const InterpolationValue& underlying,
    CompositeOperation composite) const {
  return value;
}

InterpolationValue CssInterpolationType::MaybeConvertStyle(
    const ComputedStyle& style,
    const InterpolationEnvironment& environment) const {
  const scoped_refptr<const CssValue> value =
      ComputedValueOf(environment.property().id(), style);
  DCHECK(value);
  return MaybeConvertValue(*value, environment);
}

InterpolationValue CssInterpolationType::MaybeConvertInitial(
    const InterpolationEnvironment& environment) const {
  return MaybeConvertStyle(environment.state().initial_style(), environment);
}

void CssInterpolationType::SetAnimationControls(
    const ComputedStyle& style,
    InterpolationValue& value) const {}

InterpolationValue CssInterpolationType::MaybeConvertKeyframe(
    const KeyframeValue& keyframe,
    const InterpolationValue& underlying,
    InterpolationEnvironment& environment) const {
  if (keyframe.IsNeutral()) {
    return MaybeConvertNeutral(underlying);
  }
  if (keyframe.style) {
    InterpolationValue value = MaybeConvertStyle(*keyframe.style, environment);
    if (value && keyframe.controls_style) {
      SetAnimationControls(*keyframe.controls_style, value);
    }
    return value;
  }
  const scoped_refptr<const CssValue> value = environment.Resolve(keyframe);
  DCHECK(value);
  const auto* const keyword = DynamicTo<CssWideKeywordValue>(value);
  if (!keyword) {
    return MaybeConvertValue(*value, environment);
  }

  const bool is_inherited =
      CssProperty::Get(environment.property().id()).IsInherited();
  if (keyword->value_id() == CssValueId::kInitial ||
      (keyword->value_id() == CssValueId::kUnset && !is_inherited)) {
    return MaybeConvertInitial(environment);
  }
  const ComputedStyle* const parent_style = environment.ParentStyle();
  if (!parent_style) {
    return {};
  }
  if (!is_inherited) {
    parent_style->SetChildHasExplicitInheritance();
  }
  return MaybeConvertStyle(*parent_style, environment);
}

InterpolationValue CssInterpolationType::MaybeConvertUnderlyingValue(
    InterpolationEnvironment& environment) const {
  return MaybeConvertStyle(environment.base_style(), environment);
}

}  // namespace mitto
