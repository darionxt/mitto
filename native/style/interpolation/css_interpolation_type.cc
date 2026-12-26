// Copyright 2016 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/interpolation/css_interpolation_type.h"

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
  if (keyframe.IsNeutral()) {
    return MaybeConvertNeutral(underlying);
  }
  const CssPropertyId property_id = environment.property().id();
  const scoped_refptr<const CssValue> value =
      environment.Resolve(*keyframe.value);
  DCHECK(value);
  const auto* const keyword = DynamicTo<CssWideKeywordValue>(value);
  if (!keyword) {
    return MaybeConvertValue(property_id, *value, environment.state());
  }

  const bool is_inherited = CssProperty::Get(property_id).IsInherited();
  if (keyword->value_id() == CssValueId::kInitial ||
      (keyword->value_id() == CssValueId::kUnset && !is_inherited)) {
    return MaybeConvertStyle(property_id, environment.state().initial_style());
  }
  const ComputedStyle* const parent_style = environment.ParentStyle();
  if (!parent_style) {
    return {};
  }
  if (!is_inherited) {
    parent_style->SetChildHasExplicitInheritance();
  }
  return MaybeConvertStyle(property_id, *parent_style);
}

InterpolationValue CssInterpolationType::MaybeConvertUnderlyingValue(
    InterpolationEnvironment& environment) const {
  return MaybeConvertStyle(environment.property().id(),
                           environment.base_style());
}

}  // namespace mitto
