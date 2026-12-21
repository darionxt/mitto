// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The parts of a style sheet that a page gives the CSSOM as text: a rule to
// insert, and the preludes that it sets. Each function takes the whole text,
// and returns null, nullopt or an empty list for one that is something else.
//
// `context` is that of the sheet that the rule is in or goes to, and
// `namespaces` what the sheet's @namespace rules declare, or null for a rule in
// no sheet.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_parser.cc

#ifndef MITTO_CSS_CSSOM_PARSER_H_
#define MITTO_CSS_CSSOM_PARSER_H_

#include <optional>
#include <string_view>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_namespaces.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_impl.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_selector.h"
#include "mitto/css/css_value.h"
#include "mitto/css/style_rule.h"

namespace mitto {

// What a rule stands in, as the rules around it say.
using CssNestingContext = CssParserImpl::Nesting;

// CSSParser::ParseRule(): any rule but @charset, and in a style rule also those
// that only nest. Where rules nest, what is no rule is tried as declarations:
// https://drafts.csswg.org/cssom/#insert-a-css-rule
scoped_refptr<const StyleRuleBase> ParseCssRule(
    std::u16string_view text,
    scoped_refptr<const CssParserContext> context,
    const CssNamespaces* namespaces,
    const CssNestingContext& nesting);

// One of the margins in @page, such as @top-left.
scoped_refptr<const StyleRuleBase> ParseCssPageMarginRule(
    std::u16string_view text,
    scoped_refptr<const CssParserContext> context);

scoped_refptr<const StyleRuleKeyframe> ParseCssKeyframeRule(
    std::u16string_view text,
    scoped_refptr<const CssParserContext> context);

// The selectors of a style rule.
scoped_refptr<const CssSelectorList> ParseCssRuleSelectors(
    std::u16string_view text,
    const CssParserContext& context,
    const CssNamespaces* namespaces,
    const CssNestingContext& nesting);

std::vector<CssKeyframeOffset> ParseCssKeyframeKeyList(
    std::u16string_view text,
    scoped_refptr<const CssParserContext> context);

std::optional<CssPageSelector> ParseCssPageSelector(std::u16string_view text);

// The name of an @counter-style rule, which no white space may come before.
std::optional<std::u16string> ParseCssCounterStyleName(
    std::u16string_view text,
    const CssParserContext& context);

// The value of the descriptor `id` of an @counter-style rule.
scoped_refptr<const CssValue> ParseCssCounterStyleDescriptor(
    CssPropertyId id,
    std::u16string_view text,
    const CssParserContext& context);

// Puts the declarations of `text` in the place of those in `declarations`,
// whose mode takes the place of the context's.
void ParseCssDeclarationList(MutableCssPropertyValueSet& declarations,
                             std::u16string_view text,
                             const CssParserContext& context);

}  // namespace mitto

#endif  // MITTO_CSS_CSSOM_PARSER_H_
