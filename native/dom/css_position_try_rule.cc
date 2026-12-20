// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/css_position_try_rule.h"

#include <string_view>
#include <utility>

#include "base/strings/strcat.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_css_position_try_descriptors.h"
#include "mitto/bindings/v8_css_position_try_rule.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_serialization.h"

namespace mitto {

CSSPositionTryRule::CSSPositionTryRule(scoped_refptr<const StyleRuleBase> rule)
    : CSSRule(std::move(rule)) {}

const bindings::WrapperTypeInfo* CSSPositionTryRule::GetWrapperTypeInfo()
    const {
  return &bindings::V8CSSPositionTryRule::kWrapperTypeInfo;
}

std::u16string CSSPositionTryRule::Name() const {
  std::u16string name;
  SerializeIdentifier(To<StyleRulePositionTry>(Rule()).Name(), name);
  return name;
}

std::u16string CSSPositionTryRule::CssText() const {
  const std::u16string declarations =
      CssDeclarationsText(To<StyleRulePositionTry>(Rule()).Properties());
  return base::StrCat({u"@position-try ", Name(), u" { ", declarations,
                       declarations.empty() ? u"" : u" ", u"}"});
}

StyleRuleCSSStyleDeclaration* CSSPositionTryRule::CreateStyle() {
  return bindings::MakeGarbageCollected<CSSPositionTryDescriptors>(*this);
}

CSSPositionTryDescriptors::CSSPositionTryDescriptors(CSSRule& parent_rule)
    : StyleRuleCSSStyleDeclaration(parent_rule) {}

const bindings::WrapperTypeInfo* CSSPositionTryDescriptors::GetWrapperTypeInfo()
    const {
  return &bindings::V8CSSPositionTryDescriptors::kWrapperTypeInfo;
}

void CSSPositionTryDescriptors::SetDescriptor(
    CssPropertyId property,
    const std::u16string& value,
    bindings::ExceptionState& exception_state) {
  SetValue(property, std::u16string_view(), value, /*important=*/false,
           exception_state);
}

bool CSSPositionTryDescriptors::IsPropertyValid(
    CssPropertyId unresolved_property) const {
  return unresolved_property != CssPropertyId::kVariable &&
         CssProperty::Get(ResolveCssPropertyId(unresolved_property))
             .Has(CssProperty::kValidForPositionTry);
}

}  // namespace mitto
