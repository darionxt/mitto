// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/cssom_parser.h"

#include <utility>

#include "mitto/css/allowed_rules.h"
#include "mitto/css/css_at_rule_id.h"
#include "mitto/css/css_counter_style_descriptor_parser.h"
#include "mitto/css/css_nesting_type.h"
#include "mitto/css/css_selector_parser.h"
#include "mitto/css/css_token_stream.h"

namespace mitto {

scoped_refptr<const StyleRuleBase> ParseCssRule(
    std::u16string_view text,
    scoped_refptr<const CssParserContext> context,
    const CssNamespaces* namespaces,
    const CssNestingContext& nesting) {
  AllowedRules allowed_rules = CssParserImpl::kTopLevelRules;
  allowed_rules.Remove(CssAtRuleId::kCharset);
  if (nesting.parent) {
    allowed_rules = allowed_rules | CssParserImpl::kNestedGroupRules;
  }
  CssTokenStream stream(text);
  scoped_refptr<const StyleRuleBase> rule =
      CssParserImpl(context, namespaces)
          .ConsumeOnlyRule(stream, allowed_rules, nesting);
  if (rule || nesting.type == CssNestingType::kNone) {
    return rule;
  }
  CssTokenStream declarations(text);
  return CssParserImpl(std::move(context))
      .ConsumeOnlyNestedDeclarations(declarations, nesting);
}

scoped_refptr<const StyleRuleBase> ParseCssPageMarginRule(
    std::u16string_view text,
    scoped_refptr<const CssParserContext> context) {
  CssTokenStream stream(text);
  return CssParserImpl(std::move(context))
      .ConsumeOnlyRule(stream, CssParserImpl::kPageMarginRules,
                       CssNestingContext());
}

scoped_refptr<const StyleRuleKeyframe> ParseCssKeyframeRule(
    std::u16string_view text,
    scoped_refptr<const CssParserContext> context) {
  CssTokenStream stream(text);
  const scoped_refptr<const StyleRuleBase> rule =
      CssParserImpl(std::move(context))
          .ConsumeOnlyRule(stream, CssParserImpl::kKeyframeRules,
                           CssNestingContext());
  return base::WrapRefCounted(DynamicTo<StyleRuleKeyframe>(rule));
}

scoped_refptr<const CssSelectorList> ParseCssRuleSelectors(
    std::u16string_view text,
    const CssParserContext& context,
    const CssNamespaces* namespaces,
    const CssNestingContext& nesting) {
  CssSelectorParserContext selector_context =
      CssSelectorParserContext::From(context);
  selector_context.namespaces = namespaces;
  return ParseCssSelectorList(text, selector_context, nesting.type,
                              nesting.parent);
}

std::vector<CssKeyframeOffset> ParseCssKeyframeKeyList(
    std::u16string_view text,
    scoped_refptr<const CssParserContext> context) {
  CssTokenStream stream(text);
  return CssParserImpl(std::move(context)).ConsumeOnlyKeyframeKeyList(stream);
}

std::optional<CssPageSelector> ParseCssPageSelector(std::u16string_view text) {
  CssTokenStream stream(text);
  return CssParserImpl::ConsumeOnlyPageSelector(stream);
}

std::optional<std::u16string> ParseCssCounterStyleName(
    std::u16string_view text,
    const CssParserContext& context) {
  CssTokenStream stream(text);
  return CssParserImpl::ConsumeOnlyCounterStyleName(stream, context);
}

scoped_refptr<const CssValue> ParseCssCounterStyleDescriptor(
    CssPropertyId id,
    std::u16string_view text,
    const CssParserContext& context) {
  CssTokenStream stream(text);
  return ParseCounterStyleDescriptor(id, stream, context);
}

void ParseCssDeclarationList(MutableCssPropertyValueSet& declarations,
                             std::u16string_view text,
                             const CssParserContext& context) {
  CssParserImpl parser(context.WithMode(declarations.mode()));
  CssTokenStream stream(text);
  parser.ConsumeDeclarationList(
      stream, CssDeclarationHolderForMode(declarations.mode()));
  // Only now, as the first animation of a document has its styles made while
  // the text is parsed (CssAnimationUse).
  declarations.Clear();
  declarations.AddParsedProperties(parser.TakeFilteredProperties());
}

}  // namespace mitto
