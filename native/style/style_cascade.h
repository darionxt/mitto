// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Chooses the value of every property of an element among its declarations:
// https://drafts.csswg.org/css-cascade-5/
//
// Upstream: third_party/blink/renderer/core/css/resolver/style_cascade.h
// Upstream: third_party/blink/renderer/core/css/resolver/style_cascade.cc

#ifndef MITTO_STYLE_STYLE_CASCADE_H_
#define MITTO_STYLE_STYLE_CASCADE_H_

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "base/memory/stack_allocated.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_pending_substitution_value.h"
#include "mitto/css/css_property_value.h"
#include "mitto/css/css_syntax_definition.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_unparsed_declaration_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_variable_data.h"
#include "mitto/css/css_wide_keyword_value.h"
#include "mitto/css/media_query.h"
#include "mitto/css/style_rule.h"
#include "mitto/style/cascade_map.h"
#include "mitto/style/cascade_priority.h"
#include "mitto/style/cascade_resolver.h"
#include "mitto/style/css_property_ref.h"
#include "mitto/style/css_token_sequence.h"
#include "mitto/style/interpolation/interpolation.h"
#include "mitto/style/match_result.h"
#include "mitto/style/style_resolver_state.h"
#include "mitto/style/style_tree_id.h"

namespace mitto {

class ActiveInterpolations;
class ComputedStyle;
class CssFlipRevertValue;
class Node;

// Applies the declarations of a MatchResult to the style of a state. The order
// matters, as lengths go by the font, and shorthands by the direction: first
// what decides which property a declaration is for, then the font, and then
// the rest. A var() applies the property that it names before the one it is in.
class StyleCascade {
  STACK_ALLOCATED();

 public:
  // Both outlive the cascade.
  StyleCascade(const MatchResult& match_result, StyleResolverState& state);
  StyleCascade(const StyleCascade&) = delete;
  StyleCascade& operator=(const StyleCascade&) = delete;
  ~StyleCascade();

  // Sets every property that has a declaration. The state's style must be as
  // it was made.
  void Apply();

  // Puts the interpolations of the element's animations on top, once Apply()
  // is through and `base_style` is made of what it gave the state, and sets
  // every property once more, since others can go by those that are animated.
  // The properties that make animations are left as they are.
  void ApplyInterpolations(const ComputedStyle& base_style,
                           const ActiveInterpolations& interpolations);
  // mitto::FindInterpolationWay() for `property` on an element that has
  // `base_style`, which that of the state is made from.
  InterpolationWay FindInterpolationWay(const CssPropertyRef& property,
                                        const KeyframeValue& start,
                                        const KeyframeValue& end,
                                        const ComputedStyle& base_style);

  // What `value` of a keyframe for `property`, out of a sheet of `tree`, comes
  // to, for InterpolationEnvironment::Resolve().
  scoped_refptr<const CssValue> ResolveKeyframeValue(
      const CssPropertyRef& property,
      const CssValue& value,
      StyleTreeId tree,
      CascadeResolver& resolver);
  // Gives the state such a value, for InterpolationEnvironment::Apply().
  void ApplyKeyframeValue(const CssPropertyRef& property,
                          const CssValue& value,
                          StyleTreeId tree,
                          bool is_attr_tainted);

  // MediaQueryEvaluator::EvalStyleFeature(): whether the custom property of a
  // container has the value that style() in @container asks for. `state` is
  // made from the container's style, `tree` is the root of its tree, and
  // `context` is of its document.
  static KleeneValue EvaluateContainerStyleFeature(
      const MediaQueryExp& feature,
      const Node* tree,
      const CssParserContext& context,
      StyleResolverState& state);

 private:
  using Value = scoped_refptr<const CssValue>;

  void ApplyCollected();
  void Collect();
  void CollectInterpolations();
  // The widths that snap to the pixels of the screen, and other lengths that
  // an element with another zoom than its parent cannot just inherit.
  void AddExplicitDefaults();

  void ApplyCascadeAffecting(CascadeResolver& resolver);
  void ApplyViewportUnitAffecting(CascadeResolver& resolver);
  void ApplyHighPriority(CascadeResolver& resolver);
  // A legacy property that sets fields of others, so that of both the one with
  // the higher declaration counts.
  void ApplyWideOverlapping(CascadeResolver& resolver);
  void ApplyOthers(CascadeResolver& resolver);

  // Applies the property's winning declaration, if it has one that is not
  // applied yet.
  void LookupAndApply(const CssPropertyRef& property,
                      CascadeResolver& resolver);
  void ApplyInterpolationsOf(const CssPropertyRef& property,
                             CascadePriority priority,
                             CascadeResolver& resolver);

  // What `value` of the declaration with `priority` comes to, without
  // references and the keywords that go back to another declaration. `tree` is
  // that of its sheet, or null for none. `origin` gets the origin of the one
  // that counts.
  Value Resolve(const CssPropertyRef& property,
                const CssValue& value,
                const Node* tree,
                CascadePriority priority,
                CascadeOrigin& origin,
                CascadeResolver& resolver);
  Value ResolveSubstitutions(const CssPropertyRef& property,
                             const CssValue& value,
                             const Node* tree,
                             CascadeResolver& resolver);
  Value ResolveCustomProperty(const CssPropertyRef& property,
                              const CssUnparsedDeclarationValue& declaration,
                              const Node* tree,
                              CascadeResolver& resolver);
  // Says that the value of a registered custom property with the tokens `data`
  // goes by the element's font-size or line-height, which may be in a circle
  // with it.
  void DetectCyclesOfUnits(const CssPropertyRef& property,
                           const CssVariableData& data,
                           CascadeResolver& resolver) const;
  Value ResolveVariableReference(const CssPropertyRef& property,
                                 const CssUnparsedDeclarationValue& value,
                                 const Node* tree,
                                 CascadeResolver& resolver);
  Value ResolvePendingSubstitution(const CssPropertyRef& property,
                                   const CssPendingSubstitutionValue& value,
                                   const Node* tree,
                                   CascadeResolver& resolver);
  // ResolveFlipRevert(): the value that `value` takes from another property,
  // turned as its tactic says.
  Value ResolveFlipRevert(const CssPropertyRef& property,
                          const CssFlipRevertValue& value,
                          const Node* tree,
                          CascadePriority priority,
                          CascadeOrigin& origin,
                          CascadeResolver& resolver);
  // Goes on with the declaration at `to`, or with none for null.
  Value ResolveRevertTo(const CascadePriority* to,
                        const CssPropertyRef& property,
                        CascadePriority priority,
                        CascadeOrigin& origin,
                        CascadeResolver& resolver);

  // What follows is in style_cascade_substitution.cc.

  struct FunctionFrame;
  // Where a reference stands.
  struct Scope {
    STACK_ALLOCATED();

   public:
    // The tree to look for a function from, or null for no tree's sheet.
    const Node* tree;
    const CssParserContext& context;
    // The call of an @function whose body it is in, or null.
    FunctionFrame* function = nullptr;
  };

  // `data` with each reference replaced, or null if one is invalid.
  scoped_refptr<const CssVariableData> ResolveVariableData(
      const CssVariableData& data,
      const Scope& scope,
      CascadeResolver& resolver);
  // These append to `out` what the rest of the stream, or the arguments of the
  // function that it is in, come to. They return false where that is invalid.
  bool ResolveTokensInto(CssTokenStream& stream,
                         const Scope& scope,
                         CascadeResolver& resolver,
                         CssTokenType stop_type,
                         CssTokenSequence& out);
  bool ResolveVarInto(CssTokenStream& stream,
                      const Scope& scope,
                      CascadeResolver& resolver,
                      CssTokenSequence& out);
  bool ResolveEnvInto(CssTokenStream& stream,
                      const Scope& scope,
                      CascadeResolver& resolver,
                      CssTokenSequence& out);
  bool ResolveAutoBaseInto(CssTokenStream& stream,
                           const Scope& scope,
                           CascadeResolver& resolver,
                           CssTokenSequence& out);
  bool ResolveAttrInto(CssTokenStream& stream,
                       const Scope& scope,
                       CascadeResolver& resolver,
                       CssTokenSequence& out);
  bool ResolveIfInto(CssTokenStream& stream,
                     const Scope& scope,
                     CascadeResolver& resolver,
                     CssTokenSequence& out);
  bool ResolveFunctionInto(const std::u16string& name,
                           CssTokenStream& stream,
                           const Scope& scope,
                           CascadeResolver& resolver,
                           CssTokenSequence& out);
  // Appends `data`, or the fallback that the stream has next for null.
  bool AppendDataWithFallback(const CssVariableData* data,
                              CssTokenStream& stream,
                              const Scope& scope,
                              CascadeResolver& resolver,
                              CssTokenSequence& out);
  bool HasBaseAppearance() const;

  // What var() of the name is, with null for no value, or nothing where the
  // reference is in a circle.
  std::optional<scoped_refptr<const CssVariableData>> FindVariable(
      const std::u16string& name,
      const CssParserContext& context,
      FunctionFrame* function,
      CascadeResolver& resolver);

  // For if(). `is_attr_tainted` becomes true if the answer goes by an
  // attribute.
  bool EvaluateIfCondition(CssTokenStream& stream,
                           const Scope& scope,
                           CascadeResolver& resolver,
                           bool& is_attr_tainted);
  KleeneValue EvaluateStyleFeature(const MediaQueryExp& feature,
                                   const Scope& scope,
                                   CascadeResolver& resolver,
                                   bool& is_attr_tainted);
  // As Blink's ResolveLikeVar(): the value of var() with the text `name`, or
  // null for none.
  scoped_refptr<const CssVariableData> ResolveLikeVar(
      std::u16string_view name,
      const CssParserContext& context,
      FunctionFrame* function,
      CascadeResolver& resolver);
  Value ResolveAsNumber(const CssUnparsedDeclarationValue& value,
                        const Scope& scope,
                        CascadeResolver& resolver,
                        CssParserLocalContext& local_context,
                        bool& is_attr_tainted);

  // For the functions of @function.
  using Variables = std::
      map<std::u16string, scoped_refptr<const CssVariableData>, std::less<>>;
  // The last declaration of each name, and of the result, whose conditions
  // hold. `order` gets the names as they come first.
  void FlattenFunctionBody(const StyleRuleList& rules,
                           scoped_refptr<const CssVariableData>& result,
                           Variables& locals,
                           std::vector<std::u16string_view>& order);
  void ApplyLocalVariables(const CssParserContext& context,
                           FunctionFrame& frame,
                           CascadeResolver& resolver);
  // Gives the frame's variable its value, if it declares one of the name.
  void ApplyLocalVariable(const std::u16string& name,
                          const CssParserContext& context,
                          FunctionFrame& frame,
                          CascadeResolver& resolver);
  scoped_refptr<const CssVariableData> ResolveLocalVariable(
      const std::u16string& name,
      const CssVariableData& unresolved,
      const CssParserContext& context,
      FunctionFrame& frame,
      CascadeResolver& resolver);
  // What the keyword comes to as the value of a variable that no declaration is
  // left to go back from.
  scoped_refptr<const CssVariableData> KeywordVariableData(
      const std::u16string& name,
      const CssWideKeywordValue& keyword,
      const CssParserContext& context,
      FunctionFrame* function,
      CascadeResolver& resolver);
  // Null for any type.
  const CssSyntaxDefinition* FindVariableType(
      std::u16string_view name,
      const FunctionFrame* function) const;
  static CssParserLocalContext LocalContextOf(CssPropertyName name,
                                              const FunctionFrame* function);
  // `unresolved` as a computed value of `type`, or of any for null, so that a
  // calculation does not grow with every function that it goes through.
  scoped_refptr<const CssVariableData> ResolveTypedExpression(
      const CssVariableData& unresolved,
      const CssSyntaxDefinition* type,
      const Scope& scope,
      CascadeResolver& resolver,
      CssParserLocalContext& local_context);

  const CssValue& ValueAt(CascadePriority priority) const;
  const CssParserContext& ParserContextOf(
      const CssUnparsedDeclarationValue& value) const;
  // The property that a surrogate stands for, or `property` itself.
  CssPropertyRef PhysicalProperty(const CssPropertyRef& property);
  // The tree of the sheet with the declaration, which names in it are of and
  // its functions are looked up from, or null.
  const Node* TreeOf(CascadePriority priority) const;

  const MatchResult& match_result_;
  StyleResolverState& state_;
  CascadeMap map_;
  // The tree of the anchor functions in the value that is being resolved, which
  // can come from another declaration. None without such functions.
  std::optional<const Node*> anchor_functions_tree_;
  // Both null in Apply().
  const ComputedStyle* base_style_ = nullptr;
  const ActiveInterpolations* interpolations_ = nullptr;
  // Whether a declaration was for a surrogate, so that it would be for another
  // property in another writing mode or direction.
  bool has_surrogates_ = false;
  bool effective_zoom_changed_ = false;
};

}  // namespace mitto

#endif  // MITTO_STYLE_STYLE_CASCADE_H_
