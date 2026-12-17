// Copyright (C) 2007, 2008, 2012 Apple Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/css_keyframes_rule.h"

#include <algorithm>
#include <iterator>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_css_keyframe_rule.h"
#include "mitto/bindings/v8_css_keyframes_rule.h"
#include "mitto/css/css_serialization.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/cssom_parser.h"
#include "mitto/css/style_rule_changes.h"
#include "mitto/dom/css_style_sheet.h"

namespace mitto {

CSSKeyframeRule::CSSKeyframeRule(scoped_refptr<const StyleRuleBase> rule)
    : CSSRule(std::move(rule)) {}

const bindings::WrapperTypeInfo* CSSKeyframeRule::GetWrapperTypeInfo() const {
  return &bindings::V8CSSKeyframeRule::kWrapperTypeInfo;
}

std::u16string CSSKeyframeRule::KeyText() const {
  std::u16string text;
  for (const CssKeyframeOffset& key : To<StyleRuleKeyframe>(Rule()).Keys()) {
    if (!text.empty()) {
      text += u", ";
    }
    if (key.range != CssValueId::kInvalid) {
      base::StrAppend(&text,
                      {base::ASCIIToUTF16(CssValueName(key.range)), u" "});
    }
    base::StrAppend(&text, {SixDigitNumberText(key.fraction * 100), u"%"});
  }
  return text;
}

void CSSKeyframeRule::SetKeyText(const std::u16string& text,
                                 bindings::ExceptionState& exception_state) {
  const CSSStyleSheet::RuleMutationScope scope(ParentStyleSheet());
  std::vector<CssKeyframeOffset> keys =
      ParseCssKeyframeKeyList(text, ParserContext());
  if (keys.empty()) {
    exception_state.ThrowDOMException(
        "SyntaxError", base::StrCat({"The key '", base::UTF16ToUTF8(text),
                                     "' is invalid and cannot be parsed"}));
    return;
  }
  ReplaceRule(WithKeys(To<StyleRuleKeyframe>(Rule()), std::move(keys)));
}

std::u16string CSSKeyframeRule::CssText() const {
  const std::u16string declarations =
      CssDeclarationsText(To<StyleRuleKeyframe>(Rule()).Properties());
  return base::StrCat({KeyText(), u" { ", declarations,
                       declarations.empty() ? u"" : u" ", u"}"});
}

CSSKeyframesRule::CSSKeyframesRule(scoped_refptr<const StyleRuleBase> rule)
    : CSSRule(std::move(rule)) {}

CSSKeyframesRule::~CSSKeyframesRule() = default;

const bindings::WrapperTypeInfo* CSSKeyframesRule::GetWrapperTypeInfo() const {
  return &bindings::V8CSSKeyframesRule::kWrapperTypeInfo;
}

void CSSKeyframesRule::Trace(cppgc::Visitor* visitor) const {
  CSSRule::Trace(visitor);
  visitor->Trace(css_rules_);
}

std::u16string CSSKeyframesRule::Name() const {
  return Keyframes().Name();
}

void CSSKeyframesRule::SetName(const std::u16string& name) {
  ReplaceRule(WithName(Keyframes(), name));
}

CSSRuleList* CSSKeyframesRule::CssRules() {
  if (!css_rules_) {
    css_rules_ = bindings::MakeGarbageCollected<CSSRuleList>(*this);
  }
  return css_rules_.Get();
}

uint32_t CSSKeyframesRule::Length() const {
  return static_cast<uint32_t>(RuleCount());
}

CSSKeyframeRule* CSSKeyframesRule::AnonymousIndexedGetter(uint32_t index) {
  return static_cast<CSSKeyframeRule*>(CssRules()->Item(index));
}

void CSSKeyframesRule::AppendRule(const std::u16string& text) {
  scoped_refptr<const StyleRuleKeyframe> keyframe =
      ParseCssKeyframeRule(text, ParserContext());
  if (!keyframe) {
    return;
  }
  std::vector<scoped_refptr<const StyleRuleKeyframe>> keyframes =
      Keyframes().Keyframes();
  keyframes.push_back(std::move(keyframe));
  ReplaceRule(WithKeyframes(Keyframes(), std::move(keyframes)));
  if (css_rules_) {
    css_rules_->DidInsert(RuleCount() - 1);
  }
}

void CSSKeyframesRule::DeleteRule(const std::u16string& select) {
  const std::optional<size_t> index = FindKeyframeIndex(select);
  if (!index) {
    return;
  }
  std::vector<scoped_refptr<const StyleRuleKeyframe>> keyframes =
      Keyframes().Keyframes();
  keyframes.erase(keyframes.begin() + *index);
  ReplaceRule(WithKeyframes(Keyframes(), std::move(keyframes)));
  if (css_rules_) {
    css_rules_->DidDelete(*index);
  }
}

CSSKeyframeRule* CSSKeyframesRule::FindRule(const std::u16string& select) {
  const std::optional<size_t> index = FindKeyframeIndex(select);
  return index ? AnonymousIndexedGetter(static_cast<uint32_t>(*index))
               : nullptr;
}

std::u16string CSSKeyframesRule::CssText() const {
  std::u16string text =
      Keyframes().IsVendorPrefixed() ? u"@-webkit-keyframes " : u"@keyframes ";
  SerializeIdentifier(Name(), text);
  text += u" { \n";
  CSSRuleList& rules = *const_cast<CSSKeyframesRule*>(this)->CssRules();
  for (uint32_t i = 0; i < rules.Length(); ++i) {
    base::StrAppend(&text, {u"  ", rules.Item(i)->CssText(), u"\n"});
  }
  return text + u"}";
}

void CSSKeyframesRule::Reattach(scoped_refptr<const StyleRuleBase> rule) {
  CSSRule::Reattach(std::move(rule));
  if (!css_rules_) {
    return;
  }
  for (size_t i = 0; i < RuleCount(); ++i) {
    if (CSSRule* const wrapper = css_rules_->ExistingItem(i)) {
      wrapper->Reattach(Keyframes().Keyframes()[i]);
    }
  }
}

void CSSKeyframesRule::ReplaceChildRule(
    const StyleRuleBase& old_rule,
    scoped_refptr<const StyleRuleBase> new_rule) {
  std::vector<scoped_refptr<const StyleRuleKeyframe>> keyframes =
      Keyframes().Keyframes();
  const auto position = std::ranges::find(
      keyframes, &old_rule, [](const auto& keyframe) -> const StyleRuleBase* {
        return keyframe.get();
      });
  CHECK(position != keyframes.end());
  *position = base::WrapRefCounted(&To<StyleRuleKeyframe>(*new_rule));
  ReplaceRule(WithKeyframes(Keyframes(), std::move(keyframes)));
}

size_t CSSKeyframesRule::RuleCount() const {
  return Keyframes().Keyframes().size();
}

CSSRule* CSSKeyframesRule::CreateRuleAt(size_t index) {
  return CSSRule::Create(Keyframes().Keyframes()[index],
                         /*parent_style_sheet=*/nullptr, this);
}

const StyleRuleKeyframes& CSSKeyframesRule::Keyframes() const {
  return To<StyleRuleKeyframes>(Rule());
}

std::optional<size_t> CSSKeyframesRule::FindKeyframeIndex(
    std::u16string_view select) const {
  const std::vector<CssKeyframeOffset> keys =
      ParseCssKeyframeKeyList(select, ParserContext());
  if (keys.empty()) {
    return std::nullopt;
  }
  const auto& keyframes = Keyframes().Keyframes();
  const auto found = std::ranges::find(
      keyframes.rbegin(), keyframes.rend(), keys,
      [](const auto& keyframe) -> const std::vector<CssKeyframeOffset>& {
        return keyframe->Keys();
      });
  if (found == keyframes.rend()) {
    return std::nullopt;
  }
  return std::distance(found, keyframes.rend()) - 1;
}

}  // namespace mitto
