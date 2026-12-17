// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/css_counter_style_rule.h
// Upstream: third_party/blink/renderer/core/css/css_counter_style_rule.cc

#ifndef MITTO_DOM_CSS_COUNTER_STYLE_RULE_H_
#define MITTO_DOM_CSS_COUNTER_STYLE_RULE_H_

#include <string>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/style_rule.h"
#include "mitto/dom/css_rule.h"

namespace mitto {

// https://drafts.csswg.org/css-counter-styles/#the-csscounterstylerule-interface
class CSSCounterStyleRule final : public CSSRule {
 public:
  explicit CSSCounterStyleRule(scoped_refptr<const StyleRuleBase> rule);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface. A text that the rule cannot take changes
  // nothing.
  std::u16string Name() const;
  void SetName(const std::u16string& text);
  std::u16string System() const { return Value(CssPropertyId::kSystem); }
  void SetSystem(const std::u16string& text) {
    SetValue(CssPropertyId::kSystem, text);
  }
  std::u16string Symbols() const { return Value(CssPropertyId::kSymbols); }
  void SetSymbols(const std::u16string& text) {
    SetValue(CssPropertyId::kSymbols, text);
  }
  std::u16string AdditiveSymbols() const { return Value(CssPropertyId::kAdditiveSymbols); }
  void SetAdditiveSymbols(const std::u16string& text) {
    SetValue(CssPropertyId::kAdditiveSymbols, text);
  }
  std::u16string Negative() const { return Value(CssPropertyId::kNegative); }
  void SetNegative(const std::u16string& text) {
    SetValue(CssPropertyId::kNegative, text);
  }
  std::u16string Prefix() const { return Value(CssPropertyId::kPrefix); }
  void SetPrefix(const std::u16string& text) {
    SetValue(CssPropertyId::kPrefix, text);
  }
  std::u16string Suffix() const { return Value(CssPropertyId::kSuffix); }
  void SetSuffix(const std::u16string& text) {
    SetValue(CssPropertyId::kSuffix, text);
  }
  std::u16string Range() const { return Value(CssPropertyId::kRange); }
  void SetRange(const std::u16string& text) {
    SetValue(CssPropertyId::kRange, text);
  }
  std::u16string Pad() const { return Value(CssPropertyId::kPad); }
  void SetPad(const std::u16string& text) {
    SetValue(CssPropertyId::kPad, text);
  }
  std::u16string SpeakAs() const { return Value(CssPropertyId::kSpeakAs); }
  void SetSpeakAs(const std::u16string& text) {
    SetValue(CssPropertyId::kSpeakAs, text);
  }
  std::u16string Fallback() const { return Value(CssPropertyId::kFallback); }
  void SetFallback(const std::u16string& text) {
    SetValue(CssPropertyId::kFallback, text);
  }

  // CSSRule:
  std::u16string CssText() const override;

 private:
  std::u16string Value(CssPropertyId descriptor) const;
  void SetValue(CssPropertyId descriptor, const std::u16string& text);
};

}  // namespace mitto

#endif  // MITTO_DOM_CSS_COUNTER_STYLE_RULE_H_
