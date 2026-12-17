// Copyright 2014 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/css_at_rule_prelude.h"

#include <optional>

#include "base/memory/scoped_refptr.h"
#include "base/notreached.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_syntax_definition.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_variable_data.h"
#include "mitto/css/css_variable_parser.h"

namespace mitto {

using css_parsing_utils::AtIdent;
using css_parsing_utils::ConsumeCommaIncludingWhitespace;
using css_parsing_utils::ConsumeIfIdent;

namespace {

// Whether the ident may be a <custom-ident>, which `none` may not be here.
bool IsCustomIdentNotNone(const CssToken& token,
                          const bindings::RuntimeFeatureSet& features) {
  return token.type == CssTokenType::kIdent &&
         token.Id() != CssValueId::kNone &&
         !css_parsing_utils::IsCssWideKeyword(token.value, features) &&
         !css_parsing_utils::IsDefaultKeyword(token.value);
}

bool ConsumeDashedIdent(CssTokenStream& stream) {
  const CssToken& token = stream.Peek();
  if (token.type != CssTokenType::kIdent || !token.value.starts_with(u"--")) {
    return false;
  }
  stream.ConsumeIncludingWhitespace();
  return true;
}

// A query in parentheses or a function, which is at least a
// <general-enclosed>, whatever it holds. As in Blink, one that fails leaves the
// stream behind it.
bool ConsumeQueryInParens(CssTokenStream& stream) {
  if (stream.Peek().type != CssTokenType::kLeftParenthesis &&
      stream.Peek().type != CssTokenType::kFunction) {
    return false;
  }
  {
    const CssTokenStream::BlockGuard guard(stream);
    css_parsing_utils::ConsumeAnyValue(stream);
    if (!stream.AtEnd()) {
      return false;
    }
  }
  stream.ConsumeWhitespace();
  return true;
}

// ConditionalParser::ConsumeCondition().
bool ConsumeCondition(CssTokenStream& stream) {
  if (ConsumeIfIdent(stream, "not")) {
    return ConsumeQueryInParens(stream);
  }
  if (!ConsumeQueryInParens(stream)) {
    return false;
  }
  if (AtIdent(stream.Peek(), "and")) {
    while (ConsumeIfIdent(stream, "and")) {
      if (!ConsumeQueryInParens(stream)) {
        return false;
      }
    }
  } else {
    while (ConsumeIfIdent(stream, "or")) {
      if (!ConsumeQueryInParens(stream)) {
        return false;
      }
    }
  }
  return true;
}

// Names with a condition, only a name or only a condition, apart by commas:
// https://drafts.csswg.org/css-conditional-5/#container-rule
bool ConsumeContainerQueries(CssTokenStream& stream,
                             const bindings::RuntimeFeatureSet& features) {
  do {
    const CssToken& token = stream.Peek();
    const bool has_name = IsCustomIdentNotNone(token, features) &&
                          !AtIdent(token, "not") && !AtIdent(token, "and") &&
                          !AtIdent(token, "or");
    if (has_name) {
      stream.ConsumeIncludingWhitespace();
    }
    if (!ConsumeCondition(stream) && !has_name) {
      return false;
    }
    stream.ConsumeWhitespace();
  } while (!stream.AtEnd() && ConsumeCommaIncludingWhitespace(stream));
  return true;
}

bool ConsumeCounterStyleName(CssTokenStream& stream,
                             const CssParserContext& context) {
  const CssToken& token = stream.Peek();
  if (!IsCustomIdentNotNone(token, context.features())) {
    return false;
  }
  if (context.mode() != CssParserMode::kUaSheetMode) {
    switch (token.Id()) {
      case CssValueId::kDecimal:
      case CssValueId::kDisc:
      case CssValueId::kCircle:
      case CssValueId::kSquare:
      case CssValueId::kDisclosureOpen:
      case CssValueId::kDisclosureClosed:
        return false;
      default:
        break;
    }
  }
  stream.ConsumeIncludingWhitespace();
  return true;
}

bool ConsumeFontFamilyNames(CssTokenStream& stream,
                            const bindings::RuntimeFeatureSet& features) {
  do {
    if (css_parsing_utils::ConsumeGenericFamily(stream) ||
        !css_parsing_utils::ConsumeFamilyName(stream, features)) {
      return false;
    }
  } while (ConsumeCommaIncludingWhitespace(stream));
  return true;
}

// Consumes a selector list in parentheses, or nothing.
bool ConsumeScopeBoundary(CssTokenStream& stream,
                          const CssSelectorParserContext& selector_context,
                          CssNestingType nesting_type,
                          const scoped_refptr<const CssSelectorList>& parent) {
  if (stream.Peek().type != CssTokenType::kLeftParenthesis) {
    return false;
  }
  CssTokenStream::RestoringBlockGuard guard(stream);
  stream.ConsumeWhitespace();
  if (!ConsumeCssScopeBoundary(stream, selector_context, nesting_type,
                               parent) ||
      !guard.Release()) {
    return false;
  }
  stream.ConsumeWhitespace();
  return true;
}

// https://drafts.csswg.org/css-mixins-1/#typedef-css-type
std::optional<CssSyntaxDefinition> ConsumeFunctionType(
    CssTokenStream& stream,
    const bindings::RuntimeFeatureSet& features) {
  if (stream.Peek().FunctionId() == CssValueId::kType) {
    CssTokenStream::RestoringBlockGuard guard(stream);
    stream.ConsumeWhitespace();
    std::optional<CssSyntaxDefinition> type =
        CssSyntaxDefinition::Consume(stream, features);
    if (type && guard.Release()) {
      stream.ConsumeWhitespace();
      return type;
    }
  }
  return CssSyntaxDefinition::ConsumeComponent(stream, features);
}

bool ConsumeFunctionParameters(CssTokenStream& stream,
                               const CssParserContext& context) {
  stream.ConsumeWhitespace();
  if (stream.Peek().type == CssTokenType::kRightParenthesis) {
    return true;
  }
  do {
    if (!CssVariableParser::IsValidVariableName(stream.Peek())) {
      return false;
    }
    stream.ConsumeIncludingWhitespace();
    const std::optional<CssSyntaxDefinition> type =
        ConsumeFunctionType(stream, context.features());
    if (stream.Peek().type == CssTokenType::kColon) {
      stream.ConsumeIncludingWhitespace();
      // As in Blink, one that does not parse is as if there were none.
      bool important_ignored = false;
      const scoped_refptr<const CssVariableData> default_value =
          CssVariableParser::ConsumeUnparsedDeclaration(
              stream, {.comma_ends_declaration = true}, important_ignored,
              context);
      CssParserLocalContext local_context =
          CssParserLocalContext::WithoutProperty();
      if (type && default_value && !default_value->NeedsVariableResolution() &&
          !type->Parse(default_value->OriginalText(), context, local_context)) {
        return false;
      }
    }
  } while (ConsumeCommaIncludingWhitespace(stream));
  return stream.Peek().type == CssTokenType::kRightParenthesis;
}

// https://drafts.csswg.org/css-mixins-1/#function-rule
bool ConsumeFunctionSignature(CssTokenStream& stream,
                              const CssParserContext& context) {
  if (stream.Peek().type != CssTokenType::kFunction) {
    return false;
  }
  bool has_parameters = false;
  {
    const CssTokenStream::BlockGuard guard(stream);
    has_parameters = ConsumeFunctionParameters(stream, context);
  }
  stream.ConsumeWhitespace();
  return has_parameters &&
         (!ConsumeIfIdent(stream, "returns") ||
          ConsumeFunctionType(stream, context.features()).has_value());
}

}  // namespace

bool ConsumeUnparsedAtRulePrelude(
    CssAtRuleId id,
    CssTokenStream& stream,
    const CssParserContext& context,
    const CssSelectorParserContext& selector_context,
    CssNestingType nesting_type,
    const scoped_refptr<const CssSelectorList>& parent) {
  switch (id) {
    case CssAtRuleId::kContainer:
      return ConsumeContainerQueries(stream, context.features());
    case CssAtRuleId::kCounterStyle:
      return ConsumeCounterStyleName(stream, context);
    case CssAtRuleId::kFontFeatureValues:
      return ConsumeFontFamilyNames(stream, context.features());
    case CssAtRuleId::kFontPaletteValues:
      return ConsumeDashedIdent(stream);
    case CssAtRuleId::kFunction:
      return ConsumeFunctionSignature(stream, context);
    case CssAtRuleId::kPositionTry:
      if (context.mode() == CssParserMode::kUaSheetMode &&
          stream.Peek().type == CssTokenType::kIdent &&
          stream.Peek().value.starts_with(u"-internal-")) {
        stream.ConsumeIncludingWhitespace();
        return true;
      }
      return ConsumeDashedIdent(stream);
    case CssAtRuleId::kScope:
      ConsumeScopeBoundary(stream, selector_context, nesting_type, parent);
      if (AtIdent(stream.Peek(), "to")) {
        const CssTokenStream::State state = stream.Save();
        stream.ConsumeIncludingWhitespace();
        // & in the limit stands for the root that the rule's start names.
        if (!ConsumeScopeBoundary(stream, selector_context,
                                  CssNestingType::kScope, nullptr)) {
          stream.Restore(state);
        }
      }
      return true;
    case CssAtRuleId::kViewTransition:
      return true;
    default:
      NOTREACHED();
  }
}

}  // namespace mitto
