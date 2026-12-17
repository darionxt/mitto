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
//
// CSSKeyframesRule and the CSSKeyframeRules in it.
//
// Upstream: third_party/blink/renderer/core/css/css_keyframes_rule.h
// Upstream: third_party/blink/renderer/core/css/css_keyframes_rule.cc
// Upstream: third_party/blink/renderer/core/css/css_keyframe_rule.h
// Upstream: third_party/blink/renderer/core/css/css_keyframe_rule.cc
// Upstream: third_party/blink/renderer/core/css/style_rule_keyframe.cc

#ifndef MITTO_DOM_CSS_KEYFRAMES_RULE_H_
#define MITTO_DOM_CSS_KEYFRAMES_RULE_H_

#include <stddef.h>
#include <stdint.h>

#include <optional>
#include <string>
#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/style_rule.h"
#include "mitto/dom/css_rule.h"
#include "mitto/dom/css_rule_list.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

// https://drafts.csswg.org/css-animations/#interface-csskeyframerule
class CSSKeyframeRule final : public CSSRule {
 public:
  explicit CSSKeyframeRule(scoped_refptr<const StyleRuleBase> rule);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  std::u16string KeyText() const;
  void SetKeyText(const std::u16string& text,
                  bindings::ExceptionState& exception_state);

  // CSSRule:
  std::u16string CssText() const override;
};

// https://drafts.csswg.org/css-animations/#interface-csskeyframesrule
class CSSKeyframesRule final : public CSSRule, public CSSRuleList::Owner {
 public:
  explicit CSSKeyframesRule(scoped_refptr<const StyleRuleBase> rule);
  ~CSSKeyframesRule() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface. Of the keyframes of one selector, the last
  // is the one that a page finds and deletes, and a text that does not parse
  // is ignored.
  std::u16string Name() const;
  void SetName(const std::u16string& name);
  CSSRuleList* CssRules();
  uint32_t Length() const;
  CSSKeyframeRule* AnonymousIndexedGetter(uint32_t index);
  void AppendRule(const std::u16string& text);
  void DeleteRule(const std::u16string& select);
  CSSKeyframeRule* FindRule(const std::u16string& select);

  // CSSRule:
  std::u16string CssText() const override;
  void Reattach(scoped_refptr<const StyleRuleBase> rule) override;

 private:
  // CSSRule:
  void ReplaceChildRule(const StyleRuleBase& old_rule,
                        scoped_refptr<const StyleRuleBase> new_rule) override;
  // CSSRuleList::Owner:
  size_t RuleCount() const override;
  CSSRule* CreateRuleAt(size_t index) override;

  const StyleRuleKeyframes& Keyframes() const;
  // StyleRuleKeyframes::FindKeyframeIndex().
  std::optional<size_t> FindKeyframeIndex(std::u16string_view select) const;

  // Null until a page asks for a keyframe.
  cppgc::Member<CSSRuleList> css_rules_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CSS_KEYFRAMES_RULE_H_
