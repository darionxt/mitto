// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// (C) 2002-2003 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2002, 2005, 2006, 2007, 2012 Apple Inc. All rights reserved.
// Copyright (C) 2002, 2006, 2007, 2012 Apple Inc. All rights reserved.
// Copyright (C) 2011 Andreas Kling (kling@webkit.org)
// Copyright (C) 2002, 2005, 2006, 2008, 2012 Apple Inc. All rights reserved.
// Copyright (C) 2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2005 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011, 2012 Apple Inc.
// All rights reserved.
// Copyright (C) 2007 Nicholas Shanks <webkit@nickshanks.com>
// Copyright (C) 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2012 Adobe Systems Incorporated. All rights reserved.
// Copyright (C) 2012 Intel Corporation. All rights reserved.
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
#include "base/strings/strcat.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_serialization.h"
#include "mitto/css/css_value.h"
#include "mitto/css/style_rule_changes.h"
#include "mitto/dom/css_at_rules.h"
#include "mitto/dom/css_counter_style_rule.h"
#include "mitto/dom/css_font_feature_values_rule.h"
#include "mitto/dom/css_function_rule.h"
#include "mitto/dom/css_grouping_rule.h"
#include "mitto/dom/css_keyframes_rule.h"
#include "mitto/dom/css_page_rule.h"
#include "mitto/dom/css_position_try_rule.h"
#include "mitto/dom/css_style_rule.h"
#include "mitto/dom/css_style_sheet.h"
#include "mitto/dom/property_set_css_style_declaration.h"
#include "mitto/dom/style_sheet_contents.h"
#include "mitto/dom/window.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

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
    case Type::kCounterStyle:
      return bindings::MakeGarbageCollected<CSSCounterStyleRule>(
          std::move(rule));
    case Type::kFontFeatureValues:
      return bindings::MakeGarbageCollected<CSSFontFeatureValuesRule>(
          std::move(rule));
    case Type::kFontPaletteValues:
      return bindings::MakeGarbageCollected<CSSFontPaletteValuesRule>(
          std::move(rule));
    case Type::kPositionTry:
      return bindings::MakeGarbageCollected<CSSPositionTryRule>(
          std::move(rule));
    case Type::kViewTransition:
      return bindings::MakeGarbageCollected<CSSViewTransitionRule>(
          std::move(rule));
    case Type::kFunctionDeclarations:
      return bindings::MakeGarbageCollected<CSSFunctionDeclarations>(
          std::move(rule));
    case Type::kContainer:
      return bindings::MakeGarbageCollected<CSSContainerRule>(std::move(rule));
    case Type::kScope:
      return bindings::MakeGarbageCollected<CSSScopeRule>(std::move(rule));
    case Type::kFunction:
      return bindings::MakeGarbageCollected<CSSFunctionRule>(std::move(rule));
    case Type::kFontFeature:
      // Only within the rule of an @font-feature-values, which shows no rules.
      NOTREACHED();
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
    case RuleType::kCounterStyle:
      return 11;
    case RuleType::kSupports:
      return 12;
    case RuleType::kFontFeatureValues:
      return 14;
    default:
      return 0;
  }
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
    style_ = CreateStyle();
  }
  return style_.Get();
}

StyleRuleCSSStyleDeclaration* CSSRule::CreateStyle() {
  return bindings::MakeGarbageCollected<StyleRuleCSSStyleDeclaration>(*this);
}

void CSSRule::ClearParent() {
  parent_rule_ = nullptr;
  parent_style_sheet_ = nullptr;
}

void CSSRule::Reattach(scoped_refptr<const StyleRuleBase> rule) {
  CHECK(rule->type() == rule_->type());
  rule_ = std::move(rule);
}

void CSSRule::ChangeDeclarations(
    base::FunctionRef<MutableCssPropertyValueSet::SetResult(
        MutableCssPropertyValueSet&)> change) {
  const CSSStyleSheet::RuleMutationScope scope(ParentStyleSheet());
  const scoped_refptr<MutableCssPropertyValueSet> declarations =
      DeclarationsOf(*rule_).MutableCopy();
  // Whatever comes of it, as Blink's DidMutate() tells the sheet of each write,
  // and `all` can take other declarations away where its own stays the same.
  change(*declarations);
  ReplaceRule(WithDeclarations(*rule_, declarations));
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

void AppendCssDescriptorText(const CssPropertyValueSet& descriptors,
                             CssPropertyId id,
                             std::u16string& text) {
  // AppendDescriptorIfNotEmpty().
  const std::u16string value = CssDescriptorValueText(descriptors, id);
  if (!value.empty()) {
    base::StrAppend(&text,
                    {u" ", CssPropertyName(id).ToString(), u": ", value, u";"});
  }
}

std::u16string CssDescriptorValueText(const CssPropertyValueSet& descriptors,
                                      CssPropertyId id) {
  const CssValue* const value =
      descriptors.GetPropertyCssValue(CssPropertyName(id));
  return value ? value->CssText() : std::u16string();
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
