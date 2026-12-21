// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/css_counter_style_rule.h"

#include <optional>
#include <utility>

#include "mitto/bindings/v8_css_counter_style_rule.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_serialization.h"
#include "mitto/css/css_value.h"
#include "mitto/css/cssom_parser.h"
#include "mitto/css/style_rule_changes.h"
#include "mitto/dom/css_style_sheet.h"

namespace mitto {

CSSCounterStyleRule::CSSCounterStyleRule(
    scoped_refptr<const StyleRuleBase> rule)
    : CSSRule(std::move(rule)) {}

const bindings::WrapperTypeInfo* CSSCounterStyleRule::GetWrapperTypeInfo()
    const {
  return &bindings::V8CSSCounterStyleRule::kWrapperTypeInfo;
}

std::u16string CSSCounterStyleRule::Name() const {
  return To<StyleRuleCounterStyle>(Rule()).Name();
}

void CSSCounterStyleRule::SetName(const std::u16string& text) {
  std::optional<std::u16string> name =
      ParseCssCounterStyleName(text, *ParserContext());
  if (!name || *name == Name()) {
    return;
  }
  const CSSStyleSheet::RuleMutationScope scope(ParentStyleSheet());
  ReplaceRule(WithName(To<StyleRuleCounterStyle>(Rule()), *std::move(name)));
}

std::u16string CSSCounterStyleRule::CssText() const {
  const auto& rule = To<StyleRuleCounterStyle>(Rule());
  std::u16string text = u"@counter-style ";
  SerializeIdentifier(rule.Name(), text);
  text += u" {";
  for (const CssPropertyId id :
       {CssPropertyId::kSystem, CssPropertyId::kSymbols,
        CssPropertyId::kAdditiveSymbols, CssPropertyId::kNegative,
        CssPropertyId::kPrefix, CssPropertyId::kSuffix, CssPropertyId::kPad,
        CssPropertyId::kRange, CssPropertyId::kFallback,
        CssPropertyId::kSpeakAs}) {
    AppendCssDescriptorText(rule.Descriptors(), id, text);
  }
  return text + u" }";
}

std::u16string CSSCounterStyleRule::Value(CssPropertyId descriptor) const {
  return CssDescriptorValueText(To<StyleRuleCounterStyle>(Rule()).Descriptors(),
                                descriptor);
}

void CSSCounterStyleRule::SetValue(CssPropertyId descriptor,
                                   const std::u16string& text) {
  scoped_refptr<const CssValue> value =
      ParseCssCounterStyleDescriptor(descriptor, text, *ParserContext());
  if (!value) {
    return;
  }
  scoped_refptr<const StyleRuleCounterStyle> rule = WithDescriptor(
      To<StyleRuleCounterStyle>(Rule()), descriptor, std::move(value));
  if (!rule) {
    return;
  }
  const CSSStyleSheet::RuleMutationScope scope(ParentStyleSheet());
  ReplaceRule(std::move(rule));
}

}  // namespace mitto
