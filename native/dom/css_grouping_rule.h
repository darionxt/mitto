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
// Copyright 2016 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Copyright 2022 The Chromium Authors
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
//
// The rules that hold others: CSSGroupingRule, and the interfaces of @media,
// @supports, @layer with a block and @starting-style, which have nothing but
// that and a prelude.
//
// Upstream: third_party/blink/renderer/core/css/css_grouping_rule.h
// Upstream: third_party/blink/renderer/core/css/css_grouping_rule.cc
// Upstream: third_party/blink/renderer/core/css/css_condition_rule.cc
// Upstream: third_party/blink/renderer/core/css/css_media_rule.cc
// Upstream: third_party/blink/renderer/core/css/css_supports_rule.cc
// Upstream: third_party/blink/renderer/core/css/css_layer_block_rule.cc
// Upstream: third_party/blink/renderer/core/css/css_starting_style_rule.cc
// Upstream: third_party/blink/renderer/core/css/css_container_rule.cc
// Upstream: third_party/blink/renderer/core/css/css_scope_rule.cc

#ifndef MITTO_DOM_CSS_GROUPING_RULE_H_
#define MITTO_DOM_CSS_GROUPING_RULE_H_

#include <stddef.h>
#include <stdint.h>

#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/cssom_parser.h"
#include "mitto/css/media_query.h"
#include "mitto/css/style_rule.h"
#include "mitto/dom/css_rule.h"
#include "mitto/dom/css_rule_list.h"
#include "mitto/dom/media_list.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-traced-handle.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

// What a rule with `parent` around it nests in: its closest style rule or
// @scope, if any.
CssNestingContext NestingContextIn(const CSSRule* parent);

// A rule that holds others in an order that a page changes, which CSSStyleRule
// is and CSSGroupingRule, though neither inherits from the other.
class CSSParentRule : public CSSRule, public CSSRuleList::Owner {
 public:
  ~CSSParentRule() override;

  void Trace(cppgc::Visitor* visitor) const override;

  // The members of both interfaces.
  CSSRuleList* CssRules();
  uint32_t InsertRule(const std::u16string& text,
                      uint32_t index,
                      bindings::ExceptionState& exception_state);
  void DeleteRule(uint32_t index, bindings::ExceptionState& exception_state);

  // CSSRule:
  void Reattach(scoped_refptr<const StyleRuleBase> rule) final;

 protected:
  explicit CSSParentRule(scoped_refptr<const StyleRuleBase> rule);

  // The text of each rule in it that has any, as cssText gives them in their
  // parent's, each between `before` and `after`.
  std::u16string ChildRulesText(std::u16string_view before,
                                std::u16string_view after) const;

 private:
  // CSSRule:
  void ReplaceChildRule(const StyleRuleBase& old_rule,
                        scoped_refptr<const StyleRuleBase> new_rule) final;
  // CSSRuleList::Owner:
  size_t RuleCount() const final;
  CSSRule* CreateRuleAt(size_t index) final;

  // The rule that `text` is, if it may stand at `index`, or else null, having
  // thrown: https://drafts.csswg.org/cssom/#insert-a-css-rule
  scoped_refptr<const StyleRuleBase> ParseRuleForInsert(
      std::u16string_view text,
      uint32_t index,
      bindings::ExceptionState& exception_state) const;

  // Null until a page asks for it.
  cppgc::Member<CSSRuleList> css_rules_;
};

// https://drafts.csswg.org/cssom/#the-cssgroupingrule-interface
class CSSGroupingRule : public CSSParentRule {
 public:
  explicit CSSGroupingRule(scoped_refptr<const StyleRuleBase> rule);

 protected:
  // cssText of a group that starts with `prelude`.
  std::u16string GroupText(std::u16string_view prelude) const;
};

// https://drafts.csswg.org/css-conditional-3/#the-cssconditionrule-interface
class CSSConditionRule : public CSSGroupingRule {
 public:
  explicit CSSConditionRule(scoped_refptr<const StyleRuleBase> rule);

  // The member of the interface.
  virtual std::u16string ConditionText() const = 0;
};

// https://drafts.csswg.org/css-conditional-3/#the-cssmediarule-interface
class CSSMediaRule final : public CSSConditionRule, public MediaList::Owner {
 public:
  explicit CSSMediaRule(scoped_refptr<const StyleRuleBase> rule);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The member of the interface.
  MediaList* Media();

  // CSSRule:
  std::u16string CssText() const override;
  // CSSConditionRule:
  std::u16string ConditionText() const override;
  // MediaList::Owner:
  const MediaQuerySet& MediaQueries() const override;
  void SetMediaQueries(std::unique_ptr<const MediaQuerySet> queries) override;

 private:
  cppgc::Member<MediaList> media_;
};

// https://drafts.csswg.org/css-conditional-3/#the-csssupportsrule-interface
class CSSSupportsRule final : public CSSConditionRule {
 public:
  explicit CSSSupportsRule(scoped_refptr<const StyleRuleBase> rule);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // CSSRule:
  std::u16string CssText() const override;
  // CSSConditionRule:
  std::u16string ConditionText() const override;
};

// https://drafts.csswg.org/css-conditional-5/#the-csscontainerrule-interface
class CSSContainerRule final : public CSSConditionRule {
 public:
  explicit CSSContainerRule(scoped_refptr<const StyleRuleBase> rule);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface. The name and the query are those of a rule
  // with one query, and "" for another. The conditions are the same frozen
  // array on each read.
  std::u16string ContainerName() const;
  std::u16string ContainerQuery() const;
  v8::Local<v8::Value> Conditions();

  // CSSRule:
  std::u16string CssText() const override;
  // CSSConditionRule:
  std::u16string ConditionText() const override;

 private:
  v8::TracedReference<v8::Array> conditions_;
};

// https://drafts.csswg.org/css-cascade-6/#the-cssscoperule-interface
class CSSScopeRule final : public CSSGroupingRule {
 public:
  explicit CSSScopeRule(scoped_refptr<const StyleRuleBase> rule);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  std::optional<std::u16string> Start() const;
  std::optional<std::u16string> End() const;

  // CSSRule:
  std::u16string CssText() const override;
};

// https://drafts.csswg.org/css-cascade-5/#the-csslayerblockrule-interface
class CSSLayerBlockRule final : public CSSGroupingRule {
 public:
  explicit CSSLayerBlockRule(scoped_refptr<const StyleRuleBase> rule);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The member of the interface.
  std::u16string Name() const;

  // CSSRule:
  std::u16string CssText() const override;
};

// https://drafts.csswg.org/css-transitions-2/#the-cssstartingstylerule-interface
class CSSStartingStyleRule final : public CSSGroupingRule {
 public:
  explicit CSSStartingStyleRule(scoped_refptr<const StyleRuleBase> rule);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // CSSRule:
  std::u16string CssText() const override;
};

}  // namespace mitto

#endif  // MITTO_DOM_CSS_GROUPING_RULE_H_
