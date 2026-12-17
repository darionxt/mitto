// Copyright 2015 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// (C) 2002-2003 Dirk Mueller (mueller@kde.org)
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

#include "mitto/dom/css_at_rules.h"

#include <utility>
#include <vector>

#include "base/strings/strcat.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/v8_css_font_face_rule.h"
#include "mitto/bindings/v8_css_layer_statement_rule.h"
#include "mitto/bindings/v8_css_namespace_rule.h"
#include "mitto/bindings/v8_css_property_rule.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_serialization.h"
#include "mitto/css/css_string_value.h"
#include "mitto/css/css_value.h"
#include "mitto/dom/script_values.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

std::vector<std::u16string> LayerNames(const CSSRule& rule) {
  std::vector<std::u16string> names;
  for (const CssLayerName& name :
       To<StyleRuleLayerStatement>(rule.Rule()).Names()) {
    names.push_back(CssLayerNameText(name));
  }
  return names;
}

// The value of a descriptor of @property, or null if the rule has none.
const CssValue* Descriptor(const CSSRule& rule, CssPropertyId id) {
  return To<StyleRuleProperty>(rule.Rule())
      .Descriptors()
      .GetPropertyCssValue(CssPropertyName(id));
}

}  // namespace

CSSNamespaceRule::CSSNamespaceRule(scoped_refptr<const StyleRuleBase> rule)
    : CSSRule(std::move(rule)) {}

const bindings::WrapperTypeInfo* CSSNamespaceRule::GetWrapperTypeInfo() const {
  return &bindings::V8CSSNamespaceRule::kWrapperTypeInfo;
}

std::u16string CSSNamespaceRule::NamespaceURI() const {
  return To<StyleRuleNamespace>(Rule()).Uri();
}

std::u16string CSSNamespaceRule::Prefix() const {
  return To<StyleRuleNamespace>(Rule()).Prefix().value_or(u"");
}

std::u16string CSSNamespaceRule::CssText() const {
  std::u16string text = u"@namespace ";
  const std::u16string prefix = Prefix();
  if (!prefix.empty()) {
    SerializeIdentifier(prefix, text);
    text += u' ';
  }
  text += u"url(";
  SerializeString(NamespaceURI(), text);
  return text + u");";
}

CSSLayerStatementRule::CSSLayerStatementRule(
    scoped_refptr<const StyleRuleBase> rule)
    : CSSRule(std::move(rule)) {}

const bindings::WrapperTypeInfo* CSSLayerStatementRule::GetWrapperTypeInfo()
    const {
  return &bindings::V8CSSLayerStatementRule::kWrapperTypeInfo;
}

v8::Local<v8::Value> CSSLayerStatementRule::NameList() const {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  // Of the receiver's realm, as Blink converts the frozen array with the
  // receiver's ScriptState.
  const v8::Context::Scope context_scope(
      bindings::ReceiverRealmScope::CreationContext(isolate));
  return FrozenArrayOfStrings(isolate, LayerNames(*this));
}

std::u16string CSSLayerStatementRule::CssText() const {
  std::u16string names;
  for (const std::u16string& name : LayerNames(*this)) {
    base::StrAppend(&names, {names.empty() ? u"" : u", ", name});
  }
  return base::StrCat({u"@layer ", names, u";"});
}

CSSFontFaceRule::CSSFontFaceRule(scoped_refptr<const StyleRuleBase> rule)
    : CSSRule(std::move(rule)) {}

const bindings::WrapperTypeInfo* CSSFontFaceRule::GetWrapperTypeInfo() const {
  return &bindings::V8CSSFontFaceRule::kWrapperTypeInfo;
}

std::u16string CSSFontFaceRule::CssText() const {
  const std::u16string descriptors =
      CssDeclarationsText(To<StyleRuleFontFace>(Rule()).Descriptors());
  return base::StrCat(
      {u"@font-face { ", descriptors, descriptors.empty() ? u"" : u" ", u"}"});
}

CSSPropertyRule::CSSPropertyRule(scoped_refptr<const StyleRuleBase> rule)
    : CSSRule(std::move(rule)) {}

const bindings::WrapperTypeInfo* CSSPropertyRule::GetWrapperTypeInfo() const {
  return &bindings::V8CSSPropertyRule::kWrapperTypeInfo;
}

std::u16string CSSPropertyRule::Name() const {
  return To<StyleRuleProperty>(Rule()).Name();
}

std::u16string CSSPropertyRule::Syntax() const {
  const CssValue* const syntax = Descriptor(*this, CssPropertyId::kSyntax);
  return syntax ? To<CssStringValue>(*syntax).Value() : std::u16string();
}

bool CSSPropertyRule::Inherits() const {
  return To<StyleRuleProperty>(Rule()).Inherits();
}

std::optional<std::u16string> CSSPropertyRule::InitialValue() const {
  const CssValue* const value = Descriptor(*this, CssPropertyId::kInitialValue);
  return value ? std::optional(value->CssText()) : std::nullopt;
}

std::u16string CSSPropertyRule::CssText() const {
  // https://drafts.css-houdini.org/css-properties-values-api-1/#serialize-a-csspropertyrule
  std::u16string text = u"@property ";
  SerializeIdentifier(Name(), text);
  text += u" {";
  for (const CssPropertyId id :
       {CssPropertyId::kSyntax, CssPropertyId::kInherits,
        CssPropertyId::kInitialValue}) {
    const CssValue* const value = Descriptor(*this, id);
    const std::u16string value_text =
        value ? value->CssText() : std::u16string();
    if (!value_text.empty()) {
      base::StrAppend(&text, {u" ", CssPropertyName(id).ToString(), u": ",
                              value_text, u";"});
    }
  }
  return text + u" }";
}

}  // namespace mitto
