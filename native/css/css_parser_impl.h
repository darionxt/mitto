// Copyright 2014 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The parser of what style sheets and style attributes are made of, as Blink's
// CSSParserImpl: rules, and the declarations of a block. css_parser.h and
// style_sheet_rules.h have the functions that others call.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_parser_impl.h
// Upstream: third_party/blink/renderer/core/css/parser/css_parser_impl.cc
// Upstream: third_party/blink/renderer/core/css/property_registration.cc
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.cc
// Upstream: third_party/blink/renderer/core/css/style_scope.cc

#ifndef MITTO_CSS_CSS_PARSER_IMPL_H_
#define MITTO_CSS_CSS_PARSER_IMPL_H_

#include <stddef.h>

#include <optional>
#include <string_view>
#include <vector>

#include "base/functional/function_ref.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/allowed_rules.h"
#include "mitto/css/css_at_rule_id.h"
#include "mitto/css/css_namespaces.h"
#include "mitto/css/css_nesting_type.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_parser.h"
#include "mitto/css/css_property_value.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_selector.h"
#include "mitto/css/css_selector_parser.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/style_rule.h"

namespace mitto {

class CssParserImpl {
 public:
  // The rules of a group rule such as @media that is nested in no style rule.
  static constexpr AllowedRules kRegularRules =
      AllowedRules(CssQualifiedRuleType::kStyle) |
      AllowedRules{
          CssAtRuleId::kViewTransition,
          CssAtRuleId::kFontFace,
          CssAtRuleId::kFontPaletteValues,
          CssAtRuleId::kKeyframes,
          CssAtRuleId::kLayer,
          CssAtRuleId::kMedia,
          CssAtRuleId::kPage,
          CssAtRuleId::kPositionTry,
          CssAtRuleId::kProperty,
          CssAtRuleId::kLocation,
          CssAtRuleId::kNavigation,
          CssAtRuleId::kContainer,
          CssAtRuleId::kCounterStyle,
          CssAtRuleId::kScope,
          CssAtRuleId::kStartingStyle,
          CssAtRuleId::kSupports,
          CssAtRuleId::kWebkitKeyframes,
          CssAtRuleId::kFontFeatureValues,
          CssAtRuleId::kFunction,
          CssAtRuleId::kMixin,
          CssAtRuleId::kCustomMedia,
      };
  static constexpr AllowedRules kTopLevelRules =
      kRegularRules | AllowedRules{CssAtRuleId::kCharset, CssAtRuleId::kImport,
                                   CssAtRuleId::kNamespace};
  static constexpr AllowedRules kKeyframeRules =
      AllowedRules(CssQualifiedRuleType::kKeyframe);
  static constexpr AllowedRules kPageMarginRules = {
      CssAtRuleId::kTopLeftCorner,  CssAtRuleId::kTopLeft,
      CssAtRuleId::kTopCenter,      CssAtRuleId::kTopRight,
      CssAtRuleId::kTopRightCorner, CssAtRuleId::kBottomLeftCorner,
      CssAtRuleId::kBottomLeft,     CssAtRuleId::kBottomCenter,
      CssAtRuleId::kBottomRight,    CssAtRuleId::kBottomRightCorner,
      CssAtRuleId::kLeftTop,        CssAtRuleId::kLeftMiddle,
      CssAtRuleId::kLeftBottom,     CssAtRuleId::kRightTop,
      CssAtRuleId::kRightMiddle,    CssAtRuleId::kRightBottom,
  };
  static constexpr AllowedRules kFontFeatureRules = {
      CssAtRuleId::kAnnotation, CssAtRuleId::kCharacterVariant,
      CssAtRuleId::kOrnaments,  CssAtRuleId::kStylistic,
      CssAtRuleId::kStyleset,   CssAtRuleId::kSwash,
  };
  // Those in @function:
  // https://drafts.csswg.org/css-conditional-3/#conditional-group-rule
  static constexpr AllowedRules kConditionalRules = {
      CssAtRuleId::kMedia,
      CssAtRuleId::kSupports,
      CssAtRuleId::kContainer,
      CssAtRuleId::kNavigation,
  };
  // Those that nest in a style rule:
  // https://drafts.csswg.org/css-nesting/#nested-group-rules
  static constexpr AllowedRules kNestedGroupRules =
      kConditionalRules |
      AllowedRules{
          CssAtRuleId::kLayer,         CssAtRuleId::kScope,
          CssAtRuleId::kStartingStyle, CssAtRuleId::kViewTransition,
          CssAtRuleId::kApplyMixin,
      };

  // What a rule stands in: the kind of rule, and the selectors of the closest
  // style rule around it, if any is closer than an @scope.
  struct Nesting {
    CssNestingType type = CssNestingType::kNone;
    scoped_refptr<const CssSelectorList> parent;
  };

  // `namespaces`, which the selectors resolve their prefixes with, must outlive
  // the parser, and may grow while it parses.
  explicit CssParserImpl(scoped_refptr<const CssParserContext> context,
                         const CssNamespaces* namespaces = nullptr);
  CssParserImpl(const CssParserImpl&) = delete;
  CssParserImpl& operator=(const CssParserImpl&) = delete;
  ~CssParserImpl();

  const CssParserContext& context() const { return *context_; }
  const CssSelectorParserContext& SelectorContext();

  // Consumes rules up to the stream's end, and calls `callback` with each:
  // https://drafts.csswg.org/css-syntax/#consume-stylesheet-contents
  // With kTopLevelRules, `<!--` and `-->` are skipped. Returns whether the
  // first one is a rule that Chrome keeps.
  bool ConsumeRuleList(
      CssTokenStream& stream,
      AllowedRules allowed_rules,
      const Nesting& nesting,
      base::FunctionRef<void(scoped_refptr<const StyleRuleBase>)> callback);
  // Consumes the declarations of a block that holds no rules, up to the
  // stream's end. Rules in it are dropped.
  void ConsumeDeclarationList(CssTokenStream& stream,
                              CssDeclarationHolder holder);
  // Consumes the value of `unresolved_property`, which is no custom property.
  void ConsumeDeclarationValue(CssTokenStream& stream,
                               CssPropertyId unresolved_property,
                               bool is_in_declaration_list,
                               CssDeclarationHolder holder);
  // Consumes the value of the custom property `variable_name`, and returns
  // whether it is one.
  bool ConsumeVariableValue(CssTokenStream& stream,
                            std::u16string_view variable_name,
                            bool allow_important_annotation,
                            bool is_animation_tainted);
  // Consumes a declaration whose name is next, and returns whether Chrome has
  // the property and it takes the value. Keeps nothing of it.
  bool ConsumeSupportsDeclaration(CssTokenStream& stream);
  // Consumes a declaration, up to the end, of a property whose values mitto
  // does not parse yet, and returns whether it is one. Any value counts as one
  // that Chrome takes, so that the sheet of an @import rule with it is still
  // fetched.
  bool ConsumeDeclarationOfUnparsedProperty(CssTokenStream& stream) const;

  // What the CSSOM parses: all that `stream` holds as one rule of those that
  // `allowed_rules` names, or as a part of one. Each returns null, nullopt or
  // an empty list if that is not what it holds.
  //
  // `nesting` is what the rule is to stand in.
  scoped_refptr<const StyleRuleBase> ConsumeOnlyRule(CssTokenStream& stream,
                                                     AllowedRules allowed_rules,
                                                     const Nesting& nesting);
  // Declarations without a rule around them, as the rule that they make in
  // another: https://drafts.csswg.org/cssom/#insert-a-css-rule
  scoped_refptr<const StyleRuleBase> ConsumeOnlyNestedDeclarations(
      CssTokenStream& stream,
      const Nesting& nesting);
  std::vector<CssKeyframeOffset> ConsumeOnlyKeyframeKeyList(
      CssTokenStream& stream);
  static std::optional<CssPageSelector> ConsumeOnlyPageSelector(
      CssTokenStream& stream);

  // What the functions above parsed, in order.
  std::vector<CssPropertyValue>& ParsedProperties() {
    return parsed_properties_;
  }
  // What they parsed as a set in the context's mode, with the important
  // declarations last and only the last of each property's.
  scoped_refptr<const CssPropertyValueSet> TakePropertyValueSet() {
    return TakePropertyValueSet(context_->mode());
  }
  // The same as a list, for a set that script changes. TakePropertyValueSet()
  // leaves the order of two declarations as it is, and this does not.
  std::vector<CssPropertyValue> TakeFilteredProperties();

 private:
  // Consumes the declarations and rules of a block, up to the stream's end:
  // https://drafts.csswg.org/css-syntax/#consume-block-contents
  //
  // The declarations before the first rule are left in ParsedProperties(), or,
  // with `wraps_leading_declarations`, become a rule themselves, as those after
  // a rule do. `nesting` is what the block's rules stand in. Without
  // `child_rules`, they are dropped.
  void ConsumeBlockContents(CssTokenStream& stream,
                            CssDeclarationHolder holder,
                            const Nesting& nesting,
                            bool wraps_leading_declarations,
                            StyleRuleList* child_rules);
  // Consumes the block of a group rule such as @media, where in a style rule
  // and in @function declarations may stand too.
  StyleRuleList ConsumeGroupRuleContents(CssTokenStream& stream,
                                         const Nesting& nesting);
  // Makes a rule of the parsed declarations from `start` on, if there are any.
  void EmitNestedDeclarations(size_t start,
                              const Nesting& nesting,
                              StyleRuleList& child_rules);

  // Each of the functions below consumes the whole rule, and returns null if it
  // is an error. Those for at-rules start after the at-keyword, and those that
  // take no `nesting` are for rules that do not nest.
  scoped_refptr<const StyleRuleBase> ConsumeAtRule(CssTokenStream& stream,
                                                   CssAtRuleId id,
                                                   AllowedRules allowed_rules,
                                                   const Nesting& nesting);
  scoped_refptr<const StyleRuleBase> ConsumeQualifiedRule(
      CssTokenStream& stream,
      AllowedRules allowed_rules,
      const Nesting& nesting);
  // Consumes a rule in a block, an at-rule if `id` is one. Keeps the parsed
  // declarations that are the block's.
  scoped_refptr<const StyleRuleBase> ConsumeNestedRule(
      CssTokenStream& stream,
      std::optional<CssAtRuleId> id,
      CssDeclarationHolder holder,
      const Nesting& nesting,
      bool& invalid_rule_error);
  // `nested` says whether a semicolon ends a prelude that is no selector, and
  // then the stream is left there. `invalid_rule_error` is set for a rule whose
  // block was consumed and whose prelude is no selector list:
  // https://drafts.csswg.org/css-syntax/#invalid-rule-error
  scoped_refptr<const StyleRuleBase> ConsumeStyleRule(CssTokenStream& stream,
                                                      const Nesting& nesting,
                                                      bool nested,
                                                      bool& invalid_rule_error);
  scoped_refptr<const StyleRuleBase> ConsumeKeyframeRule(
      CssTokenStream& stream);

  scoped_refptr<const StyleRuleBase> ConsumeImportRule(CssTokenStream& stream);
  scoped_refptr<const StyleRuleBase> ConsumeNamespaceRule(
      CssTokenStream& stream);
  scoped_refptr<const StyleRuleBase> ConsumeMediaRule(CssTokenStream& stream,
                                                      const Nesting& nesting);
  scoped_refptr<const StyleRuleBase> ConsumeSupportsRule(
      CssTokenStream& stream,
      const Nesting& nesting);
  scoped_refptr<const StyleRuleBase> ConsumeStartingStyleRule(
      CssTokenStream& stream,
      const Nesting& nesting);
  scoped_refptr<const StyleRuleBase> ConsumeLayerRule(CssTokenStream& stream,
                                                      const Nesting& nesting);
  scoped_refptr<const StyleRuleBase> ConsumeFontFaceRule(
      CssTokenStream& stream);
  scoped_refptr<const StyleRuleBase> ConsumeKeyframesRule(
      CssTokenStream& stream,
      bool is_vendor_prefixed);
  scoped_refptr<const StyleRuleBase> ConsumePageRule(CssTokenStream& stream);
  scoped_refptr<const StyleRuleBase> ConsumePageMarginRule(
      CssTokenStream& stream,
      CssAtRuleId id);
  scoped_refptr<const StyleRuleBase> ConsumePropertyRule(
      CssTokenStream& stream);
  scoped_refptr<const StyleRuleBase> ConsumeContainerRule(
      CssTokenStream& stream,
      const Nesting& nesting);
  scoped_refptr<const StyleRuleBase> ConsumeScopeRule(CssTokenStream& stream,
                                                      const Nesting& nesting);
  scoped_refptr<const StyleRuleBase> ConsumeFunctionRule(
      CssTokenStream& stream);
  scoped_refptr<const StyleRuleBase> ConsumeCounterStyleRule(
      CssTokenStream& stream);
  scoped_refptr<const StyleRuleBase> ConsumeFontFeatureValuesRule(
      CssTokenStream& stream);
  // Consumes nothing if what follows is no block.
  scoped_refptr<const StyleRuleBase> ConsumeFontFeatureRule(
      CssTokenStream& stream,
      CssFontFeatureType type);
  scoped_refptr<const StyleRuleBase> ConsumeFontPaletteValuesRule(
      CssTokenStream& stream);
  scoped_refptr<const StyleRuleBase> ConsumePositionTryRule(
      CssTokenStream& stream);
  scoped_refptr<const StyleRuleBase> ConsumeViewTransitionRule(
      CssTokenStream& stream);

  // Consumes a selector list in parentheses, with the whitespace after it, or
  // returns null and consumes nothing.
  scoped_refptr<const CssSelectorList> ConsumeScopeBoundary(
      CssTokenStream& stream,
      const Nesting& nesting);

  scoped_refptr<const CssPropertyValueSet> TakePropertyValueSet(
      CssParserMode mode);

  // Consumes a declaration and returns whether it set anything. It leaves the
  // stream
  //
  // - at the token where a colon should be, if there is none;
  // - after the colon, if no property has the name;
  // - and else at its end, whether or not the value was valid.
  //
  // A caller that goes back to parse a nested rule does not need more.
  bool ConsumeDeclaration(CssTokenStream& stream, CssDeclarationHolder holder);

  const scoped_refptr<const CssParserContext> context_;
  const raw_ptr<const CssNamespaces> namespaces_;
  // Made once a selector needs it.
  std::optional<CssSelectorParserContext> selector_context_;
  std::vector<CssPropertyValue> parsed_properties_;
  // Whether the block that is parsed is in one of a style rule, at any depth.
  bool in_nested_style_rule_ = false;
};

// What holds the declarations of a set with this mode.
CssDeclarationHolder CssDeclarationHolderForMode(CssParserMode mode);

}  // namespace mitto

#endif  // MITTO_CSS_CSS_PARSER_IMPL_H_
