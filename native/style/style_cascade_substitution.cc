// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// CSS Media Query Evaluator
//
// Copyright (C) 2006 Kimmo Kinnunen <kimmo.t.kinnunen@nokia.com>.
// Copyright (C) 2013 Apple Inc. All rights reserved.
// Copyright (C) 2013 Intel Corporation. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// What the references in a value come to: var(), env(), attr(), if() and the
// functions of @function.
//
// Upstream: third_party/blink/renderer/core/css/media_query_evaluator.cc
// Upstream: third_party/blink/renderer/core/css/resolver/style_cascade.cc

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/containers/span.h"
#include "base/memory/ref_counted.h"
#include "base/memory/stack_allocated.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_attr_type.h"
#include "mitto/css/css_if_parser.h"
#include "mitto/css/css_invalid_variable_value.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_parser.h"
#include "mitto/css/css_property_value.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_syntax_definition.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_variable_parser.h"
#include "mitto/css/css_wide_keyword_value.h"
#include "mitto/css/media_query.h"
#include "mitto/css/media_query_evaluator.h"
#include "mitto/css/property_registration.h"
#include "mitto/css/style_rule.h"
#include "mitto/style/custom_property.h"
#include "mitto/style/environment_variables.h"
#include "mitto/style/registered_value.h"
#include "mitto/style/style_builder.h"
#include "mitto/style/style_builder_converter.h"
#include "mitto/style/style_cascade.h"
#include "mitto/style/style_initial_data.h"
#include "mitto/style/variable_names.h"

namespace mitto {

// One call of an @function.
struct StyleCascade::FunctionFrame {
  STACK_ALLOCATED();

 public:
  using Types =
      std::map<std::u16string, const CssSyntaxDefinition*, std::less<>>;

  // Null without a value of the name's own, or with one that is invalid, which
  // hides those of the frames around it all the same.
  static std::optional<scoped_refptr<const CssVariableData>> Find(
      const Variables& variables,
      std::u16string_view name) {
    const auto found = variables.find(name);
    return found == variables.end() ? std::nullopt
                                    : std::optional(found->second);
  }

  const CssSyntaxDefinition* TypeOf(std::u16string_view name) const {
    const auto found = types.find(name);
    return found == types.end() ? nullptr : found->second;
  }

  const StyleRuleFunction& function;
  // That of the sheet with the function, where its body looks for others.
  const Node* tree;
  const Variables& arguments;
  // What the body declares, each with its value once something needs it.
  const Variables& unresolved_locals;
  // Their names in the order that they come first, by which Blink's hash
  // table of them gives the order to resolve them in.
  base::span<const std::u16string_view> unresolved_order;
  Variables locals;
  // Those of the parameters.
  const Types& types;
  // Of the call that this one is in, whose variables the body sees too.
  FunctionFrame* parent;
  int invocation;
};

namespace {

// The name at the start of the arguments of var(), env() or attr(), which the
// parser has checked.
std::u16string ConsumeVariableName(CssTokenStream& stream) {
  stream.ConsumeWhitespace();
  CssToken token = stream.ConsumeIncludingWhitespace();
  CHECK(token.type == CssTokenType::kIdent);
  return std::move(token.value);
}

// The keyword that all of `data` is, or null.
scoped_refptr<const CssValue> ParseAsCssWideKeyword(
    const CssVariableData& data,
    const CssParserContext& context) {
  CssTokenStream stream(data.OriginalText());
  stream.ConsumeWhitespace();
  bool important = false;
  return CssPropertyParser::ConsumeCssWideKeyword(
      stream, context, /*allow_important_annotation=*/false, important);
}

// Whether `text` is the name of a custom property and nothing more, which
// counts as var() of it in a <style-range>.
bool IsVariableNameOnly(std::u16string_view text) {
  if (!CssVariableParser::IsValidVariableName(text)) {
    return false;
  }
  CssTokenStream stream(text);
  if (stream.Peek().type != CssTokenType::kIdent) {
    return false;
  }
  stream.ConsumeIncludingWhitespace();
  return stream.AtEnd();
}

// EqualsIgnoringAttrTainting()
bool HaveSameText(const CssVariableData& a, const CssVariableData& b) {
  return a.OriginalText() == b.OriginalText();
}

bool HasRandomFunctions(const CssVariableData& data) {
  return data.features().Has(CssVariableData::Feature::kRandomFunctions);
}

// https://drafts.csswg.org/css-cascade-5/#cascade-dependent-keyword
bool IsCascadeDependentKeyword(const CssWideKeywordValue& keyword) {
  return keyword.value_id() == CssValueId::kRevert ||
         keyword.value_id() == CssValueId::kRevertLayer ||
         keyword.value_id() == CssValueId::kRevertRule;
}

KleeneValue ToKleeneValue(bool value) {
  return value ? KleeneValue::kTrue : KleeneValue::kFalse;
}

}  // namespace

bool StyleCascade::ResolveTokensInto(CssTokenStream& stream,
                                     const Scope& scope,
                                     CascadeResolver& resolver,
                                     CssTokenType stop_type,
                                     CssTokenSequence& out) {
  bool success = true;
  size_t nesting_level = 0;
  while (true) {
    const CssToken& token = stream.Peek();
    if (token.type == CssTokenType::kEndOfFile ||
        (token.type == stop_type && nesting_level == 0)) {
      break;
    }
    // A failure leaves nothing to use, but what comes after it can still close
    // a circle of references.
    switch (token.FunctionId()) {
      case CssValueId::kVar: {
        const CssTokenStream::BlockGuard guard(stream);
        success &= ResolveVarInto(stream, scope, resolver, out);
        continue;
      }
      case CssValueId::kEnv: {
        const CssTokenStream::BlockGuard guard(stream);
        success &= ResolveEnvInto(stream, scope, resolver, out);
        continue;
      }
      case CssValueId::kAttr: {
        const CssTokenStream::BlockGuard guard(stream);
        state_.builder().SetHasAttrFunction();
        success &= ResolveAttrInto(stream, scope, resolver, out);
        continue;
      }
      case CssValueId::kInternalAutoBase: {
        const CssTokenStream::BlockGuard guard(stream);
        success &= ResolveAutoBaseInto(stream, scope, resolver, out);
        continue;
      }
      case CssValueId::kIf: {
        const CssTokenStream::BlockGuard guard(stream);
        success &= ResolveIfInto(stream, scope, resolver, out);
        continue;
      }
      default:
        break;
    }
    if (token.type == CssTokenType::kFunction &&
        CssVariableParser::IsValidVariableName(token.value) &&
        state_.features().IsEnabled(bindings::RuntimeFeature::kCSSFunctions)) {
      const std::u16string name = token.value;
      const CssTokenStream::BlockGuard guard(stream);
      success &= ResolveFunctionInto(name, stream, scope, resolver, out);
      continue;
    }
    if (token.block_type == CssBlockType::kBlockStart) {
      ++nesting_level;
    } else if (token.block_type == CssBlockType::kBlockEnd) {
      if (nesting_level == 0) {
        break;
      }
      --nesting_level;
    }
    const size_t start = stream.Offset();
    const CssToken& consumed = stream.ConsumeRaw();
    const size_t end = stream.Offset();
    out.Append(consumed, stream.StringRangeAt(start, end - start),
               stream.IsAttrTainted(start, end));
  }
  return success;
}

scoped_refptr<const CssVariableData> StyleCascade::ResolveVariableData(
    const CssVariableData& data,
    const Scope& scope,
    CascadeResolver& resolver) {
  CssTokenSequence sequence(data);
  CssTokenStream stream(data.OriginalText());
  if (!ResolveTokensInto(stream, scope, resolver, CssTokenType::kEndOfFile,
                         sequence) ||
      sequence.Text().size() > CssVariableData::kMaxVariableLength) {
    return nullptr;
  }
  return sequence.BuildVariableData();
}

bool StyleCascade::AppendDataWithFallback(const CssVariableData* data,
                                          CssTokenStream& stream,
                                          const Scope& scope,
                                          CascadeResolver& resolver,
                                          CssTokenSequence& out) {
  if (data) {
    return out.Append(*data);
  }
  if (stream.Peek().type != CssTokenType::kComma) {
    return false;
  }
  stream.Consume();
  stream.ConsumeWhitespace();
  CssTokenSequence fallback;
  return ResolveTokensInto(stream, scope, resolver, CssTokenType::kEndOfFile,
                           fallback) &&
         out.AppendFallback(fallback, !fallback.AttrTaintRanges().empty());
}

// var()

std::optional<scoped_refptr<const CssVariableData>> StyleCascade::FindVariable(
    const std::u16string& name,
    const CssParserContext& context,
    FunctionFrame* function,
    CascadeResolver& resolver) {
  // In the body of a function, what it declares hides its arguments, they hide
  // what the functions around it have, and those hide the custom properties:
  // https://drafts.csswg.org/css-mixins-1/#locally-substitute-a-var
  for (FunctionFrame* frame = function; frame; frame = frame->parent) {
    ApplyLocalVariable(name, context, *frame, resolver);
    if (auto local = FunctionFrame::Find(frame->locals, name)) {
      return local;
    }
    if (auto argument = FunctionFrame::Find(frame->arguments, name)) {
      return argument;
    }
  }
  const CssPropertyRef property{std::u16string_view(name)};
  if (!resolver.DetectCycle(property)) {
    LookupAndApply(property, resolver);
  }
  if (resolver.InCycle()) {
    // Either this property or one that it needs is in the circle.
    return std::nullopt;
  }
  const CssVariableData* data = state_.builder().GetVariableData(name);
  // https://drafts.csswg.org/css-variables/#animation-tainted
  const CssPropertyRef* const user = resolver.CurrentProperty();
  if (data && data->IsAnimationTainted() && user &&
      user->Get().IsAnimationAffecting()) {
    data = nullptr;
  }
  return base::WrapRefCounted(data);
}

bool StyleCascade::ResolveVarInto(CssTokenStream& stream,
                                  const Scope& scope,
                                  CascadeResolver& resolver,
                                  CssTokenSequence& out) {
  const std::optional<scoped_refptr<const CssVariableData>> data = FindVariable(
      ConsumeVariableName(stream), scope.context, scope.function, resolver);
  return data &&
         AppendDataWithFallback(data->get(), stream, scope, resolver, out);
}

// env()

bool StyleCascade::ResolveEnvInto(CssTokenStream& stream,
                                  const Scope& scope,
                                  CascadeResolver& resolver,
                                  CssTokenSequence& out) {
  state_.builder().SetHasEnv();
  const std::u16string name = ConsumeVariableName(stream);
  bool has_indices = false;
  while (stream.Peek().type == CssTokenType::kNumber) {
    stream.ConsumeIncludingWhitespace();
    has_indices = true;
  }
  const scoped_refptr<const CssVariableData> data =
      has_indices ? nullptr : EnvironmentVariable(name);
  // As in Blink, a fallback in a function does not see the variables there.
  return AppendDataWithFallback(data.get(), stream,
                                {.tree = scope.tree, .context = scope.context},
                                resolver, out);
}

// -internal-auto-base(<value>, <value with base appearance>)

bool StyleCascade::ResolveAutoBaseInto(CssTokenStream& stream,
                                       const Scope& scope,
                                       CascadeResolver& resolver,
                                       CssTokenSequence& out) {
  const CssPropertyRef appearance(CssPropertyId::kAppearance);
  if (resolver.DetectCycle(appearance)) {
    return false;
  }
  LookupAndApply(appearance, resolver);
  if (HasBaseAppearance()) {
    stream.SkipUntilPeekedTypeIs<CssTokenType::kComma>();
    if (stream.AtEnd()) {
      // Only Chrome's own sheets are parsed with the function, so a page's
      // declaration can have any argument here.
      return false;
    }
    stream.ConsumeIncludingWhitespace();
  }
  return ResolveTokensInto(stream,
                           {.tree = scope.tree, .context = scope.context},
                           resolver, CssTokenType::kComma, out);
}

bool StyleCascade::HasBaseAppearance() const {
  const StyleResolverState::ElementContext& element = state_.element();
  if (element.SupportsBaseAppearance(state_.builder().Appearance())) {
    return true;
  }
  // What has no look of its own follows what it is a part of.
  return state_.builder().InBaseAppearance() &&
         (element.IsFileSelectorButton() ||
          !(element.SupportsBaseAppearance(AppearanceValue::kBase) ||
            element.SupportsBaseAppearance(AppearanceValue::kBaseSelect)));
}

// attr()

bool StyleCascade::ResolveAttrInto(CssTokenStream& stream,
                                   const Scope& scope,
                                   CascadeResolver& resolver,
                                   CssTokenSequence& out) {
  std::u16string name;
  std::optional<CssAttrType> given_type;
  if (state_.features().IsEnabled(
          bindings::RuntimeFeature::kCSSArgumentGrammar)) {
    // The argument is checked only once its own references are put in.
    CssTokenSequence argument;
    if (!ResolveTokensInto(stream, scope, resolver, CssTokenType::kComma,
                           argument)) {
      return false;
    }
    const std::u16string text = argument.Text();
    CssTokenStream argument_stream(text);
    argument_stream.ConsumeWhitespace();
    if (argument_stream.Peek().type != CssTokenType::kIdent) {
      return false;
    }
    name = ConsumeVariableName(argument_stream);
    given_type = CssAttrType::Consume(argument_stream, state_.features());
    if (!argument_stream.AtEnd()) {
      return false;
    }
  } else {
    name = ConsumeVariableName(stream);
    given_type = CssAttrType::Consume(stream, state_.features());
  }
  const CssAttrType type = given_type.value_or(CssAttrType());

  const CascadeResolver::Node node = CascadeResolver::Node::Attribute(name);
  if (resolver.DetectCycle(node)) {
    return false;
  }
  const CascadeResolver::AutoLock lock(node, resolver);

  std::optional<std::u16string> text;
  if (const std::u16string* const attribute =
          state_.element().FindAttribute(name)) {
    text = *attribute;
  }
  // An attribute that parses with a syntax can have references too:
  // https://drafts.csswg.org/css-values-5/#parse-with-a-syntax
  if (text && type.syntax()) {
    CssTokenSequence sequence;
    CssTokenStream attribute_stream(*text);
    if (CssVariableParser::ParseDeclarationValue(
            *text, /*is_animation_tainted=*/false, scope.context) &&
        ResolveTokensInto(attribute_stream, scope, resolver,
                          CssTokenType::kEndOfFile, sequence)) {
      text = sequence.Text();
    } else {
      text.reset();
    }
  }
  if (text && !resolver.InCycle()) {
    CssParserLocalContext local_context =
        CssParserLocalContext::WithoutProperty();
    if (const Value value = type.Parse(*text, scope.context, local_context)) {
      return out.Append(value->CssText(), /*is_attr_tainted=*/true);
    }
  }

  CssTokenSequence fallback;
  if (stream.Peek().type == CssTokenType::kComma) {
    stream.ConsumeIncludingWhitespace();
    if (!ResolveTokensInto(stream, scope, resolver, CssTokenType::kEndOfFile,
                           fallback)) {
      return false;
    }
  } else if (!given_type) {
    // The fallback of an attr() of neither is the empty string:
    // https://drafts.csswg.org/css-values-5/#attr-notation
    fallback.Append(u"''", /*is_attr_tainted=*/true);
  } else {
    return false;
  }
  return out.AppendFallback(fallback, /*is_attr_tainted=*/true);
}

// if()

scoped_refptr<const CssVariableData> StyleCascade::ResolveLikeVar(
    std::u16string_view name,
    const CssParserContext& context,
    FunctionFrame* function,
    CascadeResolver& resolver) {
  CssTokenStream stream(name);
  return FindVariable(ConsumeVariableName(stream), context, function, resolver)
      .value_or(nullptr);
}

KleeneValue StyleCascade::EvaluateContainerStyleFeature(
    const MediaQueryExp& feature,
    const Node* tree,
    const CssParserContext& context,
    StyleResolverState& state) {
  const MatchResult no_declarations;
  StyleCascade cascade(no_declarations, state);
  const Scope scope{.tree = tree, .context = context};
  const MediaQueryExpBounds& bounds = feature.bounds;
  if (bounds.IsRange()) {
    CssParserLocalContext local_context =
        CssParserLocalContext::WithoutProperty();
    bool is_attr_tainted = false;
    const auto resolve = [&](const CssValue& value, Value& number) {
      const auto& unparsed = To<CssUnparsedDeclarationValue>(value);
      if (HasRandomFunctions(unparsed.VariableData())) {
        return KleeneValue::kUnknown;
      }
      // Each side counts the calls of functions for itself.
      CascadeResolver resolver;
      number = cascade.ResolveAsNumber(unparsed, scope, resolver, local_context,
                                       is_attr_tainted);
      return ToKleeneValue(!!number);
    };
    Value reference;
    KleeneValue result = resolve(*feature.reference, reference);
    if (result != KleeneValue::kTrue) {
      return result;
    }
    for (const bool is_left : {true, false}) {
      const MediaQueryExpComparison& comparison =
          is_left ? bounds.left : bounds.right;
      if (!comparison.IsValid()) {
        continue;
      }
      Value bound;
      const KleeneValue resolved =
          resolve(comparison.value.GetCssValue(), bound);
      if (resolved != KleeneValue::kTrue) {
        return resolved;
      }
      if (MediaQueryEvaluator::EvalStyleRange(*reference, *bound, comparison.op,
                                              /*is_reversed=*/is_left) !=
          KleeneValue::kTrue) {
        result = KleeneValue::kFalse;
      }
    }
    return result;
  }

  // style(--a) asks for another value than the initial one.
  const bool has_value = bounds.right.IsValid();
  Value query =
      has_value
          ? base::WrapRefCounted(&bounds.right.value.GetCssValue())
          : base::MakeRefCounted<CssWideKeywordValue>(CssValueId::kInitial);
  if (const auto* const keyword = DynamicTo<CssWideKeywordValue>(query)) {
    if (IsCascadeDependentKeyword(*keyword)) {
      return KleeneValue::kFalse;
    }
  } else {
    const CssVariableData& data =
        To<CssUnparsedDeclarationValue>(*query).VariableData();
    if (HasRandomFunctions(data)) {
      return KleeneValue::kUnknown;
    }
    if (data.NeedsVariableResolution()) {
      CascadeResolver resolver;
      scoped_refptr<const CssVariableData> resolved =
          cascade.ResolveVariableData(data, scope, resolver);
      if (resolved && HasRandomFunctions(*resolved)) {
        return KleeneValue::kUnknown;
      }
      // With an invalid reference it asks for a property without a value.
      query = resolved
                  ? Value(base::MakeRefCounted<CssUnparsedDeclarationValue>(
                        std::move(resolved), &context))
                  : base::MakeRefCounted<CssInvalidVariableValue>();
    }
  }

  // StyleResolver::ComputeValue(): what the property would be in the container
  // with that value.
  const std::u16string& name = feature.feature;
  const scoped_refptr<const CssVariableData> data =
      base::WrapRefCounted(state.builder().GetVariableData(name));
  const Value computed = CustomPropertyValue(state.builder(), name);
  ApplyProperty(CssPropertyRef(name), *query, state);
  const Value queried = state.HasUnsupportedGuaranteedInvalid()
                            ? nullptr
                            : CustomPropertyValue(state.builder(), name);
  const auto* const tokens = DynamicTo<CssUnparsedDeclarationValue>(queried);
  if (!tokens) {
    return ToKleeneValue(CssValuesEquivalent(queried.get(), computed.get()) ==
                         has_value);
  }
  if (HasRandomFunctions(tokens->VariableData()) ||
      (data && HasRandomFunctions(*data))) {
    return KleeneValue::kUnknown;
  }
  // As in Blink, also where style(--a) finds the initial value of a property
  // that is registered with any syntax.
  return ToKleeneValue(data && HaveSameText(*data, tokens->VariableData()));
}

StyleCascade::Value StyleCascade::ResolveAsNumber(
    const CssUnparsedDeclarationValue& value,
    const Scope& scope,
    CascadeResolver& resolver,
    CssParserLocalContext& local_context,
    bool& is_attr_tainted) {
  const std::u16string& text = value.VariableData().OriginalText();
  scoped_refptr<const CssVariableData> data;
  if (IsVariableNameOnly(text)) {
    data = ResolveLikeVar(text, scope.context, scope.function, resolver);
  } else {
    CssTokenSequence sequence;
    CssTokenStream stream(text);
    if (ResolveTokensInto(stream, scope, resolver, CssTokenType::kEndOfFile,
                          sequence) &&
        sequence.Text().size() <= CssVariableData::kMaxVariableLength) {
      data = sequence.BuildVariableData();
    }
  }
  if (!data) {
    return nullptr;
  }
  is_attr_tainted |= data->IsAttrTainted();

  local_context.SetRandomValueCount(resolver.RandomValueCount());
  const Value parsed = CssSyntaxDefinition::CreateNumeric().Parse(
      data->OriginalText(), scope.context, local_context);
  if (!parsed) {
    return nullptr;
  }
  resolver.SetRandomValueCount(local_context.RandomValueCount());
  // A random() needs a property to take its key from, which the style() of a
  // container query has not.
  const auto* const number = DynamicTo<CssPrimitiveValue>(parsed.get());
  if (!resolver.CurrentProperty() && number && number->HasRandomFunctions()) {
    return nullptr;
  }
  return style_builder_converter::ConvertRegisteredPropertyValue(
      state_, *parsed, /*parser_context=*/nullptr);
}

KleeneValue StyleCascade::EvaluateStyleFeature(const MediaQueryExp& feature,
                                               const Scope& scope,
                                               CascadeResolver& resolver,
                                               bool& is_attr_tainted) {
  const CssPropertyRef* const property = resolver.CurrentProperty();
  CssParserLocalContext local_context =
      property ? LocalContextOf(property->IsCustomProperty()
                                    ? CssPropertyName(std::u16string(
                                          property->custom_property_name()))
                                    : CssPropertyName(property->id()),
                                scope.function)
               : CssParserLocalContext::WithoutProperty();
  local_context.SetIsInCondition();

  const MediaQueryExpBounds& bounds = feature.bounds;
  if (bounds.IsRange()) {
    const Value reference = ResolveAsNumber(*feature.reference, scope, resolver,
                                            local_context, is_attr_tainted);
    if (!reference) {
      return KleeneValue::kFalse;
    }
    // Blink looks at the right one even if the left one does not match, which
    // counts its random() values too, but not if the left one is no number.
    KleeneValue result = KleeneValue::kTrue;
    for (const bool is_left : {true, false}) {
      const MediaQueryExpComparison& comparison =
          is_left ? bounds.left : bounds.right;
      if (!comparison.IsValid()) {
        continue;
      }
      const Value bound = ResolveAsNumber(
          To<CssUnparsedDeclarationValue>(comparison.value.GetCssValue()),
          scope, resolver, local_context, is_attr_tainted);
      if (!bound) {
        return KleeneValue::kFalse;
      }
      if (MediaQueryEvaluator::EvalStyleRange(*reference, *bound, comparison.op,
                                              /*is_reversed=*/is_left) !=
          KleeneValue::kTrue) {
        result = KleeneValue::kFalse;
      }
    }
    return result;
  }

  const std::u16string& name = feature.feature;
  const scoped_refptr<const CssVariableData> computed =
      ResolveLikeVar(name, scope.context, scope.function, resolver);
  if (resolver.InCycle()) {
    return KleeneValue::kFalse;
  }
  is_attr_tainted |= computed && computed->IsAttrTainted();
  if (!bounds.right.IsValid()) {
    return ToKleeneValue(!!computed);
  }

  const CssValue& query = bounds.right.value.GetCssValue();
  scoped_refptr<const CssVariableData> queried;
  if (const auto* const keyword = DynamicTo<CssWideKeywordValue>(&query)) {
    // Not IsCascadeDependentKeyword(): in Blink, revert-rule asks for a
    // property without a value here.
    if (keyword->value_id() == CssValueId::kRevert ||
        keyword->value_id() == CssValueId::kRevertLayer) {
      return KleeneValue::kFalse;
    }
    queried = KeywordVariableData(name, *keyword, scope.context, scope.function,
                                  resolver);
    if (!computed && !queried) {
      // style(--a: initial) asks for a property without a value.
      return KleeneValue::kTrue;
    }
  } else {
    queried = ResolveTypedExpression(
        To<CssUnparsedDeclarationValue>(query).VariableData(),
        FindVariableType(name, scope.function), scope, resolver, local_context);
  }
  if (!computed || !queried) {
    return KleeneValue::kFalse;
  }
  is_attr_tainted |= queried->IsAttrTainted();
  return ToKleeneValue(HaveSameText(*computed, *queried));
}

// Consumes the condition and the colon after it.
bool StyleCascade::EvaluateIfCondition(CssTokenStream& stream,
                                       const Scope& scope,
                                       CascadeResolver& resolver,
                                       bool& is_attr_tainted) {
  class Visitor final : public ConditionalExpNodeVisitor {
    STACK_ALLOCATED();

   public:
    Visitor(StyleCascade& cascade,
            const Scope& scope,
            CascadeResolver& resolver,
            bool& is_attr_tainted)
        : cascade_(cascade),
          scope_(scope),
          resolver_(resolver),
          is_attr_tainted_(is_attr_tainted) {}

    KleeneValue EvaluateFeature(const MediaQueryExp& exp) override {
      return cascade_.EvaluateStyleFeature(exp, scope_, resolver_,
                                           is_attr_tainted_);
    }
    KleeneValue EvaluateMediaQuerySet(const MediaQuerySet& query_set) override {
      cascade_.state_.builder().SetAffectedByFunctionalMedia();
      return ToKleeneValue(
          cascade_.state_.element().MatchesMediaQueries(query_set));
    }

   private:
    StyleCascade& cascade_;
    const Scope& scope_;
    CascadeResolver& resolver_;
    bool& is_attr_tainted_;
  };

  const std::unique_ptr<ConditionalExpNode> condition =
      ConsumeIfCondition(stream, scope.context);
  CHECK(condition);
  stream.ConsumeWhitespace();
  CHECK(stream.Peek().type == CssTokenType::kColon);
  stream.ConsumeIncludingWhitespace();
  Visitor visitor(*this, scope, resolver, is_attr_tainted);
  return condition->Evaluate(visitor) == KleeneValue::kTrue;
}

bool StyleCascade::ResolveIfInto(CssTokenStream& stream,
                                 const Scope& scope,
                                 CascadeResolver& resolver,
                                 CssTokenSequence& out) {
  stream.ConsumeWhitespace();
  // What a condition asks about an attribute taints the value that it picks.
  bool is_attr_tainted = false;
  while (!EvaluateIfCondition(stream, scope, resolver, is_attr_tainted)) {
    stream.SkipUntilPeekedTypeIs<CssTokenType::kSemicolon>();
    if (stream.AtEnd()) {
      return false;
    }
    stream.ConsumeIncludingWhitespace();
    if (stream.AtEnd()) {
      return false;
    }
  }
  CssTokenSequence result;
  return ResolveTokensInto(stream, scope, resolver, CssTokenType::kSemicolon,
                           result) &&
         out.Append(result, is_attr_tainted);
}

// --name()

bool StyleCascade::ResolveFunctionInto(const std::u16string& name,
                                       CssTokenStream& stream,
                                       const Scope& scope,
                                       CascadeResolver& resolver,
                                       CssTokenSequence& out) {
  state_.builder().SetAffectedByCSSFunction();
  // The arguments are for the tree of the declaration, and the body of the
  // function is for that of the sheet with it.
  const auto [function, tree] = state_.element().FindFunction(name, scope.tree);
  if (!function) {
    return false;
  }
  const CascadeResolver::Node node = CascadeResolver::Node::Function(function);
  if (resolver.DetectCycle(node)) {
    return false;
  }
  const CascadeResolver::AutoLock lock(node, resolver);

  const std::vector<CssFunctionParameter>& parameters = function->Parameters();
  const std::vector<std::u16string> texts =
      CssVariableParser::ConsumeFunctionArguments(stream, parameters.size());
  if (!stream.AtEnd()) {
    return false;
  }
  Variables arguments;
  // The default values of the parameters that have no valid argument, which may
  // refer to other arguments, as the body does.
  Variables unresolved_defaults;
  std::vector<std::u16string_view> defaults_order;
  FunctionFrame::Types types;
  for (size_t i = 0; i < parameters.size(); ++i) {
    const CssFunctionParameter& parameter = parameters[i];
    types.emplace(parameter.name, &parameter.type);
    scoped_refptr<const CssVariableData> argument;
    if (i < texts.size()) {
      CssParserLocalContext local_context =
          LocalContextOf(CssPropertyName(parameter.name), scope.function);
      argument = ResolveTypedExpression(
          *CssVariableData::Create(texts[i], /*is_animation_tainted=*/false,
                                   /*is_attr_tainted=*/false,
                                   /*has_references=*/true),
          &parameter.type, scope, resolver, local_context);
    } else if (!parameter.default_value) {
      return false;
    }
    if (!argument && parameter.default_value) {
      const auto [added, is_new] =
          unresolved_defaults.emplace(parameter.name, parameter.default_value);
      if (is_new) {
        defaults_order.push_back(added->first);
      }
    } else {
      arguments.emplace(parameter.name, std::move(argument));
    }
  }

  const int invocation = resolver.NextFunctionInvocationCount();
  if (!unresolved_defaults.empty()) {
    // They are what a frame of their own declares:
    // https://drafts.csswg.org/css-mixins-1/#evaluate-a-custom-function
    FunctionFrame defaults{.function = *function,
                           .tree = tree,
                           .arguments = arguments,
                           .unresolved_locals = unresolved_defaults,
                           .unresolved_order = defaults_order,
                           .locals = {},
                           .types = types,
                           .parent = scope.function,
                           .invocation = invocation};
    ApplyLocalVariables(scope.context, defaults, resolver);
    if (resolver.InCycle()) {
      return false;
    }
    arguments.merge(defaults.locals);
  }

  scoped_refptr<const CssVariableData> unresolved_result;
  Variables unresolved_locals;
  std::vector<std::u16string_view> locals_order;
  FlattenFunctionBody(function->ChildRules(), unresolved_result,
                      unresolved_locals, locals_order);
  if (!unresolved_result) {
    return false;
  }
  FunctionFrame frame{.function = *function,
                      .tree = tree,
                      .arguments = arguments,
                      .unresolved_locals = unresolved_locals,
                      .unresolved_order = locals_order,
                      .locals = {},
                      .types = types,
                      .parent = scope.function,
                      .invocation = invocation};
  ApplyLocalVariables(scope.context, frame, resolver);
  if (resolver.InCycle()) {
    return false;
  }
  CssParserLocalContext local_context =
      LocalContextOf(CssPropertyName(CssPropertyId::kResult), &frame);
  const scoped_refptr<const CssVariableData> result = ResolveTypedExpression(
      *unresolved_result, &function->ReturnType(),
      {.tree = tree, .context = scope.context, .function = &frame}, resolver,
      local_context);
  return result && out.Append(*result);
}

void StyleCascade::FlattenFunctionBody(
    const StyleRuleList& rules,
    scoped_refptr<const CssVariableData>& result,
    Variables& locals,
    std::vector<std::u16string_view>& order) {
  for (const scoped_refptr<const StyleRuleBase>& rule : rules) {
    if (const auto* const declarations =
            DynamicTo<StyleRuleFunctionDeclarations>(rule.get())) {
      for (const CssPropertyValue& declaration :
           declarations->Descriptors().Properties()) {
        const auto* const value =
            DynamicTo<CssUnparsedDeclarationValue>(&declaration.Value());
        if (!value) {
          continue;
        }
        scoped_refptr<const CssVariableData> data =
            base::WrapRefCounted(&value->VariableData());
        if (declaration.PropertyId() == CssPropertyId::kResult) {
          result = std::move(data);
        } else if (declaration.PropertyId() == CssPropertyId::kVariable) {
          const auto [added, is_new] = locals.insert_or_assign(
              declaration.name().custom_property_name(), std::move(data));
          if (is_new) {
            order.push_back(added->first);
          }
        }
      }
    } else if (const auto* const supports =
                   DynamicTo<StyleRuleSupports>(rule.get())) {
      if (supports->ConditionIsSupported()) {
        FlattenFunctionBody(supports->ChildRules(), result, locals, order);
      }
    } else if (const auto* const media =
                   DynamicTo<StyleRuleMedia>(rule.get())) {
      state_.builder().SetAffectedByFunctionalMedia();
      if (state_.element().MatchesMediaQueries(media->MediaQueries())) {
        FlattenFunctionBody(media->ChildRules(), result, locals, order);
      }
    } else if (const auto* const container =
                   DynamicTo<StyleRuleContainer>(rule.get())) {
      state_.builder().SetHasContainerRelativeValue();
      if (state_.element().MatchesContainerQueries(
              container->ContainerQueries())) {
        FlattenFunctionBody(container->ChildRules(), result, locals, order);
      }
    }
  }
}

void StyleCascade::ApplyLocalVariables(const CssParserContext& context,
                                       FunctionFrame& frame,
                                       CascadeResolver& resolver) {
  for (const std::u16string_view name :
       InHashTableOrderAsInserted(frame.unresolved_order)) {
    ApplyLocalVariable(frame.unresolved_locals.find(name)->first, context,
                       frame, resolver);
  }
}

void StyleCascade::ApplyLocalVariable(const std::u16string& name,
                                      const CssParserContext& context,
                                      FunctionFrame& frame,
                                      CascadeResolver& resolver) {
  const auto unresolved = frame.unresolved_locals.find(name);
  if (unresolved == frame.unresolved_locals.end() ||
      frame.locals.contains(name)) {
    return;
  }
  // One that comes to nothing is there as null, and hides those around it.
  scoped_refptr<const CssVariableData> data =
      ResolveLocalVariable(name, *unresolved->second, context, frame, resolver);
  frame.locals.emplace(name, std::move(data));
}

scoped_refptr<const CssVariableData> StyleCascade::ResolveLocalVariable(
    const std::u16string& name,
    const CssVariableData& unresolved,
    const CssParserContext& context,
    FunctionFrame& frame,
    CascadeResolver& resolver) {
  const CascadeResolver::Node node =
      CascadeResolver::Node::LocalVariable(name, &frame.function);
  if (resolver.DetectCycle(node)) {
    return nullptr;
  }
  const CascadeResolver::AutoLock lock(node, resolver);
  CssParserLocalContext local_context =
      LocalContextOf(CssPropertyName(name), &frame);
  scoped_refptr<const CssVariableData> data = ResolveTypedExpression(
      unresolved, frame.TypeOf(name),
      {.tree = frame.tree, .context = context, .function = &frame}, resolver,
      local_context);
  if (!data) {
    return nullptr;
  }
  if (const Value keyword = ParseAsCssWideKeyword(*data, context)) {
    return KeywordVariableData(name, To<CssWideKeywordValue>(*keyword), context,
                               &frame, resolver);
  }
  return data;
}

scoped_refptr<const CssVariableData> StyleCascade::KeywordVariableData(
    const std::u16string& name,
    const CssWideKeywordValue& keyword,
    const CssParserContext& context,
    FunctionFrame* function,
    CascadeResolver& resolver) {
  const CssValueId id = keyword.value_id();
  if (function) {
    // https://drafts.csswg.org/css-mixins-1/#resolve-function-styles
    if (id == CssValueId::kInitial) {
      return FunctionFrame::Find(function->arguments, name).value_or(nullptr);
    }
    if (id == CssValueId::kInherit) {
      return ResolveLikeVar(name, context, function->parent, resolver);
    }
    return nullptr;
  }
  const bool is_inherited =
      CustomProperty(name, state_.Registration(name)).IsInherited() ||
      state_.is_for_highlight();
  if (id == CssValueId::kInherit ||
      (id == CssValueId::kUnset && is_inherited)) {
    return base::WrapRefCounted(state_.parent_style().GetVariableData(name));
  }
  const StyleInitialData* const initial = state_.builder().InitialData();
  if (initial && (id == CssValueId::kInitial || id == CssValueId::kUnset)) {
    return base::WrapRefCounted(initial->GetVariableData(name));
  }
  return nullptr;
}

const CssSyntaxDefinition* StyleCascade::FindVariableType(
    std::u16string_view name,
    const FunctionFrame* function) const {
  for (const FunctionFrame* frame = function; frame; frame = frame->parent) {
    if (const CssSyntaxDefinition* const type = frame->TypeOf(name)) {
      return type;
    }
  }
  const PropertyRegistration* const registration = state_.Registration(name);
  return registration ? &registration->Syntax() : nullptr;
}

// static
CssParserLocalContext StyleCascade::LocalContextOf(
    CssPropertyName name,
    const FunctionFrame* function) {
  return function
             ? CssParserLocalContext(std::move(name), CssPropertyId::kInvalid,
                                     function->function.Name(),
                                     function->invocation)
             : CssParserLocalContext(std::move(name), CssPropertyId::kInvalid);
}

scoped_refptr<const CssVariableData> StyleCascade::ResolveTypedExpression(
    const CssVariableData& unresolved,
    const CssSyntaxDefinition* type,
    const Scope& scope,
    CascadeResolver& resolver,
    CssParserLocalContext& local_context) {
  scoped_refptr<const CssVariableData> data =
      unresolved.NeedsVariableResolution()
          ? ResolveVariableData(unresolved, scope, resolver)
          : base::WrapRefCounted(&unresolved);
  // CssSyntaxDefinition::Parse() would refuse a CSS-wide keyword for "*".
  if (!data || !type || type->IsUniversal()) {
    return data;
  }
  local_context.SetRandomValueCount(resolver.RandomValueCount());
  const Value value =
      type->Parse(data->OriginalText(), scope.context, local_context);
  if (!value) {
    return nullptr;
  }
  resolver.SetRandomValueCount(local_context.RandomValueCount());
  return RegisteredVariableData(
      *style_builder_converter::ConvertRegisteredPropertyValue(state_, *value,
                                                               &scope.context),
      data->IsAnimationTainted(), data->IsAttrTainted());
}

}  // namespace mitto
