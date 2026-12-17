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

#include "mitto/dom/css_page_rule.h"

#include <optional>
#include <utility>

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/v8_css_margin_rule.h"
#include "mitto/bindings/v8_css_page_rule.h"
#include "mitto/css/css_at_rule_id.h"
#include "mitto/css/css_selector.h"
#include "mitto/css/css_serialization.h"
#include "mitto/css/cssom_parser.h"
#include "mitto/css/style_rule_changes.h"

namespace mitto {

CSSPageRule::CSSPageRule(scoped_refptr<const StyleRuleBase> rule)
    : CSSGroupingRule(std::move(rule)) {}

const bindings::WrapperTypeInfo* CSSPageRule::GetWrapperTypeInfo() const {
  return &bindings::V8CSSPageRule::kWrapperTypeInfo;
}

std::u16string CSSPageRule::SelectorText() const {
  const CssPageSelector& selector = To<StyleRulePage>(Rule()).Selector();
  std::u16string text;
  if (selector.page_type) {
    SerializeIdentifier(*selector.page_type, text);
  }
  switch (selector.pseudo_type) {
    case CssPseudoType::kFirstPage:
      text += u":first";
      break;
    case CssPseudoType::kLeftPage:
      text += u":left";
      break;
    case CssPseudoType::kRightPage:
      text += u":right";
      break;
    default:
      break;
  }
  return text;
}

void CSSPageRule::SetSelectorText(const std::u16string& text) {
  std::optional<CssPageSelector> selector = ParseCssPageSelector(text);
  if (selector) {
    ReplaceRule(WithSelector(To<StyleRulePage>(Rule()), *std::move(selector)));
  }
}

std::u16string CSSPageRule::CssText() const {
  const std::u16string selector = SelectorText();
  const std::u16string declarations =
      CssDeclarationsText(To<StyleRulePage>(Rule()).Properties());
  return base::StrCat({u"@page ", selector, selector.empty() ? u"" : u" ",
                       u"{ ", declarations, declarations.empty() ? u"" : u" ",
                       ChildRulesText(u"", u" "), u"}"});
}

CSSMarginRule::CSSMarginRule(scoped_refptr<const StyleRuleBase> rule)
    : CSSRule(std::move(rule)) {}

const bindings::WrapperTypeInfo* CSSMarginRule::GetWrapperTypeInfo() const {
  return &bindings::V8CSSMarginRule::kWrapperTypeInfo;
}

std::u16string CSSMarginRule::Name() const {
  return base::ASCIIToUTF16(
      CssAtRuleIdToString(To<StyleRulePageMargin>(Rule()).Id()));
}

std::u16string CSSMarginRule::CssText() const {
  const std::u16string declarations =
      CssDeclarationsText(To<StyleRulePageMargin>(Rule()).Properties());
  return base::StrCat({u"@", Name(), u" { ", declarations,
                       declarations.empty() ? u"" : u" ", u"}"});
}

}  // namespace mitto
