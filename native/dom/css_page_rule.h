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
// CSSPageRule and the CSSMarginRules in it.
//
// Upstream: third_party/blink/renderer/core/css/css_page_rule.h
// Upstream: third_party/blink/renderer/core/css/css_page_rule.cc
// Upstream: third_party/blink/renderer/core/css/css_margin_rule.h
// Upstream: third_party/blink/renderer/core/css/css_margin_rule.cc

#ifndef MITTO_DOM_CSS_PAGE_RULE_H_
#define MITTO_DOM_CSS_PAGE_RULE_H_

#include <string>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/style_rule.h"
#include "mitto/dom/css_grouping_rule.h"
#include "mitto/dom/css_rule.h"

namespace mitto {

// https://drafts.csswg.org/cssom/#the-csspagerule-interface
// What it holds are the rules of its margins.
class CSSPageRule final : public CSSGroupingRule {
 public:
  explicit CSSPageRule(scoped_refptr<const StyleRuleBase> rule);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface. A text that is no page selector changes
  // nothing.
  std::u16string SelectorText() const;
  void SetSelectorText(const std::u16string& text);

  // CSSRule:
  std::u16string CssText() const override;
};

// https://drafts.csswg.org/cssom/#the-cssmarginrule-interface
class CSSMarginRule final : public CSSRule {
 public:
  explicit CSSMarginRule(scoped_refptr<const StyleRuleBase> rule);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The member of the interface, such as "top-left".
  std::u16string Name() const;

  // CSSRule:
  std::u16string CssText() const override;
};

}  // namespace mitto

#endif  // MITTO_DOM_CSS_PAGE_RULE_H_
