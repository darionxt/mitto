// Copyright 2016 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/interpolation/css_interpolation_type.h"

#include <utility>

#include "base/check.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_wide_keyword_value.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/interpolation/interpolation.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

InterpolationValue CssInterpolationType::MaybeConvertSingle(
    const KeyframeValue& keyframe,
    const InterpolationValue& underlying,
    InterpolationEnvironment& environment) const {
  InterpolationValue value =
      MaybeConvertKeyframe(keyframe, underlying, environment);
  return value && keyframe.composite != CompositeOperation::kReplace
             ? AddBeforeInterpolation(std::move(value), underlying)
             : std::move(value);
}

InterpolationValue CssInterpolationType::AddBeforeInterpolation(
    InterpolationValue value,
    const InterpolationValue& underlying) const {
  return value;
}

InterpolationValue CssInterpolationType::MaybeConvertKeyframe(
    const KeyframeValue& keyframe,
    const InterpolationValue& underlying,
    InterpolationEnvironment& environment) const {
  if (keyframe.IsNeutral()) {
    return MaybeConvertNeutral(underlying);
  }
  const scoped_refptr<const CssValue> value =
      environment.Resolve(*keyframe.value);
  DCHECK(value);
  const auto* const keyword = DynamicTo<CssWideKeywordValue>(value);
  if (!keyword) {
    return MaybeConvertValue(*value, environment);
  }

  const bool is_inherited =
      CssProperty::Get(environment.property().id()).IsInherited();
  if (keyword->value_id() == CssValueId::kInitial ||
      (keyword->value_id() == CssValueId::kUnset && !is_inherited)) {
    return MaybeConvertStyle(environment.state().initial_style(), environment);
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
