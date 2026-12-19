// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2006, 2007, 2008, 2009, 2010, 2012 Apple Inc. All rights
// reserved.
// Copyright (C) 2004, 2006, 2007, 2012 Apple Inc. All rights reserved.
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
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/style_sheet_rules.h"

#include <utility>

#include "mitto/css/css_parser_impl.h"
#include "mitto/css/css_token_stream.h"

namespace mitto {

namespace {

// StyleSheetContents::ParserAppendRule(). The parser lets no rule but an @layer
// statement come before an @import.
void Append(StyleSheetRules& rules, scoped_refptr<const StyleRuleBase> rule) {
  if (const auto* statement = DynamicTo<StyleRuleLayerStatement>(rule);
      statement && rules.import_rules.empty() &&
      rules.namespace_rules.empty() && rules.child_rules.empty()) {
    rules.pre_import_layer_statements.push_back(
        base::WrapRefCounted(statement));
  } else if (const auto* import = DynamicTo<StyleRuleImport>(rule)) {
    rules.import_rules.push_back(base::WrapRefCounted(import));
  } else if (const auto* name_space = DynamicTo<StyleRuleNamespace>(rule)) {
    rules.namespaces.Add(name_space->Prefix(), name_space->Uri());
    rules.namespace_rules.push_back(base::WrapRefCounted(name_space));
  } else {
    rules.child_rules.push_back(std::move(rule));
  }
}

std::unique_ptr<StyleSheetRules> Parse(
    std::u16string_view text,
    scoped_refptr<const CssParserContext> context,
    CssNamespaces namespaces,
    bool takes_imports) {
  auto rules = std::make_unique<StyleSheetRules>();
  rules->namespaces = std::move(namespaces);
  CssParserImpl parser(std::move(context), &rules->namespaces);
  CssTokenStream stream(text);
  rules->starts_with_rule = parser.ConsumeRuleList(
      stream, CssParserImpl::kTopLevelRules, CssParserImpl::Nesting(),
      [&](scoped_refptr<const StyleRuleBase> rule) {
        if (!takes_imports && DynamicTo<StyleRuleImport>(rule)) {
          rules->had_refused_import = true;
          return;
        }
        Append(*rules, std::move(rule));
      });
  return rules;
}

}  // namespace

StyleSheetRules::StyleSheetRules() = default;
StyleSheetRules::~StyleSheetRules() = default;

std::unique_ptr<StyleSheetRules> ParseStyleSheet(
    std::u16string_view text,
    scoped_refptr<const CssParserContext> context) {
  return Parse(text, std::move(context), CssNamespaces(),
               /*takes_imports=*/true);
}

std::unique_ptr<StyleSheetRules> ParseConstructedStyleSheet(
    std::u16string_view text,
    scoped_refptr<const CssParserContext> context,
    CssNamespaces namespaces) {
  return Parse(text, std::move(context), std::move(namespaces),
               /*takes_imports=*/false);
}

}  // namespace mitto
