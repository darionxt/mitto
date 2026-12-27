// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/properties/longhands/custom_property.cc

#include "mitto/style/custom_property.h"

#include <string>
#include <utility>

#include "base/check.h"
#include "mitto/css/css_invalid_variable_value.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_unparsed_declaration_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_variable_data.h"
#include "mitto/css/css_wide_keyword_value.h"
#include "mitto/css/property_registration.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/registered_value.h"
#include "mitto/style/style_builder_converter.h"
#include "mitto/style/style_initial_data.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

bool CustomProperty::IsInherited() const {
  return !registration_ || registration_->Inherits();
}

void CustomProperty::ApplyInitial(StyleResolverState& state) const {
  state.builder().SetHasVariableDeclaration();
  const StyleInitialData* const initial =
      registration_ ? state.builder().InitialData() : nullptr;
  if (!initial) {
    Set(state, nullptr, nullptr);
    return;
  }
  Set(state, base::WrapRefCounted(initial->GetVariableData(name_)),
      base::WrapRefCounted(initial->GetVariableValue(name_)));
}

void CustomProperty::ApplyInherit(StyleResolverState& state) const {
  const ComputedStyle& parent = state.parent_style();
  Set(state, base::WrapRefCounted(parent.GetVariableData(name_)),
      base::WrapRefCounted(parent.GetVariableValue(name_)));
}

void CustomProperty::ApplyValue(StyleResolverState& state,
                                const CssValue& value,
                                const CustomPropertyMarks& marks) const {
  DCHECK(!DynamicTo<CssWideKeywordValue>(&value));
  state.builder().SetHasVariableDeclaration();

  if (DynamicTo<CssInvalidVariableValue>(&value)) {
    if (SupportsGuaranteedInvalid()) {
      Set(state, nullptr, nullptr);
    } else {
      state.SetHasUnsupportedGuaranteedInvalid();
      ApplyUnset(state);
    }
    return;
  }

  const auto* const declaration =
      DynamicTo<CssUnparsedDeclarationValue>(&value);
  if (!registration_) {
    if (declaration) {
      Set(state, base::WrapRefCounted(&declaration->VariableData()), nullptr);
    }
    return;
  }

  const CssParserContext* const context =
      declaration && declaration->ParserContext() ? declaration->ParserContext()
                                                  : DefaultCssParserContext();
  scoped_refptr<const CssValue> registered;
  if (declaration) {
    CssParserLocalContext local_context(CssPropertyName(std::u16string(name_)),
                                        CssPropertyId::kInvalid);
    registered = registration_->Syntax().Parse(
        declaration->VariableData().OriginalText(), *context, local_context);
  } else {
    registered = base::WrapRefCounted(&value);
  }
  if (!registered) {
    // Not ApplyUnset(): a highlight has the initial value of a property that
    // does not inherit.
    state.SetHasUnsupportedGuaranteedInvalid();
    if (IsInherited()) {
      ApplyInherit(state);
    } else {
      ApplyInitial(state);
    }
    return;
  }

  // The tokens are what var() puts in, and the value is what all else reads.
  registered = style_builder_converter::ConvertRegisteredPropertyValue(
      state, *registered, context);
  scoped_refptr<const CssVariableData> data = RegisteredVariableData(
      *registered, marks.is_animation_tainted,
      marks.is_attr_tainted ||
          (declaration && declaration->VariableData().IsAttrTainted()));
  Set(state, std::move(data), std::move(registered));
}

bool CustomProperty::SupportsGuaranteedInvalid() const {
  return !registration_ || registration_->Syntax().IsUniversal();
}

void CustomProperty::ApplyUnset(StyleResolverState& state) const {
  if (IsInherited() || state.is_for_highlight()) {
    ApplyInherit(state);
  } else {
    ApplyInitial(state);
  }
}

void CustomProperty::Set(StyleResolverState& state,
                         scoped_refptr<const CssVariableData> data,
                         scoped_refptr<const CssValue> value) const {
  const bool is_inherited = IsInherited();
  state.builder().SetVariableData(name_, std::move(data), is_inherited);
  if (registration_) {
    state.builder().SetVariableValue(name_, std::move(value), is_inherited);
  }
}

scoped_refptr<const CssValue> CustomPropertyValue(
    const ComputedStyleGetters& style,
    std::u16string_view name) {
  if (const CssValue* const value = style.GetVariableValue(name)) {
    return base::WrapRefCounted(value);
  }
  const CssVariableData* const data = style.GetVariableData(name);
  return data ? base::MakeRefCounted<CssUnparsedDeclarationValue>(
                    base::WrapRefCounted(data), /*context=*/nullptr)
              : nullptr;
}

}  // namespace mitto
