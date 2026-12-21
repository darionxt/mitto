// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// (C) 2002-2003 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2002, 2006, 2007, 2012 Apple Inc. All rights reserved.
// Copyright (C) 2011 Andreas Kling (kling@webkit.org)
// Copyright (C) 2002, 2005, 2006, 2007, 2012 Apple Inc. All rights reserved.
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
//
// CSSRule and what every rule of the CSSOM shares. A rule of a style sheet
// (mitto/css/style_rule.h) never changes, so a wrapper that changes its rule
// makes another and puts that in place of the old one in what holds it, up to
// the sheet.
//
// Upstream: third_party/blink/renderer/core/css/css_rule.h
// Upstream: third_party/blink/renderer/core/css/css_rule.cc
// Upstream: third_party/blink/renderer/core/css/css_markup.cc
// Upstream: third_party/blink/renderer/core/css/style_rule.cc

#ifndef MITTO_DOM_CSS_RULE_H_
#define MITTO_DOM_CSS_RULE_H_

#include <stdint.h>

#include <string>

#include "base/functional/function_ref.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/style_rule.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class CSSStyleDeclaration;
class CSSStyleSheet;
class StyleRuleCSSStyleDeclaration;

// https://drafts.csswg.org/cssom/#the-cssrule-interface
class CSSRule : public bindings::ScriptWrappable {
 public:
  // A wrapper for `rule`, which is not an @import rule, of the interface of its
  // type. One of the two is what holds the rule, and the other null.
  static CSSRule* Create(scoped_refptr<const StyleRuleBase> rule,
                         CSSStyleSheet* parent_style_sheet,
                         CSSRule* parent_rule);

  ~CSSRule() override;

  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  uint16_t Type() const;
  virtual std::u16string CssText() const = 0;
  // https://drafts.csswg.org/cssom/#dom-cssrule-csstext
  void SetCssText(const std::u16string& text) {}
  CSSRule* ParentRule() const { return parent_rule_.Get(); }
  CSSStyleSheet* ParentStyleSheet() const;
  // The `style` of the interfaces whose rules have declarations, the same
  // object on each read.
  CSSStyleDeclaration* Style();

  const StyleRuleBase& Rule() const { return *rule_; }
  // Puts the rule in no other rule and no sheet, as one that was deleted is.
  void ClearParent();
  // Wraps `rule`, of the same type, which took the place of the old one by what
  // changed around it.
  virtual void Reattach(scoped_refptr<const StyleRuleBase> rule);

  // Lets `change` change the declarations in the rule, and tells the sheet.
  void ChangeDeclarations(
      base::FunctionRef<MutableCssPropertyValueSet::SetResult(
          MutableCssPropertyValueSet&)> change);
  // What text for the rule parses in: the sheet's context, or for a rule in no
  // sheet one without a URL, in standard mode.
  scoped_refptr<const CssParserContext> ParserContext() const;

 protected:
  explicit CSSRule(scoped_refptr<const StyleRuleBase> rule);

  void SetParentStyleSheet(CSSStyleSheet& sheet) {
    parent_style_sheet_ = &sheet;
  }

  // Wraps `rule`, of the same type, and puts it in place of the old one in what
  // holds that.
  void ReplaceRule(scoped_refptr<const StyleRuleBase> rule);
  // Puts `new_rule` in place of `old_rule`, which is one of this rule's.
  virtual void ReplaceChildRule(const StyleRuleBase& old_rule,
                                scoped_refptr<const StyleRuleBase> new_rule);

 private:
  virtual StyleRuleCSSStyleDeclaration* CreateStyle();

  scoped_refptr<const StyleRuleBase> rule_;
  // Set for a rule in another, and the sheet for one at the top of a sheet.
  cppgc::Member<CSSRule> parent_rule_;
  cppgc::Member<CSSStyleSheet> parent_style_sheet_;
  cppgc::Member<StyleRuleCSSStyleDeclaration> style_;
};

// Appends " name: value;" to `text`, which is the cssText of a rule of
// descriptors, if it has the descriptor `id`.
void AppendCssDescriptorText(const CssPropertyValueSet& descriptors,
                             CssPropertyId id,
                             std::u16string& text);

// The text of the value of a descriptor, or "" for none.
std::u16string CssDescriptorValueText(const CssPropertyValueSet& descriptors,
                                      CssPropertyId id);

// The text of the declarations in a rule's block, such as "color: red;", or ""
// for none.
std::u16string CssDeclarationsText(const CssPropertyValueSet& declarations);

// The name of a cascade layer, with a dot between its parts, or "" for an
// anonymous layer.
std::u16string CssLayerNameText(const CssLayerName& name);

}  // namespace mitto

#endif  // MITTO_DOM_CSS_RULE_H_
