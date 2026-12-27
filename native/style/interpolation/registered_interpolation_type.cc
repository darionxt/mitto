// Copyright 2016 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/animation/css_interpolation_type.cc
// Upstream: third_party/blink/renderer/core/animation/invalidatable_interpolation.cc

#include "mitto/style/interpolation/registered_interpolation_type.h"

#include <string>
#include <string_view>
#include <utility>

#include "base/check.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_syntax_definition.h"
#include "mitto/css/css_unparsed_declaration_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_variable_data.h"
#include "mitto/css/css_wide_keyword_value.h"
#include "mitto/css/property_registration.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/interpolation/interpolation.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/interpolation/interpolation_value.h"
#include "mitto/style/style_initial_data.h"
#include "mitto/style/style_resolver_state.h"
#include "mitto/style/style_tree_id.h"

namespace mitto {

namespace {

bool IsAttrTainted(const ComputedStyle& style, std::u16string_view name) {
  const CssVariableData* const data = style.GetVariableData(name);
  return data && data->IsAttrTainted();
}

}  // namespace

InterpolationValue RegisteredInterpolationType::MaybeConvertSingle(
    const KeyframeValue& keyframe,
    const InterpolationValue& underlying,
    InterpolationEnvironment& environment) const {
  InterpolationValue value =
      keyframe.IsNeutral() ? MaybeConvertNeutral(underlying)
                           : MaybeConvertDeclaration(keyframe, environment);
  if (!value) {
    return value;
  }
  value.is_attr_tainted |= keyframe.is_attr_tainted;
  if (keyframe.composite != CompositeOperation::kReplace && underlying) {
    // Blink loses the mark of one of the two here where the type adds them up
    // before the interpolation.
    const bool is_attr_tainted =
        value.is_attr_tainted || underlying.is_attr_tainted;
    value = AddBeforeInterpolation(std::move(value), underlying,
                                   keyframe.composite);
    value.is_attr_tainted = is_attr_tainted;
  }
  return value;
}

InterpolationValue RegisteredInterpolationType::MaybeConvertUnderlyingValue(
    InterpolationEnvironment& environment) const {
  return MaybeConvertStyle(environment.base_style(), environment);
}

void RegisteredInterpolationType::Apply(
    const InterpolationValue& value,
    InterpolationEnvironment& environment) const {
  environment.Apply(*CreateCssValue(*value.interpolable_value, environment),
                    StyleTreeId(), value.is_attr_tainted);
}

InterpolationValue RegisteredInterpolationType::MaybeConvertComputedValue(
    const CssValue& value,
    const InterpolationEnvironment& environment) const {
  return MaybeConvertValue(value, environment);
}

InterpolationValue RegisteredInterpolationType::AddBeforeInterpolation(
    InterpolationValue value,
    const InterpolationValue& underlying,
    CompositeOperation composite) const {
  return value;
}

InterpolationValue RegisteredInterpolationType::MaybeConvertDeclaration(
    const KeyframeValue& keyframe,
    InterpolationEnvironment& environment) const {
  if (keyframe.style) {
    return MaybeConvertStyle(*keyframe.style, environment);
  }
  const PropertyRegistration& registration = *environment.registration();
  const std::u16string_view name =
      environment.property().custom_property_name();
  scoped_refptr<const CssValue> value = environment.Resolve(keyframe);
  bool is_attr_tainted = false;

  // A circle comes here only beside a neutral keyframe, and counts as `unset`.
  const auto* const keyword = DynamicTo<CssWideKeywordValue>(value);
  if (!value || keyword) {
    const CssValueId id = keyword ? keyword->value_id() : CssValueId::kUnset;
    value = nullptr;
    if (id == CssValueId::kInherit ||
        (id == CssValueId::kUnset && registration.Inherits())) {
      const ComputedStyle& parent_style = environment.state().parent_style();
      if (!registration.Inherits()) {
        parent_style.SetChildHasExplicitInheritance();
      }
      value = base::WrapRefCounted(parent_style.GetVariableValue(name));
      is_attr_tainted = IsAttrTainted(parent_style, name);
    }
    if (!value) {
      value = base::WrapRefCounted(
          environment.state().builder().InitialData()->GetVariableValue(name));
    }
  }

  if (const auto* const declaration =
          DynamicTo<CssUnparsedDeclarationValue>(value)) {
    is_attr_tainted |= declaration->VariableData().IsAttrTainted();
    const CssParserContext* const context = declaration->ParserContext()
                                                ? declaration->ParserContext()
                                                : DefaultCssParserContext();
    CssParserLocalContext local_context(CssPropertyName(std::u16string(name)),
                                        CssPropertyId::kInvalid);
    value = registration.Syntax().Parse(
        declaration->VariableData().OriginalText(), *context, local_context);
  }
  if (!value) {
    return {};
  }
  InterpolationValue converted = MaybeConvertValue(*value, environment);
  converted.is_attr_tainted = is_attr_tainted;
  return converted;
}

InterpolationValue RegisteredInterpolationType::MaybeConvertStyle(
    const ComputedStyle& style,
    const InterpolationEnvironment& environment) const {
  const std::u16string_view name =
      environment.property().custom_property_name();
  const CssValue* const value = style.GetVariableValue(name);
  if (!value) {
    return {};
  }
  InterpolationValue converted = MaybeConvertComputedValue(*value, environment);
  converted.is_attr_tainted = IsAttrTainted(style, name);
  return converted;
}

}  // namespace mitto
