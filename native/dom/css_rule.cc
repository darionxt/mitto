// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// (C) 2002-2003 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2002, 2005, 2006, 2007, 2012 Apple Inc. All rights reserved.
// Copyright (C) 2002, 2006, 2007, 2012 Apple Inc. All rights reserved.
// Copyright (C) 2011 Andreas Kling (kling@webkit.org)
// Copyright (C) 2002, 2005, 2006, 2008, 2012 Apple Inc. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.

#include "mitto/dom/css_rule.h"

#include <utility>

#include "base/memory/ref_counted.h"
#include "base/notreached.h"
#include "mitto/bindings/interfaces_without_class.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/v8_css_condition_rule.h"
#include "mitto/bindings/v8_css_grouping_rule.h"
#include "mitto/bindings/v8_css_rule.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_serialization.h"
#include "mitto/dom/css_at_rules.h"
#include "mitto/dom/css_grouping_rule.h"
#include "mitto/dom/css_keyframes_rule.h"
#include "mitto/dom/css_page_rule.h"
#include "mitto/dom/css_style_rule.h"
#include "mitto/dom/css_style_sheet.h"
#include "mitto/dom/property_set_css_style_declaration.h"
#include "mitto/dom/style_sheet_contents.h"
#include "mitto/dom/window.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// The wrapper of a rule that mitto does not read yet, of the interface that
// Chrome gives it, whose own members are Known Gaps.
CSSRule* CreateForUnread(scoped_refptr<const StyleRuleBase> rule) {
  const auto make = [&rule]<typename T>(const bindings::WrapperTypeInfo& info) {
    return bindings::MakeGarbageCollected<bindings::OfInterface<T>>(
        info, std::move(rule));
  };
  switch (UnreadAtRuleId(*rule).value_or(CssAtRuleId::kInvalid)) {
    case CssAtRuleId::kContainer:
      return make.operator()<CSSConditionRule>(
          bindings::V8CSSContainerRule::kWrapperTypeInfo);
    case CssAtRuleId::kScope:
      return make.operator()<CSSGroupingRule>(
          bindings::V8CSSScopeRule::kWrapperTypeInfo);
    case CssAtRuleId::kFunction:
      return make.operator()<CSSGroupingRule>(
          bindings::V8CSSFunctionRule::kWrapperTypeInfo);
    case CssAtRuleId::kCounterStyle:
      return make.operator()<CSSRule>(
          bindings::V8CSSCounterStyleRule::kWrapperTypeInfo);
    case CssAtRuleId::kFontFeatureValues:
      return make.operator()<CSSRule>(
          bindings::V8CSSFontFeatureValuesRule::kWrapperTypeInfo);
    case CssAtRuleId::kFontPaletteValues:
      return make.operator()<CSSRule>(
          bindings::V8CSSFontPaletteValuesRule::kWrapperTypeInfo);
    case CssAtRuleId::kPositionTry:
      return make.operator()<CSSRule>(
          bindings::V8CSSPositionTryRule::kWrapperTypeInfo);
    case CssAtRuleId::kViewTransition:
      return make.operator()<CSSRule>(
          bindings::V8CSSViewTransitionRule::kWrapperTypeInfo);
    default:
      return bindings::MakeGarbageCollected<CSSRule>(std::move(rule));
  }
}

CSSRule* CreateOfType(scoped_refptr<const StyleRuleBase> rule) {
  using Type = StyleRuleBase::Type;
  switch (rule->type()) {
    case Type::kStyle:
      return bindings::MakeGarbageCollected<CSSStyleRule>(std::move(rule));
    case Type::kNestedDeclarations:
      return bindings::MakeGarbageCollected<CSSNestedDeclarations>(
          std::move(rule));
    case Type::kImport:
      // CSSStyleSheet makes it, with its import.
      NOTREACHED();
    case Type::kNamespace:
      return bindings::MakeGarbageCollected<CSSNamespaceRule>(std::move(rule));
    case Type::kLayerStatement:
      return bindings::MakeGarbageCollected<CSSLayerStatementRule>(
          std::move(rule));
    case Type::kFontFace:
      return bindings::MakeGarbageCollected<CSSFontFaceRule>(std::move(rule));
    case Type::kKeyframes:
      return bindings::MakeGarbageCollected<CSSKeyframesRule>(std::move(rule));
    case Type::kKeyframe:
      return bindings::MakeGarbageCollected<CSSKeyframeRule>(std::move(rule));
    case Type::kPageMargin:
      return bindings::MakeGarbageCollected<CSSMarginRule>(std::move(rule));
    case Type::kProperty:
      return bindings::MakeGarbageCollected<CSSPropertyRule>(std::move(rule));
    case Type::kMedia:
      return bindings::MakeGarbageCollected<CSSMediaRule>(std::move(rule));
    case Type::kSupports:
      return bindings::MakeGarbageCollected<CSSSupportsRule>(std::move(rule));
    case Type::kStartingStyle:
      return bindings::MakeGarbageCollected<CSSStartingStyleRule>(
          std::move(rule));
    case Type::kLayerBlock:
      return bindings::MakeGarbageCollected<CSSLayerBlockRule>(std::move(rule));
    case Type::kPage:
      return bindings::MakeGarbageCollected<CSSPageRule>(std::move(rule));
    default:
      return CreateForUnread(std::move(rule));
  }
}

}  // namespace

// static
CSSRule* CSSRule::Create(scoped_refptr<const StyleRuleBase> rule,
                         CSSStyleSheet* parent_style_sheet,
                         CSSRule* parent_rule) {
  CSSRule* const wrapper = CreateOfType(std::move(rule));
  wrapper->parent_style_sheet_ = parent_style_sheet;
  wrapper->parent_rule_ = parent_rule;
  return wrapper;
}

CSSRule::CSSRule(scoped_refptr<const StyleRuleBase> rule)
    : rule_(std::move(rule)) {}

CSSRule::~CSSRule() = default;

const bindings::WrapperTypeInfo* CSSRule::GetWrapperTypeInfo() const {
  return &bindings::V8CSSRule::kWrapperTypeInfo;
}

void CSSRule::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(parent_rule_);
  visitor->Trace(parent_style_sheet_);
  visitor->Trace(style_);
}

uint16_t CSSRule::Type() const {
  // The numbers of the interface's constants. A rule that came after them has
  // none: https://wiki.csswg.org/spec/cssom-constants
  using RuleType = StyleRuleBase::Type;
  switch (rule_->type()) {
    case RuleType::kStyle:
      return 1;
    case RuleType::kImport:
      return 3;
    case RuleType::kMedia:
      return 4;
    case RuleType::kFontFace:
      return 5;
    case RuleType::kPage:
      return 6;
    case RuleType::kKeyframes:
      return 7;
    case RuleType::kKeyframe:
      return 8;
    case RuleType::kPageMargin:
      return 9;
    case RuleType::kNamespace:
      return 10;
    case RuleType::kSupports:
      return 12;
    default:
      break;
  }
  switch (UnreadAtRuleId(*rule_).value_or(CssAtRuleId::kInvalid)) {
    case CssAtRuleId::kCounterStyle:
      return 11;
    case CssAtRuleId::kFontFeatureValues:
      return 14;
    default:
      return 0;
  }
}

std::u16string CSSRule::CssText() const {
  bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
      ->ReportKnownGapOfBehaviour("CSSRule.prototype.cssText");
  return std::u16string();
}

CSSStyleSheet* CSSRule::ParentStyleSheet() const {
  const CSSRule* rule = this;
  while (const CSSRule* const parent = rule->parent_rule_.Get()) {
    rule = parent;
  }
  return rule->parent_style_sheet_.Get();
}

CSSStyleDeclaration* CSSRule::Style() {
  if (!style_) {
    style_ =
        bindings::MakeGarbageCollected<StyleRuleCSSStyleDeclaration>(*this);
  }
  return style_.Get();
}

void CSSRule::ClearParent() {
  parent_rule_ = nullptr;
  parent_style_sheet_ = nullptr;
}

void CSSRule::Reattach(scoped_refptr<const StyleRuleBase> rule) {
  CHECK(rule->type() == rule_->type());
  rule_ = std::move(rule);
}

void CSSRule::ReplaceRule(scoped_refptr<const StyleRuleBase> rule) {
  const scoped_refptr<const StyleRuleBase> old_rule =
      std::exchange(rule_, rule);
  if (CSSRule* const parent = parent_rule_.Get()) {
    parent->ReplaceChildRule(*old_rule, std::move(rule));
  } else if (CSSStyleSheet* const sheet = parent_style_sheet_.Get()) {
    sheet->ReplaceChildRule(*old_rule, std::move(rule));
  }
}

void CSSRule::ReplaceChildRule(const StyleRuleBase& old_rule,
                               scoped_refptr<const StyleRuleBase> new_rule) {
  // Only the subclasses hold rules.
  NOTREACHED();
}

scoped_refptr<const CssParserContext> CSSRule::ParserContext() const {
  if (const CSSStyleSheet* const sheet = ParentStyleSheet()) {
    return sheet->Contents().ParserContext();
  }
  // StrictCSSParserContext().
  CssParserContext::Options options;
  options.features =
      bindings::PerIsolateData::From(v8::Isolate::GetCurrent())->features();
  options.is_secure_context = Window::Current().IsSecureContext();
  return base::MakeRefCounted<CssParserContext>(std::move(options));
}

std::optional<CssAtRuleId> UnreadAtRuleId(const StyleRuleBase& rule) {
  return StyleRuleUnparsed::Is(rule)
             ? std::optional(To<StyleRuleUnparsed>(rule).Id())
             : std::nullopt;
}

std::u16string CssDeclarationsText(const CssPropertyValueSet& declarations) {
  return declarations.AsText(
      bindings::PerIsolateData::From(v8::Isolate::GetCurrent())->features());
}

std::u16string CssLayerNameText(const CssLayerName& name) {
  std::u16string text;
  for (const std::u16string& part : name) {
    if (!text.empty()) {
      text += u'.';
    }
    SerializeIdentifier(part, text);
  }
  return text;
}

}  // namespace mitto
