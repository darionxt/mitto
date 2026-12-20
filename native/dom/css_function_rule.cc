// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/css_function_rule.h"

#include <string_view>
#include <utility>
#include <vector>

#include "base/strings/strcat.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_css_function_declarations.h"
#include "mitto/bindings/v8_css_function_descriptors.h"
#include "mitto/bindings/v8_css_function_rule.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/css/css_serialization.h"
#include "mitto/css/css_syntax_definition.h"
#include "mitto/css/css_variable_data.h"
#include "mitto/dom/script_values.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// Appends `before` and the type to `text`, or nothing for any type:
// https://drafts.csswg.org/css-mixins-1/#typedef-css-type
void AppendType(std::u16string_view before,
                const CssSyntaxDefinition& type,
                std::u16string& text) {
  if (type.IsUniversal()) {
    return;
  }
  const bool is_list = type.Components().size() != 1;
  base::StrAppend(&text, {before, is_list ? u"type(" : u"", type.ToString(),
                          is_list ? u")" : u""});
}

}  // namespace

CSSFunctionRule::CSSFunctionRule(scoped_refptr<const StyleRuleBase> rule)
    : CSSGroupingRule(std::move(rule)) {}

const bindings::WrapperTypeInfo* CSSFunctionRule::GetWrapperTypeInfo() const {
  return &bindings::V8CSSFunctionRule::kWrapperTypeInfo;
}

std::u16string CSSFunctionRule::Name() const {
  return To<StyleRuleFunction>(Rule()).Name();
}

std::vector<v8::Local<v8::Value>> CSSFunctionRule::GetParameters() const {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::Context::Scope context_scope(
      bindings::ReceiverRealmScope::CreationContext(isolate));
  std::vector<v8::Local<v8::Value>> parameters;
  for (const CssFunctionParameter& parameter :
       To<StyleRuleFunction>(Rule()).Parameters()) {
    std::vector<std::pair<std::string_view, v8::Local<v8::Value>>> members;
    if (parameter.default_value) {
      members.emplace_back(
          "defaultValue",
          bindings::ToV8String(isolate, parameter.default_value->Serialize()));
    }
    members.emplace_back("name", bindings::ToV8String(isolate, parameter.name));
    members.emplace_back(
        "type", bindings::ToV8String(isolate, parameter.type.ToString()));
    parameters.push_back(PlainObject(isolate, members));
  }
  return parameters;
}

std::u16string CSSFunctionRule::ReturnType() const {
  return To<StyleRuleFunction>(Rule()).ReturnType().ToString();
}

std::u16string CSSFunctionRule::CssText() const {
  const auto& rule = To<StyleRuleFunction>(Rule());
  std::u16string text = u"@function ";
  SerializeIdentifier(rule.Name(), text);
  text += u'(';
  bool is_first = true;
  for (const CssFunctionParameter& parameter : rule.Parameters()) {
    if (!is_first) {
      text += u", ";
    }
    is_first = false;
    SerializeIdentifier(parameter.name, text);
    AppendType(u" ", parameter.type, text);
    if (parameter.default_value) {
      base::StrAppend(&text, {u": ", parameter.default_value->Serialize()});
    }
  }
  text += u')';
  AppendType(u" returns ", rule.ReturnType(), text);
  base::StrAppend(&text, {u" {", ChildRulesText(u" ", u""), u" }"});
  return text;
}

CSSFunctionDeclarations::CSSFunctionDeclarations(
    scoped_refptr<const StyleRuleBase> rule)
    : CSSRule(std::move(rule)) {}

const bindings::WrapperTypeInfo* CSSFunctionDeclarations::GetWrapperTypeInfo()
    const {
  return &bindings::V8CSSFunctionDeclarations::kWrapperTypeInfo;
}

std::u16string CSSFunctionDeclarations::CssText() const {
  return CssDeclarationsText(
      To<StyleRuleFunctionDeclarations>(Rule()).Descriptors());
}

StyleRuleCSSStyleDeclaration* CSSFunctionDeclarations::CreateStyle() {
  return bindings::MakeGarbageCollected<CSSFunctionDescriptors>(*this);
}

CSSFunctionDescriptors::CSSFunctionDescriptors(CSSRule& parent_rule)
    : StyleRuleCSSStyleDeclaration(parent_rule) {}

const bindings::WrapperTypeInfo* CSSFunctionDescriptors::GetWrapperTypeInfo()
    const {
  return &bindings::V8CSSFunctionDescriptors::kWrapperTypeInfo;
}

std::u16string CSSFunctionDescriptors::Result() const {
  return ValueOf(CssPropertyId::kResult);
}

void CSSFunctionDescriptors::SetResult(
    const std::u16string& value,
    bindings::ExceptionState& exception_state) {
  SetValue(CssPropertyId::kResult, std::u16string_view(), value,
           /*important=*/false, exception_state);
}

bool CSSFunctionDescriptors::IsPropertyValid(
    CssPropertyId unresolved_property) const {
  return unresolved_property == CssPropertyId::kVariable ||
         unresolved_property == CssPropertyId::kResult;
}

}  // namespace mitto
