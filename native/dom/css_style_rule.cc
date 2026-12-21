// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// (C) 2002-2003 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2002, 2005, 2006, 2008, 2012 Apple Inc. All rights reserved.
// Copyright (C) 2002, 2006, 2008, 2012 Apple Inc. All rights reserved.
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

#include "mitto/dom/css_style_rule.h"

#include <utility>

#include "base/strings/strcat.h"
#include "mitto/bindings/v8_css_nested_declarations.h"
#include "mitto/bindings/v8_css_style_rule.h"
#include "mitto/css/css_namespaces.h"
#include "mitto/css/css_selector.h"
#include "mitto/css/cssom_parser.h"
#include "mitto/css/style_rule_changes.h"
#include "mitto/dom/css_style_sheet.h"
#include "mitto/dom/cssom/style_property_map.h"
#include "mitto/dom/style_sheet_contents.h"

namespace mitto {

CSSStyleRule::CSSStyleRule(scoped_refptr<const StyleRuleBase> rule)
    : CSSParentRule(std::move(rule)),
      style_map_(
          bindings::MakeGarbageCollected<DeclaredStylePropertyMap>(*this)) {}

CSSStyleRule::~CSSStyleRule() = default;

const bindings::WrapperTypeInfo* CSSStyleRule::GetWrapperTypeInfo() const {
  return &bindings::V8CSSStyleRule::kWrapperTypeInfo;
}

void CSSStyleRule::Trace(cppgc::Visitor* visitor) const {
  CSSParentRule::Trace(visitor);
  visitor->Trace(style_map_);
}

std::u16string CSSStyleRule::SelectorText() const {
  return To<StyleRule>(Rule()).Selectors()->SelectorsText();
}

void CSSStyleRule::SetSelectorText(const std::u16string& text) {
  CSSStyleSheet* const sheet = ParentStyleSheet();
  const CSSStyleSheet::RuleMutationScope scope(sheet);
  const CssNamespaces* const namespaces =
      sheet ? &sheet->Contents().Rules().namespaces : nullptr;
  scoped_refptr<const CssSelectorList> selectors = ParseCssRuleSelectors(
      text, *ParserContext(), namespaces, NestingContextIn(ParentRule()));
  if (!selectors) {
    return;
  }
  const scoped_refptr<const StyleRule> rule =
      WithSelectors(To<StyleRule>(Rule()), std::move(selectors));
  ReplaceRule(rule);
  // The rules in it are others now, whose & means the new selectors.
  Reattach(rule);
}

std::u16string CSSStyleRule::CssText() const {
  // https://drafts.csswg.org/cssom/#serialize-a-css-rule
  const std::u16string declarations =
      CssDeclarationsText(To<StyleRule>(Rule()).Properties());
  const std::u16string rules = ChildRulesText(u"\n  ", u"");
  std::u16string text = base::StrCat({SelectorText(), u" {"});
  if (rules.empty()) {
    base::StrAppend(&text,
                    {declarations.empty() ? u"" : u" ", declarations, u" }"});
    return text;
  }
  base::StrAppend(&text, {declarations.empty() ? u"" : u"\n  ", declarations,
                          rules, u"\n}"});
  return text;
}

CSSNestedDeclarations::CSSNestedDeclarations(
    scoped_refptr<const StyleRuleBase> rule)
    : CSSRule(std::move(rule)) {}

const bindings::WrapperTypeInfo* CSSNestedDeclarations::GetWrapperTypeInfo()
    const {
  return &bindings::V8CSSNestedDeclarations::kWrapperTypeInfo;
}

std::u16string CSSNestedDeclarations::CssText() const {
  return CssDeclarationsText(
      To<StyleRuleNestedDeclarations>(Rule()).InnerStyleRule().Properties());
}

}  // namespace mitto
