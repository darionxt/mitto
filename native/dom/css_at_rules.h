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
//
// The rules that hold no other: those of @namespace, of @layer without a
// block, of @font-face and of @property.
//
// Upstream: third_party/blink/renderer/core/css/css_namespace_rule.cc
// Upstream: third_party/blink/renderer/core/css/css_layer_statement_rule.cc
// Upstream: third_party/blink/renderer/core/css/css_font_face_rule.cc
// Upstream: third_party/blink/renderer/core/css/css_property_rule.cc

#ifndef MITTO_DOM_CSS_AT_RULES_H_
#define MITTO_DOM_CSS_AT_RULES_H_

#include <optional>
#include <string>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/style_rule.h"
#include "mitto/dom/css_rule.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

// https://drafts.csswg.org/cssom/#the-cssnamespacerule-interface
class CSSNamespaceRule final : public CSSRule {
 public:
  explicit CSSNamespaceRule(scoped_refptr<const StyleRuleBase> rule);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface. The default namespace's prefix is "".
  std::u16string NamespaceURI() const;
  std::u16string Prefix() const;

  // CSSRule:
  std::u16string CssText() const override;
};

// https://drafts.csswg.org/css-cascade-5/#the-csslayerstatementrule-interface
class CSSLayerStatementRule final : public CSSRule {
 public:
  explicit CSSLayerStatementRule(scoped_refptr<const StyleRuleBase> rule);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The member of the interface, a new array on each read, as Blink's is.
  v8::Local<v8::Value> NameList() const;

  // CSSRule:
  std::u16string CssText() const override;
};

// https://drafts.csswg.org/css-fonts/#cssfontfacerule
class CSSFontFaceRule final : public CSSRule {
 public:
  explicit CSSFontFaceRule(scoped_refptr<const StyleRuleBase> rule);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // CSSRule:
  std::u16string CssText() const override;
};

// https://drafts.css-houdini.org/css-properties-values-api-1/#the-css-property-rule-interface
class CSSPropertyRule final : public CSSRule {
 public:
  explicit CSSPropertyRule(scoped_refptr<const StyleRuleBase> rule);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  std::u16string Name() const;
  std::u16string Syntax() const;
  bool Inherits() const;
  std::optional<std::u16string> InitialValue() const;

  // CSSRule:
  std::u16string CssText() const override;
};

}  // namespace mitto

#endif  // MITTO_DOM_CSS_AT_RULES_H_
