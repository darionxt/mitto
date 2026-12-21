// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// (C) 2002-2003 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2002, 2006, 2008, 2012 Apple Inc. All rights reserved.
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
//
// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// CSSStyleRule, and CSSNestedDeclarations, the declarations between and after
// the rules in one.
//
// Upstream: third_party/blink/renderer/core/css/css_style_rule.h
// Upstream: third_party/blink/renderer/core/css/css_style_rule.cc
// Upstream: third_party/blink/renderer/core/css/css_nested_declarations_rule.h
// Upstream: third_party/blink/renderer/core/css/css_nested_declarations_rule.cc

#ifndef MITTO_DOM_CSS_STYLE_RULE_H_
#define MITTO_DOM_CSS_STYLE_RULE_H_

#include <string>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/style_rule.h"
#include "mitto/dom/css_grouping_rule.h"
#include "mitto/dom/css_rule.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class StylePropertyMap;

// https://drafts.csswg.org/cssom/#the-cssstylerule-interface
class CSSStyleRule final : public CSSParentRule {
 public:
  explicit CSSStyleRule(scoped_refptr<const StyleRuleBase> rule);

  ~CSSStyleRule() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface, beside CSSParentRule's. A text that is no
  // selector list changes nothing.
  std::u16string SelectorText() const;
  void SetSelectorText(const std::u16string& text);
  // The same object on each read.
  StylePropertyMap* StyleMap() { return style_map_.Get(); }

  // CSSRule:
  std::u16string CssText() const override;

 private:
  const cppgc::Member<StylePropertyMap> style_map_;
};

// https://drafts.csswg.org/css-nesting/#the-cssnestrule
class CSSNestedDeclarations final : public CSSRule {
 public:
  explicit CSSNestedDeclarations(scoped_refptr<const StyleRuleBase> rule);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // CSSRule: the declarations alone, in no braces.
  std::u16string CssText() const override;
};

}  // namespace mitto

#endif  // MITTO_DOM_CSS_STYLE_RULE_H_
