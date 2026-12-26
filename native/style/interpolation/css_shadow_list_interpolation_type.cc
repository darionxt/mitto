// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_shadow_list_interpolation_type.cc

#include "mitto/style/interpolation/css_shadow_list_interpolation_type.h"

#include <memory>
#include <utility>
#include <vector>

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_text_values.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_list.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/css_to_length_conversion_data.h"
#include "mitto/style/interpolation/color_property_functions.h"
#include "mitto/style/interpolation/interpolable_list.h"
#include "mitto/style/interpolation/interpolable_shadow.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/shadow_list.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

namespace {

InterpolationValue ValueOf(InterpolableList::Items shadows) {
  return InterpolationValue(
      std::make_unique<InterpolableList>(std::move(shadows)));
}

bool AreCompatible(const InterpolableValue& a, const InterpolableValue& b) {
  return InterpolableShadow::AreCompatible(InterpolableShadow::From(a),
                                           InterpolableShadow::From(b));
}

bool MakeCompatible(InterpolableValue& a, InterpolableValue& b) {
  return InterpolableShadow::MakeCompatible(InterpolableShadow::From(a),
                                            InterpolableShadow::From(b));
}

}  // namespace

InterpolationValue CssShadowListInterpolationType::MaybeConvertNeutral(
    const InterpolationValue& underlying) const {
  return ValueOf({});
}

InterpolationValue CssShadowListInterpolationType::MaybeConvertStyle(
    const ComputedStyle& style,
    const InterpolationEnvironment& environment) const {
  const CssPropertyId property_id = environment.property().id();
  const ShadowList* const list = property_id == CssPropertyId::kBoxShadow
                                     ? style.BoxShadow()
                                     : style.TextShadow();
  InterpolableList::Items shadows;
  if (list) {
    for (const ShadowData& shadow : list->Shadows()) {
      shadows.push_back(std::make_unique<InterpolableShadow>(
          shadow, style.EffectiveZoom(),
          GetCurrentColorFor(property_id, environment.state().builder())));
    }
  }
  return ValueOf(std::move(shadows));
}

InterpolationValue CssShadowListInterpolationType::MaybeConvertValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  // `none`
  if (CssIdentifierValue::Is(value)) {
    return ValueOf({});
  }
  InterpolableList::Items shadows;
  for (const scoped_refptr<const CssValue>& item : To<CssValueList>(value)) {
    std::unique_ptr<InterpolableShadow> shadow =
        InterpolableShadow::MaybeConvertCssValue(To<CssShadowValue>(*item),
                                                 environment);
    if (!shadow) {
      return {};
    }
    shadows.push_back(std::move(shadow));
  }
  return ValueOf(std::move(shadows));
}

PairwiseInterpolationValue CssShadowListInterpolationType::MaybeMergeSingles(
    InterpolationValue start,
    InterpolationValue end) const {
  return InterpolableList::MaybeMergePadded(
      std::move(start), std::move(end), &MakeCompatible,
      [](const InterpolableValue& item) -> std::unique_ptr<InterpolableValue> {
        return InterpolableShadow::From(item).CreateNeutral();
      });
}

InterpolationValue CssShadowListInterpolationType::AddBeforeInterpolation(
    InterpolationValue value,
    const InterpolationValue& underlying,
    CompositeOperation composite) const {
  return underlying ? InterpolableList::AddTo(underlying, std::move(value),
                                              composite, &AreCompatible)
                    : InterpolationValue();
}

void CssShadowListInterpolationType::Composite(
    InterpolationValue& underlying,
    double underlying_fraction,
    InterpolationValue value,
    double interpolation_fraction) const {
  underlying = std::move(value);
}

void CssShadowListInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  StyleResolverState& state = environment.state();
  std::vector<ShadowData> shadows;
  for (const std::unique_ptr<InterpolableValue>& shadow :
       InterpolableList::From(*value.interpolable_value).items()) {
    shadows.push_back(InterpolableShadow::From(*shadow).CreateShadowData(
        state.LengthConversionData()));
  }
  scoped_refptr<const ShadowList> list;
  if (!shadows.empty()) {
    list = base::MakeRefCounted<ShadowList>(std::move(shadows));
  }
  if (environment.property().id() == CssPropertyId::kBoxShadow) {
    state.builder().SetBoxShadow(std::move(list));
  } else {
    state.builder().SetTextShadow(std::move(list));
  }
}

}  // namespace mitto
