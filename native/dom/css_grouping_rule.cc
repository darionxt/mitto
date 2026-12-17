// Copyright (C) 2011 Adobe Systems Incorporated. All rights reserved.
// Copyright (C) 2012 Apple Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1. Redistributions of source code must retain the above
//    copyright notice, this list of conditions and the following
//    disclaimer.
// 2. Redistributions in binary form must reproduce the above
//    copyright notice, this list of conditions and the following
//    disclaimer in the documentation and/or other materials
//    provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDER "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER BE
// LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY,
// OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR
// TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF
// THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
// SUCH DAMAGE.
//
// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// (C) 2002-2003 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2002, 2006, 2008, 2012 Apple Inc. All rights reserved.
// Copyright (C) 2006 Samuel Weinig (sam@webkit.org)
// Copyright (C) 2002, 2005, 2006, 2012 Apple Computer, Inc.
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
//
// Copyright 2016 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2012 Motorola Mobility Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above
//    copyright notice, this list of conditions and the following disclaimer in
//    the documentation and/or other materials provided with the distribution.
// 3. Neither the name of Motorola Mobility Inc. nor the names of its
//    contributors may be used to endorse or promote products derived from this
//    software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/css_grouping_rule.h"

#include <algorithm>
#include <optional>
#include <utility>

#include "base/check_op.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_css_condition_rule.h"
#include "mitto/bindings/v8_css_grouping_rule.h"
#include "mitto/bindings/v8_css_layer_block_rule.h"
#include "mitto/bindings/v8_css_media_rule.h"
#include "mitto/bindings/v8_css_starting_style_rule.h"
#include "mitto/bindings/v8_css_supports_rule.h"
#include "mitto/css/css_at_rule_id.h"
#include "mitto/css/css_namespaces.h"
#include "mitto/css/css_nesting_type.h"
#include "mitto/css/style_rule_changes.h"
#include "mitto/dom/css_style_sheet.h"
#include "mitto/dom/style_sheet_contents.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// Whether a rule may stand in a style rule, next to it or in a group in it.
bool MayNest(const StyleRuleBase& rule) {
  using Type = StyleRuleBase::Type;
  switch (rule.type()) {
    case Type::kStyle:
    case Type::kNestedDeclarations:
    case Type::kMedia:
    case Type::kSupports:
    case Type::kStartingStyle:
      return true;
    default: {
      const std::optional<CssAtRuleId> id = UnreadAtRuleId(rule);
      return id == CssAtRuleId::kContainer || id == CssAtRuleId::kScope;
    }
  }
}

}  // namespace

CssNestingContext NestingContextIn(const CSSRule* parent) {
  for (const CSSRule* rule = parent; rule; rule = rule->ParentRule()) {
    if (StyleRule::Is(rule->Rule())) {
      return CssNestingContext(CssNestingType::kNesting,
                               To<StyleRule>(rule->Rule()).Selectors());
    }
  }
  return CssNestingContext();
}

CSSParentRule::CSSParentRule(scoped_refptr<const StyleRuleBase> rule)
    : CSSRule(std::move(rule)) {}

CSSParentRule::~CSSParentRule() = default;

void CSSParentRule::Trace(cppgc::Visitor* visitor) const {
  CSSRule::Trace(visitor);
  visitor->Trace(css_rules_);
}

CSSRuleList* CSSParentRule::CssRules() {
  if (!css_rules_) {
    css_rules_ = bindings::MakeGarbageCollected<CSSRuleList>(*this);
  }
  return css_rules_.Get();
}

uint32_t CSSParentRule::InsertRule(const std::u16string& text,
                                   uint32_t index,
                                   bindings::ExceptionState& exception_state) {
  scoped_refptr<const StyleRuleBase> rule =
      ParseRuleForInsert(text, index, exception_state);
  if (!rule) {
    return 0;
  }
  if (UnreadAtRuleId(Rule())) {
    // A rule whose content mitto does not read has nowhere to put it.
    bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
        ->ReportKnownGapOfBehaviour("CSSGroupingRule.prototype.insertRule");
    return index;
  }
  StyleRuleList rules = ChildRulesOf(Rule());
  rules.insert(rules.begin() + index, std::move(rule));
  ReplaceRule(WithChildRules(Rule(), std::move(rules)));
  if (css_rules_) {
    css_rules_->DidInsert(index);
  }
  return index;
}

void CSSParentRule::DeleteRule(uint32_t index,
                               bindings::ExceptionState& exception_state) {
  if (index >= RuleCount()) {
    exception_state.ThrowDOMException(
        "IndexSizeError",
        base::StrCat({"the index ", base::NumberToString(index),
                      " is greated than the length of the rule list."}));
    return;
  }
  StyleRuleList rules = ChildRulesOf(Rule());
  rules.erase(rules.begin() + index);
  ReplaceRule(WithChildRules(Rule(), std::move(rules)));
  if (css_rules_) {
    css_rules_->DidDelete(index);
  }
}

void CSSParentRule::Reattach(scoped_refptr<const StyleRuleBase> rule) {
  CSSRule::Reattach(std::move(rule));
  if (!css_rules_) {
    return;
  }
  const StyleRuleList& rules = ChildRulesOf(Rule());
  for (size_t i = 0; i < rules.size(); ++i) {
    if (CSSRule* const wrapper = css_rules_->ExistingItem(i)) {
      wrapper->Reattach(rules[i]);
    }
  }
}

std::u16string CSSParentRule::ChildRulesText(std::u16string_view before,
                                             std::u16string_view after) const {
  std::u16string text;
  // Each from its wrapper, which a page does not see, as there is one.
  CSSRuleList& rules = *const_cast<CSSParentRule*>(this)->CssRules();
  for (uint32_t i = 0; i < rules.Length(); ++i) {
    const std::u16string rule_text = rules.Item(i)->CssText();
    if (!rule_text.empty()) {
      base::StrAppend(&text, {before, rule_text, after});
    }
  }
  return text;
}

void CSSParentRule::ReplaceChildRule(
    const StyleRuleBase& old_rule,
    scoped_refptr<const StyleRuleBase> new_rule) {
  StyleRuleList rules = ChildRulesOf(Rule());
  const auto position = std::ranges::find(
      rules, &old_rule, [](const auto& rule) { return rule.get(); });
  CHECK(position != rules.end());
  *position = std::move(new_rule);
  ReplaceRule(WithChildRules(Rule(), std::move(rules)));
}

size_t CSSParentRule::RuleCount() const {
  return ChildRulesOf(Rule()).size();
}

CSSRule* CSSParentRule::CreateRuleAt(size_t index) {
  return CSSRule::Create(ChildRulesOf(Rule())[index],
                         /*parent_style_sheet=*/nullptr, this);
}

scoped_refptr<const StyleRuleBase> CSSParentRule::ParseRuleForInsert(
    std::u16string_view text,
    uint32_t index,
    bindings::ExceptionState& exception_state) const {
  if (index > RuleCount()) {
    exception_state.ThrowDOMException(
        "IndexSizeError",
        base::StrCat(
            {"the index ", base::NumberToString(index),
             " must be less than or equal to the length of the rule list."}));
    return nullptr;
  }
  const CssNestingContext nesting = NestingContextIn(this);
  const CSSStyleSheet* const sheet = ParentStyleSheet();
  const CssNamespaces* const namespaces =
      sheet ? &sheet->Contents().Rules().namespaces : nullptr;
  scoped_refptr<const StyleRuleBase> rule =
      StyleRulePage::Is(Rule())
          ? ParseCssPageMarginRule(text, ParserContext())
          : ParseCssRule(text, ParserContext(), namespaces, nesting);
  if (!rule) {
    exception_state.ThrowDOMException(
        "SyntaxError", base::StrCat({"the rule '", base::UTF16ToUTF8(text),
                                     "' is invalid and cannot be parsed."}));
    return nullptr;
  }
  if (StyleRuleNamespace::Is(*rule)) {
    exception_state.ThrowDOMException(
        "HierarchyRequestError",
        "'@namespace' rules cannot be inserted inside a group rule.");
    return nullptr;
  }
  if (StyleRuleImport::Is(*rule)) {
    exception_state.ThrowDOMException(
        "HierarchyRequestError",
        "'@import' rules cannot be inserted inside a group rule.");
    return nullptr;
  }
  if (nesting.type == CssNestingType::kNesting && !MayNest(*rule)) {
    exception_state.ThrowDOMException(
        "HierarchyRequestError",
        "Only conditional nested group rules, style rules, @scope rules,"
        "@apply rules, @private rules, and nested declaration rules may be "
        "nested.");
    return nullptr;
  }
  return rule;
}

CSSGroupingRule::CSSGroupingRule(scoped_refptr<const StyleRuleBase> rule)
    : CSSParentRule(std::move(rule)) {}

const bindings::WrapperTypeInfo* CSSGroupingRule::GetWrapperTypeInfo() const {
  return &bindings::V8CSSGroupingRule::kWrapperTypeInfo;
}

std::u16string CSSGroupingRule::GroupText(std::u16string_view prelude) const {
  // https://drafts.csswg.org/cssom/#serialize-a-css-rule
  return base::StrCat({prelude, u" {\n", ChildRulesText(u"  ", u"\n"), u"}"});
}

CSSConditionRule::CSSConditionRule(scoped_refptr<const StyleRuleBase> rule)
    : CSSGroupingRule(std::move(rule)) {}

const bindings::WrapperTypeInfo* CSSConditionRule::GetWrapperTypeInfo() const {
  return &bindings::V8CSSConditionRule::kWrapperTypeInfo;
}

std::u16string CSSConditionRule::ConditionText() const {
  bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
      ->ReportKnownGapOfBehaviour("CSSConditionRule.prototype.conditionText");
  return std::u16string();
}

CSSMediaRule::CSSMediaRule(scoped_refptr<const StyleRuleBase> rule)
    : CSSConditionRule(std::move(rule)) {}

const bindings::WrapperTypeInfo* CSSMediaRule::GetWrapperTypeInfo() const {
  return &bindings::V8CSSMediaRule::kWrapperTypeInfo;
}

void CSSMediaRule::Trace(cppgc::Visitor* visitor) const {
  CSSConditionRule::Trace(visitor);
  visitor->Trace(media_);
}

MediaList* CSSMediaRule::Media() {
  if (!media_) {
    media_ = bindings::MakeGarbageCollected<MediaList>(*this, this);
  }
  return media_.Get();
}

std::u16string CSSMediaRule::CssText() const {
  return GroupText(base::StrCat({u"@media ", ConditionText()}));
}

std::u16string CSSMediaRule::ConditionText() const {
  return MediaQueries().MediaText();
}

const MediaQuerySet& CSSMediaRule::MediaQueries() const {
  return To<StyleRuleMedia>(Rule()).MediaQueries();
}

void CSSMediaRule::SetMediaQueries(
    std::unique_ptr<const MediaQuerySet> queries) {
  ReplaceRule(WithMediaQueries(To<StyleRuleMedia>(Rule()), std::move(queries)));
}

CSSSupportsRule::CSSSupportsRule(scoped_refptr<const StyleRuleBase> rule)
    : CSSConditionRule(std::move(rule)) {}

const bindings::WrapperTypeInfo* CSSSupportsRule::GetWrapperTypeInfo() const {
  return &bindings::V8CSSSupportsRule::kWrapperTypeInfo;
}

std::u16string CSSSupportsRule::CssText() const {
  return GroupText(base::StrCat({u"@supports ", ConditionText()}));
}

std::u16string CSSSupportsRule::ConditionText() const {
  return To<StyleRuleSupports>(Rule()).ConditionText();
}

CSSLayerBlockRule::CSSLayerBlockRule(scoped_refptr<const StyleRuleBase> rule)
    : CSSGroupingRule(std::move(rule)) {}

const bindings::WrapperTypeInfo* CSSLayerBlockRule::GetWrapperTypeInfo() const {
  return &bindings::V8CSSLayerBlockRule::kWrapperTypeInfo;
}

std::u16string CSSLayerBlockRule::Name() const {
  return CssLayerNameText(To<StyleRuleLayerBlock>(Rule()).Name());
}

std::u16string CSSLayerBlockRule::CssText() const {
  const std::u16string name = Name();
  return GroupText(base::StrCat({u"@layer", name.empty() ? u"" : u" ", name}));
}

CSSStartingStyleRule::CSSStartingStyleRule(
    scoped_refptr<const StyleRuleBase> rule)
    : CSSGroupingRule(std::move(rule)) {}

const bindings::WrapperTypeInfo* CSSStartingStyleRule::GetWrapperTypeInfo()
    const {
  return &bindings::V8CSSStartingStyleRule::kWrapperTypeInfo;
}

std::u16string CSSStartingStyleRule::CssText() const {
  return GroupText(u"@starting-style");
}

}  // namespace mitto
