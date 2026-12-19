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
//
// What a style sheet's text holds, as the parser gives it: the rules, in the
// groups whose order the parser keeps, and the namespaces they declare.
//
// Upstream: third_party/blink/renderer/core/css/style_sheet_contents.h
// Upstream: third_party/blink/renderer/core/css/style_sheet_contents.cc
// Upstream: third_party/blink/renderer/core/css/parser/css_parser.cc
// Upstream: third_party/blink/renderer/core/css/parser/css_parser_impl.cc

#ifndef MITTO_CSS_STYLE_SHEET_RULES_H_
#define MITTO_CSS_STYLE_SHEET_RULES_H_

#include <memory>
#include <string_view>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_namespaces.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/style_rule.h"

namespace mitto {

struct StyleSheetRules {
  StyleSheetRules();
  StyleSheetRules(const StyleSheetRules&) = delete;
  StyleSheetRules& operator=(const StyleSheetRules&) = delete;
  ~StyleSheetRules();

  // The @layer statements before everything else.
  std::vector<scoped_refptr<const StyleRuleLayerStatement>>
      pre_import_layer_statements;
  std::vector<scoped_refptr<const StyleRuleImport>> import_rules;
  std::vector<scoped_refptr<const StyleRuleNamespace>> namespace_rules;
  // The others.
  StyleRuleList child_rules;

  // What `namespace_rules` declare, and what those that have gone declared.
  CssNamespaces namespaces;

  // Whether the text started with a rule that parsed, after white space,
  // comments, `<!--` and `-->`: StyleSheetContents'
  // HasSyntacticallyValidCSSHeader().
  bool starts_with_rule = false;
  // Whether the text had an @import that its sheet cannot have:
  // ParseSheetResult::kHasUnallowedImportRule.
  bool had_refused_import = false;
};

// Parses the text of a style sheet:
// https://drafts.csswg.org/css-syntax/#parse-stylesheet
std::unique_ptr<StyleSheetRules> ParseStyleSheet(
    std::u16string_view text,
    scoped_refptr<const CssParserContext> context);
// As ParseStyleSheet() for a constructed sheet, which cannot have @import
// rules. `namespaces`, what the rules that the text replaces have declared,
// stay declared in it, as they do in Blink.
std::unique_ptr<StyleSheetRules> ParseConstructedStyleSheet(
    std::u16string_view text,
    scoped_refptr<const CssParserContext> context,
    CssNamespaces namespaces = CssNamespaces());

}  // namespace mitto

#endif  // MITTO_CSS_STYLE_SHEET_RULES_H_
