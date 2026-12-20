// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The rule of @function, and the one of its declarations with its `style`.
//
// Upstream: third_party/blink/renderer/core/css/css_function_rule.cc
// Upstream: third_party/blink/renderer/core/css/css_function_declarations_rule.cc
// Upstream: third_party/blink/renderer/core/css/css_function_descriptors.h
// Upstream: third_party/blink/renderer/core/css/css_function_descriptors.cc

#ifndef MITTO_DOM_CSS_FUNCTION_RULE_H_
#define MITTO_DOM_CSS_FUNCTION_RULE_H_

#include <string>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/style_rule.h"
#include "mitto/dom/css_grouping_rule.h"
#include "mitto/dom/css_rule.h"
#include "mitto/dom/property_set_css_style_declaration.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

// https://drafts.csswg.org/css-mixins-1/#cssfunctionrule
class CSSFunctionRule final : public CSSGroupingRule {
 public:
  explicit CSSFunctionRule(scoped_refptr<const StyleRuleBase> rule);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  std::u16string Name() const;
  std::vector<v8::Local<v8::Value>> GetParameters() const;
  std::u16string ReturnType() const;

  // CSSRule:
  std::u16string CssText() const override;
};

// https://drafts.csswg.org/css-mixins-1/#cssfunctiondeclarations
class CSSFunctionDeclarations final : public CSSRule {
 public:
  explicit CSSFunctionDeclarations(scoped_refptr<const StyleRuleBase> rule);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // CSSRule:
  std::u16string CssText() const override;

 private:
  // CSSRule:
  StyleRuleCSSStyleDeclaration* CreateStyle() override;
};

// https://drafts.csswg.org/css-mixins-1/#cssfunctiondescriptors
class CSSFunctionDescriptors final : public StyleRuleCSSStyleDeclaration {
 public:
  explicit CSSFunctionDescriptors(CSSRule& parent_rule);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The member of the interface.
  std::u16string Result() const;
  void SetResult(const std::u16string& value,
                 bindings::ExceptionState& exception_state);

 private:
  // PropertySetCSSStyleDeclaration: custom properties and the result.
  bool IsPropertyValid(CssPropertyId unresolved_property) const override;
};

}  // namespace mitto

#endif  // MITTO_DOM_CSS_FUNCTION_RULE_H_
